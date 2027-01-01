// Checks ArduinoLib's Time.cpp against the C library. From the repo root:
//   g++ -std=c++17 -IESPHamClock/ArduinoLib ios/test/time_test.cpp ESPHamClock/ArduinoLib/Time.cpp -o /tmp/time_test && /tmp/time_test
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include "Arduino.h"
#include "TimeLib.h"

uint32_t millis (void) { return (0); }          // instead of Arduino.cpp, for now()

int main()
{
    for (long long s = 0; s < 4102444800LL; s += 40009) {       // 1970 to 2099
        time_t t = (time_t) s;
        struct tm g;
        gmtime_r (&t, &g);
        tmElements_t e;
        breakTime (t, e);
        if (year(t) != g.tm_year + 1900 || month(t) != g.tm_mon + 1 || day(t) != g.tm_mday
                    || weekday(t) != g.tm_wday + 1 || hour(t) != g.tm_hour || minute(t) != g.tm_min
                    || second(t) != g.tm_sec || makeTime (e) != t) {
            printf ("FAIL at %lld\n", s);
            return (1);
        }
    }
    printf ("time ok\n");
    return (0);
}
