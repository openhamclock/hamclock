/* WiFiServer for the browser build, in place of ArduinoLib/WiFiServer.cpp.
 *
 * A page can't listen on a port, so devserver.py listens for HamClock's RESTful API instead (see
 * --rest-port) and queues each request. A thread here collects them with a long poll to
 * /rest/next, straight from HamClock's own threads like the TCP relay, so a background tab, whose
 * page script browsers slow down, doesn't slow the API. available() then hands each request to
 * webserver.cpp, unchanged, as a WiFiClient that reads the request and collects the reply (see
 * WiFiClient_wasm.cpp), and the reply goes back to devserver.py with /rest/reply when HamClock
 * closes that client. So checkWebServer() runs every command on HamClock's main thread, as on the
 * other ports.
 */

#include <deque>
#include <map>
#include <mutex>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <unistd.h>

#include <emscripten/eventloop.h>
#include <emscripten/fetch.h>

#include "WiFiClient.h"
#include "WiFiServer.h"
#include "rest_wasm.h"

static std::mutex rest_lock;
static std::deque<int> rest_ready;                  // request ids not yet handed to HamClock
static std::map<int, std::string> rest_requests;    // their bytes, until a client takes them
static bool rest_polling;                           // poller thread started
static std::string rest_base;                       // HC_REST_BASE: the page's server's /rest

// a synchronous request to the page's server from this thread; returns the HTTP status (0 if the
// server could not be reached), the body in *body and the X-Rest-Id header in *id
static int restFetch (const char *method, const char *url, const std::string *data,
                                std::string *body, int *id)
{
    const char *headers[] = {"X-HamClock-Proxy", "1", "Content-Type", "application/octet-stream", NULL};
    emscripten_fetch_attr_t attr;
    emscripten_fetch_attr_init (&attr);
    strcpy (attr.requestMethod, method);
    attr.attributes = EMSCRIPTEN_FETCH_LOAD_TO_MEMORY | EMSCRIPTEN_FETCH_SYNCHRONOUS | EMSCRIPTEN_FETCH_REPLACE;
    attr.requestHeaders = headers;
    if (data && !data->empty()) {
        attr.requestData = data->data();
        attr.requestDataSize = data->size();
    }
    // see syncFetch() in WiFiClient_wasm.cpp for why the keepalive count is managed like this
    emscripten_runtime_keepalive_push();
    emscripten_fetch_t *f = emscripten_fetch (&attr, url);
    if (f && f->status != 0)
        emscripten_runtime_keepalive_pop();
    if (!f)
        return (0);
    int status = f->status;
    if (body)
        body->assign (f->data ? f->data : "", (size_t) f->numBytes);
    if (id) {
        *id = 0;
        size_t n = emscripten_fetch_get_response_headers_length (f);
        std::string hdrs (n + 1, '\0');
        emscripten_fetch_get_response_headers (f, &hdrs[0], n + 1);
        for (char *p = &hdrs[0]; *p; p++)
            if (strncasecmp (p, "x-rest-id:", 10) == 0) {
                *id = atoi (p + 10);
                break;
            }
    }
    emscripten_fetch_close (f);
    return (status);
}

// thread: collect requests from the page's server for as long as HamClock runs
static void *restPoller (void *)
{
    int was = -1;
    for (;;) {
        std::string req;
        int id = 0;
        int status = restFetch ("GET", (rest_base + "/next?wait=20000").c_str(), NULL, &req, &id);
        if (status != was && status != 200 && status != 204)
            printf ("RESTful: the page's server %s (%d); RESTful API unavailable for now\n",
                        status == 404 ? "has no RESTful port" : "is not answering", status);
        if (was > 0 && was != 200 && was != 204 && (status == 200 || status == 204))
            printf ("RESTful: the page's server is passing RESTful requests again\n");
        was = status;
        if (status == 200 && id > 0) {
            std::lock_guard<std::mutex> g (rest_lock);
            rest_requests[id] = req;
            rest_ready.push_back (id);
        } else if (status == 404) {
            usleep (30000000);              // no --rest-port: look now and then in case it's restarted
        } else if (status != 204) {
            usleep (2000000);               // stopped or refusing: try again soon
        }
    }
    return (NULL);
}

bool restTakeRequest (int id, std::string &req)
{
    std::lock_guard<std::mutex> g (rest_lock);
    auto it = rest_requests.find (id);
    if (it == rest_requests.end())
        return (false);
    req.swap (it->second);
    rest_requests.erase (it);
    return (true);
}

void restSendReply (int id, const std::string &reply)
{
    std::string url = rest_base + "/reply?id=" + std::to_string (id);
    int status = restFetch ("POST", url.c_str(), &reply, NULL, NULL);
    if (status != 204)
        printf ("RESTful: could not return reply %d (%d)\n", id, status);
}

WiFiServer::WiFiServer (int newport)
{
    port = newport;
    socket = -1;
}

bool WiFiServer::begin (char ynot[])
{
    std::lock_guard<std::mutex> g (rest_lock);
    const char *base = getenv ("HC_REST_BASE");
    if (!base || !base[0]) {
        strcpy (ynot, "this page's server has no RESTful port");
        return (false);
    }
    rest_base = base;
    if (!rest_polling) {
        pthread_t tid;
        if (pthread_create (&tid, NULL, restPoller, NULL) == 0) {
            pthread_detach (tid);
            rest_polling = true;
        } else {
            strcpy (ynot, "can not start the RESTful request thread");
            return (false);
        }
    }
    socket = port;                          // anything >= 0: "listening"
    return (true);
}

// the next request as a connection, else an inactive WiFiClient
WiFiClient WiFiServer::available()
{
    WiFiClient client;
    int id = 0;
    {
        std::lock_guard<std::mutex> g (rest_lock);
        if (socket < 0 || rest_ready.empty())
            return (client);
        id = rest_ready.front();
        rest_ready.pop_front();
    }
    char cmd[40];
    snprintf (cmd, sizeof(cmd), REST_CONNECT_PREFIX "%d", id);
    client.connectCommand (cmd);
    return (client);
}

WiFiClient WiFiServer::next()
{
    return (available());
}

void WiFiServer::stop()
{
    socket = -1;
}
