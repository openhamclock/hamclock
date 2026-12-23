/* WASM transport backend for WiFiClient:
 * - HTTP/HTTPS over Emscripten's synchronous Fetch API (legal because HamClock runs in a Web
 *   Worker under -sPROXY_TO_PTHREAD).
 * - Other TCP ports via the page server's HTTP/long-poll TCP relay (HC_TCP_BASE).
 * - The server side of a RESTful request collected by WiFiServer_wasm.cpp: reads give the request,
 *   writes collect the reply, and stop() sends it back.
 */

#include <atomic>
#include <ctype.h>
#include <errno.h>
#include <map>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <strings.h>
#include <time.h>
#include <unistd.h>
#include <vector>

#include <emscripten/eventloop.h>
#include <emscripten/fetch.h>

#include "WiFiClient.h"
#include "rest_wasm.h"

struct WiFiClient::Impl {
    bool isHttp = false;                    // virtual HTTP connection
    bool bodyOnly = false;                  // curl-style: deliver body without headers
    bool fetched = false;                   // request has been performed
    char host[128] = {};                    // host as given to connect()
    int port = 0;                           // port as given to connect()
    std::string req;                        // accumulated request text
    std::string xhdrs;                      // curl mode: extra "Name: value\r\n" request headers
    std::vector<uint8_t> resp;              // synthesized response
    size_t resp_pos = 0;

    // other ports: a TCP connection through the page server's relay, if it has one
    int relayId = 0;                        // the relay's connection id, 0 if none
    unsigned relayGen = 0;                  // which use of that id is ours

    // a RESTful request: resp holds the request, req collects the reply
    int restId = 0;                         // the request's id, 0 if not one
    bool replied = false;                   // reply sent (copies of this client share it)
};

static std::atomic<int> wasm_next_fd{100000}; // fake fds for virtual connections, never passed to libc

/* emscripten_fetch() in synchronous mode, for every request this file makes.
 *
 * Emscripten counts each fetch on a "keep this thread alive" counter, then gives it back from its
 * error handler. When a synchronous request fails at the network level (the page's server is
 * stopped, say), Safari and Firefox both fire the request's error event and throw from send(), and
 * Emscripten (3.1.51) gives the count back for each, so the counter drops by two. Once it would go
 * below zero, an assertion in the runtime aborts all of HamClock: two failed requests while
 * devserver.py is stopped were enough. Chromium only throws, so it never happened there.
 *
 * Add one before each request and give it back unless the request failed that way (status 0).
 * With a double give-back the books balance; with a single one, the counter is left one higher,
 * which only means "keep this thread alive", as it is anyway.
 */
static emscripten_fetch_t *syncFetch (emscripten_fetch_attr_t *attr, const char *url)
{
    emscripten_runtime_keepalive_push();
    emscripten_fetch_t *f = emscripten_fetch (attr, url);
    if (f && f->status != 0)
        emscripten_runtime_keepalive_pop();
    return (f);
}

// return s without leading or trailing blanks
static std::string trimBlanks (const std::string &s)
{
    size_t a = s.find_first_not_of (" \t");
    if (a == std::string::npos)
        return ("");
    size_t b = s.find_last_not_of (" \t");
    return (s.substr (a, b - a + 1));
}

// call fn(name,value,line) for each "name: value" line in a CRLF-separated block, starting at pos.
// stops at the first empty line.
template <typename F> static void forEachHeader (const std::string &block, size_t pos, F fn)
{
    while (pos < block.size()) {
        size_t eol = block.find ("\r\n", pos);
        std::string line = block.substr (pos, eol == std::string::npos ? std::string::npos : eol - pos);
        if (line.empty())
            break;
        size_t colon = line.find (':');
        if (colon != std::string::npos)
            fn (trimBlanks (line.substr (0, colon)), trimBlanks (line.substr (colon + 1)), line);
        if (eol == std::string::npos)
            break;
        pos = eol + 2;
    }
}

