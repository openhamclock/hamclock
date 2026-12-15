/* HamClock's TCP servers inside the iOS app. hc_ios_prefix.h routes HamClock's bind() and accept()
 * here. Same job as the Vega app's SysWraps.cpp, which needs a linker option Apple's ld lacks:
 *
 *   bind    servers listen on 127.0.0.1 only, unless LAN access is on.
 *   accept  peers outside the allowed ranges are dropped (vega LanFilter.cpp: this device, plus
 *           private LAN addresses when LAN access is on), and so is anything from the cellular side.
 *   retire  HamClock never closes its servers; a desktop restart replaces the process. Here the
 *           next run needs their ports, so each listener is replaced by /dev/null: that closes it
 *           and wakes its accept(), while the number stays taken until the old thread has ended.
 */

#include "hc_ios_sockets.h"
#include "EngineHost.h"         // vega: peerAllowed()

#undef bind
#undef accept

#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <netinet/in.h>
#include <pthread.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include <map>
#include <mutex>
#include <set>

std::atomic<bool> hc_ios_lan {false};

namespace {

std::mutex smu;                         // guards listeners and retired
std::map<int,int> listeners;            // fd -> port of this run's servers
std::set<int> retired;                  // numbers kept busy until the old server thread ends

int localPort (int fd)
{
    struct sockaddr_in sa {};
    socklen_t len = sizeof(sa);
    return (getsockname (fd, (struct sockaddr *)&sa, &len) == 0 ? ntohs (sa.sin_port) : -1);
}

bool isRetired (int fd)
{
    std::lock_guard<std::mutex> lk (smu);
    return (retired.count (fd) > 0);
}

/* bind a TCP socket as HamClock's servers do, but to this device only unless LAN access is on */
int bindServer (int fd, int port)
{
    struct sockaddr_in sa {};
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = htonl (hc_ios_lan ? INADDR_ANY : INADDR_LOOPBACK);
    sa.sin_port = htons ((unsigned short) port);
    return (::bind (fd, (struct sockaddr *)&sa, sizeof(sa)));
}

/* whether a connection came in over the mobile network, where private addresses aren't the user's LAN */
bool overCellular (int fd)
{
    struct sockaddr_in me {};
    socklen_t len = sizeof(me);
    if (getsockname (fd, (struct sockaddr *)&me, &len) != 0)
        return (true);
    struct ifaddrs *ifs = nullptr;
    if (getifaddrs (&ifs) != 0)
        return (true);
    bool cell = false;
    for (struct ifaddrs *i = ifs; i; i = i->ifa_next)
        if (i->ifa_addr && i->ifa_addr->sa_family == AF_INET && strncmp (i->ifa_name, "pdp_ip", 6) == 0
                    && ((struct sockaddr_in *)i->ifa_addr)->sin_addr.s_addr == me.sin_addr.s_addr)
            cell = true;
    freeifaddrs (ifs);
    return (cell);
}

bool peerOk (int fd)
{
    struct sockaddr_storage peer {};
    socklen_t len = sizeof(peer);
    return (getpeername (fd, (struct sockaddr *)&peer, &len) == 0
                && hcengine::peerAllowed ((struct sockaddr *)&peer, hc_ios_lan)
                && !overCellular (fd));
}

} // namespace


extern "C" int hc_ios_bind (int fd, const struct sockaddr *addr, socklen_t len)
{
    int type = 0;
    socklen_t tl = sizeof(type);
    bool server = addr && addr->sa_family == AF_INET && len >= (socklen_t) sizeof(struct sockaddr_in)
                && getsockopt (fd, SOL_SOCKET, SO_TYPE, &type, &tl) == 0 && type == SOCK_STREAM;
    if (!server)
        return (::bind (fd, addr, len));            // UDP, e.g. WSJT-X

    int port = ntohs (((const struct sockaddr_in *)addr)->sin_port);
    int rc = bindServer (fd, port);
    if (rc == 0) {
        std::lock_guard<std::mutex> lk (smu);
        retired.erase (fd);
        listeners[fd] = port;
    }
    return (rc);
}

extern "C" int hc_ios_accept (int fd, struct sockaddr *addr, socklen_t *len)
{
    for (;;) {
        if (isRetired (fd)) {
            // the engine thread polls its server and must go on; server threads are done
            if (hc_on_engine_thread()) {
                errno = EINVAL;
                return (-1);
            }
            {
                std::lock_guard<std::mutex> lk (smu);
                retired.erase (fd);
            }
            close (fd);
            pthread_exit (nullptr);
        }

        int c = ::accept (fd, addr, len);
        if (c < 0) {
            if (isRetired (fd))
                continue;
            return (-1);
        }
        if (peerOk (c))
            return (c);
        close (c);
        if (hc_on_engine_thread()) {
            errno = ECONNABORTED;
            return (-1);
        }
    }
}

bool hc_ios_port_free (int port)
{
    int fd = socket (AF_INET, SOCK_STREAM, 0);
    if (fd < 0)
        return (true);                              // can't tell; let HamClock's own bind decide
    int one = 1;
    (void) setsockopt (fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));    // as HamClock's servers
    bool ok = bindServer (fd, port) == 0 || errno != EADDRINUSE;
    close (fd);
    return (ok);
}

int hc_ios_any_port (void)
{
    int fd = socket (AF_INET, SOCK_STREAM, 0);
    if (fd < 0)
        return (0);
    int port = bindServer (fd, 0) == 0 ? localPort (fd) : 0;
    close (fd);
    return (port > 0 ? port : 0);
}

void hc_ios_retire_listeners (void)
{
    int idle = open ("/dev/null", O_RDONLY | O_CLOEXEC);
    if (idle < 0)
        return;                                     // ports stay busy: the next run uses others

    std::lock_guard<std::mutex> lk (smu);
    for (const auto &l : listeners) {
        int port = localPort (l.first);
        if (port >= 0 && port != l.second)
            continue;                               // closed since, and the number used again
        retired.insert (l.first);                   // before waking its accept()
        (void) shutdown (l.first, SHUT_RDWR);       // Linux needs this to wake it, Darwin ignores it
        (void) dup2 (idle, l.first);
    }
    listeners.clear();
    close (idle);
}
