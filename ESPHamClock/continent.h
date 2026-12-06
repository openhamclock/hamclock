/* coarse continent lookup by location, see continent.cpp
 */

#ifndef _CONTINENT_H
#define _CONTINENT_H

#include <stdint.h>

typedef enum {
    CONT_EU,
    CONT_NA,
    CONT_SA,
    CONT_AF,
    CONT_AS,
    CONT_OC,
    CONT_AN,
    CONT_N,                     // number of real continents
    CONT_UNKNOWN = CONT_N,      // open ocean far from any continent
} ContinentId;

#define CONT_ALLMASK    ((1U << CONT_N) - 1)    // bit (1<<ContinentId) for each continent

extern ContinentId ll2Continent (float lat_d, float lng_d);
extern const char *continentCode (ContinentId c);

#endif // _CONTINENT_H
