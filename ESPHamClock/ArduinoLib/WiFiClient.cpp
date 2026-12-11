/* implement WiFiClient using normal UNIX sockets
 */

#include <signal.h>

#include <chrono>
#include <condition_variable>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

#include "IPAddress.h"
#include "WiFiClient.h"

/* DNS lookups that can't freeze the caller.
 * getaddrinfo() has no timeout: with the resolver unreachable it can block for many seconds, and most
 * callers run on the main thread. So each lookup runs on its own detached thread and the caller waits
 * at most DNS_WAIT_MS. If it is slow or fails, use the last address that worked for that host, so a DNS
 * hiccup alone doesn't break connections; after that, callers don't wait again until a lookup succeeds.
 */
#define DNS_WAIT_MS 2000

struct DNSLookup {
    bool done = false;
    int err = 0;
    struct sockaddr_in sa;
};
struct DNSState {
    std::mutex lock;
    std::condition_variable cv;
    std::map<std::string, struct sockaddr_in> good;                     // last good address per host
    std::map<std::string, std::shared_ptr<DNSLookup>> pending;          // lookups still running
    std::map<std::string, bool> failing;                                // last lookup failed or was slow
    std::map<std::string, bool> unreachable;                            // last connect to host failed
};
static DNSState &dns = *new DNSState;           // never freed: lookup threads may outlast exit()

