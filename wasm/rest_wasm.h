/* HamClock's RESTful server in the browser build: shared between WiFiServer_wasm.cpp, which collects
 * requests from the page's server, and WiFiClient_wasm.cpp, which presents each one to HamClock's
 * unchanged webserver.cpp as a connection.
 */

#ifndef _REST_WASM_H
#define _REST_WASM_H

#include <string>

// connectCommand() with this prefix and a request id attaches a WiFiClient to that request
#define REST_CONNECT_PREFIX     "\001hc-rest "

// take the bytes of request id; false if there is no such request
extern bool restTakeRequest (int id, std::string &req);

// send the reply to request id back to the page's server, which passes it to whoever asked
extern void restSendReply (int id, const std::string &reply);

#endif // _REST_WASM_H
