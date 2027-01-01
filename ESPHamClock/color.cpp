#include <math.h>
#include <stdint.h>

#include <algorithm>

#include "HamClock.h"

/* HSV to RGB conversion. Hue goes once around the color wheel in 256 steps, 0 is red.
 */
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


/* RGB to HSV conversion. Hue goes once around the color wheel in 256 steps, 0 is red.
 */
void rgbtohsv (uint8_t *h, uint8_t *s, uint8_t *v, uint8_t r, uint8_t g, uint8_t b)
{
    int hi = std::max ({r, g, b});
    int range = hi - std::min ({r, g, b});
    *v = hi;
    *s = hi ? lroundf (255.0F*range/hi) : 0;

    float sixths = 0;                           // grays have no hue
    if (range > 0)
        sixths = hi == r ? (float)(g - b)/range : hi == g ? 2 + (float)(b - r)/range : 4 + (float)(r - g)/range;
    *h = (uint8_t) (lroundf (sixths*256/6) & 0xFF); // mask avoids negative float-to-uint8_t UB
}

/* handy function to get h, s, v from RGB565
 */
void RGB565_2_HSV (uint16_t rgb565, uint8_t *hp, uint8_t *sp, uint8_t *vp)
{
    uint8_t r = RGB565_R (rgb565);
    uint8_t g = RGB565_G (rgb565);
    uint8_t b = RGB565_B (rgb565);
    rgbtohsv (hp, sp, vp, r, g, b);

}


/* handy function to get RGB565 pixel from h, s, v
 */
uint16_t HSV_2_RGB565 (uint8_t h, uint8_t s, uint8_t v) 
{
    uint8_t r, g, b;

    hsvtorgb (&r, &g, &b, h, s, v);
    return (RGB565(r,g,b));
}

