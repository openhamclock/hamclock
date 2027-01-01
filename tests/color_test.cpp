// Checks ESPHamClock/color.cpp HSV <-> RGB conversions and negative-hue wrap.
//   g++ -std=c++17 -IESPHamClock -IESPHamClock/ArduinoLib tests/color_test.cpp ESPHamClock/color.cpp -o color_test && ./color_test
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>

extern void hsvtorgb (uint8_t *r, uint8_t *g, uint8_t *b, uint8_t h, uint8_t s, uint8_t v);
extern void rgbtohsv (uint8_t *h, uint8_t *s, uint8_t *v, uint8_t r, uint8_t g, uint8_t b);

int main()
{
    uint8_t h, s, v, r, g, b;

    // negative sixths case (red max, b > g): should wrap cleanly into high hue (~242)
    rgbtohsv (&h, &s, &v, 255, 0, 80);
    assert (h > 200 && s == 255 && v == 255);

    // grays have saturation 0 and preserve value
    rgbtohsv (&h, &s, &v, 123, 123, 123);
    assert (h == 0 && s == 0 && v == 123);

    // round-trip across primary hues and sampled RGB values
    for (int ri = 0; ri < 256; ri += 17) {
        for (int gi = 0; gi < 256; gi += 17) {
            for (int bi = 0; bi < 256; bi += 17) {
                rgbtohsv (&h, &s, &v, (uint8_t)ri, (uint8_t)gi, (uint8_t)bi);
                hsvtorgb (&r, &g, &b, h, s, v);
                assert (std::abs ((int)r - ri) <= 4);
                assert (std::abs ((int)g - gi) <= 4);
                assert (std::abs ((int)b - bi) <= 4);
            }
        }
    }

    printf ("color ok\n");
    return (0);
}