static void dnsLookupThread (std::string host, std::shared_ptr<DNSLookup> lu)
{
    struct addrinfo hints, *aip = NULL;
    memset (&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    int err = ::getaddrinfo (host.c_str(), NULL, &hints, &aip);

    std::lock_guard<std::mutex> g (dns.lock);
    lu->err = err;
    if (!err) {
        memcpy (&lu->sa, aip->ai_addr, sizeof(lu->sa));
        dns.good[host] = lu->sa;
        freeaddrinfo (aip);
    }
    dns.failing[host] = err != 0;
    lu->done = true;
    dns.pending.erase (host);
    dns.cv.notify_all();
}

bool resolveIPv4 (const char *host, int port, struct sockaddr_in *sa)
{
    std::string h (host);
    std::unique_lock<std::mutex> lk (dns.lock);
    auto good = dns.good.find (h);
    std::shared_ptr<DNSLookup> lu;

    // start a lookup unless one is still running
    auto p = dns.pending.find (h);
    if (p != dns.pending.end()) {
        lu = p->second;
    } else {
        lu = std::make_shared<DNSLookup>();
        dns.pending[h] = lu;
        std::thread (dnsLookupThread, h, lu).detach();
    }

    // wait for it unless DNS is already known to be failing and we have a fallback
    if (good == dns.good.end() || !dns.failing[h]) {
        if (!dns.cv.wait_for (lk, std::chrono::milliseconds(DNS_WAIT_MS), [&]{ return lu->done; }))
            dns.failing[h] = true;
    }

    if (lu->done && !lu->err) {
        *sa = lu->sa;
    } else if ((good = dns.good.find (h)) != dns.good.end()) {
        if (lu->done)
            printf ("DNS: %s: %s, using last good address\n", host, gai_strerror(lu->err));
        else
            printf ("DNS: %s: lookup slow, using last good address\n", host);
        *sa = good->second;
    } else {
        if (lu->done)
            printf ("DNS: %s: %s\n", host, gai_strerror(lu->err));
        else
            printf ("DNS: %s: lookup timed out\n", host);
        return (false);
    }
    sa->sin_port = htons (port);
    return (true);
}

#if defined(_IS_WASM)
#include <atomic>
#include <string>
#include <vector>
#include <map>
#include <strings.h>
#include <pthread.h>
#include <emscripten/fetch.h>
#include <emscripten/eventloop.h>

/* browser build: HTTP over Emscripten's Fetch API.
 *
 * Browsers can not open raw sockets. Instead, connect() to an HTTP port creates a virtual
 * connection, write() collects the request HamClock builds by hand, and the first read performs
 * it with emscripten_fetch() in EMSCRIPTEN_FETCH_SYNCHRONOUS mode. Underneath that is a synchronous
 * XMLHttpRequest, which browsers only allow off their main thread; that is why the wasm build links
 * with -sPROXY_TO_PTHREAD: all of HamClock runs in a Web Worker and blocks here just as it blocks
 * in read(2) on a real socket. The reply is re-serialized as an HTTP/1.0 response so httpSkipHeader()
 * and all existing callers work unchanged.
 *
 * Notes:
 *   backend_host requests may be redirected to a same-origin or CORS-enabled base URL given in the
 *     HC_BACKEND_BASE environment variable, eg "/ohb" or "https://ohb.hamclock.app".
 *   Browsers will not let a page set User-Agent, so HamClock's (telemetry-laden) UA line is
 *     forwarded as X-HamClock-UA instead.
 *   Third-party https APIs fetched with curl (hams.at, the Meshtastic map) don't allow cross-origin
 *     requests, so when the page sets HC_XHTTP_BASE, eg "/xhttp", https://host/path is fetched
 *     as HC_XHTTP_BASE/host/path from the page's own server instead, with curl's -H headers (such
 *     as an API key) and X-HamClock-Proxy, which that server requires.
 *   Browsers ignore timeouts on synchronous requests, so a server that accepts but never answers
 *     holds this thread until the browser gives up.
 */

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

void WiFiClient::wasmReset()
{
    m_req.clear();
    m_xhdrs.clear();
    m_resp.clear();
    m_resp_pos = 0;
    m_isHttp = m_bodyOnly = m_fetched = false;
    m_host[0] = '\0';
    m_port = 0;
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

// call fn(name,value) for each "name: value" line in a CRLF-separated block, starting at pos.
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
    m_fetched = true;

    // build the URL and pick out the request headers worth forwarding
    std::vector<std::string> hdrs;              // extra request headers: name, value, name, value...
    std::string url, ims, ua, ct, body;
    bool is_post = false;
    if (!m_host[0]) {

        // curl mode: m_req is the URL, m_xhdrs the -A and -H headers from the command line
        url = m_req;
        if (!m_xhdrs.empty())
            forEachHeader (m_xhdrs, 0, [&](const std::string &name, const std::string &value,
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

        const std::string &req = m_req;

        // request line: GET|POST <path> HTTP/1.0
        size_t eol = req.find ("\r\n");
        std::string line0 = req.substr (0, eol);
        size_t sp1 = line0.find (' ');
        size_t sp2 = sp1 == std::string::npos ? std::string::npos : line0.find (' ', sp1 + 1);
        bool is_post_line = line0.compare (0, 5, "POST ") == 0;
        is_post = is_post_line;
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
        if (be && be[0] && strcmp (m_host, backend_host) == 0) {
            url = be;
            hdrs.push_back ("X-HamClock-Proxy");
            hdrs.push_back ("1");
        } else {
            url = m_port == 443 ? "https://" : "http://";
            url += m_host;
            if (m_port != 80 && m_port != 443)
                url += ":" + std::to_string (m_port);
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
    if (!m_bodyOnly) {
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
    m_resp.resize (head.size() + body_len);
    if (!head.empty())
        memcpy (m_resp.data(), head.data(), head.size());
    if (body_len > 0)
        memcpy (m_resp.data() + head.size(), f->data, body_len);
    m_resp_pos = 0;

    if (debugLevel (DEBUG_NET, 1))
        printf ("WiFiCl: GET %s -> %d, %zu bytes\n", url.c_str(), (int)f->status, m_resp.size());

    emscripten_fetch_close (f);
    return (true);
}

/* browser build: other TCP through the page server's relay.
 *
 * HamAlert, DX clusters and APRS-IS need plain TCP, which browsers can't do. When the page sets
 * HC_TCP_BASE (eg "/tcp", which devserver.py provides), connect() to a port other than 80, 443 or
 * 8080 asks that server to open the connection, write() sends through it, and one background
 * thread long-polls the server for whatever has arrived on all of this page's connections and files
 * it by connection. available() and read() take it from there, waiting the same timeouts they
 * would on a socket. When the server reports a connection ended, available() stop()s as on EOF,
 * so HamClock's own lost-connection handling works unchanged.
 */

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
    m_relayGen = rc.gen;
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

    m_relayId = id;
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
        auto it = relay_conns.find (m_relayId);
        if (it == relay_conns.end() || it->second.gen != m_relayGen) {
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
    auto it = relay_conns.find (m_relayId);
    bool ours = it != relay_conns.end() && it->second.gen == m_relayGen;
    if (ours)
        relay_conns.erase (it);
    pthread_mutex_unlock (&relay_lock);

    if (ours)
        relayRequest ("POST", "close", "id=" + std::to_string (m_relayId), NULL, 0, NULL);
    m_relayId = 0;
}

#endif // _IS_WASM

// default constructor
WiFiClient::WiFiClient()
{
        // init
    socket = -1;
    n_peek = 0;
    next_peek = 0;
    read_pending_ms = get_timeout_ms();
    m_isPipe = false;
    m_pipe = nullptr;
#if defined(_IS_WASM)
    m_relayId = 0;
    m_relayGen = 0;
    wasmReset();
#endif
}

// constructor handed an open socket to use
WiFiClient::WiFiClient(int fd)
{
    if (fd >= 0 && debugLevel (DEBUG_NET, 1))
        printf ("WiFiCl: new WiFiClient inheriting fd %d\n", fd);

    // init
    socket = fd;
    n_peek = 0;
    next_peek = 0;
    read_pending_ms = get_timeout_ms();
    m_isPipe = false;
    m_pipe = nullptr;
#if defined(_IS_WASM)
    m_relayId = 0;
    m_relayGen = 0;
    wasmReset();
#endif
}

// return whether this socket is active
WiFiClient::operator bool()
{
    bool active = socket >= 0;
    if (active && debugLevel (DEBUG_NET, 2))
        printf ("WiFiCl: fd %d is active\n", socket);
    return (active);
}

int WiFiClient::connect_to (int sockfd, struct sockaddr *serv_addr, int addrlen, int to_ms)
{
    socklen_t len;
    int err;
    int flags;
    int ret;

    /* set socket non-blocking */
    flags = fcntl (sockfd, F_GETFL, 0);
    (void) fcntl (sockfd, F_SETFL, flags | O_NONBLOCK);

    /* start the connect */
    ret = ::connect (sockfd, serv_addr, addrlen);
    if (ret < 0 && errno != EINPROGRESS)
        return (-1);

    /* wait for sockfd to become useable */
    ret = tout (to_ms, sockfd);
    if (ret < 0)
        return (-1);

    /* verify connection really completed */
    len = sizeof(err);
    err = 0;
    ret = getsockopt (sockfd, SOL_SOCKET, SO_ERROR, (char *) &err, &len);
    if (ret < 0)
        return (-1);
    if (err != 0) {
        errno = err;
        return (-1);
    }

    /* looks good - restore blocking */
    if (fcntl (sockfd, F_SETFL, flags) < 0)
        printf ("WiFiCl: fcntl fd %d: %s\n", sockfd, strerror(errno));

    return (0);
}

int WiFiClient::tout (int to_ms, int fd)
{
    fd_set rset, wset;
    struct timeval tv;
    int ret;

    FD_ZERO (&rset);
    FD_ZERO (&wset);
    FD_SET (fd, &rset);
    FD_SET (fd, &wset);

    tv.tv_sec = to_ms / 1000;
    tv.tv_usec = to_ms % 1000;

    ret = select (fd + 1, &rset, &wset, NULL, &tv);
    if (ret > 0)
        return (0);
    if (ret == 0)
        errno = ETIMEDOUT;
    return (-1);
}

/* Add this new method to WiFiClient (e.g. in the .cpp file) */
/* Call it instead of connect() when you want to run curl via a pipe */
#if defined(_IS_ANDROID)
extern "C" bool android_connect_http(const char *cmd, int *read_fd);
#elif defined(_IS_VEGA)
// Vega apps can't run subprocesses; the app fetches the URL and writes the body to read_fd
// (vega/hcengine/kepler/engine/HttpFetch.cpp).
extern "C" bool vega_connect_http(const char *cmd, int *read_fd);
#endif

bool WiFiClient::connectCommand(const char* command)
{
#if defined(_IS_WASM)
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

    m_isHttp = true;
    m_bodyOnly = true;
    m_req = url;
    m_xhdrs = xhdrs;
    socket = wasm_next_fd++;
    n_peek = next_peek = 0;
    return (true);
#endif
    /* clean up any previous pipe */
    if (m_pipe) {
        pclose(m_pipe);
        m_pipe = nullptr;
    }
#if defined(_IS_ANDROID) || defined(_IS_VEGA)
    if (m_isPipe && socket >= 0) {
        close(socket);
        socket = -1;
    }
#endif
    m_isPipe = false;

#if defined(_IS_ANDROID)
    int rfd = -1;
    if (android_connect_http(command, &rfd)) {
        socket = rfd;
        m_isPipe = true;
        n_peek = 0;
        next_peek = 0;
        return true;
    }
    return false;
#elif defined(_IS_VEGA)
    int rfd = -1;
    if (vega_connect_http(command, &rfd)) {
        socket = rfd;
        m_isPipe = true;
        n_peek = 0;
        next_peek = 0;
        return true;
    }
    return false;
#else
    m_pipe = popen(command, "r");
    if (!m_pipe) {
        return false;
    }

    socket = fileno(m_pipe);   /* reuse the same "socket" member as the file descriptor */
    if (socket < 0) {
        pclose(m_pipe);
        m_pipe = nullptr;
        return false;
    }

    m_isPipe = true;
    n_peek = 0;
    next_peek = 0;

    return true;
#endif
}
/* return whether the most recent connect() to host, from any thread, failed.
 */
bool hostUnreachable (const char *host)
{
    std::lock_guard<std::mutex> g (dns.lock);
    auto u = dns.unreachable.find (host);
    return (u != dns.unreachable.end() && u->second);
}

static void noteReachable (const char *host, bool ok)
{
    std::lock_guard<std::mutex> g (dns.lock);
    dns.unreachable[host] = !ok;
}

bool WiFiClient::connect(const char *host, int port)
{
    bool ok = connectHost (host, port);
    noteReachable (host, ok);
    return (ok);
}

bool WiFiClient::connectHost(const char *host, int port)
{
    struct sockaddr_in sa;
    int sockfd;
    /* connect is not a command pipe so clear pipe information */
    m_isPipe = false;
    m_pipe = nullptr;

#if defined(_IS_WASM)
    // browser build: HTTP becomes a virtual connection performed later with the Fetch API. Browsers
    // can not open raw TCP (HamAlert, DX clusters, APRS-IS...), so other ports go through the
    // page server's relay when it has one.
    stop();
    if (port == 80 || port == 443 || port == 8080) {
        m_isHttp = true;
        snprintf (m_host, sizeof(m_host), "%s", host);
        m_port = port;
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
#endif
    /* lookup host address */
    if (!resolveIPv4 (host, port, &sa))
        return (false);

    /* create socket */
    sockfd = ::socket (AF_INET, SOCK_STREAM, 0);
    if (sockfd < 0) {
        printf ("WiFiCl: socket(%s:%d): %s\n", host, port, strerror(errno));
        return (false);
    }

    /* connect */
    if (connect_to (sockfd, (struct sockaddr *)&sa, sizeof(sa), 8000) < 0) {
        printf ("WiFiCl: connect(%s:%d): %s\n", host, port, strerror(errno));
        close (sockfd);
        return (false);
    }

    /* handle write errors inline */
    signal (SIGPIPE, SIG_IGN);

    /* ok start fresh */
    if (debugLevel (DEBUG_NET, 1))
        printf ("WiFiCl: new %s:%d fd %d\n", host, port, sockfd);

    // init much like constructors
    socket = sockfd;
    n_peek = 0;
    next_peek = 0;

    return (true);
}

bool WiFiClient::connect(IPAddress ip, int port)
{
    char host[32];
    snprintf (host, sizeof(host), "%d.%d.%d.%d", ip[0], ip[1], ip[2], ip[3]);
    return (connect (host, port));
}

void WiFiClient::setNoDelay(bool on)
{
    // control Nagle algorithm
#if defined(_IS_WASM)
    if (m_isHttp || m_relayId) return;
#endif
    socklen_t flag = on;
    if (setsockopt(socket, IPPROTO_TCP, TCP_NODELAY, (void *) &flag, sizeof(flag)) < 0)
        printf ("WiFiCl: TCP_NODELAY(%d): %s\n", on, strerror(errno));     // not fatal
}

void WiFiClient::stop()
{
#if defined(_IS_WASM)
    if (m_relayId) {
        relayStop();
        socket = -1;
        n_peek = 0;
        next_peek = 0;
        return;
    }
    if (m_isHttp) {
        wasmReset();
        socket = -1;
        n_peek = 0;
        next_peek = 0;
        return;
    }
#endif
    if (m_isPipe) {
        if (m_pipe != nullptr) {
            pclose(m_pipe);
            m_pipe = nullptr;
        }
#if defined(_IS_ANDROID) || defined(_IS_VEGA)
        if (socket >= 0) {
            close(socket);
            socket = -1;
        }
#endif
        m_isPipe = false;
    } else if (socket >= 0) {
              if (debugLevel (DEBUG_NET, 1))
                printf ("WiFiCl: stopping fd %d\n", socket);
        shutdown (socket, SHUT_RDWR);
        close (socket);
        socket = -1;

    } else if (debugLevel (DEBUG_NET, 2))
            printf ("WiFiCl: fd %d already stopped\n", socket);
    n_peek = 0;
    next_peek = 0;
}

bool WiFiClient::connected()
{
    return (socket >= 0);
}

/* return whether more is available after waiting up to ms.
 * non-standard
 */
bool WiFiClient::pending(int ms)
{
    struct timeval tv;
    fd_set rset;
    int s;
    do {
        FD_ZERO (&rset);
        FD_SET (socket, &rset);
        tv.tv_sec = ms/1000;
        tv.tv_usec = (ms-1000*tv.tv_sec)*1000;
        s = select (socket+1, &rset, NULL, NULL, &tv);
    } while (s < 0 && errno == EINTR);
    if (s < 0) {
        printf ("WiFiCl: fd %d select(%d ms): %s\n", socket, ms, strerror(errno));
        stop();
        return (false);
    }

    bool more = s > 0;

    if (debugLevel (DEBUG_NET, 2))
        printf ("WiFiCl: %smore pending\n", more ? "" : "no ");

    return (more);
}

/* return next value in peek or wait up to given time to add more.
 * return 1 if read() or readArray() will return immediately else 0 if nothing more.
 */
int WiFiClient::available (int pending_ms)
{
    // certainly none if closed
    if (socket < 0)
        return (0);

    // simple if unread bytes already available
    if (next_peek < n_peek)
        return (1);

#if defined(_IS_WASM)
    if (m_relayId)
        return (relayAvailable (pending_ms));
    if (m_isHttp) {
        if (!m_fetched && !wasmPerform()) {
            stop();
            return (0);
        }
        if (m_resp_pos < m_resp.size()) {
            size_t avail = m_resp.size() - m_resp_pos;
            int n = avail > sizeof(peek) ? (int)sizeof(peek) : (int)avail;
            memcpy (peek, m_resp.data() + m_resp_pos, n);
            m_resp_pos += n;
            n_peek = n;
            next_peek = 0;
            return (1);
        }
        stop();                             // like EOF on a real socket
        return (0);
    }
#endif

    // wait as instructed
    if (!pending(pending_ms))
        return (0);

    // read more
    int nr = ::read(socket, peek, sizeof(peek));
    if (nr > 0) {
        if (debugLevel (DEBUG_NET, 2))
            printf ("WiFiCl: available read(%d,%ld) %d\n", socket, (long)sizeof(peek), nr);
        if (debugLevel (DEBUG_NET, 3))
            logBuffer (peek, nr);
        n_peek = nr;
        next_peek = 0;
        return (1);
    } else if (nr == 0) {
        if (debugLevel (DEBUG_NET, 1))
            printf ("WiFiCl: available read(%d) EOF\n", socket);
        stop();
        return (0);
    } else {
        if (debugLevel (DEBUG_NET, 1))
            printf ("WiFiCl: available read(%d): %s\n", socket, strerror(errno));
        stop();
        return (0);
    }
}

/* wait as long as READ_PENDING_MS read next char.
 * return char else -1 if EOF
 */
int WiFiClient::read()
{
    if (available (read_pending_ms)) {
        uint8_t p = peek[next_peek++];
        if (debugLevel (DEBUG_NET, 3)) {
            int n_more = n_peek - next_peek;
            if (isprint (p))
                printf ("WiFiCl: read(%d) returning %c %d, %d more\n", socket, p, p, n_more);
            else
                printf ("WiFiCl: read(%d) returning   %d, %d more\n", socket, p, n_more);
        }
        return (p);
    }
    return (-1);
}

/* wait as long as read_pending_ms to read up to count more bytes into array.
 * return actual count or 0 when no more.
 */
int WiFiClient::readArray (uint8_t *array, long count)
{
    int n_return = 0;

    if (available (read_pending_ms)) {
        int n_available = n_peek - next_peek;
        n_return = count > n_available ? n_available : count;
        memcpy (array, &peek[next_peek], n_return);
        next_peek += n_return;
    }

    if (debugLevel (DEBUG_NET, 2))
        printf ("WiFiCl: readArray(%d,%ld) %d\n", socket, count, n_return);
    return (n_return);
}

int WiFiClient::write (const uint8_t *buf, int n)
{
    // can't if closed
    if (socket < 0)
        return (0);

#if defined(_IS_WASM)
    if (m_relayId) {
        std::string resp;
        int status = relayRequest ("POST", "send", "id=" + std::to_string (m_relayId), buf, n, &resp);
        if (status != 200) {
            if (debugLevel (DEBUG_NET, 1))
                printf ("WiFiCl: relayed write: %d %s\n", status, resp.c_str());
            stop();                         // as a failed write(2) does
            return (0);
        }
        return (n);
    }
    if (m_isHttp) {
        m_req.append ((const char *) buf, n);
        return (n);
    }
#endif

    int nw = 0;
    for (int ntot = 0; ntot < n; ntot += nw) {
        nw = ::write (socket, buf+ntot, n-ntot);
        if (nw < 0) {
            // select says it won't block but it still might be temporarily EAGAIN
            if (errno != EAGAIN) {
                printf ("WiFiCl: write(%d) after %d: %s\n", socket, ntot, strerror(errno));
                stop();             // avoid repeated failed attempts
                return (0);
            } else
                nw = 0;             // act like nothing happened
        } else if (nw == 0) {
            printf ("WiFiCl: write(%d) returns 0 after %d\n", socket, ntot);
            stop();             // avoid repeated failed attempts
            return (0);
        }
    }

    if (debugLevel (DEBUG_NET, 2))
        printf ("WiFiCl: write(%d) %d\n", socket, n);
    if (debugLevel (DEBUG_NET, 3))
        logBuffer (buf, n);

    return (n);
}

/* log the given buffer contents
 */
void WiFiClient::logBuffer (const uint8_t *buf, int nbuf)
{
    const int max_pg_w = 100;
    int pg_w = 0;
    bool last_nl = false;
    while (nbuf-- > 0) {
        uint8_t c = *buf++;
        if (isprint(c)) {
            pg_w += printf ("%c", c);
            last_nl = false;
        } else {
            pg_w += printf (" %02X", c);
            last_nl = c == '\n';
        }
        if (pg_w > max_pg_w) {
            printf ("\n");
            pg_w = 0;
            last_nl = true;
        }
    }
    if (!last_nl)
        printf ("\n");
}

void WiFiClient::print (void)
{
}

void WiFiClient::print (String s)
{
    const uint8_t *sp = (const uint8_t *) s.c_str();
    int n = strlen ((char*)sp);
    write (sp, n);
}

void WiFiClient::print (const char *str)
{
    write ((const uint8_t *) str, strlen(str));
}

void WiFiClient::print (float f)
{
    char buf[32];
    int n = snprintf (buf, sizeof(buf), "%g", f);
    write ((const uint8_t *) buf, n);
}

void WiFiClient::print (float f, int s)
{
    char buf[32];
    int n = snprintf (buf, sizeof(buf), "%.*f", s, f);
    write ((const uint8_t *) buf, n);
}

void WiFiClient::println (void)
{
    write ((const uint8_t *) "\r\n", 2);
}

void WiFiClient::println (String s)
{
    const uint8_t *sp = (const uint8_t *) s.c_str();
    int n = strlen ((char*)sp);
    write (sp, n);
    write ((const uint8_t *) "\r\n", 2);
}

void WiFiClient::println (const char *str)
{
    write ((const uint8_t *) str, strlen(str));
    write ((const uint8_t *) "\r\n", 2);
}

void WiFiClient::println (float f)
{
    char buf[32];
    int n = snprintf (buf, sizeof(buf), "%g\r\n", f);
    write ((const uint8_t *) buf, n);
}

void WiFiClient::println (float f, int s)
{
    char buf[32];
    int n = snprintf (buf, sizeof(buf), "%.*f\r\n", s, f);
    write ((const uint8_t *) buf, n);
}

void WiFiClient::println (int i)
{
    char buf[32];
    int n = snprintf (buf, sizeof(buf), "%d\r\n", i);
    write ((const uint8_t *) buf, n);
}

void WiFiClient::println (uint32_t i)
{
    char buf[32];
    int n = snprintf (buf, sizeof(buf), "%u\r\n", i);
    write ((const uint8_t *) buf, n);
}

IPAddress WiFiClient::remoteIP()
{
#if defined(_IS_WASM)
    if (m_isHttp || m_relayId)
        return (IPAddress(0,0,0,0));
#endif
    struct sockaddr_in sa;
    socklen_t len = sizeof(sa);

    getpeername(socket, (struct sockaddr *)&sa, &len);
    struct in_addr ip_addr = sa.sin_addr;

    char *s = inet_ntoa (ip_addr);
    int oct0, oct1, oct2, oct3;
    sscanf (s, "%d.%d.%d.%d", &oct0, &oct1, &oct2, &oct3);
    return (IPAddress(oct0,oct1,oct2,oct3));
}
