/* WebSocket server of the iOS app, hc_ios_ws.cpp, with the names ESPHamClock/liveweb.cpp uses.
 * The other platforms get ESPHamClock/wsServer's ws.h instead, whose GPL doesn't suit the App Store.
 */

#ifndef HC_IOS_WS_H
#define HC_IOS_WS_H

#include <netinet/in.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>

#define MAX_CLIENTS 101                 // connections at once, pages and WebSockets together

struct ws_cli_conn_t {
    int fd;
    int port;                           // of our server
    char ip[INET6_ADDRSTRLEN];          // of the other end
    time_t action_t;                    // for liveweb.cpp
    bool closing;                       // our close message is sent
};

// each connection's calls all come from its own thread
struct ws_events {
    void (*onopen) (ws_cli_conn_t *client);
    void (*onclose) (ws_cli_conn_t *client);
    void (*onmessage) (ws_cli_conn_t *client, const unsigned char *msg, uint64_t size, int type);
    void (*onnonws) (FILE *sockfp, const char *header);     // any other request; we close sockfp
};

// listen on port in a new thread. sending gives up when the other end takes nothing for timeout_ms
int ws_socket (struct ws_events *evs, uint16_t port, int thread_loop, uint32_t timeout_ms);

// call these only from the connection's own thread. the sends return size, or -1
int ws_sendframe_txt (ws_cli_conn_t *client, const char *msg);
int ws_sendframe_bin (ws_cli_conn_t *client, const char *msg, uint64_t size);
int ws_close_client (ws_cli_conn_t *client);                // onclose follows later
char *ws_getaddress (ws_cli_conn_t *client);

#endif // HC_IOS_WS_H
