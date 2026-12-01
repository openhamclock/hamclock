/* coarse continent lookup by location.
 *
 * Each continent is a hand-drawn polygon in longitude and latitude, generous over open water and
 * following the usual amateur radio (DXCC) conventions where cheap to do so: Azores in EU; Canary
 * Islands, Madeira and Cape Verde in AF; Greenland, Bermuda and the Caribbean in NA except
 * Aruba, Bonaire, Curacao and Trinidad and Tobago in SA; Hawaii, Indonesia and the Philippines in OC;
 * Easter Island and the Galapagos in SA; European Russia and Thrace in EU; Cyprus in AS.
 *
 * It is coarse: places within a few tens of km of a boundary may land on the wrong side, eg some
 * Greek islands hugging the Turkish coast, and the European/Asiatic Russia line only roughly follows
 * the oblast borders DXCC uses. Anything south of 60S is AN, so South Shetland and South Orkney
 * are AN here although DXCC puts them in SA. Good enough for filtering spots, not for awards.
 *
 * The polygons are tested in a fixed order and may overlap where an earlier one wins.
 */

#include "continent.h"


typedef struct {
    float lng, lat;
} LngLat;

#define NARR(a)     (sizeof(a)/sizeof(a[0]))


// Europe, including Iceland, the Azores, Svalbard, Malta, Crete, Thrace and Russia west of the Urals
static const LngLat eu_poly[] = {
    {-32, 36}, {-6, 36}, {3, 37.8}, {8, 38.3}, {11.2, 37.4}, {12.3, 37.6}, {13.4, 36.4},
    {13.6, 35.6}, {15, 35.6}, {16, 36.2}, {20, 34.6}, {28.5, 34.5}, {28.5, 36.5}, {27, 37.2},
    {26.25, 38.3}, {26.55, 39.2}, {26.3, 40}, {26.7, 40.4}, {29, 40.95}, {29.2, 41.3},
    {39.9, 43.4}, {44, 42.7}, {46.5, 41.9}, {48.6, 41.8}, {49.3, 46}, {47, 48}, {46.8, 49.5},
    {48.5, 50.5}, {50, 51.5}, {52.5, 51.5}, {53.5, 54}, {52, 57.5}, {47, 61}, {50, 65.5},
    {60, 67.5}, {66, 68.5}, {66, 75}, {70, 82}, {70, 90}, {-8, 90}, {-8, 82}, {-10, 75},
    {-14, 72}, {-18, 69}, {-26, 66.8}, {-26, 63}, {-32, 62.5},
};

// Africa including Madeira, Canaries, Cape Verde, Sinai, Madagascar, the Mascarenes, Seychelles,
// Chagos, St Helena, Ascension, Tristan da Cunha, Bouvet and the southern Indian Ocean islands
static const LngLat af_poly[] = {
    {-30, 38}, {20, 38}, {26, 35}, {29, 34.2}, {32.5, 34.2}, {34.2, 31.35}, {34.9, 29.5},
    {35, 27}, {38, 22}, {40.5, 17}, {43.1, 12.7}, {45, 12.2}, {51.5, 12.2}, {52.5, 11.5},
    {60, 4}, {74, -3}, {74, -9}, {66, -15}, {66, -26}, {80, -30}, {80, -57}, {-20, -57},
    {-20, -10}, {-30, 10},
};

// North America including Greenland, Bermuda, Mexico, Central America, most of the Caribbean,
// Cocos Island, Clipperton, Revillagigedo and Alaska; western Aleutians are in na_aleut_poly
static const LngLat na_poly[] = {
    {-168.95, 90}, {-168.95, 65.5}, {-171, 64}, {-180, 62.5}, {-180, 50}, {-125, 28},
    {-112, 10}, {-92, 4}, {-77.9, 7.2}, {-77.2, 8.7}, {-74, 12}, {-68, 13.2}, {-62, 11.6},
    {-59, 11.5}, {-50, 15}, {-40, 40}, {-32, 60}, {-20, 68}, {-8, 82}, {-8, 90},
};
static const LngLat na_aleut_poly[] = {
    {172, 50}, {180, 50}, {180, 56}, {172, 56},
};

