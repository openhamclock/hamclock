/* HamClock's clock and calendar functions, see TimeLib.h
 */

#include "Arduino.h"
#include "TimeLib.h"


static struct tm utc (time_t t)
{
    struct tm tm = {};
    gmtime_r (&t, &tm);
    return (tm);
}

int year (time_t t)    { return (utc(t).tm_year + 1900); }
int month (time_t t)   { return (utc(t).tm_mon + 1); }
int day (time_t t)     { return (utc(t).tm_mday); }
int weekday (time_t t) { return (utc(t).tm_wday + 1); }
int hour (time_t t)    { return (utc(t).tm_hour); }
int minute (time_t t)  { return (utc(t).tm_min); }
int second (time_t t)  { return (utc(t).tm_sec); }

void breakTime (time_t t, tmElements_t &te)
{
    struct tm tm = utc (t);
    te.Second = tm.tm_sec;
    te.Minute = tm.tm_min;
    te.Hour = tm.tm_hour;
    te.Wday = tm.tm_wday + 1;
    te.Day = tm.tm_mday;
    te.Month = tm.tm_mon + 1;
    te.Year = tm.tm_year - 70;
}

time_t makeTime (const tmElements_t &te)
{
    struct tm tm = {};
    memset (&tm, 0, sizeof(tm));
    tm.tm_sec = te.Second;
    tm.tm_min = te.Minute;
    tm.tm_hour = te.Hour;
    tm.tm_mday = te.Day;
    tm.tm_mon = te.Month - 1;
    tm.tm_year = te.Year + 70;
    return (timegm (&tm));
}


static time_t clock_t0;                         // time when last set
static uint32_t clock_ms;                       // millis() at clock_t0
static time_t next_sync;                        // ask the provider when the clock reaches this
static time_t sync_interval = 300;
static time_t (*sync_provider)(void);
static timeStatus_t status = timeNotSet;

/* read the clock without syncing.
 * moves clock_t0 along by whole seconds so that millis() may roll over.
 */
static time_t readClock (void)
{
    uint32_t secs = (millis() - clock_ms) / 1000;
    clock_t0 += secs;
    clock_ms += secs * 1000;
    return (clock_t0);
}

void setTime (time_t t)
{
    clock_t0 = t;
    clock_ms = millis();
    next_sync = t + sync_interval;
    status = timeSet;
}

time_t now (void)
{
    time_t t = readClock();
    if (sync_provider && t >= next_sync) {
        time_t synced = sync_provider();
        if (synced) {
            setTime (synced);
        } else {
            next_sync = t + sync_interval;
            if (status == timeSet)
                status = timeNeedsSync;
        }
        t = readClock();
    }
    return (t);
}

timeStatus_t timeStatus (void)
{
    (void) now();                               // sync if due
    return (status);
}

void setSyncProvider (time_t (*provider)(void))
{
    sync_provider = provider;
    next_sync = 0;                              // now
    (void) now();
}

void setSyncInterval (time_t secs)
{
    sync_interval = secs;
    next_sync = readClock() + secs;
}
