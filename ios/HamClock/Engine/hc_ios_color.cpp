/* HSV conversions for the iOS app, in place of those in ESPHamClock/color.cpp, whose CC BY-SA license
 * doesn't suit the App Store. Hue goes once around the color wheel in 256 steps, 0 is red.
 */

#include <math.h>
#include <stdint.h>

#include <algorithm>

void hsvtorgb (uint8_t *r, uint8_t *g, uint8_t *b, uint8_t h, uint8_t s, uint8_t v)
{
    // each primary is full within 60 degrees of its own hue, and gone beyond 120
    auto primary = [=] (float own_hue) {
        float away = fabsf (remainderf (h*360/256.0F - own_hue, 360));
        float share = std::min (std::max (2 - away/60, 0.0F), 1.0F);
        return ((uint8_t) lroundf (v*(1 - s/255.0F*(1 - share))));
    };
    *r = primary (0);
    *g = primary (120);
    *b = primary (240);
}

void rgbtohsv (uint8_t *h, uint8_t *s, uint8_t *v, uint8_t r, uint8_t g, uint8_t b)
{
    int hi = std::max ({r, g, b});
    int range = hi - std::min ({r, g, b});
    *v = hi;
    *s = hi ? lroundf (255.0F*range/hi) : 0;

    float sixths = 0;                           // grays have no hue
    if (range > 0)
        sixths = hi == r ? (float)(g - b)/range : hi == g ? 2 + (float)(b - r)/range : 4 + (float)(r - g)/range;
    *h = (uint8_t) lroundf (sixths*256/6);      // negative wraps, as the wheel does
}
