/* Line drawing for the iOS app, in place of the GPL code in ESPHamClock/ArduinoLib/Adafruit_RA8875.cpp,
 * which doesn't suit the App Store. Caller holds fb_lock.
 */

#include "Adafruit_RA8875.h"

#include <math.h>
#include <stdlib.h>

#include <algorithm>

void Adafruit_RA8875::plotLineRaw (int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t thick, fbpix_t color)
{
    int dx = x1 - x0, dy = y1 - y0;

    if (thick <= 1) {
        // step along the longer axis. a diagonal step also fills both its corners, so thin lines have no gaps
        int sx = dx < 0 ? -1 : 1, sy = dy < 0 ? -1 : 1;
        int ax = abs (dx), ay = abs (dy);
        int err = (ax > ay ? ax : ay)/2;
        int x = x0, y = y0;
        plotfb (x, y, color);
        for (int n = ax > ay ? ax : ay; n > 0; --n) {
            bool step_x = true, step_y = true;
            err -= ax > ay ? ay : ax;
            if (err < 0)
                err += ax > ay ? ax : ay;
            else if (ax > ay)
                step_y = false;
            else
                step_x = false;
            if (step_x && step_y) {
                plotfb (x + sx, y, color);
                plotfb (x, y + sy, color);
            }
            x += step_x ? sx : 0;
            y += step_y ? sy : 0;
            plotfb (x, y, color);
        }
        return;
    }

    // a rectangle along the line, square at both ends: in each row, the pixels whose centers are in it
    float len = hypotf (dx, dy);
    float ux = len > 0 ? dx/len : 1, uy = len > 0 ? dy/len : 0;
    float half = thick/2.0F;
    int reach = (int) ceilf (half) + 1;
    int top = std::max ((int) std::min (y0, y1) - reach, 0);
    int bottom = std::min ((int) std::max (y0, y1) + reach, FB_YRES - 1);
    for (int y = top; y <= bottom; y++) {
        float ry = y - y0;
        float from = std::min (x0, x1) - reach, to = std::max (x0, x1) + reach;

        // keep lo <= a*x + b < hi
        auto clip = [&] (float a, float b, float lo, float hi) {
            if (fabsf (a) < 1e-6F) {
                if (b < lo || b >= hi)
                    to = from - 1;
                return;
            }
            float p = x0 + (lo - b)/a, q = x0 + (hi - b)/a;
            from = std::max (from, std::min (p, q));
            to = std::min (to, std::max (p, q));
        };
        clip (ux, uy*ry, -0.5F, len + 0.5F);            // along the line
        clip (-uy, ux*ry, -half, half);                 // across it

        int last = std::min ((int) ceilf (to) - 1, FB_XRES - 1);
        for (int x = std::max ((int) ceilf (from), 0); x <= last; x++)
            plotfb (x, y, color);
    }
}
