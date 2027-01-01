/* WebSocket server (RFC 6455) for HamClock's live view in the iOS app, see ws.h.
 * One thread per server and one per connection. bind() and accept() are those of hc_ios_sockets.cpp,
 * which also ends the server threads when HamClock restarts.
 */

#include "ws.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <pthread.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <atomic>
#include <string>
#include <vector>

#include "Arduino.h"                    // exitFailure()

namespace {

enum { OP_CONT = 0, OP_TEXT = 1, OP_BIN = 2, OP_CLOSE = 8, OP_PING = 9, OP_PONG = 10 };

const size_t MAX_HEADER = 16384;        // request header, bytes
const int HEADER_MS = 10000;            // time to send it
const uint64_t MAX_MSG = 65536;         // live.html's messages are short commands
const int IDLE_MS = 30000;              // quiet time before a ping
const int MAX_IDLE = 3;                 // pings without any answer before giving up
const int CLOSE_MS = 2000;              // wait for the answer to our close message

struct Server {
    ws_events evs;
    int fd;
    int port;
    uint32_t timeout_ms;
};

struct Connection {
    ws_events evs;
    ws_cli_conn_t client;
};

std::atomic<int> n_connections;

long long nowMS()
{
    struct timespec ts;
    clock_gettime (CLOCK_MONOTONIC, &ts);
    return (ts.tv_sec*1000LL + ts.tv_nsec/1000000);
}

/* wait for something to read: 1 yes, 0 timed out, -1 trouble */
int waitRead (int fd, int ms)
{
    struct pollfd pfd = {fd, POLLIN, 0};
    int n;
    do
        n = poll (&pfd, 1, ms);
    while (n < 0 && errno == EINTR);
    return (n);
}

bool sendAll (int fd, const void *data, size_t size)
{
    const char *p = (const char *) data;
    while (size > 0) {
        ssize_t n = send (fd, p, size, 0);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            return (false);
        p += n;
        size -= n;
    }
    return (true);
}

/* read exactly size bytes of a message that has begun */
bool recvAll (int fd, void *data, size_t size)
{
    char *p = (char *) data;
    while (size > 0) {
        if (waitRead (fd, HEADER_MS) <= 0)
            return (false);
        ssize_t n = recv (fd, p, size, 0);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            return (false);
        p += n;
        size -= n;
    }
    return (true);
}

/* send one whole message */
bool sendFrame (ws_cli_conn_t *client, int op, const void *data, uint64_t size)
{
    if (client->closing)
        return (false);

    unsigned char head[10];
    int n_head = 2;
    head[0] = 0x80 | op;
    if (size < 126)
        head[1] = size;
    else {
        int n_len = size < 65536 ? 2 : 8;
        head[1] = n_len == 2 ? 126 : 127;
        for (int i = 0; i < n_len; i++)
            head[n_head++] = size >> 8*(n_len-1-i);
    }
    if (sendAll (client->fd, head, n_head) && sendAll (client->fd, data, size))
        return (true);

    // the other end can't make sense of anything after half a message
    client->closing = true;
    shutdown (client->fd, SHUT_RDWR);
    return (false);
}

void sendClose (ws_cli_conn_t *client, int code)
{
    unsigned char c[2] = {(unsigned char)(code >> 8), (unsigned char) code};
    if (sendFrame (client, OP_CLOSE, c, sizeof(c))) {
        client->closing = true;
        shutdown (client->fd, SHUT_WR);
    }
}

/* close on a client that breaks the rules. closing with its data unread could lose our reason */
void refuse (ws_cli_conn_t *client, int code)
{
    sendClose (client, code);
    char junk[4096];
    for (long long end = nowMS() + CLOSE_MS, left; (left = end - nowMS()) > 0; )
        if (waitRead (client->fd, (int) left) <= 0 || recv (client->fd, junk, sizeof(junk), 0) <= 0)
            break;
}

/* SHA-1 (RFC 3174) in base64, as the handshake wants it */
std::string acceptKey (const std::string &key)
{
    std::string m = key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
    uint64_t n_bits = m.size()*8;
    m += (char) 0x80;
    while (m.size() % 64 != 56)
        m += '\0';
    for (int i = 7; i >= 0; --i)
        m += (char)(n_bits >> 8*i);

    auto rol = [] (uint32_t x, int n) { return ((x << n) | (x >> (32-n))); };
    uint32_t h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
    for (size_t at = 0; at < m.size(); at += 64) {
        uint32_t w[80];
        for (int t = 0; t < 16; t++) {
            const unsigned char *p = (const unsigned char *) &m[at + 4*t];
            w[t] = (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3];
        }
        for (int t = 16; t < 80; t++)
            w[t] = rol (w[t-3] ^ w[t-8] ^ w[t-14] ^ w[t-16], 1);
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int t = 0; t < 80; t++) {
            uint32_t f = t < 20 ? ((b & c) | (~b & d)) + 0x5A827999
                       : t < 40 ? (b ^ c ^ d) + 0x6ED9EBA1
                       : t < 60 ? ((b & c) | (b & d) | (c & d)) + 0x8F1BBCDC
                       :          (b ^ c ^ d) + 0xCA62C1D6;
            f += rol (a, 5) + e + w[t];
            e = d; d = c; c = rol (b, 30); b = a; a = f;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
    }

    // 20 bytes: six groups of three, then two and one =
    unsigned char sum[21] = {0};
    for (int i = 0; i < 20; i++)
        sum[i] = h[i/4] >> (24 - 8*(i%4));
    const char *b64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    for (int i = 0; i < 21; i += 3) {
        uint32_t v = sum[i] << 16 | sum[i+1] << 8 | sum[i+2];
        for (int s = 18; s >= 0; s -= 6)
            out += b64[(v >> s) & 63];
    }
    out.back() = '=';
    return (out);
}

/* read a request up to and including its blank line */
bool readHeader (int fd, std::string &header)
{
    long long end = nowMS() + HEADER_MS;
    while (header.size() < MAX_HEADER) {
        long long left = end - nowMS();
        if (left <= 0 || waitRead (fd, (int) left) <= 0)
            return (false);
        char buf[1024];
        ssize_t n = recv (fd, buf, sizeof(buf), 0);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            return (false);
        header.append (buf, n);
        if (header.find ("\r\n\r\n") != std::string::npos)
            return (true);
    }
    return (false);
}

/* value of the given header field, else empty */
std::string headerField (const std::string &header, const char *name)
{
    size_t n_name = strlen (name);
    for (size_t at = header.find ("\r\n"); at != std::string::npos; at = header.find ("\r\n", at)) {
        at += 2;
        if (strncasecmp (&header[at], name, n_name) == 0 && header[at + n_name] == ':') {
            size_t from = header.find_first_not_of (" \t", at + n_name + 1);
            size_t to = header.find ("\r\n", at);
            while (to > from && (header[to-1] == ' ' || header[to-1] == '\t'))
                --to;
            return (from < to ? header.substr (from, to - from) : "");
        }
    }
    return ("");
}

/* run the WebSocket until either end closes it */
void converse (Connection *cp)
{
    ws_cli_conn_t *client = &cp->client;
    int fd = client->fd;
    std::vector<unsigned char> msg;                     // so far, when it comes in pieces
    int msg_op = -1;                                    // its type, or -1 if none has begun
    int n_idle = 0;
    long long close_by = 0;                             // once closing

    for (;;) {

        int wait = IDLE_MS;
        if (client->closing) {
            if (!close_by)
                close_by = nowMS() + CLOSE_MS;
            wait = (int)(close_by - nowMS());
            if (wait <= 0)
                return;
        }

        int ready = waitRead (fd, wait);
        if (ready < 0)
            return;
        if (ready == 0) {
            // counted, not timed: iOS may have suspended the app meanwhile
            if (client->closing || ++n_idle > MAX_IDLE || !sendFrame (client, OP_PING, "", 0))
                return;
            continue;
        }
        n_idle = 0;

        unsigned char head[2], ext[8], mask[4];
        if (!recvAll (fd, head, 2))
            return;
        bool fin = head[0] & 0x80;
        int op = head[0] & 0x0F;
        bool control = op & 0x08;
        uint64_t size = head[1] & 0x7F;

        // browsers must mask, and we agreed to no extensions
        bool ok = (head[0] & 0x70) == 0 && (head[1] & 0x80);
        if (control)
            ok = ok && fin && size < 126 && op <= OP_PONG;
        else
            ok = ok && op <= OP_BIN && (op == OP_CONT) == (msg_op >= 0);
        if (!ok) {
            refuse (client, 1002);
            return;
        }

        if (size > 125) {
            int n_ext = size == 126 ? 2 : 8;
            if (!recvAll (fd, ext, n_ext))
                return;
            size = 0;
            for (int i = 0; i < n_ext; i++)
                size = size << 8 | ext[i];
        }
        if (size > MAX_MSG || (!control && msg.size() + size > MAX_MSG)) {
            refuse (client, 1009);
            return;
        }

        std::vector<unsigned char> data (size);
        if (!recvAll (fd, mask, 4) || !recvAll (fd, data.data(), size))
            return;
        for (size_t i = 0; i < size; i++)
            data[i] ^= mask[i%4];

        if (op == OP_CLOSE) {
            sendClose (client, 1000);                   // nothing if we began it
            return;
        }
        if (client->closing || op == OP_PONG)
            continue;
        if (op == OP_PING) {
            if (!sendFrame (client, OP_PONG, data.data(), size))
                return;
            continue;
        }

        // shortcut: text isn't checked to be UTF-8, do that if liveweb.cpp ever shows or stores it
        if (op != OP_CONT)
            msg_op = op;
        msg.insert (msg.end(), data.begin(), data.end());
        if (fin) {
            msg.push_back (0);                          // never an empty vector
            (*cp->evs.onmessage) (client, msg.data(), msg.size()-1, msg_op);
            msg.clear();
            msg_op = -1;
        }
    }
}

void *connectionThread (void *vp)
{
    Connection *cp = (Connection *) vp;
    int fd = cp->client.fd;

    std::string header;
    if (readHeader (fd, header)) {
        std::string key = headerField (header, "Sec-WebSocket-Key");
        if (key.empty()) {
            FILE *fp = fdopen (fd, "w");
            if (fp) {
                (*cp->evs.onnonws) (fp, header.c_str());
                fclose (fp);
                fd = -1;
            }
        } else {
            std::string reply = "HTTP/1.1 101 Switching Protocols\r\n"
                                "Upgrade: websocket\r\n"
                                "Connection: Upgrade\r\n"
                                "Sec-WebSocket-Accept: " + acceptKey (key) + "\r\n\r\n";
            if (sendAll (fd, reply.data(), reply.size())) {
                (*cp->evs.onopen) (&cp->client);
                converse (cp);
                (*cp->evs.onclose) (&cp->client);
            }
        }
    }

    if (fd >= 0)
        close (fd);
    delete cp;
    --n_connections;
    return (nullptr);
}

bool startThread (void *(*fp)(void *), void *arg)
{
    pthread_t tid;
    if (pthread_create (&tid, nullptr, fp, arg) != 0)
        return (false);
    pthread_detach (tid);
    return (true);
}

void *serverThread (void *vp)
{
    // accept() ends this thread when HamClock restarts, so own nothing that needs freeing
    Server s = *(Server *) vp;
    delete (Server *) vp;

    for (;;) {
        struct sockaddr_storage ss;
        socklen_t len = sizeof(ss);
        int fd = accept (s.fd, (struct sockaddr *) &ss, &len);
        if (fd < 0) {
            usleep (100000);                            // eg, out of files: don't spin
            continue;
        }

        if (++n_connections > MAX_CLIENTS) {
            --n_connections;
            close (fd);
            continue;
        }

        int on = 1;
        setsockopt (fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on));
        struct timeval tv;
        tv.tv_sec = s.timeout_ms/1000;
        tv.tv_usec = (s.timeout_ms%1000)*1000;
        setsockopt (fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

        Connection *cp = new Connection();
        cp->evs = s.evs;
        cp->client.fd = fd;
        cp->client.port = s.port;
        if (ss.ss_family == AF_INET)
            inet_ntop (AF_INET, &((struct sockaddr_in *)&ss)->sin_addr, cp->client.ip, sizeof(cp->client.ip));
        else if (ss.ss_family == AF_INET6)
            inet_ntop (AF_INET6, &((struct sockaddr_in6 *)&ss)->sin6_addr, cp->client.ip, sizeof(cp->client.ip));
        if (!startThread (connectionThread, cp)) {
            close (fd);
            delete cp;
            --n_connections;
        }
    }
    return (nullptr);
}

} // namespace


