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
 *   HTTPS     platform_connect_http(): the curl command is parsed here and the app fetches it
 *             with URLSession, writing the body into a pipe that HamClock reads like curl's
 *             output (same design as Android's).
 *
 * Every run gets fresh, free ports. A run's listening sockets can't be closed from outside
 * (their threads sit in accept()), and iOS may take listening sockets away from an app while it
 * is suspended, so a restart on new ports is also how the app recovers after coming back to the
 * foreground (EngineController.swift). The servers listen on 127.0.0.1 only (WiFiServer.cpp,
 * ws.cpp under _IS_IOS); only the R/W Live Web server is started.
 */

#include "HamClockEngine.h"

#include "HamClock.h"

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <string>
#include <vector>

#include <arpa/inet.h>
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

std::atomic<int> state {HC_STATE_IDLE};
std::atomic<int> live_port {0};
std::atomic<unsigned> generation {0};
std::atomic<bool> started {false};
pthread_t engine_thread;

std::atomic<hc_open_url_fn> open_url_fn {nullptr};
std::atomic<hc_clipboard_fn> clipboard_fn {nullptr};
std::atomic<hc_fetch_fn> fetch_fn {nullptr};

bool onEngineThread()
{
    return (started && pthread_equal (pthread_self(), engine_thread));
}

/* a TCP port that is free on 127.0.0.1 right now, or 0 */
int freePort()
{
    int fd = socket (AF_INET, SOCK_STREAM, 0);
    if (fd < 0)
        return (0);
    struct sockaddr_in sa {};
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = htonl (INADDR_LOOPBACK);
    sa.sin_port = 0;
    socklen_t len = sizeof(sa);
    int port = 0;
    if (bind (fd, (struct sockaddr *)&sa, sizeof(sa)) == 0
                    && getsockname (fd, (struct sockaddr *)&sa, &len) == 0)
        port = ntohs (sa.sin_port);
    close (fd);
    return (port);
}

/* arguments for a run started by the app. caller holds mu.
 *   -k: no "tap for Setup" countdown; HamClock still runs Setup by itself until a call sign is set.
 *   -u: straight into Setup.
 *   -r -1, -e -1: no read-only Live Web and no RESTful server; only the app's page is needed.
 */
std::vector<std::string> appArgs (int port, bool open_setup)
{
    std::vector<std::string> a = {"hamclock-ios", "-d", data_dir, "-w", std::to_string(port),
                                  "-r", "-1", "-e", "-1", "-k"};
    if (open_setup)
        a.push_back ("-u");
    if (!backend.empty()) {
        a.push_back ("-b");
        a.push_back (backend);
    }
    return (a);
}

/* HamClock's own restart arguments, moved to a fresh Live Web port */
std::vector<std::string> withPort (std::vector<std::string> a, int port)
{
    for (size_t i = 0; i + 1 < a.size(); i++) {
        if (a[i] == "-w") {
            a[i+1] = std::to_string (port);
            return (a);
        }
    }
    a.push_back ("-w");
    a.push_back (std::to_string (port));
    return (a);
}

/* use the device's clock unless the user chose NTP, GPSD or NMEA time; as the Android app does */
void presetTimeSource()
{
    uint8_t ntp = 0, gpsd = 0, nmea = 0;
    bool gps_time = (NVReadUInt8 (NV_USEGPSD, &gpsd) && (gpsd & 0x1))
                 || (NVReadUInt8 (NV_USENMEA, &nmea) && (nmea & 0x1));
    if (!NVReadUInt8 (NV_NTPSET, &ntp) || (ntp == 0 && !gps_time))
        NVWriteUInt8 (NV_NTPSET, 2);        // NTPSC_OS, "Computer"
}

void runOnce (const std::vector<std::string> &args)
{
    // HamClock keeps our_argv and edits its strings in place on restart, so give it its own
    // copies, and keep them: other engine threads may still look at them.
    char **av = new char *[args.size() + 1];
    for (size_t i = 0; i < args.size(); i++)
        av[i] = strdup (args[i].c_str());
    av[args.size()] = nullptr;

    hamclock_stop_requested = false;
    {
        // a restart asked for while the arguments were being made up
        std::lock_guard<std::mutex> lk (mu);
        if (app_restart)
            hamclock_stop_requested = true;
    }
    try {
        (void) hamclock_main ((int) args.size(), av);
    } catch (const EngineStop &) {
        // restart, exit or stop: the hooks below have said which
    }
}

void *engineMain (void *)
{
    std::vector<std::string> args;
    {
        std::lock_guard<std::mutex> lk (mu);
        args = appArgs (freePort(), false);
        our_dir = data_dir + "/";
    }

    for (;;) {

        presetTimeSource();

        int port = 0;
        for (size_t i = 0; i + 1 < args.size(); i++)
            if (args[i] == "-w")
                port = atoi (args[i+1].c_str());
        live_port = port;
        ++generation;
        state = HC_STATE_RUNNING;

        runOnce (args);

        live_port = 0;
        state = HC_STATE_RESTARTING;

        std::unique_lock<std::mutex> lk (mu);
        if (hc_restart) {
            // HamClock restarted itself, e.g. after restoring a saved configuration
            args = withPort (hc_restart_args, freePort());
            hc_restart = false;
            app_restart = false;
            continue;
        }
        if (!app_restart) {
            // HamClock exited; wait for the app to start it again
            state = HC_STATE_STOPPED;
            ++generation;
            cv.wait (lk, [] { return app_restart; });
        }
        args = appArgs (freePort(), app_open_setup);
        app_restart = false;
        app_open_setup = false;
        state = HC_STATE_RESTARTING;
    }
    return (nullptr);
}


/* hooks HamClock calls, see ArduinoLib/Arduino.h */

void restartHook (char *argv[])
{
    {
        std::lock_guard<std::mutex> lk (mu);
        hc_restart_args.clear();
        for (int i = 0; argv && argv[i]; i++)
            hc_restart_args.push_back (argv[i]);
        hc_restart = true;
    }
    hamclock_stop_requested = true;
    if (onEngineThread())
        throw EngineStop();
    // another HamClock thread: the engine thread ends the run at its next delay() or loop()
    // pass. this hook must not return.
    for (;;)
        sleep (60);
}

void stopHook()
{
    if (onEngineThread())
        throw EngineStop();
}

void exitHook()
{
    {
        std::lock_guard<std::mutex> lk (mu);
        hc_restart = false;
    }
    hamclock_stop_requested = true;
    if (onEngineThread())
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

} // namespace


/* HamClock's HTTPS (WiFiClient::connectCommand under _IS_IOS): parse the curl command, have the
 * app fetch it, and hand HamClock the read end of a pipe that gets the body.
 * HamClock's commands carry the URL, -A user agent and at most one -H header.
 */
extern "C" bool platform_connect_http (const char *cmd, int *read_fd)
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
    backend = backend_hostport ? backend_hostport : "";

    // writes to a closed socket or pipe must return EPIPE, not kill the app
    signal (SIGPIPE, SIG_IGN);

    hamclock_restart_hook = restartHook;
    hamclock_stop_hook = stopHook;
    hamclock_exit_hook = exitHook;
    hamclock_open_url_hook = openURLHook;
    hamclock_get_clipboard_hook = clipboardHook;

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
        if (backend_hostport)
            backend = backend_hostport;
        app_restart = true;
        app_open_setup = open_setup;
        hc_restart = false;
    }
    hamclock_stop_requested = true;
    cv.notify_all();
}

extern "C" int hc_engine_state (void)
{
    return (state);
}

extern "C" int hc_engine_live_port (void)
{
    return (state == HC_STATE_RUNNING ? live_port.load() : 0);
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
