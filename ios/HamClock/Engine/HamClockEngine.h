/* C interface between the iOS app (Swift) and the HamClock engine.
 *
 * The engine is HamClock itself, built from ../../../ESPHamClock with _WEB_ONLY, running
 * hamclock_main() on a thread inside the app. It draws into memory and serves its Live Web page
 * on 127.0.0.1; the app shows that page in a WKWebView, as the Android app does.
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

/* End the current run and start a new one, or start again after HamClock exited.
 * open_setup: go straight to HamClock's Setup pages in the new run.
 * backend: as for hc_engine_start(); NULL keeps the current choice.
 */
void hc_engine_restart (bool open_setup, const char *backend);

int hc_engine_state (void);

/* TCP port of the Live Web page (http://127.0.0.1:<port>/live.html) of the current run, else 0.
 * Each run gets a fresh port, see HamClockEngine.cpp.
 */
int hc_engine_live_port (void);

/* Counts runs: it changes whenever the page must be loaded again. */
unsigned hc_engine_generation (void);

/* Whether something accepts connections on 127.0.0.1:port within timeout_ms. Blocks. */
bool hc_engine_port_ready (int port, int timeout_ms);

/* HamClock's version string, e.g. "4.22". */
const char *hc_engine_version (void);

#ifdef __cplusplus
}
#endif

#endif // HAMCLOCK_ENGINE_H
