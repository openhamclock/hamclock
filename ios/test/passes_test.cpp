// Checks hc_passes against times worked out with another orbit model (SGP4, the Python sgp4 package):
//   g++ -std=c++17 -IWatch/Shared Watch/Shared/hc_passes.cpp test/passes_test.cpp -o passes_test && ./passes_test

#include "hc_passes.h"

#include <cmath>
#include <cstdio>

static int failures;

static void near(const char *what, double got, double want, double within)
{
    const bool ok = std::fabs(got - want) <= within;
    printf("%s %s: %.1f, expected %.1f\n", ok ? "ok  " : "FAIL", what, got, want);
    failures += !ok;
}

int main()
{
    const char iss1[] = "1 25544U 98067A   26353.12609834  .00003584  00000-0  70952-4 0  9999";
    const char iss2[] = "2 25544  51.6317 104.7647 0006919 144.0649 216.0806 15.49920572600426";
    const char qo1[] = "1 43700U 18090A   26353.31901110  .00000172  00000-0  00000-0 0  9997";
    const char qo2[] = "2 43700   0.0115  42.8396 0002402 266.9064 278.8277  1.00272032 29533";
    const double lat = 40.7608, lng = -111.891;         // Salt Lake City
    const double t0 = 1797786000;                       // 2026-12-20 17:00 UTC
    HcPass p;

    near("epoch", hc_sat_epoch(iss1, iss2), 1797649294.9, 5);   // 2026-12-19 03:01:35 UTC

    near("ISS passes", hc_sat_next_pass(iss1, iss2, lat, lng, t0, 1, &p), 1, 0);
    near("rise", p.rise - t0, 4321.5, 10);
    near("set", p.set - t0, 4941.5, 10);
    near("peak", p.peak - t0, 4632.5, 15);
    near("rise azimuth", p.rise_az, 293.9, 1);
    near("set azimuth", p.set_az, 162.5, 1);
    near("peak elevation", p.peak_el, 17.9, 0.5);
    near("azimuth at the peak", hc_sat_look(iss1, iss2, lat, lng, t0 + 4632.5).az, 228.3, 3);

    const HcPass first = p;
    near("under way: still that pass", hc_sat_next_pass(iss1, iss2, lat, lng, first.peak, 1, &p), 1, 0);
    near("same rise", p.rise - t0, first.rise - t0, 2);
    near("same set", p.set - t0, first.set - t0, 2);

    near("after it: the next one", hc_sat_next_pass(iss1, iss2, lat, lng, first.set + 60, 1, &p), 1, 0);
    near("rise", p.rise - t0, 58675, 10);
    near("none in the hour before", hc_sat_next_pass(iss1, iss2, lat, lng, t0, 1 / 24., &p), 0, 0);

    // geostationary over Africa
    near("QO-100 from Salt Lake City: never", hc_sat_next_pass(qo1, qo2, lat, lng, t0, 1, &p), 0, 0);
    near("QO-100 from Berlin: up", hc_sat_next_pass(qo1, qo2, 52.5, 13.4, t0, 1, &p), 1, 0);
    near("always", p.rises || p.sets, 0, 0);

    return failures != 0;
}
