/* C interface between the iOS app (Swift) and the HamClock engine.
 *
 * The engine is HamClock itself, built from ../../../ESPHamClock with _WEB_ONLY, running
 * hamclock_main() on a thread inside the app. It draws into memory and serves its Live Web page
 * on 127.0.0.1; the app shows that page in a WKWebView, as the Android app does. With LAN access on,
 * other devices on the same network can open it too.
 *
 * All functions may be called from any thread.
 */

#ifndef HAMCLOCK_ENGINE_H
#define HAMCLOCK_ENGINE_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* engine states, from hc_engine_state() */
#define HC_STATE_IDLE       0       /* not started yet */
#define HC_STATE_RUNNING    1       /* a run is under way; its Live Web port is hc_engine_live_port() */
#define HC_STATE_RESTARTING 2       /* between runs */
#define HC_STATE_STOPPED    3       /* HamClock exited; hc_engine_restart() starts it again */

/* Handlers the app provides. The engine calls them on its own threads.
 *   open_url:  open a web page in the browser.
 *   clipboard: copy the clipboard's text into buf (NUL-terminated, at most buf_len bytes);
 *              return false if there is none.
 *   fetch:     fetch url (HTTPS) with the given User-Agent and optional header line
 *              ("Name: value"), write the response body to write_fd, then close write_fd.
 *              On failure just close it. It stands in for the curl commands HamClock runs on
 *              desktops; user_agent and header may be NULL.
 */
typedef void (*hc_open_url_fn) (const char *url);
typedef bool (*hc_clipboard_fn) (char *buf, size_t buf_len);
typedef void (*hc_fetch_fn) (const char *url, const char *user_agent, const char *header, int write_fd);

void hc_set_platform_handlers (hc_open_url_fn open_url, hc_clipboard_fn clipboard, hc_fetch_fn fetch);

/* Start the engine once per app process. data_dir must exist and be writable; backend is
 * "host:port", or NULL or "" for HamClock's default. Returns false if already started or if the
 * engine thread could not be created.
 */
bool hc_engine_start (const char *data_dir, const char *backend);

/* Use this location as HamClock's DE in the next run, once. Without it, an install with no location
 * yet looks one up from its IP address (the backend's service), so that Setup starts near the user.
 */
void hc_engine_set_location (double lat, double lng);

/* Draw at this size from the next run on: 1600 (x960), 2400 (x1440) or 3200 (x1920) pixels wide. Without
 * it, 1600.
 */
void hc_engine_set_size (int width);

/* Let devices on the local network connect. Servers already running keep the address they listen on:
 * follow it with hc_engine_restart().
 */
void hc_engine_set_lan (bool on);

/* Check what the user typed. Returns true with the value to save in out, else false with a message
 * for the user in out. An empty value gives the default.
 */
#define HC_SETTING_BACKEND  0       /* host:port */
#define HC_SETTING_NAME     1       /* network name, without .local */
bool hc_check_setting (int which, const char *typed, char *out, size_t out_len);

/* End the current run and start a new one, or start again after HamClock exited.
 * open_setup: go straight to HamClock's Setup pages in the new run.
 * backend: host:port; NULL keeps the current choice. A new one also clears HamClock's cached files.
 */
void hc_engine_restart (bool open_setup, const char *backend);

int hc_engine_state (void);

/* TCP port of the Live Web page (http://127.0.0.1:<port>/live.html) of the current run, else 0.
 * Normally 8081, see HamClockEngine.cpp.
 */
int hc_engine_live_port (void);

/* TCP port of HamClock's REST server and its antennas, ADIF and parks pages, normally 8080; -1 if no
 * port was free, 0 between runs. HamClock opens it once its Setup is done.
 */
int hc_engine_rest_port (void);

/* Counts runs: it changes whenever the page must be loaded again. */
unsigned hc_engine_generation (void);

/* Whether something accepts connections on 127.0.0.1:port within timeout_ms. Blocks. */
bool hc_engine_port_ready (int port, int timeout_ms);

/* Announce "<name>.local" at ipv4 on the local network, or <name>-2.local and so on if that is taken
 * (hc_ios_mdns.cpp). Replaces an earlier announcement. hc_mdns_host() gives the name in use, "" until
 * it is confirmed; hc_mdns_denied() whether the user has refused the app local network access.
 * Call all four on the main thread.
 */
void hc_mdns_start (const char *name, const char *ipv4);
void hc_mdns_stop (void);
const char *hc_mdns_host (void);
bool hc_mdns_denied (void);

/* HamClock's version string, e.g. "4.22". */
const char *hc_engine_version (void);

#ifdef __cplusplus
}
#endif

#endif // HAMCLOCK_ENGINE_H