bool WiFiClient::wasmPerform()
{
    Impl &w = *m_impl;
    w.fetched = true;

    // build the URL and pick out the request headers worth forwarding
    std::vector<std::string> hdrs;              // extra request headers: name, value, name, value...
    std::string url, ims, ua, ct, body;
    bool is_post = false;
    if (!w.host[0]) {

        // curl mode: req is the URL, xhdrs the -A and -H headers from the command line
        url = w.req;
        if (!w.xhdrs.empty())
            forEachHeader (w.xhdrs, 0, [&](const std::string &name, const std::string &value,
                                                                            const std::string &) {
                if (strcasecmp (name.c_str(), "User-Agent") == 0)
                    ua = value;
                else {
                    hdrs.push_back (name);
                    hdrs.push_back (value);
                }
            });

        // https to backend_host goes to the backend base like plain http does. Other https hosts
        // don't allow cross-origin requests, so they go through the page's proxy if it has one.
        if (url.compare (0, 8, "https://") == 0) {
            std::string hostpath = url.substr (8);
            std::string host = hostpath.substr (0, hostpath.find_first_of ("/:?"));
            size_t slash = hostpath.find ('/');
            std::string path = slash == std::string::npos ? "/" : hostpath.substr (slash);
            const char *be = getenv ("HC_BACKEND_BASE");
            const char *xb = getenv ("HC_XHTTP_BASE");
            if (be && be[0] && host == backend_host) {
                url = std::string (be) + path;
                hdrs.push_back ("X-HamClock-Proxy");
                hdrs.push_back ("1");
            } else if (xb && xb[0]) {
                url = std::string (xb) + "/" + hostpath;
                hdrs.push_back ("X-HamClock-Proxy");
                hdrs.push_back ("1");
            }
        }

    } else {

        const std::string &req = w.req;

        // request line: GET|POST <path> HTTP/1.0
        size_t eol = req.find ("\r\n");
        std::string line0 = req.substr (0, eol);
        size_t sp1 = line0.find (' ');
        size_t sp2 = sp1 == std::string::npos ? std::string::npos : line0.find (' ', sp1 + 1);
        is_post = line0.compare (0, 5, "POST ") == 0;
        if ((!is_post && line0.compare (0, 4, "GET ") != 0) || sp2 == std::string::npos) {
            printf ("WiFiCl: unexpected request: %s\n", line0.c_str());
            return (false);
        }
        std::string path = line0.substr (sp1 + 1, sp2 - sp1 - 1);

        if (eol != std::string::npos)
            forEachHeader (req, eol + 2, [&](const std::string &name, const std::string &value,
                                                                            const std::string &) {
                if (strcasecmp (name.c_str(), "If-Modified-Since") == 0)
                    ims = value;
                else if (strcasecmp (name.c_str(), "User-Agent") == 0)
                    ua = value;
                else if (strcasecmp (name.c_str(), "Content-Type") == 0)
                    ct = value;
            });

        // origin: backend_host may be redirected to a same-origin or CORS-enabled base
        const char *be = getenv ("HC_BACKEND_BASE");
        if (be && be[0] && strcmp (w.host, backend_host) == 0) {
            url = be;
            hdrs.push_back ("X-HamClock-Proxy");
            hdrs.push_back ("1");
        } else {
            url = w.port == 443 ? "https://" : "http://";
            url += w.host;
            if (w.port != 80 && w.port != 443)
                url += ":" + std::to_string (w.port);
        }
        url += path;
        if (is_post) {
            size_t hdr_end = req.find ("\r\n\r\n");
            if (hdr_end != std::string::npos)
                body = req.substr (hdr_end + 4);
        }
    }

    // name/value pairs, NULL terminated
    if (!ims.empty()) {
        hdrs.push_back ("If-Modified-Since");
        hdrs.push_back (ims);
    }
    if (!ua.empty()) {
        hdrs.push_back ("X-HamClock-UA");
        hdrs.push_back (ua);
    }
    if (!ct.empty()) {
        hdrs.push_back ("Content-Type");
        hdrs.push_back (ct);
    }
    std::vector<const char *> headers;
    for (const std::string &h : hdrs)
        headers.push_back (h.c_str());
    headers.push_back (NULL);

    // perform, blocking this thread. REPLACE skips the IndexedDB lookup the Fetch API does by default;
    // HamClock keeps its own cache in ~/.hamclock.
    emscripten_fetch_attr_t attr;
    emscripten_fetch_attr_init (&attr);
    strcpy (attr.requestMethod, is_post ? "POST" : "GET");
    attr.attributes = EMSCRIPTEN_FETCH_LOAD_TO_MEMORY | EMSCRIPTEN_FETCH_SYNCHRONOUS | EMSCRIPTEN_FETCH_REPLACE;
    attr.requestHeaders = headers.data();
    if (is_post && !body.empty()) {
        attr.requestData = body.data();
        attr.requestDataSize = body.size();
    }
    emscripten_fetch_t *f = syncFetch (&attr, url.c_str());
    if (!f) {
        printf ("WiFiCl: %s %s: emscripten_fetch() refused\n", attr.requestMethod, url.c_str());
        return (false);
    }
    if (f->status == 0) {
        // the browser reports no status for network errors, CORS refusals and unreachable hosts
        printf ("WiFiCl: %s %s failed: network error, CORS refusal or unreachable host\n",
                                                                attr.requestMethod, url.c_str());
        emscripten_fetch_close (f);
        return (false);
    }
    size_t body_len = (size_t) f->numBytes;

    // unless curl mode, rebuild an HTTP/1.0 response head from what the browser exposes
    std::string head;
    if (!w.bodyOnly) {
        char status_line[128];
        snprintf (status_line, sizeof(status_line), "HTTP/1.0 %d %s\r\n", (int)f->status,
                                                        f->statusText[0] ? f->statusText : "OK");
        head = status_line;

        size_t hl = emscripten_fetch_get_response_headers_length (f);
        std::string all (hl, '\0');
        if (hl > 0)
            emscripten_fetch_get_response_headers (f, &all[0], hl);
        all.resize (strlen (all.c_str()));
        forEachHeader (all, 0, [&](const std::string &name, const std::string &, const std::string &line) {
            // the browser already undid any transfer or content encoding
            if (strcasecmp (name.c_str(), "Content-Length") && strcasecmp (name.c_str(), "Content-Encoding")
                        && strcasecmp (name.c_str(), "Transfer-Encoding") && strcasecmp (name.c_str(), "Connection"))
                head += line + "\r\n";
        });
        head += "Content-Length: " + std::to_string (body_len) + "\r\nConnection: close\r\n\r\n";
    }

    // save for available() and read() to drain
    w.resp.resize (head.size() + body_len);
    if (!head.empty())
        memcpy (w.resp.data(), head.data(), head.size());
    if (body_len > 0)
        memcpy (w.resp.data() + head.size(), f->data, body_len);
    w.resp_pos = 0;

    if (debugLevel (DEBUG_NET, 1))
        printf ("WiFiCl: GET %s -> %d, %zu bytes\n", url.c_str(), (int)f->status, w.resp.size());

    emscripten_fetch_close (f);
    return (true);
}

