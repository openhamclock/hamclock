/* HamClock's TCP servers inside the iOS app; see hc_ios_sockets.cpp. For HamClockEngine.cpp. */

#ifndef HC_IOS_SOCKETS_H
#define HC_IOS_SOCKETS_H

#include <atomic>

extern std::atomic<bool> hc_ios_lan;    // LAN access; read when a server starts and for each connection
bool hc_on_engine_thread (void);        // HamClockEngine.cpp
bool hc_ios_port_free (int port);       // whether a server could listen on port now
int  hc_ios_any_port (void);            // some free port, or 0
void hc_ios_retire_listeners (void);    // after a run: free its servers' ports and end their threads

#endif // HC_IOS_SOCKETS_H
