/* WiFiUDP for the browser build, in place of ArduinoLib/WiFiUdp.cpp.
 *
 * A page can't open a UDP socket, so devserver.py opens it for HamClock (see /udp/ there): the DX
 * Cluster pane's listener for the spots WSJT-X, JTDX and some loggers send, on a port or a
 * multicast group. begin() and beginMulticast() ask devserver.py to open it; a thread then
 * collects what arrives with a long poll to /udp/next, straight from HamClock's own threads like
 * the TCP relay, and queues each packet, so parsePacket() and read() stay as quick as dxcluster.cpp
 * expects; stop() closes it. If devserver.py closes it by itself, as when the browser paused the
 * tab for a minute, the thread opens it again: unlike a TCP connection, HamClock would never notice
 * a UDP socket that has stopped delivering. The sending side is used only for NTP, which the browser build never
 * asks (NO_NTP: the time comes from the computer), so it just fails.
 */

#include <deque>
#include <mutex>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <unistd.h>

#include <emscripten/eventloop.h>
#include <emscripten/fetch.h>

#include "WiFiUdp.h"

namespace {

struct Packet {
    uint32_t from;                          // sender's IPv4 address, network order
    std::string data;
};

struct UdpConn {                            // one socket at devserver.py, shared with its poller
    int handle = 0;                         // HamClock's sockfd for it: stays the same when reopened
    int id = 0;                             // devserver.py's id for it
    std::string query;                      // how it was opened, to open it again
    bool closed = false;                    // stop() has let go of it
    std::deque<Packet> packets;
};

std::mutex udp_lock;
std::deque<UdpConn *> udp_conns;            // open ones, by handle; their pollers free them
int udp_handles;
char udp_sid[33];                           // identifies this page's sockets to devserver.py

// a synchronous request to the page's server from this thread: the HTTP status (0 if it could not
// be reached), and the body in *body
int udpFetch (const char *method, const std::string &url, std::string *body)
{
    const char *headers[] = {"X-HamClock-Proxy", "1", NULL};
    emscripten_fetch_attr_t attr;
    emscripten_fetch_attr_init (&attr);
    strcpy (attr.requestMethod, method);
    attr.attributes = EMSCRIPTEN_FETCH_LOAD_TO_MEMORY | EMSCRIPTEN_FETCH_SYNCHRONOUS | EMSCRIPTEN_FETCH_REPLACE;
    attr.requestHeaders = headers;
    // see syncFetch() in WiFiClient_wasm.cpp for why the keepalive count is managed like this
    emscripten_runtime_keepalive_push();
    emscripten_fetch_t *f = emscripten_fetch (&attr, url.c_str());
    if (f && f->status != 0)
        emscripten_runtime_keepalive_pop();
    if (!f)
        return (0);
    int status = f->status;
    if (body) {
        body->assign (f->data ? f->data : "", (size_t) f->numBytes);
        if (status != 200)                  // a message saying why: drop its newline
            while (!body->empty() && (body->back() == '\n' || body->back() == '\r'))
                body->pop_back();
    }
    emscripten_fetch_close (f);
    return (status);
}

std::string udpURL (const char *op, const std::string &query)
{
    if (!udp_sid[0]) {
        static const char hex[] = "0123456789abcdef";
        for (int i = 0; i < 32; i++)
            udp_sid[i] = hex[random() % 16];
    }
    const char *base = getenv ("HC_UDP_BASE");
    return (std::string (base ? base : "/udp") + "/" + op + "?s=" + udp_sid + "&" + query);
}

// open a socket at devserver.py: its id, else 0 with why in *why
int udpOpenId (const std::string &query, std::string *why)
{
    const char *base = getenv ("HC_UDP_BASE");
    if (base && strcmp (base, "-") == 0) {
        *why = "this page's server takes no UDP";
        return (0);
    }
    std::string body;
    int status = udpFetch ("POST", udpURL ("open", query), &body);
    if (status == 200 && atoi (body.c_str()) > 0)
        return (atoi (body.c_str()));
    *why = status ? body : std::string ("the page's server can not be reached");
    return (0);
}

// thread: collect what arrives on one socket until stop() lets go of it
void *udpPoller (void *arg)
{
    UdpConn *c = (UdpConn *) arg;
    int failures = 0;
    for (;;) {
        int id;
        {
            std::lock_guard<std::mutex> g (udp_lock);
            if (c->closed)
                break;
            id = c->id;
        }
        std::string next = udpURL ("next", "id=" + std::to_string (id) + "&wait=20000");
        std::string body;
        int status = udpFetch ("GET", next, &body);
        if (status == 200) {
            failures = 0;
            std::lock_guard<std::mutex> g (udp_lock);
            // each packet: 4-byte length, 4-byte sender address, the packet
            for (size_t i = 0; i + 8 <= body.size(); ) {
                const uint8_t *p = (const uint8_t *) body.data() + i;
                size_t n = ((size_t)p[0] << 24) | ((size_t)p[1] << 16) | ((size_t)p[2] << 8) | p[3];
                if (i + 8 + n > body.size())
                    break;
                Packet pk;
                memcpy (&pk.from, p + 4, 4);
                pk.data.assign (body, i + 8, n);
                if (!c->closed && c->packets.size() < 500)
                    c->packets.push_back (pk);
                i += 8 + n;
            }
        } else if (status == 204) {
            failures = 0;                   // nothing arrived: ask again
        } else if (status == 410) {
            // closed at devserver.py, not by stop(): open it again, until it opens or stop()
            printf ("UDP: the page's server closed the socket (%s); opening it again\n", body.c_str());
            for (;;) {
                {
                    std::lock_guard<std::mutex> g (udp_lock);
                    if (c->closed)
                        break;
                }
                std::string why;
                int id = udpOpenId (c->query, &why);
                if (id > 0) {
                    std::lock_guard<std::mutex> g (udp_lock);
                    c->id = id;
                    break;
                }
                usleep (5000000);
            }
        } else {
            if (failures++ == 0)
                printf ("UDP: the page's server is not answering (%d); trying again\n", status);
            usleep (2000000);
        }
    }
    // stop() has let go of it and taken it off udp_conns. Close what it last had at devserver.py,
    // in case that changed by reopening as stop() closed the one before (a 410 if already closed)
    int id;
    {
        std::lock_guard<std::mutex> g (udp_lock);
        id = c->id;
        delete c;
    }
    udpFetch ("POST", udpURL ("close", "id=" + std::to_string (id)), NULL);
    return (NULL);
}

// open a socket and start its poller: HamClock's handle for it, else -1
int udpOpen (const std::string &query)
{
    std::string why;
    int id = udpOpenId (query, &why);
    if (id <= 0) {
        printf ("UDP: %s\n", why.c_str());
        return (-1);
    }
    UdpConn *c = new UdpConn;
    c->id = id;
    c->query = query;
    std::lock_guard<std::mutex> g (udp_lock);
    c->handle = ++udp_handles;
    pthread_t tid;
    if (pthread_create (&tid, NULL, udpPoller, c) != 0) {
        printf ("UDP: can not start collecting packets\n");
        udpFetch ("POST", udpURL ("close", "id=" + std::to_string (id)), NULL);
        delete c;
        return (-1);
    }
    pthread_detach (tid);
    udp_conns.push_back (c);
    return (c->handle);
}

UdpConn *findConn (int handle)              // caller holds udp_lock
{
    for (UdpConn *c : udp_conns)
        if (c->handle == handle)
            return (c);
    return (NULL);
}

}   // namespace