/* browser build: other TCP through the page server's relay. */
struct RelayConn {
    std::string rx;                         // arrived, not yet read
    bool eof;                               // nothing more will arrive
    unsigned gen;                           // tells a reused id from an earlier connection
};
static pthread_mutex_t relay_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t relay_cv = PTHREAD_COND_INITIALIZER;     // data, EOF, or a new connection
static std::map<int, RelayConn> relay_conns;
static unsigned relay_gen;
static char relay_sid[33];                  // identifies this page's connections to the relay
static bool relay_polling;                  // poller thread is running

// perform a relay request (op is open, send, close or poll) synchronously.
// return the HTTP status, 0 if the server could not be reached, and the reply in *resp.
static int relayRequest (const char *method, const char *op, const std::string &query,
                                const uint8_t *body, int body_len, std::string *resp)
{
    const char *base = getenv ("HC_TCP_BASE");
    std::string url = std::string (base ? base : "") + "/" + op + "?s=" + relay_sid + "&" + query;
    const char *headers[] = {"X-HamClock-Proxy", "1", "Content-Type", "application/octet-stream", NULL};

    emscripten_fetch_attr_t attr;
    emscripten_fetch_attr_init (&attr);
    strcpy (attr.requestMethod, method);
    attr.attributes = EMSCRIPTEN_FETCH_LOAD_TO_MEMORY | EMSCRIPTEN_FETCH_SYNCHRONOUS | EMSCRIPTEN_FETCH_REPLACE;
    attr.requestHeaders = headers;
    if (body && body_len > 0) {
        attr.requestData = (const char *) body;
        attr.requestDataSize = body_len;
    }
    emscripten_fetch_t *f = syncFetch (&attr, url.c_str());
    if (!f)
        return (0);
    int status = f->status;
    if (resp) {
        resp->assign (f->data ? f->data : "", (size_t) f->numBytes);
        if (status != 200)                  // a message saying why: drop its newline
            while (!resp->empty() && (resp->back() == '\n' || resp->back() == '\r'))
                resp->pop_back();
    }
    emscripten_fetch_close (f);
    return (status);
}

