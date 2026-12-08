#ifndef _WIFICLIENT_H
#define _WIFICLIENT_H

#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <signal.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <time.h>
#include <fcntl.h>
#include <ctype.h>
#include <pthread.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/resource.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <netdb.h>
#include <arpa/inet.h>

/* version of Arduino WiFiClient that runs on rasp pi
 */

#include "Arduino.h"
#include "IPAddress.h"
#include "timeout.h"
#if defined(__EMSCRIPTEN__)
#include <vector>
#endif

// look up host as IPv4 without blocking long; see WiFiClient.cpp
extern bool resolveIPv4 (const char *host, int port, struct sockaddr_in *sa);

// whether the most recent WiFiClient::connect() to host, from any thread, failed
extern bool hostUnreachable (const char *host);

class WiFiClient {

public:

    WiFiClient();
    WiFiClient(int fd);
    bool connect (const char *host, int port);
    bool connectCommand (const char *cmd);
    bool connect (IPAddress ip, int port);
    void stop (void);
    int available(int pending_ms = 0);
    void setNoDelay(bool on);
    bool connected();
    int read();
    int readArray (uint8_t *array, long count);
    operator bool();
    int write (const uint8_t *buf, int n);
    void print (void);
    void print (String s);
    void print (const char *str);
    void print (float f);
    void print (float f, int s);
    void println (void);
    void println (String s);
    void println (const char *str);
    void println (uint32_t ui);
    void println (int i);
    void println (float f);
    void println (float f, int n);
    void flush(void){};
    IPAddress remoteIP(void);
    void setTimeout(uint16_t ms) { read_pending_ms = ms; }

private:

    uint16_t read_pending_ms;               // max read wait time, ms
    int socket;                             // open if >= 0
    uint8_t peek[4096*10];                  // read-ahead buffer
    int n_peek;                             // n useful values in peek[]
    int next_peek;                          // next peek[] index to use

    int connect_to (int sockfd, struct sockaddr *serv_addr, int addrlen, int to_ms);
    bool connectHost (const char *host, int port);
    int tout (int to_ms, int fd);
    bool pending(int ms);
    void logBuffer (const uint8_t *buf, int nbuf);
    bool m_isPipe;
    FILE* m_pipe;

#if defined(__EMSCRIPTEN__)
    // browser build: no raw sockets. HTTP "connections" are virtual: writes accumulate the
    // request, the first read performs it with emscripten_fetch() in synchronous mode (legal
    // because HamClock runs in a Web Worker under PROXY_TO_PTHREAD), and reads then drain the
    // synthesized response.
    bool m_isHttp;                          // this is a virtual HTTP connection
    bool m_bodyOnly;                        // curl-style: deliver body without headers
    bool m_fetched;                         // request has been performed
    char m_host[128];                       // host as given to connect()
    int m_port;                             // port as given to connect()
    std::string m_req;                      // accumulated request text
    std::string m_xhdrs;                    // curl mode: extra "Name: value\r\n" request headers
    std::vector<uint8_t> m_resp;            // synthesized response
    size_t m_resp_pos;
    void wasmReset();
    bool wasmPerform();

    // other ports: a TCP connection through the page server's relay, if it has one
    int m_relayId;                          // the relay's connection id, 0 if none
    unsigned m_relayGen;                    // which use of that id is ours
    bool relayConnect (const char *host, int port);
    int relayAvailable (int pending_ms);
    void relayStop();
#endif

};



#endif // _WIFICLIENT_H
