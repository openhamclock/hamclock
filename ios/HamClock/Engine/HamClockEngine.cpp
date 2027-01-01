/* Runs HamClock inside the iOS app; see HamClockEngine.h.
 *
 * HamClock was written to own a whole process: it restarts itself with execvp(), exits, and
 * shells out to curl for HTTPS. Inside an app those would replace or kill the app, or aren't
 * allowed at all. The hooks HamClock offers for embedding hosts (ArduinoLib/Arduino.h, as used
 * by the Android and Vega builds) contain them:
 *
 *   restart   hamclock_restart_hook: the engine thread unwinds out of hamclock_main() with a
 *             C++ exception and starts it again with the new arguments.
 *   exit      hamclock_exit_hook: the thread unwinds and waits; the app offers to start again.
 *   stop      hamclock_stop_hook: lets a restart asked for by the app end the run from inside
 *             HamClock's own wait loops (delay()).
 *   links     hamclock_open_url_hook -> the app opens Safari.
 *   paste     hamclock_get_clipboard_hook -> the app reads the clipboard.
 *   HTTPS     connectHttp(): the curl command is parsed here and the app fetches it
 *             with URLSession, writing the body into a pipe that HamClock reads like curl's
 *             output (same design as Android's).
 *
 * Ports are HamClock's usual 8081 (live), 8082 (live, read-only) and 8080 (REST), or a fallback if
 * another app has one. The servers are reachable from this device only, unless LAN access is on
 * (hc_ios_sockets.cpp). iOS may take them away while the app is suspended; the app then restarts
 * HamClock when it comes back to the foreground (EngineController.swift).
 *
 * HamClock's drawing size is fixed when it is compiled, so there is one framework per size
 * (hc_ios_engine.h). A new size is loaded between two runs, as in the Vega app; the old one stays in
 * memory, because some of its threads may still be ending.
 *
 * Shared with the Vega app (../../../vega/hcengine/kepler/engine): port choice, LAN filter, and
 * the checks on what the user types in Settings.
 */

#include "HamClockEngine.h"

#include "EngineHost.h"         // vega
#include "PortPick.h"           // vega
#include "hc_ios_engine.h"
#include "hc_ios_sockets.h"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <filesystem>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include <arpa/inet.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#if defined(__APPLE__)
#include <pthread/qos.h>
#endif

extern const char *hc_version;          // ESPHamClock/version.cpp

// hc_ios_sockets.cpp
extern "C" int hc_ios_bind (int fd, const struct sockaddr *addr, socklen_t len);
extern "C" int hc_ios_accept (int fd, struct sockaddr *addr, socklen_t *len);

// %d: the display size's width
#if !defined(HC_ENGINE_LIB)
#define HC_ENGINE_LIB   "@executable_path/Frameworks/HCEngine%d.framework/HCEngine%d"
#endif