// thread: collect whatever arrives on any relayed connection while there are any.
static void *relayPoller (void *)
{
    bool failing = false;
    for (;;) {
        // wait for a connection, then poll for all of them
        std::string ids;
        pthread_mutex_lock (&relay_lock);
        while (relay_conns.empty())
            pthread_cond_wait (&relay_cv, &relay_lock);
        for (auto &rc : relay_conns)
            if (!rc.second.eof)
                ids += (ids.empty() ? "" : ",") + std::to_string (rc.first);
        pthread_mutex_unlock (&relay_lock);

        std::string resp;
        int status = relayRequest ("GET", "poll", "wait=20000&ids=" + ids, NULL, 0, &resp);
        if (status != 200) {
            // the page's server stopped or refuses: end every connection so HamClock sees them drop
            if (!failing)
                printf ("WiFiCl: TCP relay poll failed (%d %s): ending relayed connections\n", status,
                                                            status ? resp.c_str() : "unreachable");
            failing = true;
            pthread_mutex_lock (&relay_lock);
            for (auto &rc : relay_conns)
                rc.second.eof = true;
            pthread_cond_broadcast (&relay_cv);
            pthread_mutex_unlock (&relay_lock);
            usleep (2000000);
            continue;
        }
        failing = false;

        // frames of "ID LENGTH EOF\n" then LENGTH bytes
        pthread_mutex_lock (&relay_lock);
        size_t pos = 0;
        while (pos < resp.size()) {
            size_t nl = resp.find ('\n', pos);
            int id, eof;
            long len;
            if (nl == std::string::npos || sscanf (resp.c_str() + pos, "%d %ld %d", &id, &len, &eof) != 3
                                        || len < 0 || nl + 1 + (size_t)len > resp.size()) {
                printf ("WiFiCl: TCP relay sent a bad poll reply\n");
                break;
            }
            auto it = relay_conns.find (id);
            if (it != relay_conns.end()) {
                static const size_t RELAY_MAX_RX = 1u << 20;
                if (it->second.rx.size() + (size_t)len <= RELAY_MAX_RX)
                    it->second.rx.append (resp, nl + 1, (size_t)len);
                else
                    it->second.eof = true;
                if (eof)
                    it->second.eof = true;
            }
            pos = nl + 1 + (size_t)len;
        }
        pthread_cond_broadcast (&relay_cv);
        pthread_mutex_unlock (&relay_lock);
    }
    return (NULL);
}

bool WiFiClient::relayConnect (const char *host, int port)
{
    pthread_mutex_lock (&relay_lock);
    if (!relay_sid[0]) {
        uint8_t r[16];
        if (getentropy (r, sizeof(r)) != 0)
            for (size_t i = 0; i < sizeof(r); i++)
                r[i] = (uint8_t) rand();
        for (size_t i = 0; i < sizeof(r); i++)
            snprintf (relay_sid + 2*i, 3, "%02x", r[i]);
    }
    pthread_mutex_unlock (&relay_lock);

    std::string q = "host=";
    for (const char *c = host; *c; c++) {
        char hex[4];
        if (isalnum ((unsigned char)*c) || *c == '.' || *c == '-')
            q += *c;
        else {
            snprintf (hex, sizeof(hex), "%%%02X", (unsigned char)*c);
            q += hex;
        }
    }
    q += "&port=" + std::to_string (port);

    std::string resp;
    int status = relayRequest ("POST", "open", q, NULL, 0, &resp);
    int id = status == 200 ? atoi (resp.c_str()) : 0;
    if (id <= 0) {
        printf ("WiFiCl: %s:%d: %s\n", host, port, status ? resp.c_str() : "TCP relay not reachable");
        errno = ECONNREFUSED;
        return (false);
    }

    pthread_mutex_lock (&relay_lock);
    RelayConn &rc = relay_conns[id];
    rc.rx.clear();
    rc.eof = false;
    rc.gen = ++relay_gen;
    if (!m_impl)
        m_impl = std::make_shared<Impl>();
    m_impl->relayGen = rc.gen;
    m_impl->relayId = id;
    if (!relay_polling) {
        pthread_t tid;
        if (pthread_create (&tid, NULL, relayPoller, NULL) == 0) {
            pthread_detach (tid);
            relay_polling = true;
        } else
            printf ("WiFiCl: can not start TCP relay poller\n");
    }
    pthread_cond_broadcast (&relay_cv);
    pthread_mutex_unlock (&relay_lock);

    socket = wasm_next_fd++;
    n_peek = next_peek = 0;
    if (debugLevel (DEBUG_NET, 1))
        printf ("WiFiCl: %s:%d relayed as #%d\n", host, port, id);
    return (true);
}

