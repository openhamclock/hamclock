// Checks the live view's WebSocket server against a client made from RFC 6455. From the repo root:
//   g++ -std=c++17 -pthread -Iios/HamClock/Engine -IESPHamClock/ArduinoLib ios/HamClock/Engine/hc_ios_ws.cpp ios/test/ws_test.cpp -o /tmp/ws_test && /tmp/ws_test
#include "ws.h"

#include <arpa/inet.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <string>
#include <thread>
#include <vector>

#define PORT 18765

static std::atomic<int> n_open, failures;

void exitFailure (void) { exit (1); }           // instead of Arduino.cpp

static void check (const char *what, bool ok)
{
    if (!ok) {
        printf ("FAIL %s\n", what);
        ++failures;
    }
}

static void onOpen (ws_cli_conn_t *c)
{
    ++n_open;
    check ("address", !strcmp (ws_getaddress (c), "127.0.0.1") && c->port == PORT);
}
static void onClose (ws_cli_conn_t *) { --n_open; }
static void onMessage (ws_cli_conn_t *c, const unsigned char *msg, uint64_t size, int type)
{
    std::string s ((const char *) msg, size);
    if (s == "bye") {
        check ("last words", ws_sendframe_txt (c, "so long") == 7);
        ws_close_client (c);
        check ("no send after close", ws_sendframe_txt (c, "x") == -1);
    } else if (s == "big") {
        std::string big (3000000, 'b');
        ws_sendframe_bin (c, big.data(), big.size());
    } else if (type == 1)
        ws_sendframe_txt (c, s.c_str());
    else
        ws_sendframe_bin (c, s.data(), size);
}
static void onPage (FILE *fp, const char *header)
{
    fprintf (fp, "HTTP/1.0 200 OK\r\n\r\n%.9s", header);
}

