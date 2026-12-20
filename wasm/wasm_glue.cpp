/* wasm_glue.cpp: entry points the browser page calls to drive the _WEB_ONLY HamClock build.
 *
 * HamClock itself runs in a Web Worker (linked with -sPROXY_TO_PTHREAD). The page, on the
 * browser main thread, reads pixels directly from the shared wasm memory.
 *
 * Input must not call into HamClock from the browser main thread: setMouse() and putChar() take
 * mutexes that HamClock threads may hold while waiting on a call proxied to that same main thread,
 * which deadlocks. So the page only appends events to a lock-free single-producer queue in shared
 * memory, and an input thread here drains it and does exactly what liveweb.cpp does for a Live
 * Web client.
 *
 * URLs go the other way through a one-entry slot: openURL() stages a url exactly as for a Live
 * Web touch, the input thread moves it into url_slot, and the page takes it with hc_url_take() /
 * hc_url_done(), again with atomics only.
 *
 * Restarts: a program can't re-exec itself in a browser, so this installs hamclock_restart_hook,
 * the generic hook ESP::restart() offers hosts that run HamClock in their own process (as Vega
 * does). ESP::restart() works out the new arguments as for any restart; the hook notes -K and -0
 * in them and raises restart_req; the page saves ~/.hamclock to IndexedDB and reloads itself,
 * passing -K/-0 on to the next start (see index.html). The page supplies the other arguments.
 *
 * ADIF logs: the page has no RESTful server for adif.html to post to. Instead it gets a log from
 * devserver.py (the file chosen in the launcher, whenever it changes) or from a file dropped on the
 * page, writes it to ADIF_PICK_PATH and asks with hc_adif_request(); hamclock_loop_hook then
 * installs it with uploadADIF(), the same checks and the same saved adif-upload.adi as
 * set_adif?save, on HamClock's main thread, where the ADIF list may be touched. The page polls
 * hc_adif_result() for the outcome; again only atomics cross threads.
 *
 * Only the hamclock-wasm targets compile this file (see ESPHamClock/Makefile), so it needs no
 * __EMSCRIPTEN__ guard. HamClock.h comes from ESPHamClock/, which is on the include path there.
 */

#include <atomic>
#include <emscripten.h>
#include "HamClock.h"

enum { HCE_MOUSE = 1, HCE_TOUCH = 2, HCE_KEY = 3 };

typedef struct {
    int type, a, b, c;
} HCEvent;

#define HCE_N 256
static HCEvent evq[HCE_N];
static std::atomic<int> ev_head;                // next to read, written only by input thread
static std::atomic<int> ev_tail;                // next to write, written only by page

static void dispatch (const HCEvent &e)
{
    switch (e.type) {

    case HCE_MOUSE:                             // a,b: app x,y
        tft.setMouse (e.a, e.b);
        break;

    case HCE_TOUCH:                             // a,b: app x,y; c: 0 primary else other button
        if (e.a < 0 || e.a >= tft.width() || e.b < 0 || e.b >= tft.height())
            break;
        tft.setMouse (e.a, e.b);
        pthread_mutex_lock (&wifi_tt_lock);
        wifi_tt_s.x = e.a;
        wifi_tt_s.y = e.b;
        wifi_tt_live = true;                    // N.B. before wifi_tt, see liveweb.cpp
        wifi_tt = e.c ? TT_TAP_BX : TT_TAP;
        pthread_mutex_unlock (&wifi_tt_lock);
        break;

    case HCE_KEY:                               // a: HamClock char (see CHAR_* in ArduinoLib.h)
        tft.putChar ((char)e.a, e.b != 0, e.c != 0);
        break;
    }
}

// restart/exit request for the page: 0 none, else RESTART_REQ | RESTART_K | RESTART_0 | RESTART_EXIT
#define RESTART_REQ  1
#define RESTART_K    2                          // skip the startup countdown (-K)
#define RESTART_0    4                          // restore default settings (-0)
#define RESTART_EXIT 8                          // HamClock exited (doExit / fatalError)
static std::atomic<int> restart_req;