// South America including Aruba, Bonaire, Curacao, Trinidad and Tobago, the Atlantic islands,
// Falklands, South Georgia, South Sandwich, Galapagos, Juan Fernandez and Easter Island
static const LngLat sa_poly[] = {
    {-92, 4}, {-77.9, 7.2}, {-77.2, 8.7}, {-74, 12}, {-68, 13.2}, {-62, 11.6}, {-59, 11.5},
    {-50, 15}, {-28, 3}, {-27, -25}, {-24, -60}, {-90, -60}, {-112, -30}, {-112, -24},
    {-95, -5},
};

// Oceania west of the date line: Australia, New Zealand, Indonesia, East Timor, Borneo,
// Philippines, Micronesia, Melanesia and the subantarctic islands south of them
static const LngLat oc_west_poly[] = {
    {90, -60}, {90, -5}, {95.5, 6}, {97.5, 5.5}, {100, 3.5}, {101.5, 2.3}, {103, 1.4},
    {103.6, 1.15}, {104.4, 1.2}, {104.6, 1.6}, {105, 3}, {106, 6.5}, {109, 6.5}, {117, 8},
    {119.5, 12}, {119.5, 17}, {121.5, 21.2}, {130, 21.5}, {140, 22}, {152, 24.6}, {180, 30},
    {180, -60},
};

// Oceania east of the date line: Hawaii, Midway, Polynesia, Samoa, Tonga, Line Islands, Pitcairn
static const LngLat oc_east_poly[] = {
    {-180, 32}, {-145, 24}, {-123, -18}, {-123, -60}, {-180, -60},
};

/* return whether the given location is inside the given polygon, by counting edge crossings
 */
static bool inPoly (float lat_d, float lng_d, const LngLat *poly, int n)
{
    bool inside = false;
    for (int i = 0, j = n-1; i < n; j = i++) {
        const LngLat &a = poly[i];
        const LngLat &b = poly[j];
        if ((a.lat > lat_d) != (b.lat > lat_d)) {
            float x = a.lng + (lat_d - a.lat) * (b.lng - a.lng) / (b.lat - a.lat);
            if (lng_d < x)
                inside = !inside;
        }
    }
    return (inside);
}

/* return the continent at the given location, lng_d may be any value
 */
ContinentId ll2Continent (float lat_d, float lng_d)
{
    // normalize longitude to -180 .. 180
    while (lng_d > 180)
        lng_d -= 360;
    while (lng_d < -180)
        lng_d += 360;

    if (lat_d < -60)
        return (CONT_AN);
    if (inPoly (lat_d, lng_d, eu_poly, NARR(eu_poly)))
        return (CONT_EU);
    if (inPoly (lat_d, lng_d, af_poly, NARR(af_poly)))
        return (CONT_AF);
    if (inPoly (lat_d, lng_d, na_poly, NARR(na_poly)) || inPoly (lat_d, lng_d, na_aleut_poly, NARR(na_aleut_poly)))
        return (CONT_NA);
    if (inPoly (lat_d, lng_d, sa_poly, NARR(sa_poly)))
        return (CONT_SA);
    if (inPoly (lat_d, lng_d, oc_west_poly, NARR(oc_west_poly)) || inPoly (lat_d, lng_d, oc_east_poly, NARR(oc_east_poly)))
        return (CONT_OC);

    // whatever is left of the eastern hemisphere north of the tropics is Asia, as is the tip of
    // Chukotka across the date line, else open ocean
    if ((lng_d >= 25 && lat_d >= -15) || (lng_d < -168 && lat_d >= 60))
        return (CONT_AS);
    return (CONT_UNKNOWN);
}

/* return the usual 2-letter code for the given continent
 */
const char *continentCode (ContinentId c)
{
    static const char *codes[CONT_N+1] = {"EU", "NA", "SA", "AF", "AS", "OC", "AN", "??"};
    return ((unsigned)c <= CONT_N ? codes[c] : codes[CONT_N]);
}
