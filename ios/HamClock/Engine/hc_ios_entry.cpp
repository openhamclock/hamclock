/* HamClock's side of hc_ios_engine.h; part of each HCEngine framework. */

#include "hc_ios_engine.h"
#include "EngineHost.h"         // vega: firstRunPresets()

#include "HamClock.h"           // last: its byte macro breaks standard headers

static const HcIosHost *host;

/* hc_ios_prefix.h and WiFiClient.cpp route HamClock here */
extern "C" int hc_ios_bind (int fd, const struct sockaddr *addr, socklen_t len)
{
    return (host->tcp_bind (fd, addr, len));
}

extern "C" int hc_ios_accept (int fd, struct sockaddr *addr, socklen_t *len)
{
    return (host->tcp_accept (fd, addr, len));
}

extern "C" bool platform_connect_http (const char *cmd, int *read_fd)
{
    return (host->connect_http (cmd, read_fd));
}

/* use the device's clock unless the user chose NTP, GPSD or NMEA time; as the Android app does */
static void presetTimeSource()
{
    uint8_t ntp = 0, gpsd = 0, nmea = 0;
    bool gps_time = (NVReadUInt8 (NV_USEGPSD, &gpsd) && (gpsd & 0x1))
                 || (NVReadUInt8 (NV_USENMEA, &nmea) && (nmea & 0x1));
    if (!NVReadUInt8 (NV_NTPSET, &ntp) || (ntp == 0 && !gps_time))
        NVWriteUInt8 (NV_NTPSET, 2);        // NTPSC_OS, "Computer"
}

/* make the device's location HamClock's DE, as the Android app does */
static void presetLocation (double lat, double lng)
{
    LatLong ll;
    ll.lat_d = lat;
    ll.lng_d = lng;
    ll.normalize();
    NVWriteFloat (NV_DE_LAT, ll.lat_d);
    NVWriteFloat (NV_DE_LNG, ll.lng_d);
    setNVMaidenhead (NV_DE_GRID, ll);
    setTZAuto (de_tz);
    NVWriteTZ (NV_DE_TZ, de_tz);
}

static void prepare (const std::string &data_dir, const std::string &backend, const double *lat_lng)
{
    our_dir = data_dir + "/";
    hamclock_run_count++;           // nvram.cpp: read the file again, another size may have changed it
    presetTimeSource();
    if (lat_lng)
        presetLocation (lat_lng[0], lat_lng[1]);
    else
        for (const std::string &note : hcengine::firstRunPresets (data_dir, backend))   // if none yet
            printf ("iOS: %s\n", note.c_str());
}

/* unlock the settings file: EEPROM.begin() of another size exits if it is locked */
static void finish()
{
    EEPROM.end();
}

extern "C" __attribute__((visibility("default"))) const HcIosEngine *hc_ios_engine (const HcIosHost *h)
{
    host = h;
    hamclock_restart_hook = h->restart;
    hamclock_stop_hook = h->stop;
    hamclock_exit_hook = h->exit;
    hamclock_open_url_hook = h->open_url;
    hamclock_get_clipboard_hook = h->get_clipboard;
    hamclock_connect_http_hook = platform_connect_http;

    static const HcIosEngine engine = { hamclock_main, &hamclock_stop_requested, prepare, finish };
    return (&engine);
}