int ws_socket (struct ws_events *evs, uint16_t port, int, uint32_t timeout_ms)
{
    int fd = socket (AF_INET, SOCK_STREAM, 0);
    int on = 1;
    struct sockaddr_in sa;
    memset (&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = htonl (INADDR_ANY);            // hc_ios_bind() narrows this
    sa.sin_port = htons (port);
    if (fd < 0 || setsockopt (fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on)) < 0
               || bind (fd, (struct sockaddr *) &sa, sizeof(sa)) < 0
               || listen (fd, 50) < 0
               || !startThread (serverThread, new Server {*evs, fd, port, timeout_ms})) {
        printf ("LIVE: port %d: %s\n", port, strerror (errno));
        if (fd >= 0)
            close (fd);
        exitFailure();
    }
    return (0);
}

int ws_sendframe_txt (ws_cli_conn_t *client, const char *msg)
{
    size_t size = strlen (msg);
    return (sendFrame (client, OP_TEXT, msg, size) ? (int) size : -1);
}

int ws_sendframe_bin (ws_cli_conn_t *client, const char *msg, uint64_t size)
{
    return (sendFrame (client, OP_BIN, msg, size) ? (int) size : -1);
}

int ws_close_client (ws_cli_conn_t *client)
{
    sendClose (client, 1000);
    return (0);
}

char *ws_getaddress (ws_cli_conn_t *client)
{
    return (client->ip);
}