namespace {

// thrown to unwind the engine thread out of hamclock_main()
struct EngineStop {};

constexpr size_t kEngineStack = 8 * 1024 * 1024;     // HamClock expects a main thread's stack

std::mutex mu;                          // guards everything below that isn't atomic
std::condition_variable cv;             // wakes a stopped engine thread
std::string data_dir;
std::string backend;                    // "" = HamClock's default
std::vector<std::string> hc_restart_args;   // set by HamClock's restart, else empty
bool hc_restart = false;
bool app_restart = false;               // set by hc_engine_restart()
bool app_open_setup = false;
bool clear_cache = false;               // the backend changed
bool have_location = false;             // set by hc_engine_set_location(), used once
double location_lat, location_lng;

std::atomic<int> display_width {1600};                  // for the next run
std::atomic<const HcIosEngine *> hamclock {nullptr};    // HamClock at the current run's size
std::atomic<int> state {HC_STATE_IDLE};
std::atomic<int> live_port {0};
std::atomic<int> rest_port {0};
std::atomic<unsigned> generation {0};
std::atomic<bool> started {false};
pthread_t engine_thread;

std::atomic<hc_open_url_fn> open_url_fn {nullptr};
std::atomic<hc_clipboard_fn> clipboard_fn {nullptr};
std::atomic<hc_fetch_fn> fetch_fn {nullptr};

void setArg (std::vector<std::string> &a, const char *flag, int value)
{
    for (size_t i = 0; i + 1 < a.size(); i++) {
        if (a[i] == flag) {
            a[i+1] = std::to_string (value);
            return;
        }
    }
    a.push_back (flag);
    a.push_back (std::to_string (value));
}

/* choose this run's ports and put them in its arguments */
void setPorts (std::vector<std::string> &a)
{
    hcengine::PortPlan p = hcengine::pickPorts (8081, 8082, 8080, hc_ios_port_free,
                                [] { usleep (250000); }, 8);
    if (!hc_ios_port_free (p.rw))
        p.rw = hc_ios_any_port();                   // the app can't do without this one
    setArg (a, "-w", p.rw);
    setArg (a, "-r", p.ro);
    setArg (a, "-e", p.rest);
    live_port = p.rw;
    rest_port = p.rest;
}

/* arguments for a run started by the app. caller holds mu.
 *   -k: no "tap for Setup" countdown; HamClock still runs Setup by itself until a call sign is set.
 *   -u: straight into Setup.
 */
std::vector<std::string> appArgs (bool open_setup)
{
    std::vector<std::string> a = {"hamclock-ios", "-d", data_dir, "-b", backend, "-k"};
    if (open_setup)
        a.push_back ("-u");
    return (a);
}

/* forget what the previous backend sent. keep the setup, saved configurations, and what the user
 * uploaded (ADIF_UPLOAD_FILE, HP_FILE).
 */
void clearCache()
{
    static const std::vector<std::string> keep = {
        "eeprom", ".mac_address", "configurations", "adif-upload.adi", "hunted-parks.csv"
    };
    std::error_code ec;
    std::vector<std::filesystem::path> old;
    for (const auto &e : std::filesystem::directory_iterator (data_dir, ec))
        if (std::find (keep.begin(), keep.end(), e.path().filename().string()) == keep.end())
            old.push_back (e.path());
    for (const auto &p : old)
        std::filesystem::remove_all (p, ec);
}

void runOnce (const std::vector<std::string> &args)
{
    // HamClock keeps our_argv and edits its strings in place on restart, so give it its own
    // copies, and keep them: other engine threads may still look at them.
    char **av = new char *[args.size() + 1];
    for (size_t i = 0; i < args.size(); i++)
        av[i] = strdup (args[i].c_str());
    av[args.size()] = nullptr;

    const HcIosEngine *hc = hamclock;
    *hc->stop_requested = false;
    {
        // a restart asked for while the arguments were being made up
        std::lock_guard<std::mutex> lk (mu);
        if (app_restart)
            *hc->stop_requested = true;
    }
    try {
        (void) hc->run ((int) args.size(), av);
    } catch (const EngineStop &) {
        // restart, exit or stop: the hooks below have said which
    }
}

extern const HcIosHost host;

/* use HamClock at this display size from now on. on failure the one loaded before, if any, stays */
void loadSize (int width)
{
    static std::map<int, const HcIosEngine *> loaded;
    const HcIosEngine *&hc = loaded[width];
    if (!hc) {
        char path[200];
        snprintf (path, sizeof(path), HC_ENGINE_LIB, width, width);
        void *lib = dlopen (path, RTLD_NOW | RTLD_LOCAL);
        auto entry = lib ? (decltype (&hc_ios_engine)) dlsym (lib, "hc_ios_engine") : nullptr;
        if (!entry) {
            printf ("iOS: display size %d: %s\n", width, dlerror());
            return;
        }
        hc = entry (&host);
    }
    hamclock = hc;
}

/* end the current run from inside HamClock, see ArduinoLib/Arduino.h */
void requestStop()
{
    if (const HcIosEngine *hc = hamclock)
        *hc->stop_requested = true;
}

void *engineMain (void *)
{
    std::vector<std::string> args;
    {
        std::lock_guard<std::mutex> lk (mu);
        args = appArgs (false);
    }

    for (;;) {

        loadSize (display_width);

        bool clear, located;
        double lat_lng[2];
        {
            std::lock_guard<std::mutex> lk (mu);
            clear = clear_cache;
            located = have_location;
            lat_lng[0] = location_lat;
            lat_lng[1] = location_lng;
            clear_cache = have_location = false;
        }
        if (clear)
            clearCache();

        if (const HcIosEngine *hc = hamclock) {
            bool ready = false;
            try {
                hc->prepare (data_dir, located ? lat_lng : nullptr);
                ready = true;
            } catch (const EngineStop &) {
                // exitHook: the settings file can't be opened
            }
            if (ready) {
                setPorts (args);
                ++generation;
                state = HC_STATE_RUNNING;

                runOnce (args);
            }

            live_port = rest_port = 0;
            state = HC_STATE_RESTARTING;
            hc->finish();
            hc_ios_retire_listeners();
        }

        std::unique_lock<std::mutex> lk (mu);
        if (hc_restart) {
            // HamClock restarted itself, e.g. after restoring a saved configuration
            args = hc_restart_args;
            hc_restart = false;
            app_restart = false;
            continue;
        }
        if (!app_restart) {
            // HamClock exited, or could not be loaded; wait for the app to start it again
            state = HC_STATE_STOPPED;
            ++generation;
            cv.wait (lk, [] { return app_restart; });
        }
        args = appArgs (app_open_setup);
        app_restart = false;
        app_open_setup = false;
        state = HC_STATE_RESTARTING;
    }
    return (nullptr);
}


/* what HamClock calls, see hc_ios_engine.h */

void restartHook (char *argv[])
{
    {
        std::lock_guard<std::mutex> lk (mu);
        hc_restart_args.clear();
        // without -k, so that HamClock offers its Setup for 10 seconds, as in the other apps
        for (int i = 0; argv && argv[i]; i++)
            if (strcmp (argv[i], "-k") != 0)
                hc_restart_args.push_back (argv[i]);
        hc_restart = true;
    }
    requestStop();
    if (hc_on_engine_thread())
        throw EngineStop();
    // another HamClock thread: the engine thread ends the run at its next delay() or loop()
    // pass. this hook must not return.
    for (;;)
        sleep (60);
}

void stopHook()
{
    if (hc_on_engine_thread())
        throw EngineStop();
}

void exitHook()
{
    {
        std::lock_guard<std::mutex> lk (mu);
        hc_restart = false;
    }
    requestStop();
    if (hc_on_engine_thread())
        throw EngineStop();
    // another thread: doExit() goes on to wait in wdDelay(), and the engine thread ends the run
}

void openURLHook (const char *url)
{
    hc_open_url_fn fn = open_url_fn;
    if (fn && url)
        fn (url);
}

bool clipboardHook (char *buf, size_t buf_len)
{
    hc_clipboard_fn fn = clipboard_fn;
    if (!fn || !buf || buf_len == 0)
        return (false);
    buf[0] = '\0';
    return (fn (buf, buf_len) && buf[0] != '\0');
}


/* the value of a curl option such as -A "a b" or -H 'x', else "" */
std::string curlOption (const std::string &cmd, const char *flag)
{
    std::string f = std::string(flag) + " ";
    size_t pos = cmd.find (f);
    if (pos == std::string::npos)
        return ("");
    size_t start = pos + f.size();
    while (start < cmd.size() && (cmd[start] == ' ' || cmd[start] == '\t'))
        start++;
    if (start >= cmd.size())
        return ("");
    char q = cmd[start];
    if (q == '"' || q == '\'') {
        std::string out;
        for (size_t i = start + 1; i < cmd.size(); i++) {
            if (q == '"' && cmd[i] == '\\' && i + 1 < cmd.size()) {
                out += cmd[++i];                // \" and \\ inside double quotes
            } else if (cmd[i] == q) {
                return (out);
            } else {
                out += cmd[i];
            }
        }
        return (out);
    }
    size_t end = cmd.find_first_of (" \t", start);
    return (cmd.substr (start, end == std::string::npos ? std::string::npos : end - start));
}

/* HamClock's HTTPS (WiFiClient::connectCommand under _IS_IOS): parse the curl command, have the
 * app fetch it, and hand HamClock the read end of a pipe that gets the body.
 * HamClock's commands carry the URL, -A user agent and at most one -H header.
 */
bool connectHttp (const char *cmd, int *read_fd)
{
    if (!cmd || !read_fd)
        return (false);
    hc_fetch_fn fn = fetch_fn;
    if (!fn)
        return (false);

    std::string c (cmd);
    size_t u = c.find ("https://");
    if (u == std::string::npos)
        u = c.find ("http://");
    if (u == std::string::npos) {
        printf ("iOS: no URL in %s\n", cmd);
        return (false);
    }
    size_t ue = c.find_first_of (" \t\r\n\"'", u);
    std::string url = c.substr (u, ue == std::string::npos ? std::string::npos : ue - u);
    std::string ua = curlOption (c, "-A");
    std::string hdr = curlOption (c, "-H");

    int fds[2];
    if (pipe (fds) != 0) {
        printf ("iOS: pipe: %s\n", strerror(errno));
        return (false);
    }
    (void) fcntl (fds[0], F_SETFD, FD_CLOEXEC);
    (void) fcntl (fds[1], F_SETFD, FD_CLOEXEC);
#if defined(F_SETNOSIGPIPE)
    (void) fcntl (fds[1], F_SETNOSIGPIPE, 1);       // HamClock may stop reading early
#endif

    fn (url.c_str(), ua.empty() ? nullptr : ua.c_str(), hdr.empty() ? nullptr : hdr.c_str(), fds[1]);
    *read_fd = fds[0];
    return (true);
}

const HcIosHost host = {
    restartHook, stopHook, exitHook, openURLHook, clipboardHook, connectHttp, hc_ios_bind, hc_ios_accept
};

} // namespace