// like available() on a socket: refill peek[] from what has arrived, waiting up to pending_ms.
int WiFiClient::relayAvailable (int pending_ms)
{
    struct timespec until;
    clock_gettime (CLOCK_REALTIME, &until);
    until.tv_sec += pending_ms / 1000;
    until.tv_nsec += (long)(pending_ms % 1000) * 1000000L;
    if (until.tv_nsec >= 1000000000L) {
        until.tv_sec += 1;
        until.tv_nsec -= 1000000000L;
    }

    int ret = 0;
    bool ended = false;
    pthread_mutex_lock (&relay_lock);
    for (;;) {
        auto it = relay_conns.find (m_impl->relayId);
        if (it == relay_conns.end() || it->second.gen != m_impl->relayGen) {
            ended = true;
            break;
        }
        RelayConn &rc = it->second;
        if (!rc.rx.empty()) {
            int n = rc.rx.size() < sizeof(peek) ? (int)rc.rx.size() : (int)sizeof(peek);
            memcpy (peek, rc.rx.data(), n);
            rc.rx.erase (0, n);
            n_peek = n;
            next_peek = 0;
            ret = 1;
            break;
        }
        if (rc.eof) {
            ended = true;
            break;
        }
        if (pending_ms <= 0 || pthread_cond_timedwait (&relay_cv, &relay_lock, &until) == ETIMEDOUT)
            break;
    }
    pthread_mutex_unlock (&relay_lock);

    if (ended)
        stop();                             // like EOF on a real socket
    return (ret);
}

void WiFiClient::relayStop()
{
    pthread_mutex_lock (&relay_lock);
    auto it = relay_conns.find (m_impl->relayId);
    bool ours = it != relay_conns.end() && it->second.gen == m_impl->relayGen;
    if (ours)
        relay_conns.erase (it);
    pthread_mutex_unlock (&relay_lock);

    if (ours)
        relayRequest ("POST", "close", "id=" + std::to_string (m_impl->relayId), NULL, 0, NULL);
    m_impl->relayId = 0;
}

bool WiFiClient::wasmConnectCommand (const char *command)
{
    // WiFiServer_wasm.cpp attaching this client to a RESTful request
    if (strncmp (command, REST_CONNECT_PREFIX, strlen(REST_CONNECT_PREFIX)) == 0) {
        stop();
        auto impl = std::make_shared<Impl>();
        impl->restId = atoi (command + strlen(REST_CONNECT_PREFIX));
        std::string req;
        if (impl->restId <= 0 || !restTakeRequest (impl->restId, req))
            return (false);
        impl->resp.assign (req.begin(), req.end());
        m_impl = impl;
        socket = wasm_next_fd++;
        n_peek = next_peek = 0;
        return (true);
    }

    // no processes in a browser: take the URL and any -A user agent and -H headers (eg an API
    // key) from the curl command and fetch it directly. curl prints only the body, so deliver
    // it without headers.
    stop();

    // split like a shell: blanks separate words, "..." and '...' group them
    std::vector<std::string> words;
    std::string w;
    bool in_word = false;
    char quote = 0;
    for (const char *c = command; *c; c++) {
        if (quote) {
            if (*c == quote)
                quote = 0;
            else
                w += *c;
        } else if (*c == '"' || *c == '\'') {
            quote = *c;
            in_word = true;
        } else if (*c == ' ' || *c == '\t') {
            if (in_word)
                words.push_back (w);
            w.clear();
            in_word = false;
        } else {
            w += *c;
            in_word = true;
        }
    }
    if (in_word)
        words.push_back (w);

    std::string url, xhdrs;
    for (size_t i = 0; i < words.size(); i++) {
        if (words[i] == "-A" && i + 1 < words.size())
            xhdrs += "User-Agent: " + words[++i] + "\r\n";
        else if (words[i] == "-H" && i + 1 < words.size())
            xhdrs += words[++i] + "\r\n";
        else if (words[i].compare (0, 8, "https://") == 0 || words[i].compare (0, 7, "http://") == 0)
            url = words[i];
    }
    if (url.empty())
        return (false);

    m_impl = std::make_shared<Impl>();
    m_impl->isHttp = true;
    m_impl->bodyOnly = true;
    m_impl->req = url;
    m_impl->xhdrs = xhdrs;
    socket = wasm_next_fd++;
    n_peek = next_peek = 0;
    return (true);
}

