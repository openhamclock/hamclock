/* HamClock's clock and calendar functions, built on the C library's.
 * They keep the names of the Arduino time functions HamClock was written for.
 */

#ifndef _TIMELIB_H
#define _TIMELIB_H

#include <stdint.h>
#include <time.h>

#define SECS_PER_MIN    ((time_t)60)
#define SECS_PER_HOUR   ((time_t)3600)
#define SECS_PER_DAY    ((time_t)86400)
#define DAYS_PER_WEEK   ((time_t)7)
#define SECS_PER_WEEK   ((time_t)604800)

typedef struct {
    uint8_t Second, Minute, Hour;
    uint8_t Wday;                               // 1 is Sunday
    uint8_t Day;                                // 1 ..
    uint8_t Month;                              // 1 is January
    uint8_t Year;                               // since 1970
} tmElements_t;

typedef enum {
    timeNotSet,                                 // never set
    timeNeedsSync,                              // was set but the latest sync failed
    timeSet
} timeStatus_t;

// split and join UTC
extern void breakTime (time_t t, tmElements_t &tm);
extern time_t makeTime (const tmElements_t &tm);

// parts of the given time
extern int year (time_t t);                     // all 4 digits
extern int month (time_t t);                    // 1 is January
extern int day (time_t t);                      // 1 ..
extern int weekday (time_t t);                  // 1 is Sunday
extern int hour (time_t t);
extern int minute (time_t t);
extern int second (time_t t);

// the clock: runs on millis() and is set from the sync provider, which returns 0 if it can't tell
extern time_t now (void);
inline int hour (void) { return (hour (now())); }
inline int minute (void) { return (minute (now())); }
extern void setTime (time_t t);
extern timeStatus_t timeStatus (void);
extern void setSyncProvider (time_t (*provider)(void));
extern void setSyncInterval (time_t secs);

// names, "Err" if out of range. N.B. all return the same static buffer
extern char *monthStr (uint8_t month);          // 1 is January
extern char *monthShortStr (uint8_t month);
extern char *dayStr (uint8_t day);              // 1 is Sunday
extern char *dayShortStr (uint8_t day);

#endif // _TIMELIB_H
