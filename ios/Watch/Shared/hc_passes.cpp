// See hc_passes.h

#include "hc_passes.h"

// P13.cpp includes all of HamClock.h but uses only this of it
#define _HAMCLOCK_H
#define M_PIF 3.14159265F
#include "../../../ESPHamClock/P13.cpp"

static const double MIN_EL = -0.4;      // SAT_MIN_EL in HamClock.h
static const double STEP = 30;          // search step, seconds
static const double DAY = 86400;

static const DateTime epoch(1970, 1, 1, 0, 0, 0);

static HcLook look(Satellite &sat, const Observer &obs, double when)
{
    DateTime t;
    double day = floor(when / DAY);
    t.DN = epoch.DN + (long)day;
    t.TN = (float)(when / DAY - day);

    float el, az, range, rate;
    sat.predict(t);
    sat.topo(&obs, el, az, range, rate);
    return {el, az};
}

double hc_sat_epoch(const char *line1, const char *line2)
{
    return (Satellite(line1, line2).epoch() - epoch) * DAY;
}

HcLook hc_sat_look(const char *line1, const char *line2, double lat, double lng, double when)
{
    Satellite sat(line1, line2);
    return look(sat, Observer(lat, lng, 0), when);
}

bool hc_sat_next_pass(const char *line1, const char *line2, double lat, double lng, double from, double days,
                      HcPass *pass)
{
    Satellite sat(line1, line2);
    const Observer obs(lat, lng, 0);
    const double end = from + days * DAY;

    // twice, because topo()'s refraction has a very narrow spike near -5.1 degrees
    auto up = [&](double t) { return look(sat, obs, t).el >= MIN_EL && look(sat, obs, t + 1).el >= MIN_EL; };

    // when it changes between a and b, to half a second
    auto change = [&](double a, double b) {
        const bool at_a = up(a);
        while (b - a > 0.5) {
            double mid = (a + b) / 2;
            (up(mid) == at_a ? a : b) = mid;
        }
        return b;
    };

    *pass = {};
    double start = from;
    if (up(from)) {
        for (double t = from - STEP; t > from - DAY && !pass->rises; t -= STEP) {
            if (!up(t)) {
                pass->rises = true;
                start = change(t, t + STEP);
            }
        }
    } else {
        double t = from + STEP;
        while (!up(t)) {
            t += STEP;
            if (t > end)
                return false;
        }
        pass->rises = true;
        start = change(t - STEP, t);
    }

    double stop = end;
    for (double t = (start > from ? start : from) + STEP; t < end + STEP && !pass->sets; t += STEP) {
        if (!up(t)) {
            pass->sets = true;
            stop = change(t - STEP, t);
        }
    }

    pass->rise = start;
    pass->set = stop;
    pass->rise_az = look(sat, obs, start).az;
    pass->set_az = look(sat, obs, stop).az;

    // highest point: the best of 100 steps, then the best of 100 smaller ones around it
    pass->peak_el = -90;
    for (double a = start, b = stop, pass_no = 0; pass_no < 2; pass_no++) {
        const double dt = (b - a) / 100;
        for (int i = 0; i <= 100; i++) {
            double el = look(sat, obs, a + i * dt).el;
            if (el > pass->peak_el) {
                pass->peak_el = el;
                pass->peak = a + i * dt;
            }
        }
        a = fmax(start, pass->peak - dt);
        b = fmin(stop, pass->peak + dt);
    }
    return true;
}
