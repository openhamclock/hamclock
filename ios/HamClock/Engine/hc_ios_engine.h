/* Between the app's engine host (HamClockEngine.cpp) and HamClock itself, which is compiled once per
 * display size into the frameworks HCEngine1600, HCEngine2400 and HCEngine3200. As the Vega app's
 * EngineApi.h. Each framework exports only hc_ios_engine().
 */

#ifndef HC_IOS_ENGINE_H
#define HC_IOS_ENGINE_H

#include <stddef.h>
#include <sys/socket.h>
#include <string>

/* what HamClock calls in the app */
struct HcIosHost {
    void (*restart) (char *argv[]);         // hooks, see ArduinoLib/Arduino.h
    void (*stop) (void);
    void (*exit) (void);
    void (*open_url) (const char *url);
    bool (*get_clipboard) (char *buf, size_t buf_len);
    bool (*connect_http) (const char *cmd, int *read_fd);
    int (*tcp_bind) (int fd, const struct sockaddr *addr, socklen_t len);   // hc_ios_sockets.cpp
    int (*tcp_accept) (int fd, struct sockaddr *addr, socklen_t *len);
};

/* what the app calls in HamClock; all but stop_requested on the engine thread */
struct HcIosEngine {
    int (*run) (int ac, char *av[]);        // hamclock_main()
    volatile bool *stop_requested;
    // before a run: lat_lng is the device's location, or NULL if not known
    void (*prepare) (const std::string &data_dir, const std::string &backend, const double *lat_lng);
    void (*finish) (void);                  // after a run
};

extern "C" const HcIosEngine *hc_ios_engine (const HcIosHost *host);

#endif // HC_IOS_ENGINE_H