static void wasm_request_exit (void)
{
    restart_req.store (RESTART_EXIT, std::memory_order_release);
    for (;;)
        usleep (1000000);
}

static bool wasmIpStrHook (bool backend, char *buf, size_t buf_len)
{
    if (backend) {
        // browser: getaddrinfo() returns made-up addresses, and the page fetches via its own origin
        const char *base = getenv("HC_BACKEND_BASE");
        snprintf (buf, buf_len, "%s", base ? base : "BE via browser");
    } else {
        // browser: pages can not learn their local IP; say where we are instead of "No Network"
        snprintf (buf, buf_len, "Web browser");
    }
    return true;
}

/* hamclock_restart_hook: ESP::restart() calls this with the arguments for the next run instead of
 * execvp(). Ask the page to restart HamClock by reloading itself, carrying over -K and -0 (the
 * page passes both, when wanted, as separate arguments, and ESP::restart() keeps or adds them that
 * way). Never returns, as the hook must not: this thread just waits for the page to go away.
 */
static void restartHook (char *argv[])
{
    bool minus_K = false, minus_0 = false;
    for (int i = 1; argv[i] != NULL; i++) {
        if (strcmp (argv[i], "-K") == 0)
            minus_K = true;
        else if (strcmp (argv[i], "-0") == 0)
            minus_0 = true;
    }
    Serial.printf ("Restart: asking the page to reload%s%s\n", minus_K ? " with -K" : "",
                                                                minus_0 ? " with -0" : "");
    restart_req.store (RESTART_REQ | (minus_K ? RESTART_K : 0) | (minus_0 ? RESTART_0 : 0),
                                                                std::memory_order_release);
    for (;;)
        usleep (1000000);
}

// ADIF requests from the page, answered on HamClock's main thread by loopHook()
#define ADIF_PICK_PATH  "/tmp/hc-adif-pick.adi"         // where the page puts the log to install
static std::atomic<int> adif_req;                       // set by page, cleared here
static std::atomic<int> adif_ready;                     // adif_result is waiting for the page
static char adif_result[200];                           // "ok n_good n_bad" or "error why"

/* hamclock_loop_hook: loop() calls this at the start of each pass. Install the log the page asked
 * for, if any, once the page has taken the previous answer.
 */
static void loopHook (void)
{
    if (!adif_req.load (std::memory_order_acquire) || adif_ready.load (std::memory_order_acquire))
        return;

    Message ynot;
    int n_good = 0, n_bad = 0;
    bool ok = false;
    FILE *fp = fopen (ADIF_PICK_PATH, "r");
    if (!fp) {
        ynot.printf ("can not read the log: %s", strerror(errno));
    } else {
        setvbuf (fp, NULL, _IOFBF, 64*1024);            // fewer trips to the page's file system
        struct stat st;
        long n_bytes = fstat (fileno(fp), &st) == 0 ? (long)st.st_size : 0;
        GenReader gr (fp);
        ok = uploadADIF (gr, n_bytes, n_good, n_bad, ynot);
        fclose (fp);
    }
    remove (ADIF_PICK_PATH);
    if (ok)
        snprintf (adif_result, sizeof(adif_result), "ok %d %d", n_good, n_bad);
    else
        snprintf (adif_result, sizeof(adif_result), "error %s", ynot.get());

    adif_req.store (0, std::memory_order_relaxed);
    adif_ready.store (1, std::memory_order_release);
}

// install hooks before HamClock starts (plain pointers, so they're set before main() runs)
static struct InstallWasmHooks {
    InstallWasmHooks() {
        hamclock_restart_hook = restartHook;
        hamclock_exit_hook = wasm_request_exit;
        hamclock_ip_str_hook = wasmIpStrHook;
        hamclock_loop_hook = loopHook;
    }
} install_wasm_hooks;

// one staged url for the page, as "open URL" or "embed URL"; url_ready says url_slot is full
static char url_slot[2048];
static std::atomic<int> url_ready;