bool hc_on_engine_thread (void)
{
    return (started && pthread_equal (pthread_self(), engine_thread));
}


extern "C" void hc_set_platform_handlers (hc_open_url_fn open_url, hc_clipboard_fn clipboard,
                                          hc_fetch_fn fetch)
{
    open_url_fn = open_url;
    clipboard_fn = clipboard;
    fetch_fn = fetch;
}

extern "C" bool hc_engine_start (const char *dir, const char *backend_hostport)
{
    std::lock_guard<std::mutex> lk (mu);
    if (started || !dir || !dir[0])
        return (false);
    data_dir = dir;
    while (data_dir.size() > 1 && data_dir.back() == '/')
        data_dir.pop_back();
    backend = backend_hostport && backend_hostport[0] ? backend_hostport : hcengine::kDefaultBackend;

    // writes to a closed socket or pipe must return EPIPE, not kill the app
    signal (SIGPIPE, SIG_IGN);

    pthread_attr_t attr;
    pthread_attr_init (&attr);
    pthread_attr_setstacksize (&attr, kEngineStack);
#if defined(__APPLE__)
    pthread_attr_set_qos_class_np (&attr, QOS_CLASS_USER_INITIATED, 0);
#endif
    int e = pthread_create (&engine_thread, &attr, engineMain, nullptr);
    pthread_attr_destroy (&attr);
    if (e != 0) {
        printf ("iOS: engine thread: %s\n", strerror(e));
        return (false);
    }
    started = true;
    pthread_detach (engine_thread);
    return (true);
}