// sockfd: HamClock's handle for its socket at devserver.py, -1 when none

WiFiUDP::WiFiUDP()
{
    sockfd = -1;
    r_n = w_n = sendto_n = 0;
    memset (&remoteip, 0, sizeof(remoteip));
}

WiFiUDP::~WiFiUDP()
{
    stop();
}

bool WiFiUDP::begin (int port)
{
    stop();
    sockfd = udpOpen ("port=" + std::to_string (port));
    return (sockfd >= 0);
}

bool WiFiUDP::beginMulticast (IPAddress ifIP, IPAddress mcIP, int port)
{
    (void) ifIP;                            // as natively: the system picks the interface
    stop();
    char q[64];
    snprintf (q, sizeof(q), "port=%d&group=%u.%u.%u.%u", port, mcIP[0], mcIP[1], mcIP[2], mcIP[3]);
    sockfd = udpOpen (q);
    return (sockfd >= 0);
}

// the next packet, if any: its size, 0 if none
int WiFiUDP::parsePacket()
{
    r_n = w_n = 0;
    std::lock_guard<std::mutex> g (udp_lock);
    UdpConn *c = sockfd >= 0 ? findConn (sockfd) : NULL;
    if (!c || c->packets.empty())
        return (0);
    Packet &pk = c->packets.front();
    r_n = pk.data.size() < sizeof(r_buf) ? (int) pk.data.size() : (int) sizeof(r_buf);    // as natively
    memcpy (r_buf, pk.data.data(), r_n);
    remoteip.sin_family = AF_INET;
    remoteip.sin_addr.s_addr = pk.from;
    c->packets.pop_front();
    return (r_n);
}

int WiFiUDP::read (uint8_t *buf, int n)
{
    int m = r_n - w_n < n ? r_n - w_n : n;
    if (m <= 0)
        return (0);
    memcpy (buf, r_buf + w_n, m);
    w_n += m;
    return (m);
}

IPAddress WiFiUDP::remoteIP()
{
    const uint8_t *a = (const uint8_t *) &remoteip.sin_addr.s_addr;
    return (IPAddress (a[0], a[1], a[2], a[3]));
}

void WiFiUDP::stop()
{
    if (sockfd < 0)
        return;
    int id = 0;
    {
        std::lock_guard<std::mutex> g (udp_lock);
        UdpConn *c = findConn (sockfd);
        if (c) {
            id = c->id;
            c->closed = true;               // its poller frees it once its current poll ends
            c->packets.clear();
            for (auto it = udp_conns.begin(); it != udp_conns.end(); ++it)
                if (*it == c) {
                    udp_conns.erase (it);
                    break;
                }
        }
    }
    sockfd = -1;
    if (id > 0)
        udpFetch ("POST", udpURL ("close", "id=" + std::to_string (id)), NULL);    // ends that poll
}

// sending is for NTP only, which the browser build doesn't use
void WiFiUDP::beginPacket (const char *host, int port)
{
    (void) host; (void) port;
}

void WiFiUDP::write (uint8_t *buf, int n)
{
    (void) buf; (void) n;
}

bool WiFiUDP::endPacket()
{
    printf ("UDP: sending is not available in the browser build\n");
    return (false);
}
