// Where a satellite is and when it passes, from HamClock's own orbit code (ESPHamClock/P13.cpp).
// Times are seconds since 1970 UTC, angles degrees. line1 and line2 are the satellite's TLE.

#ifndef HC_PASSES_H
#define HC_PASSES_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    double el, az;
} HcLook;

typedef struct {
    bool rises, sets;           // false if it is up without a rise in the day before, or a set in the search time
    double rise, set, peak;     // rise and set only if rises and sets
    double rise_az, set_az, peak_el;
} HcPass;

/// when the orbit was measured
double hc_sat_epoch(const char *line1, const char *line2);

HcLook hc_sat_look(const char *line1, const char *line2, double lat, double lng, double when);

/// The pass under way at from, else the next one. false if there is none within the given days
bool hc_sat_next_pass(const char *line1, const char *line2, double lat, double lng, double from, double days,
                      HcPass *pass);

#ifdef __cplusplus
}
#endif

#endif