extern "C" void hc_engine_restart (bool open_setup, const char *backend_hostport)
{
    {
        std::lock_guard<std::mutex> lk (mu);
        if (!started)
            return;
        if (backend_hostport && backend != backend_hostport) {
            backend = backend_hostport;
            clear_cache = true;
        }
        app_restart = true;
        app_open_setup = open_setup;
        hc_restart = false;
    }
    requestStop();
    cv.notify_all();
}

extern "C" void hc_engine_set_location (double lat, double lng)
{
    std::lock_guard<std::mutex> lk (mu);
    location_lat = lat;
    location_lng = lng;
    have_location = true;
}

extern "C" void hc_engine_set_size (int width)
{
    display_width = width == 2400 || width == 3200 ? width : 1600;
}

extern "C" void hc_engine_set_lan (bool on)
{
    hc_ios_lan = on;
}

extern "C" bool hc_check_setting (int which, const char *typed, char *out, size_t out_len)
{
    std::string s = typed ? typed : "";
    std::string err = which == HC_SETTING_BACKEND ? hcengine::normalizeBackend (s)
                                                  : hcengine::normalizeMdnsName (s);
    snprintf (out, out_len, "%s", err.empty() ? s.c_str() : err.c_str());
    return (err.empty());
}

extern "C" int hc_engine_state (void)
{
    return (state);
}

extern "C" int hc_engine_live_port (void)
{
    return (state == HC_STATE_RUNNING ? live_port.load() : 0);
}

extern "C" int hc_engine_rest_port (void)
{
    return (state == HC_STATE_RUNNING ? rest_port.load() : 0);
}

extern "C" unsigned hc_engine_generation (void)
{
    return (generation);
}

extern "C" bool hc_engine_port_ready (int port, int timeout_ms)
{
    if (port <= 0)
        return (false);
    int fd = socket (AF_INET, SOCK_STREAM, 0);
    if (fd < 0)
        return (false);
#if defined(SO_NOSIGPIPE)
    int one = 1;
    (void) setsockopt (fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
#endif
    int flags = fcntl (fd, F_GETFL, 0);
    (void) fcntl (fd, F_SETFL, flags | O_NONBLOCK);

    struct sockaddr_in sa {};
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = htonl (INADDR_LOOPBACK);
    sa.sin_port = htons ((unsigned short) port);

    bool ok = false;
    int rc = connect (fd, (struct sockaddr *)&sa, sizeof(sa));
    if (rc == 0) {
        ok = true;
    } else if (errno == EINPROGRESS) {
        struct pollfd pfd = {fd, POLLOUT, 0};
        int err = 0;
        socklen_t len = sizeof(err);
        ok = poll (&pfd, 1, timeout_ms) == 1
                && getsockopt (fd, SOL_SOCKET, SO_ERROR, &err, &len) == 0 && err == 0;
    }
    close (fd);
    return (ok);
}

extern "C" const char *hc_engine_version (void)
{
    return (hc_version);
}