bool WiFiClient::wasmConnectHost (const char *host, int port)
{
    // browser build: HTTP becomes a virtual connection performed later with the Fetch API. Browsers
    // can not open raw TCP (HamAlert, DX clusters, APRS-IS...), so other ports go through the
    // page server's relay when it has one.
    stop();
    if (port == 80 || port == 443 || port == 8080) {
        m_impl = std::make_shared<Impl>();
        m_impl->isHttp = true;
        snprintf (m_impl->host, sizeof(m_impl->host), "%s", host);
        m_impl->port = port;
        socket = wasm_next_fd++;
        n_peek = next_peek = 0;
        return (true);
    }
    const char *tb = getenv ("HC_TCP_BASE");
    if (tb && tb[0])
        return (relayConnect (host, port));
    printf ("WiFiCl: %s:%d: raw TCP needs the page's TCP relay, which it does not have\n", host, port);
    errno = ENOTSUP;
    return (false);
}

bool WiFiClient::wasmStop()
{
    if (!m_impl)
        return (false);
    if (m_impl->restId) {
        if (!m_impl->replied) {
            m_impl->replied = true;
            restSendReply (m_impl->restId, m_impl->req);
        }
        m_impl.reset();
        socket = -1;
        n_peek = 0;
        next_peek = 0;
        return (true);
    }
    if (m_impl->relayId) {
        relayStop();
        m_impl.reset();
        socket = -1;
        n_peek = 0;
        next_peek = 0;
        return (true);
    }
    if (m_impl->isHttp) {
        m_impl.reset();
        socket = -1;
        n_peek = 0;
        next_peek = 0;
        return (true);
    }
    return (false);
}

bool WiFiClient::wasmAvailable (int pending_ms, int *avail_out)
{
    if (!m_impl)
        return (false);
    if (m_impl->restId) {
        // the whole request arrived at once: what's left, else nothing more for now. unlike EOF on
        // a socket, don't stop: the connection stays open for the reply
        *avail_out = 0;
        if (m_impl->resp_pos < m_impl->resp.size()) {
            size_t avail = m_impl->resp.size() - m_impl->resp_pos;
            int n = avail > sizeof(peek) ? (int)sizeof(peek) : (int)avail;
            memcpy (peek, m_impl->resp.data() + m_impl->resp_pos, n);
            m_impl->resp_pos += n;
            n_peek = n;
            next_peek = 0;
            *avail_out = 1;
        }
        return (true);
    }
    if (m_impl->relayId) {
        *avail_out = relayAvailable (pending_ms);
        return (true);
    }
    if (m_impl->isHttp) {
        if (!m_impl->fetched && !wasmPerform()) {
            stop();
            *avail_out = 0;
            return (true);
        }
        if (m_impl->resp_pos < m_impl->resp.size()) {
            size_t avail = m_impl->resp.size() - m_impl->resp_pos;
            int n = avail > sizeof(peek) ? (int)sizeof(peek) : (int)avail;
            memcpy (peek, m_impl->resp.data() + m_impl->resp_pos, n);
            m_impl->resp_pos += n;
            n_peek = n;
            next_peek = 0;
            *avail_out = 1;
            return (true);
        }
        stop();                             // like EOF on a real socket
        *avail_out = 0;
        return (true);
    }
    return (false);
}

bool WiFiClient::wasmWrite (const uint8_t *buf, int n, int *written_out)
{
    if (!m_impl)
        return (false);
    if (m_impl->restId) {
        m_impl->req.append ((const char *) buf, n);
        *written_out = n;
        return (true);
    }
    if (m_impl->relayId) {
        std::string resp;
        int status = relayRequest ("POST", "send", "id=" + std::to_string (m_impl->relayId), buf, n, &resp);
        if (status != 200) {
            if (debugLevel (DEBUG_NET, 1))
                printf ("WiFiCl: relayed write: %d %s\n", status, resp.c_str());
            stop();                         // as a failed write(2) does
            *written_out = 0;
            return (true);
        }
        *written_out = n;
        return (true);
    }
    if (m_impl->isHttp) {
        m_impl->req.append ((const char *) buf, n);
        *written_out = n;
        return (true);
    }
    return (false);
}