static int dial()
{
    int fd = socket (AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in sa {};
    sa.sin_family = AF_INET;
    sa.sin_port = htons (PORT);
    sa.sin_addr.s_addr = htonl (INADDR_LOOPBACK);
    struct timeval tv = {15, 0};
    setsockopt (fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    if (connect (fd, (struct sockaddr *) &sa, sizeof(sa)) < 0)
        check ("connect", false);
    return (fd);
}
static void put (int fd, const std::string &s) { (void) !send (fd, s.data(), s.size(), 0); }
static std::string take (int fd, size_t n)
{
    std::string s (n, 0);
    size_t got = 0;
    while (got < n) {
        ssize_t r = recv (fd, &s[got], n - got, 0);
        if (r <= 0)
            break;
        got += r;
    }
    s.resize (got);
    return (s);
}

static int shake()
{
    int fd = dial();
    put (fd, "GET /live-ws HTTP/1.1\r\nHost: x\r\nupgrade: websocket\r\nConnection: Upgrade\r\n"
             "sec-websocket-KEY:  dGhlIHNhbXBsZSBub25jZQ== \r\nSec-WebSocket-Version: 13\r\n\r\n");
    std::string h;
    while (h.find ("\r\n\r\n") == std::string::npos) {
        std::string c = take (fd, 1);
        if (c.empty())
            break;
        h += c;
    }
    // this key and answer are the RFC's own example
    check ("handshake", h.find ("HTTP/1.1 101") == 0
                && h.find ("Sec-WebSocket-Accept: s3pPLMBiTxaQ9kYGzzhZRbK+xOo=\r\n") != std::string::npos);
    return (fd);
}

static std::string frame (int b0, const std::string &data, bool masked = true)
{
    std::string f (1, (char) b0);
    int m = masked ? 0x80 : 0;
    if (data.size() < 126)
        f += (char)(m | data.size());
    else {
        int n = data.size() < 65536 ? 2 : 8;
        f += (char)(m | (n == 2 ? 126 : 127));
        for (int i = n-1; i >= 0; --i)
            f += (char)((uint64_t) data.size() >> 8*i);
    }
    const char mask[] = {0x12, 0x7F, 0x00, (char) 0xE3};
    if (masked)
        f.append (mask, 4);
    for (size_t i = 0; i < data.size(); i++)
        f += masked ? (char)(data[i] ^ mask[i%4]) : data[i];
    return (f);
}
static std::string answer (int fd, int &b0)
{
    std::string h = take (fd, 2);
    b0 = -1;
    if (h.size() < 2)
        return ("");
    b0 = (unsigned char) h[0];
    uint64_t n = (unsigned char) h[1];
    if (n > 125) {
        std::string e = take (fd, n == 126 ? 2 : 8);
        n = 0;
        for (unsigned char c : e)
            n = n << 8 | c;
    }
    return (take (fd, n));
}

static void expect (const char *what, int fd, int want_b0, const std::string &want)
{
    int b0;
    std::string got = answer (fd, b0);
    check (what, b0 == want_b0 && got == want);
}

/* send what breaks the rules and expect this close code, then the end */
static void refused (const char *what, const std::string &bad, const char *code)
{
    int fd = shake();
    put (fd, bad);
    expect (what, fd, 0x88, std::string (code, 2));
    close (fd);
}

static void chat()
{
    int fd = shake();
    for (size_t n : {0, 1, 125, 126, 127, 5000, 65535, 65536})
        for (int type : {1, 2}) {
            std::string s (n, 'a' + n%26);
            put (fd, frame (0x80 | type, s));
            expect ("echo", fd, 0x80 | type, s);
        }
    close (fd);
}

int main()
{
    signal (SIGPIPE, SIG_IGN);                  // as initLiveWeb() does
    struct ws_events evs = {onOpen, onClose, onMessage, onPage};
    ws_socket (&evs, PORT, 1, 1000);

    chat();

    int fd = dial();
    put (fd, "GET /live.html HTTP/1.1\r\nHost: x\r\n\r\n");
    check ("page", take (fd, 1000) == "HTTP/1.0 200 OK\r\n\r\nGET /live");
    close (fd);

    // pieces, a ping between them, and bytes one at a time
    fd = shake();
    std::string all = frame (0x01, "get_") + frame (0x89, "hi") + frame (0x00, "live") + frame (0x80, ".bin?");
    for (char c : all) {
        put (fd, std::string (1, c));
        usleep (1000);
    }
    expect ("pong", fd, 0x8A, "hi");
    expect ("pieces", fd, 0x81, "get_live.bin?");
    put (fd, frame (0x82, "big"));
    expect ("big", fd, 0x82, std::string (3000000, 'b'));
    put (fd, frame (0x88, "\x03\xE8"));
    expect ("close", fd, 0x88, "\x03\xE8");
    check ("end", take (fd, 1).empty());
    close (fd);

    // the server closes first
    fd = shake();
    put (fd, frame (0x81, "bye"));
    expect ("so long", fd, 0x81, "so long");
    expect ("server close", fd, 0x88, "\x03\xE8");
    check ("server end", take (fd, 1).empty());
    close (fd);

    refused ("unmasked", frame (0x81, "x", false), "\x03\xEA");
    refused ("reserved bit", frame (0xC1, "x"), "\x03\xEA");
    refused ("unknown type", frame (0x83, "x"), "\x03\xEA");
    refused ("no beginning", frame (0x80, "x"), "\x03\xEA");
    refused ("two beginnings", frame (0x01, "x") + frame (0x01, "x"), "\x03\xEA");
    refused ("long ping", frame (0x89, std::string (126, 'x')), "\x03\xEA");
    refused ("too long", frame (0x81, std::string (65537, 'x')).substr (0, 10), "\x03\xF1");
    refused ("huge", std::string ("\x81\xFF\xFF\xFF\xFF\xFF\xFF\xFF\xFF\xFF", 10), "\x03\xF1");

    // takes nothing: given up after ws_socket()'s timeout
    fd = shake();
    for (int i = 0; i < 10; i++)
        put (fd, frame (0x81, "big"));
    sleep (3);
    check ("stalled", n_open == 0);
    close (fd);

    // gone without a word: in the request, in a message, before a big answer; and no request at all
    for (int i = 0; i < 20; i++) {
        fd = dial(); put (fd, "GET /li"); close (fd);
        fd = dial(); put (fd, std::string (40000, 'x')); close (fd);
        fd = shake(); put (fd, frame (0x81, "hello").substr (0, 1 + i%9)); close (fd);
        fd = shake(); put (fd, frame (0x82, "big")); close (fd);
    }

    std::vector<std::thread> many;
    for (int i = 0; i < 40; i++)
        many.emplace_back (chat);
    for (std::thread &t : many)
        t.join();

    // more than fit: the extra ones are dropped, and the rest still work
    std::vector<int> fds;
    for (int i = 0; i < MAX_CLIENTS + 20; i++)
        fds.push_back (dial());
    check ("dropped", take (fds.back(), 1).empty());
    for (int f : fds)
        close (f);
    sleep (1);
    chat();

    for (int i = 0; i < 50 && n_open > 0; i++)
        usleep (100000);
    check ("all closed once", n_open == 0);
    printf (failures ? "%d failures\n" : "ws ok\n", failures.load());
    return (failures > 0);
}