static void *inputThread (void *unused)
{
    (void) unused;
    for (;;) {
        // hand over a staged url once the page has taken the previous one
        if (url_ready.load (std::memory_order_acquire) == 0 && takeLiveWebURL (url_slot, sizeof(url_slot)))
            url_ready.store (1, std::memory_order_release);

        int h = ev_head.load (std::memory_order_relaxed);
        while (h != ev_tail.load (std::memory_order_acquire)) {
            dispatch (evq[h]);
            h = (h + 1) % HCE_N;
            ev_head.store (h, std::memory_order_release);
        }
        usleep (10000);
    }
    return (NULL);
}

extern "C" {

// framebuffer geometry and location of the staged pixels, 0x00RRGGBB per pixel when bpp is 4.
// pixels is NULL until HamClock has initialized the display.
EMSCRIPTEN_KEEPALIVE const void *hc_fb_pixels (void) { return (tft.wasmStage()); }
EMSCRIPTEN_KEEPALIVE int hc_fb_width (void)         { return (tft.wasmStageW()); }
EMSCRIPTEN_KEEPALIVE int hc_fb_height (void)        { return (tft.wasmStageH()); }
EMSCRIPTEN_KEEPALIVE int hc_fb_bpp (void)           { return (tft.wasmStageBPP()); }

// seqlock counter of staged frames (even = stable), so the page skips unchanged or mid-write frames
extern std::atomic<uint32_t> wasm_frames;
EMSCRIPTEN_KEEPALIVE uint32_t hc_fb_frames (void)   { return (wasm_frames.load(std::memory_order_acquire)); }

// app coordinate size, ie, what touch and mouse coordinates are in
EMSCRIPTEN_KEEPALIVE int hc_app_width (void)        { return (tft.width()); }
EMSCRIPTEN_KEEPALIVE int hc_app_height (void)       { return (tft.height()); }

// start the input thread; call once from the page after callMain()
EMSCRIPTEN_KEEPALIVE void hc_input_start (void)
{
    pthread_t tid;
    if (pthread_create (&tid, NULL, inputThread, NULL) == 0)
        pthread_detach (tid);
}

// queue an input event, never blocks. return 0 if the queue is full.
EMSCRIPTEN_KEEPALIVE int hc_event (int type, int a, int b, int c)
{
    int t = ev_tail.load (std::memory_order_relaxed);
    int nt = (t + 1) % HCE_N;
    if (nt == ev_head.load (std::memory_order_acquire))
        return (0);
    evq[t].type = type;
    evq[t].a = a;
    evq[t].b = b;
    evq[t].c = c;
    ev_tail.store (nt, std::memory_order_release);
    return (1);
}

// return "open URL" or "embed URL" if openURL() has one for the page, else NULL.
// the page must call hc_url_done() after copying it.
EMSCRIPTEN_KEEPALIVE const char *hc_url_take (void)
{
    return (url_ready.load (std::memory_order_acquire) ? url_slot : NULL);
}

EMSCRIPTEN_KEEPALIVE void hc_url_done (void)
{
    url_ready.store (0, std::memory_order_release);
}

// return 0, or the RESTART_* bits if HamClock wants the page to reload
EMSCRIPTEN_KEEPALIVE int hc_restart_req (void)
{
    return (restart_req.load (std::memory_order_acquire));
}

// ask HamClock to install the log the page wrote to ADIF_PICK_PATH.
// return 0 if a request is under way or its answer hasn't been taken yet.
EMSCRIPTEN_KEEPALIVE int hc_adif_request (void)
{
    if (adif_ready.load (std::memory_order_acquire))
        return (0);
    int none = 0;
    return (adif_req.compare_exchange_strong (none, 1, std::memory_order_acq_rel) ? 1 : 0);
}

// the answer to the last hc_adif_request(), else NULL while HamClock is still working on it.
// the page must call hc_adif_done() after copying it.
EMSCRIPTEN_KEEPALIVE const char *hc_adif_result (void)
{
    return (adif_ready.load (std::memory_order_acquire) ? adif_result : NULL);
}

EMSCRIPTEN_KEEPALIVE void hc_adif_done (void)
{
    adif_ready.store (0, std::memory_order_release);
}

} // extern "C"
