/* code to support a few easter eggs.
 */

#include "HamClock.h"
#include "zlib.h"                                       // ours

/* santa, his sleigh and eight reindeer.
 *
 * his pictures are at the end of this file, one for each HamClock size so he always covers the same part of the map.
 * SANTA_PIX says which one to use, ie, how many of its pixels fit in one map pixel of the original 800x480 size.
 * to make him larger or smaller than usual, set it to 1, 2, 3 or 4 by hand.
 */
#if defined(_AUTO_SIZE)
#define SANTA_PIX       (dpyTier())
#elif defined(_CLOCK_1600x960)
#define SANTA_PIX       2
#elif defined(_CLOCK_2400x1440)
#define SANTA_PIX       3
#elif defined(_CLOCK_3200x1920)
#define SANTA_PIX       4
#else   // original size
#define SANTA_PIX       1
#endif

#define SANTA_WPIX      (140*SANTA_PIX) // width in pixels
#define SANTA_HPIX      (53*SANTA_PIX)  // height in pixels
#define SLEIGH_X        (23*SANTA_PIX)  // center of santa in his sleigh from left edge, pixels
#define SLEIGH_Y        (35*SANTA_PIX)  // center of santa in his sleigh from top edge, pixels
#define SLEIGH_R        (22*SANTA_PIX)  // radius of circle around santa in his sleigh, pixels
#define SANTA_SOLID     15              // opacity of a picture pixel goes from 0, clear, to this

#if defined(_AUTO_SIZE)
extern const uint16_t *santa_colors;    // RGB565
extern const uint8_t *santa_zip;        // zlib of an index into santa_colors for each pixel, then opacity of each pixel
extern int santa_nzip;                  // n bytes in santa_zip
#else
extern const uint16_t santa_colors[];   // RGB565
extern const uint8_t santa_zip[];       // zlib of an index into santa_colors for each pixel, then opacity of each pixel
extern const int santa_nzip;            // n bytes in santa_zip
#endif

#if !defined(SANTA_ART_ONLY)


// boundary box in map pixels, not full res
#define SANTA_SZ        (BUILD_W/800)   // same as tft.SCALESZ
#if defined(_AUTO_SIZE)
// same as below for every size, but must be constant to initialize santa_b
#define SANTA_WMAP      140
#define SANTA_HMAP      53
#else
#define SANTA_WMAP      ((SANTA_WPIX+SANTA_SZ-1)/SANTA_SZ)
#define SANTA_HMAP      ((SANTA_HPIX+SANTA_SZ-1)/SANTA_SZ)
#endif
SBox santa_b = {0, 0, SANTA_WMAP, SANTA_HMAP};

/* return the unpacked picture: color index of each pixel followed by opacity of each pixel, or NULL if trouble.
 */
static const uint8_t *getSantaPicture (void)
{
    static uint8_t *picture;                                            // unpack just once, the first time he flies
    static bool tried;

    if (!tried) {
        tried = true;

        const int n_picture = 2*SANTA_WPIX*SANTA_HPIX;
        uint8_t *p = (uint8_t *) malloc (n_picture);

        z_stream strm;
        memset (&strm, 0, sizeof(strm));
        strm.next_in = (Bytef *) santa_zip;
        strm.avail_in = santa_nzip;
        strm.next_out = p;
        strm.avail_out = n_picture;
        if (p && inflateInit (&strm) == Z_OK) {
            if (inflate (&strm, Z_FINISH) == Z_STREAM_END && strm.avail_out == 0)
                picture = p;
            (void) inflateEnd (&strm);
        }

        if (!picture) {
            Serial.printf ("could not unpack santa\n");
            free (p);
        }
    }

    return (picture);
}

/* return the RGB565 color now on screen at s
 */
static uint16_t getScreenColor (const SCoord &s)
{
    uint8_t r = 0, g = 0, b = 0;
    (void) tft.getPixelRaw (s.x, s.y, &r, &g, &b);                      // N.B. wants app coords in spite of its name
    return (RGB565 (r, g, b));
}

/* return RGB565 color c0 covered by c1 with the given opacity
 */
static uint16_t coverColor (uint16_t c0, uint16_t c1, int opacity)
{
    const int r0 = RGB565_R(c0), g0 = RGB565_G(c0), b0 = RGB565_B(c0);
    const int r1 = RGB565_R(c1), g1 = RGB565_G(c1), b1 = RGB565_B(c1);
    const int r = r0 + (r1 - r0)*opacity/SANTA_SOLID;
    const int g = g0 + (g1 - g0)*opacity/SANTA_SOLID;
    const int b = b0 + (b1 - b0)*opacity/SANTA_SOLID;
    return (RGB565 (r, g, b));
}

/* draw santa at santa_b flying to the left else right. moved means he was not already drawn just like this.
 * any part that is not over the map is skipped, that way he can go right up to the edges.
 */
static void drawSantaBox (bool left, bool moved)
{
    // Serial.printf ("Painting santa at %d x %d\n", santa_b.x, santa_b.y);

    const uint8_t *index = getSantaPicture();
    if (!index)
        return;
    const uint8_t *opacity = index + SANTA_WPIX*SANTA_HPIX;

    // the map color behind each map pixel in santa_b, and the color there after drawing him
    static uint16_t behind[SANTA_HMAP][SANTA_WMAP];
    static uint16_t drawn[SANTA_HMAP][SANTA_WMAP];

    for (int y = 0; y < SANTA_HMAP; y++) {
        for (int x = 0; x < SANTA_WMAP; x++) {

            SCoord s = {(uint16_t)(santa_b.x + x), (uint16_t)(santa_b.y + y)};
            if (!overMap(s))
                continue;

            // his edges are blended with the map behind him. but if the map has not been redrawn here since last time
            // then all we would see is himself and his edges would harden, so go by what was behind him then.
            const uint16_t now = getScreenColor (s);
            if (moved || now != drawn[y][x])
                behind[y][x] = now;

            // draw each full res pixel within this map pixel
            for (int row = y*SANTA_SZ; row < (y+1)*SANTA_SZ && row < SANTA_HPIX; row++) {
                for (int col = x*SANTA_SZ; col < (x+1)*SANTA_SZ && col < SANTA_WPIX; col++) {
                    const int i = row*SANTA_WPIX + (left ? SANTA_WPIX - 1 - col : col); // picture faces right
                    if (opacity[i])
                        tft.drawPixelRaw (SANTA_SZ*s.x + col%SANTA_SZ, SANTA_SZ*s.y + row%SANTA_SZ,
                                            coverColor (behind[y][x], santa_colors[index[i]], opacity[i]));
                }
            }

            drawn[y][x] = getScreenColor (s);
        }
    }
}

static void eraseSantaBox(const SBox &s)
{
#if defined(_IS_ESP8266)
    // only ESP erases, UNIX just redraws the whole scene every update cycle.
    // Serial.printf ("Erasing santa from %d x %d\n", s.x, s.y);
    for (uint16_t y = 0; y < s.h; y++) {
        for (uint16_t x = 0; x < s.w; x++) {
            SCoord ss = {(uint16_t)(s.x + x), (uint16_t)(s.y + y)};
            drawMapCoord(ss);
        }
    }
#else
    (void) s;
#endif // _IS_ESP8266
}


/* santa's route, after the NORAD tracker at noradsanta.org: where he is at each UTC, flying steadily in between.
 *
 * these are all the places NORAD listed on Dec 24-25 2026, in order. NORAD does not say where he is going until he
 * gets there, so this can not be his exact route in any other year, but he takes much the same path on much the
 * same schedule every time.
 *
 * their list has no times. about three dozen are from their countdown and gift counter as seen that night, the
 * rest are spread out in between at his usual pace and checked against news reports of where he was. so although
 * some stops are so close that they need tenths of a minute, times are not really known that well:
 *   as far as Chicago expect them to be good to a few minutes;
 *   from there to Hawaii there were not many reports, some from earlier years, so he could be 10 minutes off.
 */
typedef struct {
    float ut;                                                           // minutes after 0 UTC Dec 24
    float lat, lng;                                                     // degrees +N +E
} SantaStop;
#define D24(h,m)        ((h)*60 + (m))                                  // UTC on Dec 24
#define D25(h,m)        ((24+(h))*60 + (m))                             // UTC on Dec 25
static const SantaStop santa_route[] = {
    {D24(11, 0.0),  90.0,  180.0},    // North Pole
    {D24(11, 6.6),  66.2, -169.8},    // Uelen, Russia
    {D24(11, 7.3),  65.6, -171.0},    // Lavrentiya, Russia
    {D24(11, 9.2),  64.7,  177.5},    // Anadyr, Russia
    {D24(11,13.2),  59.6,  150.8},    // Magadan, Russia
    {D24(11,15.3),  55.9,  158.7},    // Esso, Russia
    {D24(11,24.9),  19.3,  166.6},    // Wake Island
    {D24(11,28.8),   7.1,  171.4},    // Majuro, Marshall Islands
    {D24(11,31.7),  -0.5,  166.9},    // Yaren, Nauru
    {D24(11,34.0),   1.4,  173.0},    // Tarawa, Kiribati
    {D24(11,37.6),  -8.5,  179.2},    // Funafuti, Tuvalu
    {D24(11,40.7), -13.8, -172.5},    // Taga, Samoa
    {D24(11,43.3), -21.2, -175.2},    // Tongatapu, Tonga
    {D24(11,48.4), -36.8,  174.8},    // Auckland, New Zealand
    {D24(11,49.9), -38.7,  178.0},    // Gisborne, New Zealand
    {D24(11,52.1), -43.5,  172.6},    // Christchurch, New Zealand
    {D24(11,54.9), -44.0, -176.5},    // Chatham Island, New Zealand
    {D24(12, 5.3), -77.8,  166.7},    // McMurdo Station, Antarctica
    {D24(12,13.6), -45.0,  168.7},    // Queenstown, New Zealand
    {D24(12,21.0), -18.1,  178.4},    // Suva, Fiji
    {D24(12,24.7), -22.3,  166.5},    // Noumea, New Caledonia
    {D24(12,26.6), -17.7,  168.3},    // Port Vila, Vanuatu
    {D24(12,30.2),  -9.4,  160.0},    // Honiara, Solomon Islands
    {D24(12,31.1),  -8.8,  160.7},    // Auki, Solomon Islands
    {D24(12,35.9),   6.9,  158.2},    // Palikir, Micronesia
    {D24(12,46.7),  45.2,  147.9},    // Kurilsk, Russia
    {D24(12,49.3),  51.8,  143.2},    // Nogliki, Russia
    {D24(12,53.2),  62.0,  129.7},    // Yakutsk, Russia
    {D24(12,57.3),  48.8,  132.9},    // Birobidzhan, Russia
    {D24(12,59.4),  43.3,  132.1},    // Trudovoye, Russia
    {D24(13, 0.3),  44.2,  133.3},    // Arsenyev, Russia
    {D24(13, 2.7),  50.6,  137.0},    // Komsomolsk-on-Amur, Russia
    {D24(13, 4.7),  46.7,  141.9},    // Nevelsk, Russia
    {D24(13,13.6),  15.2,  145.7},    // Saipan
    {D24(13,14.7),  13.4,  144.7},    // Santa Rita, Guam
    {D24(13,20.5),  -5.6,  150.1},    // Kimbe, Papua New Guinea
    {D24(13,22.3),  -9.5,  147.2},    // Port Moresby, Papua New Guinea
    {D24(13,23.8),  -9.1,  143.2},    // Daru, Papua New Guinea
    {D24(13,26.0), -15.5,  145.3},    // Cooktown, Australia
    {D24(13,28.7), -23.4,  150.5},    // Rockhampton, Australia
    {D24(13,30.0), -25.5,  152.7},    // Maryborough, Australia
    {D24(13,31.1), -27.5,  153.0},    // Brisbane, Australia
    {D24(13,33.2), -33.9,  151.2},    // Sydney, Australia
    {D24(13,34.3), -35.3,  149.1},    // Canberra, Australia
    {D24(13,35.9), -37.8,  145.0},    // Melbourne, Australia
    {D24(13,37.8), -42.9,  147.3},    // Hobart, Australia
    {D24(13,40.8), -34.9,  138.6},    // Adelaide, Australia
    {D24(13,44.1), -23.7,  133.9},    // Alice Springs, Australia
    {D24(13,47.3), -12.5,  130.8},    // Darwin, Australia
    {D24(13,49.4),  -8.6,  125.6},    // Dili, East Timor
    {D24(13,52.5),  -0.9,  131.3},    // Sorong, Indonesia
    {D24(13,55.7),   7.5,  134.6},    // Babeldaob, Palau
    {D24(14, 1.9),  24.8,  141.3},    // Iwo Jima, Japan
    {D24(14, 8.1),  43.1,  141.4},    // Sapporo, Japan
    {D24(14,10.8),  35.7,  139.7},    // Tokyo, Japan
    {D24(14,12.2),  36.6,  136.6},    // Kanazawa, Japan
    {D24(14,13.2),  35.2,  136.9},    // Nagoya, Japan
    {D24(14,14.1),  35.0,  135.8},    // Kyoto, Japan
    {D24(14,15.5),  34.4,  132.5},    // Hiroshima, Japan
    {D24(14,16.5),  33.9,  130.9},    // Shimonoseki, Japan
    {D24(14,17.5),  32.8,  129.9},    // Nagasaki, Japan
    {D24(14,20.1),  26.2,  127.7},    // Naha, Japan
    {D24(14,22.8),  33.5,  126.5},    // Jeju City, South Korea
    {D24(14,24.1),  35.2,  129.1},    // Busan, South Korea
    {D24(14,25.2),  36.3,  127.4},    // Daejeon, South Korea
    {D24(14,26.2),  37.6,  127.0},    // Seoul, South Korea
    {D24(14,27.2),  39.0,  125.8},    // Pyongyang, North Korea
    {D24(14,28.7),  41.8,  123.4},    // Shenyang, China
    {D24(14,30.5),  45.8,  126.6},    // Harbin, China
    {D24(14,31.8),  44.6,  129.6},    // Mudanjiang, China
    {D24(14,35.0),  40.4,  116.6},    // Great Wall, China
    {D24(14,35.8),  39.9,  116.4},    // Beijing, China
    {D24(14,37.7),  36.1,  120.4},    // Qingdao, China
    {D24(14,39.6),  31.2,  121.5},    // Shanghai, China
    {D24(14,41.9),  25.0,  121.6},    // Taipei, Taiwan
    {D24(14,47.5),   7.1,  125.6},    // Davao City, Philippines
    {D24(14,50.4),  14.6,  121.0},    // Manila, Philippines
    {D24(14,53.7),  22.3,  114.2},    // Hong Kong
    {D24(14,54.6),  23.1,  113.3},    // Guangzhou, China
    {D24(14,56.6),  28.2,  112.9},    // Changsha, China
    {D24(14,59.1),  34.3,  108.9},    // Xi'an, China
    {D24(15, 1.0),  29.6,  106.6},    // Chongqing, China
    {D24(15, 2.3),  30.7,  104.1},    // Chengdu, China
    {D24(15, 4.5),  25.0,  102.7},    // Kunming, China
    {D24(15, 7.4),  20.0,  110.3},    // Haikou, China
    {D24(15,12.2),   4.9,  114.9},    // Bandar Seri Begawan, Brunei
    {D24(15,13.5),   3.2,  113.0},    // Bintulu, Malaysia
    {D24(15,15.6),  -2.5,  113.0},    // Sampit, Indonesia
    {D24(15,21.0), -18.0,  122.2},    // Broome, Australia
    {D24(15,23.2), -23.4,  119.7},    // Newman, Australia
    {D24(15,26.5), -32.0,  115.9},    // Perth, Australia
    {D24(15,28.1), -28.8,  114.6},    // Geraldton, Australia
    {D24(15,34.7), -10.4,  105.7},    // Christmas Island
    {D24(15,38.2),  -0.9,  100.4},    // Padang, Indonesia
    {D24(15,41.0),  -6.2,  106.8},    // Jakarta, Indonesia
    {D24(15,44.3),   4.0,  108.2},    // Natuna Besar, Indonesia
    {D24(15,46.3),   1.3,  103.8},    // Singapore
    {D24(15,47.5),   0.5,  101.4},    // Pekanbaru, Indonesia
    {D24(15,48.8),   3.1,  101.7},    // Kuala Lumpur, Malaysia
    {D24(15,50.0),   5.3,  103.1},    // Terengganu, Malaysia
    {D24(15,51.5),   7.0,  100.5},    // Hat Yai, Thailand
    {D24(15,52.6),   7.7,   98.8},    // Phi Phi Islands, Thailand
    {D24(15,54.9),  13.8,  100.5},    // Bangkok, Thailand
    {D24(15,56.8),  11.6,  104.9},    // Phnom Penh, Cambodia
    {D24(15,59.0),  16.1,  108.2},    // Da Nang, Vietnam
    {D24(16, 1.1),  21.0,  105.8},    // Hanoi, Vietnam
    {D24(16, 3.5),  18.8,   99.0},    // Chiang Mai, Thailand
    {D24(16, 5.1),  18.0,  102.6},    // Vientiane, Laos
    {D24(16, 7.4),  16.8,   96.2},    // Yangon, Myanmar
    {D24(16,11.9),  29.7,   91.1},    // Lhasa, China
    {D24(16,15.8),  38.9,  100.5},    // Zhangye, China
    {D24(16,19.3),  47.9,  106.9},    // Ulaanbaatar, Mongolia
    {D24(16,26.5),  69.3,   88.2},    // Norilsk, Russia
    {D24(16,31.3),  54.6,   82.6},    // Burmistrovo, Russia
    {D24(16,34.0),  51.2,   71.4},    // Astana, Kazakhstan
    {D24(16,37.0),  42.9,   74.6},    // Bishkek, Kyrgyzstan
    {D24(16,43.1),  27.3,   88.6},    // Gangtok, India
    {D24(16,44.0),  27.5,   89.6},    // Thimphu, Bhutan
    {D24(16,45.6),  23.8,   90.4},    // Dhaka, Bangladesh
    {D24(16,46.8),  22.6,   88.4},    // Kolkata, India
    {D24(16,49.0),  27.7,   85.3},    // Kathmandu, Nepal
    {D24(16,51.5),  30.5,   78.1},    // Mussoorie, India
    {D24(16,52.7),  28.6,   77.2},    // New Delhi, India
    {D24(16,59.6),   6.9,   79.9},    // Colombo, Sri Lanka
    {D24(17, 3.1),  -0.6,   73.1},    // Addu City, Maldives
    {D24(17, 7.9),  13.0,   77.6},    // Bangalore, India
    {D24(17,10.6),  19.1,   72.9},    // Mumbai, India
    {D24(17,12.4),  23.0,   72.6},    // Ahmedabad, India
    {D24(17,14.5),  24.9,   67.0},    // Karachi, Pakistan
    {D24(17,17.9),  31.5,   74.3},    // Lahore, Pakistan
    {D24(17,19.2),  33.7,   73.0},    // Islamabad, Pakistan
    {D24(17,20.5),  35.9,   74.3},    // Gilgit, Pakistan
    {D24(17,22.7),  38.6,   68.8},    // Dushanbe, Tajikistan
    {D24(17,23.8),  39.7,   67.0},    // Samarkand, Uzbekistan
    {D24(17,26.9),  47.8,   66.7},    // Karsakpay, Kazakhstan
    {D24(17,30.0),  55.2,   61.4},    // Chelyabinsk, Russia
    {D24(17,31.0),  56.8,   60.6},    // Yekaterinburg, Russia
    {D24(17,34.9),  48.7,   44.5},    // Volgograd, Russia
    {D24(17,39.4),  37.9,   58.4},    // Ashgabat, Turkmenistan
    {D24(17,43.4),  25.2,   55.3},    // Dubai, United Arab Emirates
    {D24(17,44.8),  23.6,   58.4},    // Muscat, Oman
    {D24(17,46.4),  24.5,   54.4},    // Abu Dhabi, United Arab Emirates
    {D24(17,50.0),  35.7,   51.4},    // Tehran, Iran
    {D24(17,51.9),  40.4,   49.9},    // Baku, Azerbaijan
    {D24(17,53.7),  41.7,   44.8},    // Tbilisi, Georgia
    {D24(17,54.7),  40.2,   44.5},    // Yerevan, Armenia
    {D24(17,55.8),  40.7,   46.4},    // Ganja, Azerbaijan
    {D24(17,56.8),  40.8,   44.5},    // Vanadzor, Armenia
    {D24(17,59.6),  33.5,   48.4},    // Khorramabad, Iran
    {D24(18, 2.4),  26.2,   50.6},    // Manama, Bahrain
    {D24(18, 3.3),  25.3,   51.5},    // Doha, Qatar
    {D24(18, 7.6),  12.5,   53.9},    // Socotra, Yemen
    {D24(18,12.1),   2.0,   45.3},    // Mogadishu, Somalia
    {D24(18,16.2),  -4.6,   55.5},    // Victoria, Seychelles
    {D24(18,19.8), -11.6,   47.3},    // Glorioso Islands
    {D24(18,23.9), -20.9,   55.5},    // Saint-Denis, Reunion
    {D24(18,25.1), -20.2,   57.5},    // Port Louis, Mauritius
    {D24(18,33.0), -49.4,   70.2},    // Port-aux-Francais, Kerguelen
    {D24(18,41.5), -18.9,   47.5},    // Antananarivo, Madagascar
    {D24(18,44.2), -11.7,   43.3},    // Moroni, Comoros
    {D24(18,46.6),  -6.2,   39.2},    // Zanzibar, Tanzania
    {D24(18,48.6),  -1.3,   36.8},    // Nairobi, Kenya
    {D24(18,52.1),   9.0,   38.7},    // Addis Ababa, Ethiopia
    {D24(18,54.1),  11.6,   43.1},    // Djibouti
    {D24(18,55.8),  15.4,   44.2},    // Sana'a, Yemen
    {D24(18,58.4),  21.4,   39.8},    // Mecca, Saudi Arabia
    {D24(19, 1.0),  24.7,   46.7},    // Riyadh, Saudi Arabia
    {D24(19, 2.9),  29.4,   48.0},    // Kuwait City, Kuwait
    {D24(19, 3.8),  30.5,   47.8},    // Al Basrah, Iraq
    {D24(19, 5.5),  33.3,   44.4},    // Baghdad, Iraq
    {D24(19, 8.4),  37.0,   35.3},    // Adana, Turkey
    {D24(19,12.9),  50.5,   30.5},    // Kyiv, Ukraine
    {D24(19,15.4),  55.8,   37.6},    // Moscow, Russia
    {D24(19,19.8),  65.1,   57.2},    // Pechora, Russia
    {D24(19,24.3),  59.9,   30.3},    // St. Petersburg, Russia
    {D24(19,25.5),  58.4,   26.7},    // Tartu, Estonia
    {D24(19,27.0),  61.7,   27.3},    // Mikkeli, Finland
    {D24(19,28.1),  60.2,   24.9},    // Helsinki, Finland
    {D24(19,29.7),  56.9,   24.1},    // Riga, Latvia
    {D24(19,30.9),  54.7,   25.3},    // Vilnius, Lithuania
    {D24(19,33.9),  46.5,   30.7},    // Odessa, Ukraine
    {D24(19,34.9),  47.0,   28.9},    // Chisinau, Moldova
    {D24(19,36.4),  44.4,   26.1},    // Bucharest, Romania
    {D24(19,37.7),  42.1,   24.7},    // Plovdiv, Bulgaria
    {D24(19,39.2),  41.0,   29.0},    // Istanbul, Turkey
    {D24(19,40.7),  39.9,   32.9},    // Ankara, Turkey
    {D24(19,43.5),  38.5,   43.4},    // Van, Turkey
    {D24(19,46.9),  36.9,   30.7},    // Antalya, Turkey
    {D24(19,48.7),  36.4,   25.4},    // Santorini, Greece
    {D24(19,49.9),  38.0,   23.7},    // Athens, Greece
    {D24(19,51.2),  38.4,   27.1},    // Izmir, Turkey
    {D24(19,54.5),  31.9,   35.9},    // Amman, Jordan
    {D24(19,55.3),  32.1,   34.8},    // Tel Aviv, Israel
    {D24(19,56.8),  35.2,   33.4},    // Nicosia, Cyprus
    {D24(19,58.1),  33.8,   35.9},    // Zahle, Lebanon
    {D24(19,59.3),  31.7,   35.2},    // Bethlehem
    {D24(20, 1.0),  30.0,   31.2},    // Cairo, Egypt
    {D24(20, 2.1),  31.2,   29.9},    // Alexandria, Egypt
    {D24(20, 4.4),  25.7,   32.6},    // Luxor, Egypt
    {D24(20, 8.6),  15.3,   38.9},    // Asmara, Eritrea
    {D24(20,11.1),  15.5,   32.5},    // Khartoum, Sudan
    {D24(20,14.8),   4.9,   31.6},    // Juba, South Sudan
    {D24(20,16.8),   0.3,   32.6},    // Kampala, Uganda
    {D24(20,18.4),  -1.9,   30.1},    // Kigali, Rwanda
    {D24(20,19.5),  -3.4,   29.4},    // Bujumbura, Burundi
    {D24(20,22.3),  -8.7,   25.0},    // Kamina, DR Congo
    {D24(20,25.2), -15.4,   28.3},    // Lusaka, Zambia
    {D24(20,27.2), -14.0,   33.8},    // Lilongwe, Malawi
    {D24(20,29.7), -19.8,   34.8},    // Beira, Mozambique
    {D24(20,31.7), -20.2,   28.6},    // Bulawayo, Zimbabwe
    {D24(20,33.7), -24.7,   25.9},    // Gaborone, Botswana
    {D24(20,34.8), -26.2,   28.0},    // Johannesburg, South Africa
    {D24(20,36.2), -26.0,   32.6},    // Maputo, Mozambique
    {D24(20,38.2), -29.3,   27.5},    // Maseru, Lesotho
    {D24(20,41.2), -33.9,   18.4},    // Cape Town, South Africa
    {D24(20,45.2), -22.6,   17.1},    // Windhoek, Namibia
    {D24(20,50.2),  -8.8,   13.2},    // Luanda, Angola
    {D24(20,52.1),  -4.3,   15.3},    // Kinshasa, DR Congo
    {D24(20,53.5),  -1.6,   13.2},    // Moanda, Gabon
    {D24(20,55.3),  -0.7,    8.8},    // Port-Gentil, Gabon
    {D24(20,56.9),   3.8,    8.8},    // Malabo, Equatorial Guinea
    {D24(20,58.2),   3.9,   11.5},    // Yaounde, Cameroon
    {D24(21, 0.5),   4.4,   18.6},    // Bangui, Central African Republic
    {D24(21, 3.9),   9.1,    7.5},    // Abuja, Nigeria
    {D24(21, 5.9),   6.4,    2.4},    // Cotonou, Benin
    {D24(21, 9.3),  17.0,    8.0},    // Agadez, Niger
    {D24(21,12.4),  13.2,   18.3},    // Ati, Chad
    {D24(21,16.3),  27.0,   14.4},    // Sabha, Libya
    {D24(21,18.3),  32.9,   13.2},    // Tripoli, Libya
    {D24(21,19.7),  35.9,   14.5},    // Valletta, Malta
    {D24(21,21.8),  41.9,   12.5},    // Rome, Italy
    {D24(21,23.1),  40.1,    9.3},    // Fonni, Sardinia
    {D24(21,24.2),  41.9,    8.7},    // Ajaccio, Corsica
    {D24(21,25.6),  44.9,   10.1},    // Fidenza, Italy
    {D24(21,26.6),  43.9,   12.4},    // San Marino
    {D24(21,28.3),  42.6,   18.1},    // Dubrovnik, Croatia
    {D24(21,29.1),  42.4,   19.3},    // Podgorica, Montenegro
    {D24(21,29.9),  41.3,   19.8},    // Tirana, Albania
    {D24(21,30.9),  41.7,   21.8},    // Veles, North Macedonia
    {D24(21,31.8),  42.7,   21.2},    // Pristina, Kosovo
    {D24(21,33.0),  43.9,   18.4},    // Sarajevo, Bosnia
    {D24(21,34.7),  45.4,   12.3},    // Venice, Italy
    {D24(21,36.0),  46.6,   15.6},    // Maribor, Slovenia
    {D24(21,37.6),  44.8,   20.5},    // Belgrade, Serbia
    {D24(21,39.0),  47.5,   19.0},    // Budapest, Hungary
    {D24(21,40.3),  50.1,   19.9},    // Krakow, Poland
    {D24(21,41.7),  48.2,   16.4},    // Vienna, Austria
    {D24(21,43.1),  48.4,   11.7},    // Freising, Germany
    {D24(21,44.4),  50.1,   14.4},    // Prague, Czech Republic
    {D24(21,45.7),  48.1,   17.1},    // Bratislava, Slovakia
    {D24(21,47.7),  52.2,   21.0},    // Warsaw, Poland
    {D24(21,49.0),  54.4,   18.6},    // Gdansk, Poland
    {D24(21,51.0),  59.3,   18.1},    // Stockholm, Sweden
    {D24(21,53.7),  52.5,   13.4},    // Berlin, Germany
    {D24(21,55.3),  55.7,   12.6},    // Copenhagen, Denmark
    {D24(22, 0.5),  70.0,   23.3},    // Alta, Norway
    {D24(22, 3.4),  63.4,   10.4},    // Trondheim, Norway
    {D24(22, 5.0),  60.4,    5.3},    // Bergen, Norway
    {D24(22, 8.0),  52.4,   10.8},    // Wolfsburg, Germany
    {D24(22,10.0),  47.4,    8.5},    // Zurich, Switzerland
    {D24(22,11.2),  49.4,    7.8},    // Kaiserslautern, Germany
    {D24(22,12.5),  48.1,   11.6},    // Munich, Germany
    {D24(22,13.8),  47.6,    7.6},    // Basel, Switzerland
    {D24(22,15.5),  47.6,   13.6},    // Hallstatt, Austria
    {D24(22,16.9),  45.5,   10.2},    // Brescia, Italy
    {D24(22,17.9),  47.1,    9.5},    // Vaduz, Liechtenstein
    {D24(22,20.1),  52.4,    4.9},    // Amsterdam, Netherlands
    {D24(22,21.1),  50.9,    2.7},    // Vleteren, Belgium
    {D24(22,22.2),  51.2,    6.0},    // Roermond, Netherlands
    {D24(22,23.0),  50.9,    4.4},    // Brussels, Belgium
    {D24(22,24.0),  49.6,    6.1},    // Luxembourg
    {D24(22,25.2),  48.9,    2.4},    // Paris, France
    {D24(22,26.6),  45.8,    1.3},    // Limoges, France
    {D24(22,28.3),  49.1,    6.2},    // Metz, France
    {D24(22,29.6),  46.2,    6.1},    // Geneva, Switzerland
    {D24(22,30.8),  43.7,    7.4},    // Monaco
    {D24(22,31.7),  43.3,    5.4},    // Marseille, France
    {D24(22,33.3),  42.5,    1.5},    // Andorra la Vella, Andorra
    {D24(22,34.9),  43.3,   -2.9},    // Bilbao, Spain
    {D24(22,36.8),  41.4,    2.2},    // Barcelona, Spain
    {D24(22,38.9),  40.4,   -3.7},    // Madrid, Spain
    {D24(22,41.1),  39.6,    2.7},    // Palma, Majorca
    {D24(22,44.3),  35.8,   -5.8},    // Tangier, Morocco
    {D24(22,45.7),  37.9,   -4.8},    // Cordoba, Spain
    {D24(22,50.5),  36.8,   10.2},    // Tunis, Tunisia
    {D24(22,54.4),  27.2,    2.5},    // Ain Salah, Algeria
    {D24(22,58.4),  16.3,   -3.4},    // Dire, Mali
    {D24(23, 1.1),  16.6,  -11.4},    // Kiffa, Mauritania
    {D24(23, 3.2),  12.6,   -8.0},    // Bamako, Mali
    {D24(23, 4.9),  11.2,   -4.3},    // Bobo-Dioulasso, Burkina Faso
    {D24(23, 7.5),   6.1,    1.2},    // Lome, Togo
    {D24(23,10.4),   0.3,    6.7},    // Sao Tome
    {D24(23,13.9),   6.7,   -1.6},    // Kumasi, Ghana
    {D24(23,15.5),   7.7,   -5.0},    // Bouake, Ivory Coast
    {D24(23,17.7),   6.3,  -10.8},    // Monrovia, Liberia
    {D24(23,19.2),   8.5,  -13.2},    // Freetown, Sierra Leone
    {D24(23,20.6),  11.3,  -12.3},    // Labe, Guinea
    {D24(23,22.2),  11.9,  -15.6},    // Bissau, Guinea-Bissau
    {D24(23,23.3),  13.5,  -16.6},    // Banjul, Gambia
    {D24(23,24.3),  14.9,  -15.9},    // Touba, Senegal
    {D24(23,25.8),  18.1,  -16.0},    // Nouakchott, Mauritania
    {D24(23,27.9),  23.7,  -15.9},    // Dakhla, Western Sahara
    {D24(23,29.9),  26.7,  -11.7},    // Smara, Western Sahara
    {D24(23,31.6),  30.4,   -9.6},    // Agadir, Morocco
    {D24(23,33.2),  33.6,   -7.6},    // Casablanca, Morocco
    {D24(23,35.3),  38.7,   -9.1},    // Lisbon, Portugal
    {D24(23,36.6),  41.1,   -8.6},    // Porto, Portugal
    {D24(23,40.5),  50.9,   -1.4},    // Southampton, England
    {D24(23,41.4),  51.5,   -0.1},    // London, England
    {D24(23,42.6),  51.5,   -3.2},    // Cardiff, Wales
    {D24(23,44.2),  54.8,   -1.6},    // Durham, England
    {D24(23,45.0),  54.9,   -2.9},    // Carlisle, England
    {D24(23,45.9),  55.9,   -3.2},    // Edinburgh, Scotland
    {D24(23,47.1),  54.6,   -5.9},    // Belfast, Northern Ireland
    {D24(23,48.1),  53.3,   -6.3},    // Dublin, Ireland
    {D24(23,49.3),  51.9,   -8.5},    // Cork, Ireland
    {D24(23,52.9),  62.0,   -6.8},    // Torshavn, Faroe Islands
    {D24(23,55.7),  64.1,  -21.9},    // Reykjavik, Iceland
    {D25( 0, 4.2),  37.7,  -25.7},    // Ponta Delgada, Azores
    {D25( 0,10.4),  16.9,  -25.0},    // Mindelo, Cape Verde
    {D25( 0,17.4),  -5.8,  -35.2},    // Natal, Brazil
    {D25( 0,20.0), -13.0,  -38.5},    // Salvador, Brazil
    {D25( 0,30.0), -54.3,  -36.5},    // King Edward Point, South Georgia
    {D25( 0,35.0), -64.8,  -64.1},    // Palmer Station, Antarctica
    {D25( 0,39.1), -51.7,  -57.9},    // Stanley, Falkland Islands
    {D25( 0,41.8), -53.2,  -70.9},    // Punta Arenas, Chile
    {D25( 0,42.9), -51.6,  -69.2},    // Rio Gallegos, Argentina
    {D25( 0,45.9), -45.9,  -67.5},    // Comodoro Rivadavia, Argentina
    {D25( 0,48.3), -41.1,  -71.3},    // San Carlos de Bariloche, Argentina
    {D25( 0,51.3), -33.4,  -70.7},    // Santiago, Chile
    {D25( 0,55.7), -34.9,  -56.2},    // Montevideo, Uruguay
    {D25( 0,59.4), -25.3,  -57.6},    // Asuncion, Paraguay
    {D25( 1, 2.8), -23.5,  -46.6},    // Sao Paulo, Brazil
    {D25( 1, 4.2), -22.9,  -43.2},    // Rio de Janeiro, Brazil
    {D25( 1, 6.9), -15.8,  -47.9},    // Brasilia, Brazil
    {D25( 1,12.5),   4.9,  -52.3},    // Cayenne, French Guiana
    {D25( 1,13.9),   5.9,  -55.2},    // Paramaribo, Suriname
    {D25( 1,17.4),  -3.1,  -60.0},    // Manaus, Brazil
    {D25( 1,20.9),   6.8,  -58.2},    // Georgetown, Guyana
    {D25( 1,22.8),  10.3,  -61.5},    // San Fernando, Trinidad
    {D25( 1,23.9),  12.1,  -61.7},    // St. George's, Grenada
    {D25( 1,24.9),  13.2,  -61.2},    // Kingstown, Saint Vincent
    {D25( 1,25.9),  13.1,  -59.6},    // Bridgetown, Barbados
    {D25( 1,27.0),  14.0,  -61.0},    // Castries, Saint Lucia
    {D25( 1,27.8),  14.7,  -61.2},    // Saint-Pierre, Martinique
    {D25( 1,28.5),  15.3,  -61.4},    // Roseau, Dominica
    {D25( 1,29.4),  16.4,  -61.5},    // Port-Louis, Guadeloupe
    {D25( 1,30.3),  17.1,  -61.8},    // St. John's, Antigua
    {D25( 1,31.1),  17.3,  -62.7},    // Basseterre, Saint Kitts
    {D25( 1,31.9),  18.0,  -63.0},    // Philipsburg, Sint Maarten
    {D25( 1,46.3),  60.0,  -43.8},    // Ikeq Island, Greenland
    {D25( 1,48.6),  65.6,  -37.6},    // Tasiilaq, Greenland
    {D25( 1,54.4),  82.5,  -62.3},    // Alert, Nunavut
    {D25( 1,58.5),  70.5,  -68.6},    // Clyde River, Nunavut
    {D25( 2, 1.6),  64.2,  -51.7},    // Nuuk, Greenland
    {D25( 2, 7.0),  47.6,  -52.7},    // St. John's, Newfoundland
    {D25( 2, 8.6),  49.2,  -57.4},    // Deer Lake, Newfoundland
    {D25( 2,10.5),  53.3,  -60.4},    // Happy Valley-Goose Bay, Labrador
    {D25( 2,13.4),  44.6,  -63.6},    // Halifax, Nova Scotia
    {D25( 2,14.4),  46.2,  -63.1},    // Charlottetown, Prince Edward Island
    {D25( 2,15.3),  46.1,  -64.8},    // Moncton, New Brunswick
    {D25( 2,17.3),  40.9,  -65.6},    // Atlantic off Cape Cod
    {D25( 2,20.1),  32.3,  -64.8},    // Hamilton, Bermuda
    {D25( 2,24.3),  18.5,  -66.1},    // San Juan, Puerto Rico
    {D25( 2,26.7),  12.5,  -70.0},    // Oranjestad, Aruba
    {D25( 2,27.6),  12.1,  -68.9},    // Willemstad, Curacao
    {D25( 2,28.8),  10.5,  -66.9},    // Caracas, Venezuela
    {D25( 2,33.5),  -5.3,  -65.2},    // Amazon Rainforest, Brazil
    {D25( 2,37.4), -17.8,  -63.2},    // Santa Cruz de la Sierra, Bolivia
    {D25( 2,39.2), -16.5,  -68.1},    // La Paz, Bolivia
    {D25( 2,41.1), -13.5,  -72.0},    // Cusco, Peru
    {D25( 2,43.0), -12.0,  -77.0},    // Lima, Peru
    {D25( 2,46.9),  -0.2,  -78.5},    // Quito, Ecuador
    {D25( 2,49.3),   4.7,  -74.1},    // Bogota, Colombia
    {D25( 2,53.9),  18.0,  -76.8},    // Kingston, Jamaica
    {D25( 2,55.7),  18.5,  -72.3},    // Port-au-Prince, Haiti
    {D25( 2,57.0),  18.5,  -69.9},    // Santo Domingo, Dominican Republic
    {D25( 2,59.4),  20.0,  -75.8},    // Santiago de Cuba, Cuba
    {D25( 3, 2.2),  23.1,  -82.4},    // Havana, Cuba
    {D25( 3, 4.2),  25.0,  -77.3},    // Nassau, Bahamas
    {D25( 3, 5.6),  26.1,  -80.1},    // Fort Lauderdale, Florida
    {D25( 3, 6.9),  24.6,  -81.8},    // Key West, Florida
    {D25( 3, 8.6),  28.5,  -81.4},    // Orlando, Florida
    {D25( 3,10.3),  32.1,  -81.1},    // Savannah, Georgia
    {D25( 3,11.8),  32.5,  -84.9},    // Columbus, Georgia
    {D25( 3,12.9),  34.0,  -84.5},    // Marietta, Georgia
    {D25( 3,14.1),  34.8,  -82.6},    // Easley, South Carolina
    {D25( 3,15.7),  35.8,  -78.6},    // Raleigh, North Carolina
    {D25( 3,17.0),  33.7,  -78.9},    // Myrtle Beach, South Carolina
    {D25( 3,18.5),  34.5,  -77.6},    // Holly Ridge, North Carolina
    {D25( 3,20.5),  36.5,  -76.2},    // Moyock, North Carolina
    {D25( 3,21.5),  36.8,  -76.3},    // Norfolk, Virginia
    {D25( 3,23.0),  37.6,  -77.5},    // Richmond, Virginia
    {D25( 3,24.9),  38.8,  -75.3},    // Milton, Delaware
    {D25( 3,26.4),  38.9,  -77.0},    // Washington, D.C.
    {D25( 3,27.5),  39.0,  -76.5},    // Annapolis, Maryland
    {D25( 3,29.4),  40.8,  -77.9},    // State College, Pennsylvania
    {D25( 3,31.4),  40.0,  -75.2},    // Philadelphia, Pennsylvania
    {D25( 3,32.7),  39.4,  -74.4},    // Atlantic City, New Jersey
    {D25( 3,34.2),  40.7,  -74.0},    // New York City, New York
    {D25( 3,36.2),  41.5,  -71.3},    // Newport, Rhode Island
    {D25( 3,37.5),  40.9,  -72.4},    // Southampton, New York
    {D25( 3,39.5),  42.7,  -70.8},    // Ipswich, Massachusetts
    {D25( 3,41.1),  41.3,  -70.1},    // Nantucket, Massachusetts
    {D25( 3,43.0),  41.9,  -72.8},    // Simsbury, Connecticut
    {D25( 3,45.2),  44.6,  -72.3},    // Greensboro, Vermont
    {D25( 3,47.0),  43.1,  -70.8},    // Portsmouth, New Hampshire
    {D25( 3,48.6),  44.5,  -71.2},    // Berlin, New Hampshire
    {D25( 3,50.0),  43.9,  -70.0},    // Brunswick, Maine
    {D25( 3,50.8),  44.3,  -69.8},    // Augusta, Maine
    {D25( 3,52.9),  48.4,  -71.1},    // Saguenay, Quebec
    {D25( 3,54.1),  46.8,  -71.2},    // Quebec City, Quebec
    {D25( 3,55.5),  45.5,  -73.6},    // Montreal, Quebec
    {D25( 3,58.9),  53.8,  -77.6},    // Radisson, Quebec
    {D25( 4, 2.3),  45.4,  -75.7},    // Ottawa, Ontario
    {D25( 4, 4.0),  42.7,  -73.8},    // Albany, New York
    {D25( 4, 6.0),  42.1,  -79.3},    // Lakewood, New York
    {D25( 4, 7.0),  43.1,  -79.1},    // Niagara Falls, Ontario
    {D25( 4, 8.0),  43.7,  -79.4},    // Toronto, Ontario
    {D25( 4,10.3),  48.5,  -81.3},    // Timmins, Ontario
    {D25( 4,13.2),  55.0,  -85.4},    // Peawanuck, Ontario
    {D25( 4,16.1),  48.4,  -89.3},    // Thunder Bay, Ontario
    {D25( 4,18.7),  43.6,  -84.2},    // Midland, Michigan
    {D25( 4,19.9),  42.3,  -85.6},    // Kalamazoo, Michigan
    {D25( 4,22.0),  42.1,  -80.1},    // Erie, Pennsylvania
    {D25( 4,23.1),  41.5,  -81.7},    // Cleveland, Ohio
    {D25( 4,24.4),  40.0,  -83.0},    // Columbus, Ohio
    {D25( 4,25.8),  38.3,  -81.6},    // Charleston, West Virginia
    {D25( 4,27.8),  39.8,  -86.2},    // Indianapolis, Indiana
    {D25( 4,29.2),  38.0,  -84.5},    // Lexington, Kentucky
    {D25( 4,31.1),  35.1,  -87.4},    // Loretto, Tennessee
    {D25( 4,32.4),  35.0,  -85.3},    // Chattanooga, Tennessee
    {D25( 4,34.0),  32.4,  -86.3},    // Montgomery, Alabama
    {D25( 4,35.2),  31.4,  -85.3},    // Headland, Alabama
    {D25( 4,36.5),  30.4,  -87.2},    // Pensacola, Florida
    {D25( 4,40.0),  21.2,  -86.8},    // Cancun, Mexico
    {D25( 4,42.0),  17.5,  -88.2},    // Belize City, Belize
    {D25( 4,43.9),  14.1,  -87.2},    // Tegucigalpa, Honduras
    {D25( 4,45.0),  13.5,  -88.2},    // San Miguel, El Salvador
    {D25( 4,46.5),  12.1,  -86.3},    // Managua, Nicaragua
    {D25( 4,49.0),  10.0,  -83.0},    // Limon, Costa Rica
    {D25( 4,51.0),   9.0,  -79.5},    // Panama City, Panama
    {D25( 4,55.9),  -0.5,  -91.0},    // Galapagos National Park, Ecuador
    {D25( 5, 1.0),  14.6,  -90.5},    // Guatemala City, Guatemala
    {D25( 5, 6.3),  26.9, -101.5},    // Ciudad Frontera, Mexico
    {D25( 5,10.0),  30.0,  -90.1},    // New Orleans, Louisiana
    {D25( 5,11.4),  30.2,  -93.2},    // Lake Charles, Louisiana
    {D25( 5,13.7),  34.3,  -88.7},    // Tupelo, Mississippi
    {D25( 5,15.6),  32.5,  -93.8},    // Shreveport, Louisiana
    {D25( 5,17.4),  36.4,  -93.7},    // Eureka Springs, Arkansas
    {D25( 5,19.1),  38.6,  -90.2},    // St. Louis, Missouri
    {D25( 5,20.7),  39.0,  -94.7},    // Overland Park, Kansas
    {D25( 5,22.6),  40.7,  -89.6},    // Peoria, Illinois
    {D25( 5,24.1),  41.6,  -93.6},    // Des Moines, Iowa
    {D25( 5,26.1),  41.6,  -87.5},    // Munster, Indiana
    {D25( 5,27.6),  42.0,  -91.7},    // Cedar Rapids, Iowa
    {D25( 5,28.8),  42.8,  -89.6},    // New Glarus, Wisconsin
    {D25( 5,29.8),  43.4,  -87.9},    // Port Washington, Wisconsin
    {D25( 5,30.6),  43.0,  -88.2},    // Waukesha, Wisconsin
    {D25( 5,31.5),  41.9,  -87.6},    // Chicago, Illinois
    {D25( 5,33.4),  44.5,  -89.3},    // Amherst, Wisconsin
    {D25( 5,35.2),  45.1,  -93.3},    // Brooklyn Center, Minnesota
    {D25( 5,36.2),  45.6,  -94.2},    // St. Cloud, Minnesota
    {D25( 5,38.7),  49.9,  -97.1},    // Winnipeg, Manitoba
    {D25( 5,42.4),  57.9,  -98.5},    // Sand Lakes Provincial Park, Manitoba
    {D25( 5,45.4),  53.2, -105.8},    // Prince Albert, Saskatchewan
    {D25( 5,47.2),  50.4, -105.5},    // Moose Jaw, Saskatchewan
    {D25( 5,49.2),  48.2, -101.3},    // Minot, North Dakota
    {D25( 5,51.6),  44.1, -103.2},    // Rapid City, South Dakota
    {D25( 5,53.9),  44.9,  -97.1},    // Watertown, South Dakota
    {D25( 5,55.8),  42.4,  -94.6},    // Rockwell City, Iowa
    {D25( 5,59.2),  41.2, -104.1},    // Pine Bluffs, Wyoming
    {D25( 6, 0.5),  40.6, -102.3},    // Holyoke, Colorado
    {D25( 6, 3.0),  41.2,  -96.0},    // La Vista, Nebraska
    {D25( 6, 5.5),  39.4, -101.7},    // Goodland, Kansas
    {D25( 6, 7.6),  37.7,  -97.3},    // Wichita, Kansas
    {D25( 6, 9.0),  36.2,  -96.0},    // Tulsa, Oklahoma
    {D25( 6,11.6),  35.2, -101.8},    // Amarillo, Texas
    {D25( 6,13.1),  33.2, -101.4},    // Post, Texas
    {D25( 6,15.2),  32.8,  -96.8},    // Dallas, Texas
    {D25( 6,17.2),  29.8,  -95.4},    // Houston, Texas
    {D25( 6,18.7),  29.9,  -97.9},    // San Marcos, Texas
    {D25( 6,20.3),  27.5,  -97.9},    // Kingsville, Texas
    {D25( 6,22.1),  25.7, -100.3},    // Monterrey, Mexico
    {D25( 6,25.0),  20.7, -103.3},    // Guadalajara, Mexico
    {D25( 6,26.3),  19.4, -102.1},    // Uruapan, Mexico
    {D25( 6,28.3),  16.9,  -99.9},    // Acapulco, Mexico
    {D25( 6,30.0),  19.4,  -99.1},    // Mexico City, Mexico
    {D25( 6,33.5),  25.5, -103.4},    // Torreon, Mexico
    {D25( 6,35.7),  28.6, -106.1},    // Chihuahua, Mexico
    {D25( 6,37.6),  31.8, -106.4},    // El Paso, Texas
    {D25( 6,39.8),  35.7, -105.9},    // Santa Fe, New Mexico
    {D25( 6,41.4),  37.3, -107.9},    // Durango, Colorado
    {D25( 6,43.2),  38.8, -104.8},    // Colorado Springs, Colorado
    {D25( 6,44.6),  40.4, -105.5},    // Estes Park, Colorado
    {D25( 6,46.7),  38.6, -109.5},    // Moab, Utah
    {D25( 6,49.3),  43.5, -110.8},    // Jackson, Wyoming
    {D25( 6,51.1),  45.8, -108.5},    // Billings, Montana
    {D25( 6,52.8),  47.5, -111.3},    // Great Falls, Montana
    {D25( 6,55.0),  51.0, -114.1},    // Calgary, Alberta
    {D25( 6,56.7),  53.5, -113.5},    // Edmonton, Alberta
    {D25( 6,58.7),  56.7, -111.4},    // Fort McMurray, Alberta
    {D25( 7, 0.3),  54.5, -110.2},    // Cold Lake, Alberta
    {D25( 7, 4.1),  62.5, -114.4},    // Yellowknife, Northwest Territories
    {D25( 7, 7.5),  68.8, -121.8},    // Tuktut Nogait National Park, Northwest Territories
    {D25( 7, 9.6),  65.2, -123.4},    // Deline, Northwest Territories
    {D25( 7,13.7),  56.2, -120.8},    // Fort St. John, British Columbia
    {D25( 7,17.1),  49.5, -115.8},    // Cranbrook, British Columbia
    {D25( 7,19.0),  46.9, -114.0},    // Missoula, Montana
    {D25( 7,20.5),  47.7, -116.8},    // Coeur d'Alene, Idaho
    {D25( 7,23.9),  41.2, -112.0},    // Ogden, Utah
    {D25( 7,26.9),  35.2, -111.7},    // Flagstaff, Arizona
    {D25( 7,28.4),  33.4, -112.4},    // Goodyear, Arizona
    {D25( 7,30.9),  36.7, -108.2},    // Farmington, New Mexico
    {D25( 7,32.4),  35.1, -106.6},    // Albuquerque, New Mexico
    {D25( 7,34.9),  32.2, -110.9},    // Tucson, Arizona
    {D25( 7,39.1),  22.9, -109.9},    // Cabo San Lucas, Mexico
    {D25( 7,43.8),  31.9, -116.6},    // Ensenada, Mexico
    {D25( 7,44.9),  32.7, -117.2},    // San Diego, California
    {D25( 7,46.3),  34.1, -116.1},    // Twentynine Palms, California
    {D25( 7,47.4),  33.9, -117.2},    // Moreno Valley, California
    {D25( 7,48.4),  33.8, -117.9},    // Anaheim, California
    {D25( 7,50.4),  36.2, -115.1},    // Las Vegas, Nevada
    {D25( 7,52.6),  36.7, -119.8},    // Fresno, California
    {D25( 7,54.2),  37.8, -122.4},    // San Francisco, California
    {D25( 7,57.1),  40.8, -115.8},    // Elko, Nevada
    {D25( 7,58.9),  43.6, -116.2},    // Boise, Idaho
    {D25( 8, 1.1),  44.1, -121.3},    // Bend, Oregon
    {D25( 8, 2.7),  45.5, -123.8},    // Tillamook, Oregon
    {D25( 8, 3.7),  45.5, -122.7},    // Portland, Oregon
    {D25( 8, 5.1),  47.3, -122.4},    // Tacoma, Washington
    {D25( 8, 6.0),  47.6, -122.3},    // Seattle, Washington
    {D25( 8, 7.2),  48.4, -123.4},    // Victoria, British Columbia
    {D25( 8, 8.3),  48.0, -122.2},    // Everett, Washington
    {D25( 8,10.8),  49.3, -123.1},    // Vancouver, British Columbia
    {D25( 8,13.6),  50.1, -120.8},    // Merritt, British Columbia
    {D25( 8,17.0),  49.7, -124.9},    // Comox, British Columbia
    {D25( 8,22.1),  54.1, -128.7},    // Kitimat, British Columbia
    {D25( 8,27.4),  58.3, -134.4},    // Juneau, Alaska
    {D25( 8,35.6),  64.8, -147.7},    // Fairbanks, Alaska
    {D25( 8,39.8),  61.2, -149.9},    // Anchorage, Alaska
    {D25( 8,46.9),  64.5, -165.4},    // Nome, Alaska
    {D25( 8,54.9),  57.8, -152.4},    // Kodiak, Alaska
    {D25( 9,19.1),  22.2, -159.5},    // Princeville, Hawaii
    {D25( 9,21.5),  21.3, -157.9},    // Honolulu, Hawaii
    {D25( 9,23.8),  20.8, -156.3},    // Kula, Hawaii
    {D25( 9,26.2),  19.7, -155.1},    // Hilo, Hawaii
    {D25( 9,37.1),   5.9, -162.1},    // Palmyra Atoll
    {D25( 9,55.1),  28.2, -177.4},    // Midway Atoll
    {D25(10,14.2),  90.0, -170.0},    // North Pole
};


/* find where santa is at the given UTC and whether he is heading to the left on the current map.
 * return false if he is not out at this time.
 */
static bool findSanta (time_t t, LatLong &ll, bool &left)
{
    if (month(t) != 12)
        return (false);

    const float ut = 1440*(day(t) - 24) + 60*hour(t) + minute(t) + second(t)/60.0F;

    for (int i = 1; i < NARRAY(santa_route); i++) {
        const SantaStop &s0 = santa_route[i-1];
        const SantaStop &s1 = santa_route[i];
        if (ut >= s0.ut && ut < s1.ut) {

            // interpolate, going the short way around the world in case this leg crosses the date line
            const float frac = (ut - s0.ut)/(s1.ut - s0.ut);
            const float dlng = fmodf (s1.lng - s0.lng + 540, 360) - 180;
            ll = LatLong (s0.lat + frac*(s1.lat - s0.lat), s0.lng + frac*dlng);

            // west is always left on Mercator and Robinson, but not beyond the pole on the azimuthal maps
            if (map_proj == MAPP_AZIMUTHAL || map_proj == MAPP_AZIM1) {
                SCoord p0, p1;
                ll2s (LatLong (s0.lat, s0.lng), p0, 0);
                ll2s (LatLong (s1.lat, s1.lng), p1, 0);
                left = p1.x <= p0.x;
            } else
                left = dlng <= 0;

            return (true);
        }
    }

    return (false);
}


/* draw santa on his way around the world on christmas eve, like the NORAD tracker.
 * this depends only on UTC so he is over the same place no matter where DE is.
 */
void drawSanta()
{
    static bool left;                                                   // whether now flying left
    bool moved = false;                                                 // whether he just moved or turned around

    // only move him while the whole map is being redrawn because that is what erases him where he was.
    // we also get called when just some small part is redrawn, then he must stay put or he will smear.
    if (santa_b.x == 0 || mapSweepActive()) {

        // location now before next iteration
        SBox s0 = santa_b;
        bool left0 = left;

        // find where he is on the map, insuring his sleigh stays clear of the edges.
        // N.B. ll2s() sets x to 0 if he is off the visible part of a zoomed mercator map
        LatLong ll;
        SCoord s = {0, 0};
        if (findSanta (nowWO(), ll, left))
            ll2s (ll, s, SLEIGH_R/SANTA_SZ);
        if (s.x == 0) {
            santa_b.x = santa_b.y = 0;
            return;
        }

        // position so the sleigh is over his location with the reindeer out front
        santa_b.x = s.x - (left ? SANTA_WPIX - SLEIGH_X : SLEIGH_X)/SANTA_SZ;
        santa_b.y = s.y - SLEIGH_Y/SANTA_SZ;
        moved = santa_b.x != s0.x || santa_b.y != s0.y || left != left0;

        // erase if previously drawn and has now moved 
        if (s0.x && moved)
            eraseSantaBox (s0);
    }

    drawSantaBox (left, moved);
}


/* return a random color
 */
static uint16_t rcolor(void)
{
    uint8_t h = random(256);
    uint8_t r, g, b;
    hsvtorgb (&r, &g, &b, h, 255, 255);
    return (RGB565(r,g,b));
}

/* take over the screen to show some fireworks at local midnight new year's day
 */
void drawFireworks()
{
    // skip unless local midnight on new year's day or already shown this year
    static int show_year;                       // prevent immediate repeat after click
    time_t local = nowWO() + getTZ (de_tz);
    if (month(local) != 1 || day(local) != 1 || hour(local) != 0
                                        || minute(local) != 0 || year(local) == show_year)
        return;
    uint32_t start_m = millis();
    show_year = year(local);

    // all ours
    eraseScreen();

    // config
    #define FW_MAX_RAYS    30                   // max n rays in each shot
    #define FW_N_KEEP      6                    // n shots to keep then erase
    #define FW_GRAV        (0.2*tft.SCALESZ)    // gravity vel change each iteration, pixels/FLOW_DT/FLOW_DT
    #define FW_VEL         (4*tft.SCALESZ)      // fw velocity, pixels/FLOW_DT
    #define FW_FLOW_DT     2                    // one ray drawing iteration, msec
    #define FW_SHOW_DT     (60*1000)            // show duration, millis()
    #define FW_SHOT_DT     (300)                // max time between shots, msec
    #define FW_SHOOT_COL   DKGRAY               // shoot color

    // counting for FW_N_KEEP
    int n_show = 0;

    // show lasts for FW_SHOW_DT or user does anything
    SCoord tap;
    bool ctrl, shift;
    while (millis() - start_m < FW_SHOW_DT
                        && readCalTouch(tap) == TT_NONE && tft.getChar(&ctrl, &shift) == CHAR_NONE) {

        // shoot upwards from random ground point at random angle and speed
        float shoot_px = 100*tft.SCALESZ + random(600*tft.SCALESZ);     // previous ground x
        float shoot_py = 9*BUILD_H/10;                                  // previous ground y
        float shoot_a = deg2rad (80 + random(20));                      // angle CCW from right
        float shoot_v0 = ((7*tft.SCALESZ) + random(3*tft.SCALESZ))*0.5; // velocity
        float shoot_vx = shoot_v0 * cosf(shoot_a);                      // Vx
        float shoot_vy = -shoot_v0 * sinf(shoot_a);                     // Vy upwards
        while (shoot_vy < 0 && shoot_py > 30) {                         // peak but insure well below top
            shoot_vy += FW_GRAV/7;                                      // slower looks much better
            float x = shoot_px + shoot_vx;
            float y = shoot_py + shoot_vy;
            if (x >= 0 && x < BUILD_W && y >= 0 && y < BUILD_H) {
                tft.drawLineRaw (roundf(shoot_px), roundf(shoot_py), roundf(x), roundf(y), 1, FW_SHOOT_COL);
                shoot_px = x;
                shoot_py = y;
                wdDelay(4);                                             // again, slower looks better
            } else
                break;
        }

        // draw rays outward from center, keep each previous point to connect the dots
        float px[FW_MAX_RAYS];
        float py[FW_MAX_RAYS];
        int n_rays = FW_MAX_RAYS/2 + random(FW_MAX_RAYS/2);

        // starting posiiton of each ray is where shot exploded
        float x = shoot_px;
        float y = shoot_py;
        for (int i = 0; i < n_rays; i++) {
            px[i] = x;
            py[i] = y;
        }

        // set max radius squared
        int maxr2 = 100*tft.SCALESZ+random(100*tft.SCALESZ);
        maxr2 *= maxr2;

        // init velocity change due to gravity
        float vg = 0;

        // point size
        int pr = random(4) == 0 ? tft.SCALESZ : 0;

        // random segment color or whole rays?
        bool rand_seg_col = random(10) < 3;
        bool rand_ray_col = random(10) < 3;
        uint16_t hue0 = rcolor();
        uint16_t cols[FW_MAX_RAYS];
        for (int i = 0; i < n_rays; i++)
            cols[i] = rand_ray_col ? rcolor() : hue0;

        // repeat until hit edge or max radius
        bool done = false;
        while(!done) {
            // add next expanding segment to each ray
            for (int i = 0; i < n_rays; i++) {
                float a = i*2*M_PIF/n_rays;
                float vx = FW_VEL * cosf(a);
                float vy = FW_VEL * sinf(a) + vg;
                x = px[i] + vx;
                y = py[i] + vy;
                if (x >= 0 && x < BUILD_W && y >= 0 && y < BUILD_H
                                        && (x-px[0])*(x-px[0]) + (y-py[0])*(y-py[0]) < maxr2) {
                    uint16_t col = rand_seg_col ? rcolor() : cols[i];
                    tft.drawLineRaw (roundf(px[i]), roundf(py[i]), roundf(x), roundf(y), 1, col);
                    if (pr > 0)
                        tft.fillCircleRaw (roundf(x), roundf(y), pr, RA8875_WHITE);
                    px[i] = x;
                    py[i] = y;
                    wdDelay(FW_FLOW_DT);
                } else
                    done = true;
            }
            vg += FW_GRAV;
        }
        wdDelay(random(FW_SHOT_DT));
        if (++n_show == FW_N_KEEP) {
            eraseScreen();
            n_show = 0;
        }
    }

    // resume
    initScreen();
}



/* NCC-1701 Enterprise easter egg for Star Trek Day (Sep 8)
 */

#define ENT_C           BRGRAY          // Enterprise colour - light grey

#define ENT_W 17
#define ENT_H 50
static const uint8_t enterprise[ENT_W*ENT_H] PROGMEM = {
 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x7c, 0x00, 0x00, 0x00, 0x00, 0x00,
 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xc0, 0xff, 0x03, 0x00, 0x00, 0x00, 0x00,
 0x00, 0x00, 0x00, 0xf0, 0xff, 0xff, 0xff, 0xff, 0x0f, 0x00, 0xf8, 0xff, 0x1f, 0x00, 0x00, 0x00, 0x00,
 0x00, 0x00, 0x80, 0xff, 0xff, 0xff, 0xff, 0xff, 0x1f, 0x00, 0xfe, 0xff, 0x7f, 0x00, 0x00, 0x00, 0x00,
 0x00, 0x00, 0xe0, 0xff, 0xff, 0xff, 0xff, 0xff, 0x3f, 0x80, 0xff, 0xff, 0xff, 0x01, 0x00, 0x00, 0x00,
 0x00, 0x00, 0xe0, 0xff, 0xff, 0xff, 0xff, 0xff, 0x7f, 0xc0, 0xff, 0xff, 0xff, 0x07, 0x00, 0x00, 0x00,
 0x00, 0x00, 0xe0, 0xff, 0xff, 0xff, 0xff, 0xff, 0x3f, 0xf0, 0xff, 0xff, 0xff, 0x0f, 0x00, 0x00, 0x00,
 0x00, 0x00, 0x80, 0xff, 0xff, 0xff, 0xff, 0xff, 0x1f, 0xf8, 0xff, 0xff, 0xff, 0x1f, 0x00, 0x00, 0x00,
 0x00, 0x00, 0x00, 0xf0, 0xff, 0xff, 0xff, 0xff, 0x0f, 0xfc, 0xff, 0xff, 0xff, 0x3f, 0x00, 0x00, 0x00,
 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xfc, 0x01, 0x00, 0xfc, 0xff, 0xff, 0xff, 0x7f, 0x00, 0x00, 0x00,
 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xfc, 0x00, 0x00, 0xfe, 0xff, 0xff, 0xff, 0x7f, 0x00, 0x00, 0x00,
 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xfe, 0x00, 0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0x00, 0x00, 0x00,
 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x7f, 0x00, 0x80, 0xff, 0xff, 0xff, 0xff, 0xff, 0x01, 0x00, 0x00,
 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x3f, 0x00, 0x80, 0xff, 0xff, 0xff, 0xff, 0xff, 0x01, 0x00, 0x00,
 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x3f, 0x00, 0xc0, 0xff, 0xff, 0xff, 0xff, 0xff, 0x03, 0x00, 0x00,
 0x00, 0x00, 0x00, 0x00, 0x00, 0xc0, 0x1f, 0x00, 0xc0, 0xff, 0xff, 0xff, 0xff, 0xff, 0x03, 0x00, 0x00,
 0x00, 0x00, 0x00, 0x00, 0x00, 0xc0, 0x0f, 0x1f, 0xe0, 0xff, 0xff, 0xff, 0xff, 0xff, 0x07, 0x00, 0x00,
 0x00, 0x00, 0x00, 0x00, 0x00, 0xe0, 0xe7, 0x7f, 0xe0, 0xff, 0xff, 0xff, 0xff, 0xff, 0x07, 0x00, 0x00,
 0x00, 0x00, 0x00, 0x00, 0x00, 0xf0, 0xf7, 0xff, 0xe1, 0xff, 0xff, 0xff, 0xff, 0xff, 0x07, 0x00, 0x00,
 0x00, 0x00, 0x00, 0x00, 0x00, 0xf0, 0xff, 0xff, 0xe3, 0xff, 0xff, 0xff, 0xff, 0xff, 0x0f, 0x00, 0x00,
 0x00, 0x00, 0x00, 0x00, 0x00, 0xf8, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x0f, 0x00, 0x00,
 0x00, 0x00, 0x00, 0x00, 0xf8, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x1f, 0x00, 0x00,
 0x00, 0x00, 0x00, 0x80, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x1f, 0x00, 0x00,
 0x00, 0x00, 0x00, 0xf0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x1f, 0x00, 0x00,
 0x00, 0x00, 0x00, 0xf8, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x1f, 0x00, 0x00,
 0x00, 0x00, 0x00, 0xf8, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x1f, 0x00, 0x00,
 0x00, 0x00, 0x00, 0xf0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x1f, 0x00, 0x00,
 0x00, 0x00, 0x00, 0x80, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x1f, 0x00, 0x00,
 0x00, 0x00, 0x00, 0x00, 0xf8, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x0f, 0x00, 0x00,
 0x00, 0x00, 0x00, 0x00, 0x00, 0xf8, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x0f, 0x00, 0x00,
 0x00, 0x00, 0x00, 0x00, 0x00, 0xf0, 0xff, 0xff, 0xe3, 0xff, 0xff, 0xff, 0xff, 0xff, 0x07, 0x00, 0x00,
 0x00, 0x00, 0x00, 0x00, 0x00, 0xf0, 0xf7, 0xff, 0xe1, 0xff, 0xff, 0xff, 0xff, 0xff, 0x07, 0x00, 0x00,
 0x00, 0x00, 0x00, 0x00, 0x00, 0xe0, 0xe7, 0x7f, 0xe0, 0xff, 0xff, 0xff, 0xff, 0xff, 0x07, 0x00, 0x00,
 0x00, 0x00, 0x00, 0x00, 0x00, 0xc0, 0x0f, 0x1f, 0xc0, 0xff, 0xff, 0xff, 0xff, 0xff, 0x07, 0x00, 0x00,
 0x00, 0x00, 0x00, 0x00, 0x00, 0xc0, 0x1f, 0x00, 0xc0, 0xff, 0xff, 0xff, 0xff, 0xff, 0x03, 0x00, 0x00,
 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x3f, 0x00, 0xc0, 0xff, 0xff, 0xff, 0xff, 0xff, 0x03, 0x00, 0x00,
 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x3f, 0x00, 0x80, 0xff, 0xff, 0xff, 0xff, 0xff, 0x01, 0x00, 0x00,
 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x7f, 0x00, 0x80, 0xff, 0xff, 0xff, 0xff, 0xff, 0x01, 0x00, 0x00,
 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xfe, 0x00, 0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0x00, 0x00, 0x00,
 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xfc, 0x00, 0x00, 0xfe, 0xff, 0xff, 0xff, 0xff, 0x00, 0x00, 0x00,
 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xfc, 0x01, 0x00, 0xfc, 0xff, 0xff, 0xff, 0x7f, 0x00, 0x00, 0x00,
 0x00, 0x00, 0x00, 0xf0, 0xff, 0xff, 0xff, 0xff, 0x0f, 0xfc, 0xff, 0xff, 0xff, 0x3f, 0x00, 0x00, 0x00,
 0x00, 0x00, 0x80, 0xff, 0xff, 0xff, 0xff, 0xff, 0x1f, 0xf8, 0xff, 0xff, 0xff, 0x1f, 0x00, 0x00, 0x00,
 0x00, 0x00, 0xe0, 0xff, 0xff, 0xff, 0xff, 0xff, 0x3f, 0xf0, 0xff, 0xff, 0xff, 0x0f, 0x00, 0x00, 0x00,
 0x00, 0x00, 0xe0, 0xff, 0xff, 0xff, 0xff, 0xff, 0x7f, 0xc0, 0xff, 0xff, 0xff, 0x07, 0x00, 0x00, 0x00,
 0x00, 0x00, 0xe0, 0xff, 0xff, 0xff, 0xff, 0xff, 0x3f, 0x80, 0xff, 0xff, 0xff, 0x03, 0x00, 0x00, 0x00,
 0x00, 0x00, 0x80, 0xff, 0xff, 0xff, 0xff, 0xff, 0x1f, 0x00, 0xfe, 0xff, 0xff, 0x00, 0x00, 0x00, 0x00,
 0x00, 0x00, 0x00, 0xf0, 0xff, 0xff, 0xff, 0xff, 0x0f, 0x00, 0xf8, 0xff, 0x3f, 0x00, 0x00, 0x00, 0x00,
 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xe0, 0xff, 0x07, 0x00, 0x00, 0x00, 0x00,
 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x7c, 0x00, 0x00, 0x00, 0x00, 0x00,
};

#define ENT_WPIX        (ENT_W*8)
#define ENT_HPIX        (ENT_H)

SBox ent_b = {0, 0, ENT_WPIX, ENT_HPIX};

static void drawEntBox(void)
{
    for (uint16_t sr = 0; sr < ENT_HPIX; sr++) {
        for (uint16_t sc = 0; sc < ENT_W; sc++) {
            uint16_t mask = pgm_read_byte(&enterprise[sr*ENT_W+sc]);
            for (uint16_t bc = 0; bc < 8; bc++) {
                uint16_t sx = tft.SCALESZ*ent_b.x + 8*sc + bc;
                uint16_t sy = tft.SCALESZ*ent_b.y + sr;
                if (mask & (1<<bc))
                    tft.drawPixelRaw (sx, sy, ENT_C);
            }
        }
    }
}

static void eraseEntBox(const SBox &s)
{
#if defined(_IS_ESP8266)
    for (uint16_t sr = 0; sr < ENT_HPIX; sr++) {
        for (uint16_t sc = 0; sc < ENT_W; sc++) {
            for (uint16_t bc = 0; bc < 8; bc++) {
                uint16_t sx = s.x + 8*sc + bc;
                uint16_t sy = s.y + sr;
                SCoord ss = {sx, sy};
                drawMapCoord(ss);
            }
        }
    }
#else
    (void) s;
#endif
}

/* draw Enterprise on Star Trek Day (Sep 8)
 */
void drawEnterprise()
{
    time_t t = nowWO() + getTZ (de_tz);
    if (month(t) != 9 || day(t) != 8) {
        ent_b.x = ent_b.y = 0;
        return;
    }
    float hr_frac = hour(t)/23.0F;
    float mn_frac = minute(t)/59.0F;
    SBox s0 = ent_b;
    const uint16_t hw = map_b.w/2;
    const uint16_t hh = map_b.h/2;
    const uint16_t xc = map_b.x + hw;
    const uint16_t yc = map_b.y + hh;
    switch ((MapProjection)map_proj) {
    case MAPP_MERCATOR: {
        uint16_t y_t = map_b.y + 1;
        uint16_t y_b = map_b.y + map_b.h - ENT_HPIX - 1;
        ent_b.y = y_t + hr_frac*(y_b-y_t);
        uint16_t x_l = map_b.x + 1;
        uint16_t x_r = map_b.x + map_b.w - ENT_WPIX - 1;
        ent_b.x = x_l + mn_frac*(x_r-x_l);
        } break;
    case MAPP_ROB: {
        uint16_t tb_border = ENT_HPIX/2;
        uint16_t y_t = map_b.y + tb_border;
        uint16_t y_b = map_b.y + map_b.h - tb_border - ENT_HPIX;
        ent_b.y = y_t + hr_frac*(y_b-y_t);
        uint16_t y_hw;
        if (ent_b.y < yc-ENT_HPIX/2)
            y_hw = hw * RobLat2G (90*(yc - ent_b.y)/hh);
        else
            y_hw = hw * RobLat2G (90*(yc - ent_b.y - ENT_HPIX)/hh);
        uint16_t x_l = xc - y_hw;
        uint16_t x_r = xc + y_hw - ENT_WPIX;
        ent_b.x = x_l + mn_frac*(x_r-x_l);
        } break;
    case MAPP_AZIMUTHAL: {
        uint16_t tb_border = ENT_HPIX/2;
        uint16_t y_t = map_b.y + tb_border;
        uint16_t y_b = map_b.y + map_b.h - tb_border - ENT_HPIX;
        ent_b.y = y_t + hr_frac*(y_b-y_t);
        float y_frac;
        if (ent_b.y < yc-ENT_HPIX/2)
            y_frac = (yc - ent_b.y)/(float)hh;
        else
            y_frac = (ent_b.y + ENT_HPIX - yc)/(float)hh;
        uint16_t ew = hh * sqrtf(1 - y_frac*y_frac);
        uint16_t x_l, x_r;
        if (mn_frac < 0.5F) {
            x_l = xc - hh - ew; x_r = xc - hh + ew - ENT_WPIX;
            ent_b.x = x_l + 2*mn_frac*(x_r-x_l);
        } else {
            x_l = xc + hh - ew; x_r = xc + hh + ew - ENT_WPIX;
            ent_b.x = x_l + 2*(mn_frac-0.5F)*(x_r-x_l);
        }
        } break;
    case MAPP_AZIM1: {
        uint16_t tb_border = ENT_HPIX/2;
        uint16_t y_t = map_b.y + tb_border;
        uint16_t y_b = map_b.y + map_b.h - tb_border - ENT_HPIX;
        ent_b.y = y_t + hr_frac*(y_b-y_t);
        float y_frac;
        if (ent_b.y < yc-ENT_HPIX/2)
            y_frac = (yc - ent_b.y)/(float)hh;
        else
            y_frac = (ent_b.y + ENT_HPIX - yc)/(float)hh;
        uint16_t ew = hw/2 * sqrtf(1 - y_frac*y_frac);
        uint16_t x_l = xc - ew;
        uint16_t x_r = xc + ew - ENT_WPIX;
        ent_b.x = x_l + mn_frac*(x_r-x_l);
        } break;
    default:
        fatalError ("drawEnterprise() map_proj %d", map_proj);
    }
    if (s0.x && (ent_b.x != s0.x || ent_b.y != s0.y))
        eraseEntBox (s0);
    if (overMap (ent_b))
        drawEntBox();
    else
        ent_b.x = 0;
}



#endif // !SANTA_ART_ONLY


/* pictures of santa for each SANTA_PIX. drawn just for HamClock, see getSantaPicture() for how they are packed.
 * N.B. auto size builds compile these once for each size, see the Makefile
 */

#if !defined(_AUTO_SIZE)

#if SANTA_PIX == 1

const uint16_t santa_colors[] PROGMEM = {
    0x0841, 0x00a2, 0x1861, 0x1082, 0x2862, 0x18a3, 0x20a2, 0x3861, 0x5020, 0x28c2, 0x20e3, 0x1125, 0x30e2, 0x4883,
    0x38e2, 0x3103, 0x2924, 0x6841, 0x3902, 0x3124, 0x7821, 0x3943, 0x4123, 0x4921, 0x4143, 0x5103, 0x8841, 0x3965,
    0x4943, 0x58cb, 0x4184, 0x6104, 0x78c1, 0x39c3, 0x8882, 0x8883, 0x39a7, 0x41a5, 0x5183, 0x41c4, 0x49a4, 0x90a3,
    0x59a3, 0xa083, 0x6982, 0x59a5, 0x8105, 0x49e6, 0xc802, 0x49e7, 0x4208, 0x6985, 0xc042, 0x59e4, 0xb863, 0x1273,
    0x59e5, 0xd021, 0x9105, 0x7983, 0x61e4, 0xb0a3, 0xc063, 0x5a23, 0x61e7, 0xc863, 0x71a7, 0x4a48, 0x8186, 0x5247,
    0x5a64, 0x3aab, 0xa145, 0x7224, 0x6a45, 0x42e5, 0x6267, 0x528a, 0xb942, 0x6288, 0xd8c4, 0x22f8, 0x5aaa, 0x81b2,
    0x6aa5, 0x7286, 0x62a9, 0x7287, 0x7a85, 0x8a45, 0x62c9, 0x9a24, 0x72c4, 0xd925, 0x72a9, 0x72c8, 0x6ae9, 0x82a6,
    0x4332, 0x6b25, 0xc9c2, 0xd185, 0xb138, 0x237a, 0xb1e9, 0x6b28, 0x8ac5, 0x82e6, 0x7309, 0xba24, 0x6b2b, 0x8ae7,
    0x8325, 0xe187, 0x8309, 0x8b26, 0x92cb, 0x8b27, 0x9307, 0xa2e5, 0xaa8b, 0x8b65, 0x3bd9, 0x7b6b, 0x8386, 0xd246,
    0x9b26, 0x738e, 0x8b69, 0xf9c6, 0xab07, 0xc2c4, 0x7b8d, 0xd210, 0x9b67, 0xe247, 0xbae7, 0x9388, 0xcac7, 0x9b88,
    0x05ea, 0x93c6, 0xa387, 0x73f0, 0x8bcc, 0x840a, 0x9baa, 0xbb47, 0xdac7, 0x8c26, 0x93eb, 0xdacb, 0x9428, 0xabc8,
    0xc385, 0x8c0e, 0xbaf6, 0xb38c, 0xa408, 0xabe9, 0xa40a, 0xcb6b, 0x9c2d, 0xb409, 0x944f, 0x9c30, 0xc405, 0xac49,
    0xac67, 0x8c72, 0xa489, 0xb44a, 0xc40a, 0x9c8f, 0xac6d, 0xb44e, 0xa48f, 0xacc8, 0xa491, 0xa4cc, 0x9c77, 0xc430,
    0xbc8b, 0xb4ac, 0xd44a, 0xdbef, 0xbcc8, 0xa4ee, 0xbcac, 0xbcad, 0xa4f1, 0xa4f2, 0xb4ee, 0xb479, 0x9518, 0xcd07,
    0xa534, 0x860d, 0xdce7, 0xb531, 0xc549, 0xbd6b, 0xb553, 0xc54e, 0xcd89, 0xb574, 0xd4f5, 0xad96, 0xc58e, 0xbd93,
    0xdd8b, 0xcdb0, 0xd5ea, 0xc5d3, 0xd5ec, 0xc62d, 0xc5b8, 0xcdf2, 0xc5f5, 0xddb4, 0xbe18, 0xc616, 0xd62e, 0xd611,
    0xd5f7, 0xce8d, 0xd635, 0xd671, 0xce5a, 0xe68e, 0xe690, 0xe6ec, 0xd69a, 0xde97, 0xde98, 0xee97, 0xeef1, 0xe750,
    0xdefb, 0xdf3c, 0xefb0, 0xefb2, 0xf795, 0xf77b, 0xf7f5, 0xefbe, 0xfff7,
};
const uint8_t santa_zip[] PROGMEM = {
120,218,237,90,125,92,148,215,149,158,247,188,223,223,58,194,132,8,213,20,195,160,152,42,24,101,141,65,92,98,113,11,
213,194,166,144,76,8,68,103,173,155,13,99,20,165,76,195,146,160,187,117,253,8,97,52,177,113,51,178,81,3,52,126,160,
41,54,91,237,90,5,119,227,22,129,176,113,42,152,58,17,109,72,99,128,36,18,91,205,223,123,238,124,0,243,130,96,34,76,
252,35,135,143,223,240,206,188,239,125,238,57,207,121,206,185,247,98,50,125,107,3,6,119,15,144,53,141,119,9,152,77,
141,92,67,61,220,21,62,169,109,243,180,120,242,224,27,0,195,133,254,89,213,185,184,165,33,189,163,41,174,54,220,81,
226,32,221,155,20,114,101,146,167,211,187,2,142,52,121,58,202,194,139,165,214,211,120,196,72,140,56,175,39,174,205,
219,177,99,118,56,161,212,114,155,122,203,188,93,43,160,246,177,16,190,52,116,245,118,148,117,140,47,119,13,15,7,111,
103,75,3,228,117,172,246,120,178,66,179,168,167,44,14,118,116,53,140,35,121,161,113,83,232,133,116,111,111,89,116,91,
71,215,142,56,195,7,187,60,209,38,168,190,232,204,157,52,46,104,160,54,41,189,35,203,112,49,189,171,161,183,169,190,
126,146,241,179,59,122,188,113,160,37,56,215,87,52,74,99,31,28,104,107,240,54,212,115,6,175,131,183,171,108,210,234,
139,158,56,195,244,197,183,46,214,188,98,53,167,60,94,237,149,96,108,235,3,6,103,77,87,86,125,215,234,197,45,85,16,
202,210,142,60,19,172,238,58,109,155,31,130,50,37,35,193,85,113,178,119,205,226,197,143,37,13,243,56,96,126,176,224,
235,162,129,134,94,79,19,64,83,189,119,71,122,232,59,121,93,93,155,128,203,181,175,119,238,170,133,224,72,104,203,55,
174,223,209,212,187,6,134,97,47,108,248,229,194,85,235,10,102,222,46,24,227,35,224,72,111,89,109,167,167,35,111,72,
244,87,247,156,175,88,107,74,200,88,223,212,64,251,110,228,50,115,115,51,55,246,246,54,90,243,170,214,12,51,30,156,
185,249,95,15,101,175,67,48,220,109,1,129,134,35,70,48,30,111,207,142,97,36,3,108,78,231,43,238,139,222,199,230,44,
94,140,247,205,219,216,86,225,222,227,90,181,175,215,83,43,220,183,49,103,120,44,125,143,36,23,20,100,63,148,188,97,
84,215,76,56,210,18,221,148,103,196,210,208,149,5,80,221,213,160,27,217,11,182,220,93,222,206,165,197,197,133,104,
110,119,121,249,158,85,251,183,252,161,163,173,44,242,169,239,79,29,110,176,13,7,207,108,143,120,232,223,175,221,188,
217,119,6,70,241,73,91,67,147,183,41,41,186,202,64,140,30,143,4,176,235,124,249,250,220,184,65,196,88,178,171,215,91,
59,101,205,166,249,142,146,226,234,190,186,186,147,39,79,30,219,178,223,253,226,79,254,224,54,79,73,138,227,134,27,
12,36,211,253,125,136,164,251,210,65,24,49,97,58,215,120,203,38,53,213,87,25,195,65,36,35,87,140,185,199,110,175,232,
37,41,14,48,125,155,99,219,230,173,167,123,61,155,238,177,206,203,205,180,138,143,54,214,32,146,99,135,87,237,169,57,
221,246,211,7,21,179,57,198,162,131,129,133,223,249,241,143,241,222,51,215,186,47,93,58,184,97,217,136,1,146,90,122,
189,233,155,90,186,58,86,27,245,75,127,171,181,238,149,138,234,165,89,155,106,23,71,150,148,56,28,167,93,155,183,238,
44,56,215,217,150,165,61,120,223,3,98,230,182,66,135,123,175,219,229,218,60,183,216,229,62,85,173,59,21,206,108,81,
82,172,253,104,224,185,133,143,124,231,31,255,227,223,222,248,39,88,182,125,89,210,250,95,253,234,169,81,136,219,226,
105,233,61,210,180,122,136,247,82,18,238,41,119,157,250,235,163,143,19,98,20,23,86,212,213,184,15,111,217,191,115,
247,111,91,43,35,211,211,163,162,98,44,28,216,237,41,75,151,46,159,245,189,249,25,229,53,46,103,38,112,22,78,137,102,
131,143,130,247,126,221,217,243,127,239,111,249,237,139,63,156,208,253,193,167,159,126,250,193,235,35,147,23,170,122,
176,238,86,119,29,25,146,214,121,245,59,54,29,105,41,43,119,58,10,3,204,56,252,194,30,247,91,191,89,240,128,98,142,
212,73,48,68,123,134,53,105,202,36,157,103,56,209,106,219,187,119,30,136,72,24,122,224,17,221,221,255,243,199,151,
254,229,165,31,126,119,89,223,181,107,31,116,119,119,31,28,5,12,97,10,87,221,179,43,119,64,74,49,194,57,142,174,222,
22,203,148,217,203,51,52,0,194,140,99,53,53,238,180,61,53,167,46,158,94,202,137,138,57,74,231,114,221,46,91,12,128,
66,110,195,59,196,148,165,146,137,30,52,37,248,135,63,255,249,233,255,68,44,75,190,11,151,174,93,235,67,60,103,70,
193,82,223,227,153,0,49,37,206,245,229,245,85,254,167,230,150,148,236,121,97,167,215,219,200,223,87,184,54,30,114,
183,21,59,92,123,93,229,133,142,133,41,25,246,114,151,187,162,66,231,20,133,43,47,79,48,115,38,224,232,224,4,104,58,
164,238,192,223,252,243,95,159,254,251,151,182,252,239,202,199,97,123,31,177,238,75,115,124,3,220,26,76,117,207,169,
138,76,83,70,198,122,79,21,0,178,180,162,162,120,235,206,95,252,226,163,206,70,101,241,223,78,140,178,58,82,20,176,
219,18,86,228,229,125,111,106,156,40,114,54,231,218,189,153,34,151,100,51,211,4,59,29,36,8,77,135,38,17,243,206,211,
221,127,252,211,149,43,173,251,54,46,191,116,237,79,221,125,221,36,171,215,188,55,103,206,45,193,128,221,233,122,165,
166,199,243,232,253,75,215,22,150,151,151,239,173,171,217,255,194,225,61,59,87,253,126,183,197,18,53,91,140,34,249,
236,76,137,154,31,35,138,190,218,19,227,76,225,146,36,96,51,56,67,253,24,52,4,188,124,232,225,137,17,255,221,122,252,
120,235,249,43,231,175,188,253,92,118,246,67,179,182,31,60,243,222,253,221,103,54,220,239,175,97,240,187,151,97,168,
217,115,171,189,109,185,155,93,133,133,157,189,53,132,165,47,236,116,215,121,127,253,83,14,53,67,143,177,192,54,183,
61,133,139,137,10,40,25,88,151,162,19,32,122,194,173,125,253,204,251,159,95,191,241,229,103,37,136,228,252,249,214,
243,173,21,217,5,235,10,178,179,159,187,121,115,206,50,214,20,227,116,216,108,14,199,222,11,23,28,37,104,219,6,217,
174,46,111,213,164,172,217,37,132,136,181,245,53,39,235,106,106,158,125,118,179,187,238,84,158,53,133,208,212,156,
107,179,136,22,139,168,244,83,91,34,97,161,233,91,135,189,249,205,196,196,196,159,92,255,178,185,149,128,185,114,124,
107,118,42,86,199,130,236,190,190,101,236,47,43,54,59,138,63,58,247,250,27,111,60,185,243,80,73,73,102,138,69,209,44,
49,49,86,107,130,117,222,19,68,74,31,120,176,106,53,166,66,73,113,161,219,85,110,183,217,38,207,78,176,187,107,156,
53,251,42,56,142,179,153,193,100,86,6,39,235,104,53,238,181,235,105,105,105,137,137,187,111,124,70,176,156,111,221,
154,157,92,176,110,221,186,236,223,92,58,56,113,59,192,203,31,190,243,197,194,136,216,105,83,83,50,115,29,62,223,148,
20,150,148,20,187,119,102,159,236,108,123,140,159,122,223,3,102,91,73,166,22,101,207,152,191,34,43,235,222,123,163,
57,205,30,195,89,215,38,209,68,189,128,147,232,175,210,0,189,58,51,141,160,153,251,249,95,90,209,142,255,107,118,118,
106,65,65,90,242,228,250,44,36,238,51,31,254,60,241,157,39,23,44,152,197,247,179,36,202,209,185,111,115,193,254,23,
127,127,248,202,126,125,118,214,108,11,201,54,162,95,154,226,215,12,244,7,102,9,237,11,70,127,182,220,38,24,38,57,
205,135,230,221,27,205,72,224,109,51,23,206,72,78,158,204,152,76,242,223,201,220,135,187,19,19,103,204,90,48,75,93,
114,238,226,51,190,181,206,46,119,221,177,99,199,86,237,119,239,123,253,7,15,43,230,41,186,62,157,131,76,119,57,146,
67,244,141,59,221,151,40,240,245,58,86,152,145,230,7,179,251,198,213,125,251,142,155,40,138,81,77,192,11,19,35,38,
191,255,78,98,218,204,89,211,126,246,48,228,151,54,55,227,115,163,175,157,170,195,34,187,63,27,165,212,219,184,24,51,
198,162,88,215,102,58,156,86,73,241,147,20,146,44,119,178,192,224,83,9,148,84,95,156,154,231,197,76,140,152,25,17,49,
57,53,59,117,242,187,159,224,229,89,211,62,185,254,151,67,249,165,145,237,207,3,152,179,246,213,213,185,93,155,147,
159,176,151,215,212,185,74,162,192,34,130,56,219,110,33,74,234,159,25,77,155,238,100,41,65,24,147,74,0,205,125,243,
198,151,23,120,33,66,16,34,38,35,146,118,188,56,99,218,180,79,98,143,94,88,84,52,253,232,158,140,204,20,205,238,114,
102,100,46,127,106,98,146,57,38,197,185,119,175,13,189,129,250,101,134,126,249,188,179,101,23,196,18,175,248,224,36,
206,125,243,250,151,55,174,127,254,249,23,95,124,209,254,44,185,60,109,198,180,119,159,136,250,216,97,203,56,80,73,
168,155,97,179,174,72,159,50,69,241,241,216,108,125,60,26,199,150,162,233,49,219,235,98,146,83,9,18,196,130,95,115,
231,254,232,231,187,119,63,251,163,185,115,125,23,22,76,187,247,94,133,33,241,57,251,60,186,96,186,211,30,147,32,42,
190,120,96,227,65,148,148,196,101,236,214,160,48,35,53,213,15,197,247,219,111,254,75,51,48,159,95,93,2,237,69,166,
248,19,57,38,40,113,217,18,44,49,254,132,49,209,156,37,128,98,44,151,195,106,234,240,150,150,92,188,96,214,212,252,
202,231,219,35,33,167,18,76,186,221,146,97,161,163,130,21,150,165,77,99,111,16,59,8,64,114,191,165,166,206,58,112,65,
197,14,233,236,1,136,175,196,48,45,181,114,102,145,101,97,92,183,67,97,102,63,144,65,168,22,126,255,145,121,31,159,3,
83,124,123,101,124,17,186,133,155,64,155,244,59,76,218,219,217,79,139,29,130,36,57,246,85,116,73,229,229,183,161,249,
64,78,105,101,164,191,9,99,195,176,163,5,19,103,38,167,250,51,27,57,156,60,19,181,118,229,81,48,45,169,92,114,185,
249,108,78,81,101,252,240,75,232,241,66,179,178,40,54,246,201,159,197,198,70,60,191,4,224,213,149,166,215,206,98,120,
42,39,53,191,91,84,89,202,153,194,106,112,244,16,192,74,140,11,156,197,236,69,170,34,22,136,60,113,225,68,101,105,78,
120,119,61,17,194,209,163,132,31,248,162,61,135,139,47,90,180,168,232,108,209,137,246,246,210,252,120,8,43,14,19,188,
118,238,237,163,71,115,114,114,74,243,243,243,219,75,75,43,79,180,127,140,118,182,52,62,188,91,228,208,244,187,72,
208,243,139,14,156,56,112,226,194,229,171,87,175,126,134,118,181,249,64,105,126,100,216,247,234,225,208,71,87,63,186,
76,64,92,184,220,124,244,64,101,105,254,162,69,254,117,196,55,113,98,1,241,139,208,226,185,254,70,242,219,35,182,111,
237,46,53,234,238,1,2,236,93,2,6,112,17,161,193,93,225,19,90,210,20,77,162,168,111,252,80,156,86,104,73,101,52,157,
97,248,48,131,1,138,214,67,251,65,80,85,77,164,68,93,214,165,240,98,97,52,73,48,18,131,86,117,154,87,117,45,172,228,
101,128,209,57,77,87,168,208,81,41,65,87,117,1,47,135,81,49,64,85,36,13,88,93,84,116,38,228,13,86,87,105,74,210,37,
24,63,52,20,103,120,54,173,233,50,8,186,174,50,6,144,154,138,141,147,162,107,34,61,46,104,40,6,104,157,53,6,73,151,
53,77,209,141,107,25,138,215,21,26,51,9,77,130,177,15,14,37,170,154,164,131,65,50,64,213,101,26,35,98,12,6,250,68,87,
100,130,69,23,169,177,173,15,20,207,48,58,171,224,100,101,3,75,37,100,10,122,65,147,152,16,56,140,234,195,161,11,130,
56,140,95,40,10,184,175,157,99,56,164,130,199,0,154,170,105,140,49,165,53,134,48,6,57,19,20,54,138,152,226,131,162,
193,48,210,75,49,156,140,225,147,111,23,140,241,17,168,92,10,163,18,166,26,63,201,34,10,193,239,5,2,147,2,224,37,145,
147,252,110,25,78,235,40,78,15,188,9,183,5,132,18,197,33,233,139,50,194,14,13,62,130,244,155,40,137,232,122,154,85,
53,125,192,134,155,59,250,88,215,124,31,82,152,81,93,3,172,4,154,56,212,49,34,160,231,37,26,134,176,215,23,13,65,146,
21,69,209,67,77,160,134,85,106,141,101,245,17,120,221,63,38,80,178,130,176,89,160,141,217,171,0,69,6,86,5,186,159,24,
120,246,17,240,139,34,74,146,172,27,77,30,86,236,112,1,64,7,238,130,17,213,12,11,172,128,245,132,81,85,48,58,70,101,
89,53,56,93,18,15,78,26,8,136,42,112,52,173,14,1,163,133,28,196,18,22,210,44,131,28,224,253,55,141,188,199,66,132,
129,165,229,97,32,19,159,104,254,209,120,96,69,57,116,96,145,198,75,134,16,177,44,66,85,7,146,151,98,37,154,193,135,
136,44,69,251,39,193,154,70,3,195,163,146,170,67,188,71,7,70,18,121,36,134,170,26,124,160,74,2,11,96,100,11,175,51,
146,222,15,134,146,37,255,109,26,11,90,32,231,71,78,34,150,80,74,214,5,99,168,169,64,158,170,234,80,142,18,95,81,164,
12,145,183,73,21,162,121,148,16,141,198,226,9,60,24,121,78,188,56,18,185,135,214,53,69,28,144,210,65,36,213,5,188,76,
135,130,81,200,44,5,32,5,72,6,94,39,183,33,159,88,204,23,70,27,84,28,41,54,72,47,49,224,151,145,201,235,35,41,210,95,
244,19,210,255,84,70,80,6,84,131,70,1,151,66,177,104,60,141,185,167,250,160,152,32,200,2,236,98,216,144,246,51,192,
88,98,16,120,169,209,62,57,27,73,240,53,236,75,252,247,32,14,89,11,205,83,69,230,105,24,160,9,143,205,20,138,23,113,
187,66,168,1,106,80,53,168,144,118,151,162,232,129,164,103,165,254,32,209,188,120,235,218,68,5,111,17,36,69,198,10,
164,25,69,3,39,66,7,4,14,72,237,97,73,217,20,33,216,58,12,16,141,26,124,126,196,133,248,50,200,28,217,55,105,218,87,
195,192,151,238,161,22,148,82,196,161,104,67,89,170,51,148,160,249,229,129,10,56,82,147,176,133,27,105,61,52,140,244,
12,142,177,162,200,228,27,161,201,146,36,137,162,40,8,2,207,243,44,203,10,65,255,179,64,241,33,96,52,81,68,116,154,
160,163,186,40,90,127,8,64,37,149,5,152,145,56,56,130,169,114,0,9,98,225,56,150,65,67,20,28,207,139,253,82,46,17,214,
138,134,9,41,60,182,219,24,101,84,231,65,61,238,168,21,151,29,1,9,15,65,233,195,215,2,169,37,104,196,81,131,220,160,
138,10,230,53,19,192,32,48,200,55,25,59,15,21,19,26,48,46,42,243,85,26,32,86,185,85,124,144,184,65,40,26,221,207,19,
154,11,9,136,202,144,78,8,2,189,6,9,130,206,225,135,240,124,137,160,96,228,175,212,152,81,160,221,202,49,82,191,4,
178,140,236,63,221,101,132,225,188,231,107,160,3,139,46,198,151,40,212,215,235,88,7,137,139,209,130,100,82,0,21,157,
20,31,218,224,58,223,143,134,162,134,57,237,39,41,168,234,157,244,244,180,62,170,177,232,22,141,161,134,200,58,106,
62,77,130,166,98,105,101,2,51,187,179,179,79,101,52,40,72,65,6,72,185,147,56,117,32,219,73,141,195,102,155,20,51,142,
130,96,147,123,103,203,174,17,130,20,152,62,75,52,93,149,137,126,250,115,25,219,122,172,132,28,6,145,68,196,231,147,
49,90,250,221,154,189,193,214,16,121,9,164,6,82,126,105,84,104,127,89,83,25,31,75,168,49,220,65,25,89,240,72,135,161,
177,200,42,92,111,249,243,57,208,79,208,216,123,251,155,244,177,92,14,143,200,94,158,215,48,79,113,117,138,204,208,
100,29,139,126,240,236,83,30,143,173,182,17,28,67,178,7,215,224,64,99,152,40,89,197,221,165,129,77,157,241,217,171,
184,69,42,105,88,118,4,162,190,42,173,162,130,226,14,2,143,139,84,118,188,247,211,164,161,64,84,92,232,242,42,174,
128,101,133,247,183,217,248,183,28,134,29,45,67,93,66,201,192,86,20,76,44,241,136,198,105,193,150,51,76,27,160,32,41,
188,160,170,130,192,225,106,0,112,171,128,96,161,53,144,117,210,143,133,121,239,87,196,190,80,192,31,130,131,52,62,
12,30,217,211,164,207,187,141,229,245,216,34,1,31,22,78,161,136,79,104,70,17,177,157,38,77,187,34,208,225,68,130,36,
64,13,197,255,50,18,112,124,89,81,7,119,74,116,120,183,200,41,150,165,201,230,12,233,230,251,251,121,77,85,68,142,
134,112,239,213,99,111,174,7,80,32,2,89,18,121,150,65,112,212,55,113,104,128,92,161,73,91,141,255,242,4,62,8,212,93,
115,190,244,173,153,76,166,255,7,0,91,40,242,
};

#elif SANTA_PIX == 2

const uint16_t santa_colors[] PROGMEM = {
    0x0862, 0x1861, 0x1882, 0x18a3, 0x20a2, 0x2882, 0x3062, 0x28c2, 0x20e3, 0x28e2, 0x4082, 0x5841, 0x6021, 0x4882,
    0x2903, 0x3102, 0x38e2, 0x1184, 0x3124, 0x7041, 0x3923, 0x40e7, 0x7841, 0x4123, 0x3165, 0x68a3, 0x3964, 0x7083,
    0x4943, 0x60e3, 0x4164, 0x3187, 0x3985, 0x4963, 0x9062, 0x8883, 0x5945, 0x60cd, 0x5183, 0x9862, 0x49a4, 0x41c6,
    0x80e4, 0x7923, 0x51c4, 0x90c4, 0x8105, 0x6983, 0x49e6, 0xb842, 0xc022, 0x59c4, 0x5204, 0xa8a3, 0x5206, 0x9105,
    0x61e4, 0xb0a3, 0xc063, 0xc843, 0x4a64, 0x5a24, 0xd062, 0x4a49, 0x6225, 0x910c, 0x5248, 0x9166, 0x2a93, 0x90f3,
    0x7224, 0x81c7, 0x6265, 0x5a68, 0x1ad7, 0x91c4, 0x6a48, 0xc8e4, 0x6a84, 0x6288, 0x7265, 0xd0e4, 0x5aa9, 0xc143,
    0x81cf, 0x7a65, 0x0c27, 0x9223, 0xd905, 0x72a7, 0x8285, 0x6ae5, 0x7ac4, 0xb9c4, 0x4af2, 0x9265, 0x7ac6, 0x6ae9,
    0xd946, 0xb225, 0x3b56, 0xba23, 0x8ac6, 0x632d, 0x6b2b, 0xca04, 0xe187, 0x2bb9, 0x92e6, 0xc209, 0x8346, 0x7b67,
    0x8b27, 0xb999, 0x7b4a, 0x8365, 0xd9e7, 0x7b4b, 0xa255, 0x8b49, 0xa306, 0xa2cc, 0x9b27, 0x9348, 0x7b8c, 0xb304,
    0xd267, 0x6c08, 0xbae4, 0x9385, 0xaaeb, 0x9b67, 0x9388, 0xcac5, 0x936b, 0x83ac, 0x7baf, 0x5bd8, 0x9b88, 0x8b8e,
    0x93c6, 0x15aa, 0xe287, 0xcae7, 0xa388, 0x9be6, 0x8c09, 0x9bca, 0xa3c8, 0xc348, 0x8c0d, 0xb3c5, 0xabc8, 0xcb65,
    0x8c0e, 0xd2ee, 0x9c48, 0xcaba, 0xbbc9, 0xa447, 0x8452, 0xa42a, 0x9c2d, 0xf2cc, 0x6499, 0xac46, 0xdb2d, 0xac29,
    0xb40a, 0xb429, 0xcbe6, 0x9c6f, 0xcbea, 0x9c70, 0xac30, 0x9491, 0xb487, 0xc40c, 0xcc27, 0xa4ab, 0xac8c, 0xb46c,
    0xbc6b, 0xc486, 0xbca7, 0xb4e8, 0xa4d0, 0xd410, 0x6dcf, 0xbcac, 0x8cf9, 0xa4f1, 0xacef, 0xd4a7, 0xa4f4, 0xbced,
    0xb52c, 0xc527, 0xbcef, 0xc529, 0xbd4a, 0xb531, 0xd528, 0xb553, 0xc54e, 0xbd51, 0xadcd, 0xad76, 0xd589, 0xbd93,
    0xd5a9, 0xc592, 0xcd90, 0xcdcc, 0xdd54, 0xc5f1, 0xc5d4, 0xd60a, 0xc5d5, 0xcdd3, 0xd5f1, 0xbe18, 0xd64b, 0xde2b,
    0xd66a, 0xd630, 0xce36, 0xde4e, 0xd635, 0xce59, 0xd674, 0xd676, 0xdecc, 0xd677, 0xe6ad, 0xee35, 0xdf0d, 0xe6d0,
    0xd6ba, 0xdeb8, 0xe6f4, 0xef30, 0xe6f9, 0xef33, 0xe71b, 0xf775, 0xe77d, 0xf7b7, 0xf7b8, 0xfffa,
};
const uint8_t santa_zip[] PROGMEM = {
120,218,237,125,123,92,84,215,189,47,107,239,61,143,61,143,61,92,156,235,24,68,4,204,193,71,208,240,80,3,76,53,92,
114,74,164,137,130,80,110,117,212,91,176,39,136,145,26,139,153,147,222,129,228,212,98,50,214,154,6,35,65,164,30,19,
57,165,128,148,198,26,69,195,185,22,212,24,51,34,71,96,180,29,32,130,193,49,60,138,18,241,17,253,239,254,214,218,123,
134,25,30,27,4,115,34,200,239,83,31,169,195,204,236,239,254,61,190,191,239,111,173,181,61,60,38,109,210,38,109,210,
198,108,72,248,53,105,238,176,20,32,15,84,158,54,9,68,63,87,241,178,151,163,42,123,214,164,199,184,192,82,229,7,174,
210,214,86,110,55,203,39,209,232,115,22,100,177,200,203,219,202,218,219,203,98,39,221,197,97,115,107,162,81,94,111,
77,187,37,182,222,150,50,9,11,239,42,128,131,87,103,141,95,147,205,110,77,241,107,179,198,34,244,164,92,182,216,149,
162,206,2,36,111,234,233,109,107,47,179,150,85,149,183,151,121,69,215,120,61,1,176,148,23,32,84,94,51,52,48,200,210,
153,86,211,147,215,217,83,86,105,201,235,105,183,91,80,121,37,245,4,184,74,121,91,66,150,221,44,226,48,209,157,189,
189,149,126,109,157,149,86,75,138,209,222,94,233,101,51,163,9,238,42,85,200,35,173,205,214,100,171,20,43,49,168,178,
215,102,204,130,95,213,150,20,84,111,47,107,154,216,153,23,33,148,98,47,143,110,179,228,181,91,69,46,20,94,86,110,
183,116,54,245,84,202,205,189,230,20,139,197,110,205,0,34,35,143,158,176,52,173,6,161,182,206,54,155,49,1,170,239,
144,184,160,154,166,242,154,182,178,182,222,222,54,212,100,203,43,76,41,180,198,202,193,133,44,101,19,208,103,230,
206,197,23,220,91,5,124,196,158,231,5,37,70,238,53,84,203,131,98,235,123,123,108,198,224,206,222,202,130,158,50,99,
74,138,217,106,68,40,207,90,29,135,38,160,171,180,69,163,170,30,91,111,79,101,153,197,82,101,129,172,91,110,25,234,
50,17,147,103,179,229,161,38,120,185,221,104,52,27,99,141,70,228,103,173,46,156,136,165,218,175,173,169,170,215,146,
215,107,75,179,84,2,177,111,175,68,245,34,37,6,153,109,22,75,143,173,189,54,5,5,103,84,91,1,24,107,115,225,184,77,
189,98,223,27,40,125,111,27,46,49,54,107,101,172,209,110,55,230,137,150,152,88,171,189,7,242,45,68,142,87,79,123,181,
49,163,185,214,28,44,31,167,180,36,161,74,236,155,163,122,40,47,85,61,149,41,181,237,41,200,102,179,180,87,3,185,31,
146,244,162,74,123,53,56,73,30,66,22,123,115,134,185,176,48,24,81,227,173,23,192,76,45,175,45,1,213,91,188,196,74,
111,141,13,74,81,143,133,170,183,153,205,101,213,246,66,128,165,160,114,168,18,131,130,171,237,205,70,99,158,87,65,
143,181,154,91,93,88,104,48,196,132,47,30,87,200,100,129,100,132,106,236,245,85,34,129,129,154,154,170,218,108,121,
80,122,43,167,117,150,153,83,32,93,4,35,143,88,91,237,144,63,130,98,171,219,237,101,102,107,79,115,225,234,164,24,67,
82,78,230,6,83,118,178,113,220,32,131,144,145,232,105,121,61,246,178,224,161,95,101,172,239,109,175,79,9,238,236,201,
107,106,55,27,51,82,204,101,112,137,150,234,234,224,161,161,4,96,122,218,219,107,227,130,89,150,101,2,211,83,13,153,
153,199,218,106,166,141,15,96,10,170,224,242,122,171,218,203,252,196,69,18,196,152,173,246,60,63,8,164,158,202,216,
148,140,194,188,88,163,95,89,115,181,88,215,131,129,105,175,214,177,172,12,81,76,96,76,76,146,33,117,79,155,109,28,
40,224,56,175,84,245,150,39,116,90,122,172,56,149,198,34,81,237,192,108,179,118,182,91,219,205,193,200,187,189,221,
106,76,169,181,87,103,44,22,187,202,57,201,21,151,46,85,148,150,229,188,225,203,249,6,45,142,51,150,85,214,91,210,30,
123,92,10,106,252,160,239,109,235,109,179,231,89,203,10,210,218,45,193,94,54,177,94,48,216,106,183,23,54,183,67,252,
148,183,55,155,11,107,155,11,189,189,68,129,76,206,201,49,24,74,74,130,75,42,78,218,202,141,105,9,209,209,9,105,105,
9,143,61,46,193,109,77,115,155,58,205,61,61,101,121,214,188,158,54,187,221,175,220,234,39,202,96,108,86,179,49,47,15,
121,181,89,107,99,11,107,171,131,124,252,131,230,138,32,67,201,100,84,82,182,41,167,164,228,243,222,222,232,130,104,
132,16,26,7,121,23,229,245,244,246,148,1,91,175,180,88,141,102,91,187,5,89,42,69,191,181,151,217,222,110,73,201,51,
214,183,215,230,5,198,239,57,150,147,83,96,200,76,142,27,250,82,25,70,155,106,72,74,221,126,172,182,179,205,107,252,
12,74,32,225,218,82,188,160,14,89,237,102,170,172,189,18,55,61,162,242,164,151,185,185,221,94,219,211,94,152,226,31,
230,31,166,203,204,12,207,204,204,177,53,13,21,26,200,92,88,93,109,54,102,149,87,213,52,213,84,61,86,137,69,52,254,
177,72,2,77,143,61,214,220,83,22,91,102,3,116,130,81,112,185,197,79,20,152,158,158,230,12,138,65,148,12,233,12,80,97,
82,51,109,157,115,221,107,12,114,216,27,246,206,206,182,170,242,56,175,132,180,172,130,2,191,71,221,153,140,1,19,84,
80,62,228,59,151,87,77,43,111,175,236,233,237,237,244,170,177,155,205,41,102,187,217,15,161,74,107,181,88,51,32,143,
171,254,218,158,157,157,153,249,134,6,249,135,135,71,173,54,151,89,234,11,230,34,23,76,216,248,212,236,204,244,228,
248,120,195,49,224,199,245,229,85,202,181,107,0,150,81,132,17,66,79,205,159,129,30,189,50,80,133,162,109,67,74,65,
168,188,179,183,173,45,15,164,18,91,66,155,53,197,152,97,174,45,243,242,136,109,174,206,16,251,38,65,59,43,74,51,43,
42,118,100,150,150,214,150,101,164,36,128,185,148,24,132,62,174,50,27,76,153,57,37,165,197,31,188,149,251,121,91,91,
147,165,170,64,181,246,153,23,223,47,48,46,65,15,9,138,116,254,242,245,235,215,47,82,63,66,76,18,64,68,154,219,212,
86,94,35,166,170,249,149,217,237,245,126,160,169,244,180,231,197,102,24,203,98,141,41,200,82,43,42,30,161,160,152,
112,157,103,126,14,148,152,147,189,189,5,105,9,208,11,34,185,35,110,230,36,23,218,155,75,243,243,115,114,115,13,63,
91,181,62,31,112,1,119,137,243,84,77,121,166,104,222,182,101,15,129,11,154,182,97,81,196,250,85,235,95,125,245,213,
245,139,36,143,80,156,174,79,64,53,214,202,30,155,232,88,24,165,88,109,149,157,118,187,45,195,203,171,176,189,7,66,9,
68,146,12,63,241,187,72,201,194,77,169,169,166,156,99,109,61,198,232,4,12,7,183,122,203,246,157,59,119,230,228,228,
231,103,27,130,194,77,57,59,223,91,149,91,186,254,245,183,46,216,32,221,86,249,104,131,95,158,62,117,234,75,220,200,
191,255,142,43,247,174,47,93,181,114,37,198,229,209,1,83,144,230,225,213,214,86,101,55,199,138,137,176,228,42,203,
108,61,205,213,32,31,64,95,216,92,11,76,173,57,195,79,46,126,91,145,204,119,79,242,106,99,30,148,152,166,154,213,128,
71,110,78,118,186,33,38,208,83,22,159,83,90,81,81,138,173,120,213,91,197,165,7,94,127,171,251,2,224,82,30,230,31,155,
150,149,246,242,211,35,119,23,116,241,222,189,191,45,213,243,184,224,80,146,62,146,225,78,77,103,116,121,79,61,96,18,
221,110,137,22,229,81,200,104,179,231,153,43,43,19,128,193,90,11,205,181,205,102,79,157,127,208,204,161,127,6,33,115,
173,221,102,41,40,136,197,37,38,35,62,60,208,147,129,80,226,140,215,123,107,243,43,42,78,130,193,239,7,94,125,175,
184,180,56,255,245,141,161,71,110,253,249,104,160,214,119,241,226,224,180,232,135,192,229,202,157,123,247,94,12,136,
136,116,0,19,49,99,236,169,22,21,244,118,182,117,214,151,89,243,252,176,56,157,101,19,251,62,148,209,10,3,15,99,86,
86,123,115,173,209,119,203,231,103,114,50,11,76,153,201,41,3,145,33,9,132,75,222,82,11,165,183,190,42,75,189,208,88,
80,80,144,22,180,157,120,140,169,190,183,179,4,188,133,0,115,242,228,159,94,253,160,56,63,63,63,247,47,145,27,143,
207,62,191,68,75,204,91,43,67,35,198,229,250,245,59,167,119,168,103,233,49,48,235,87,173,90,26,186,97,76,237,3,104,
141,85,9,157,182,202,222,246,44,16,167,59,109,246,122,84,41,78,97,169,20,43,244,188,181,32,146,196,5,134,133,199,0,
79,11,195,106,64,19,221,159,145,68,37,111,129,28,242,203,28,107,103,39,212,152,151,103,108,141,139,93,236,171,75,53,
196,132,233,88,10,21,212,180,149,150,86,96,103,169,128,95,31,172,122,15,227,82,82,93,243,235,69,179,103,51,26,173,78,
167,213,234,252,125,125,169,145,93,28,218,113,229,202,197,211,31,33,73,196,202,85,96,127,3,239,185,119,231,226,180,
177,49,216,206,158,44,57,80,88,139,197,88,102,111,47,67,245,121,195,228,139,184,218,246,158,158,218,56,68,81,140,12,
133,17,170,182,167,173,205,131,118,241,147,57,219,119,166,155,114,114,50,211,151,127,144,107,133,26,83,85,165,241,
153,49,227,217,109,47,239,226,132,142,7,205,45,207,47,197,152,144,252,114,96,229,207,114,243,243,75,143,89,65,42,47,
207,210,128,105,53,26,93,160,86,23,20,52,108,123,68,8,55,122,126,199,71,31,61,239,129,2,150,46,253,219,61,12,202,189,
59,119,174,124,132,198,164,218,247,90,252,64,156,182,88,237,70,202,210,158,87,223,108,20,167,246,160,146,64,143,92,
155,110,2,170,70,161,176,152,240,168,12,172,6,100,33,30,18,239,45,59,115,178,77,134,244,204,156,226,226,220,223,173,
122,189,164,22,83,146,114,153,231,140,41,207,252,100,234,110,225,85,104,225,150,61,249,165,37,37,37,165,249,57,80,
196,179,245,17,59,179,161,92,151,124,94,91,86,16,167,141,143,151,129,6,163,241,247,103,117,58,95,142,17,69,229,127,
254,248,199,255,250,175,255,228,129,104,146,254,159,198,158,2,176,220,185,121,243,250,216,112,1,185,217,82,5,148,196,
187,178,51,47,184,210,102,131,2,227,145,53,244,160,7,91,84,102,197,201,146,138,146,13,37,165,39,109,149,60,85,75,72,
128,54,153,73,222,14,152,24,194,18,58,219,74,242,115,182,172,91,94,124,96,253,235,31,220,128,50,84,149,197,106,131,
19,94,126,106,234,20,68,113,65,201,56,193,24,194,49,16,217,217,233,38,83,186,105,75,68,68,114,170,41,59,39,31,112,90,
45,243,47,201,247,5,232,100,90,127,13,131,209,25,60,152,208,12,41,220,192,31,255,251,191,255,226,23,63,252,95,63,224,
219,110,168,75,119,136,93,191,126,241,226,233,13,163,199,165,0,88,75,155,165,183,183,183,9,53,129,36,96,44,180,227,
177,176,165,86,44,150,80,124,106,146,79,12,161,106,88,13,200,138,198,84,45,30,210,105,118,106,184,143,46,126,11,112,
215,252,244,244,220,3,144,51,138,15,188,126,228,234,7,205,95,87,21,234,124,131,49,207,13,246,7,11,244,145,225,31,49,
152,76,208,59,135,199,196,196,196,71,61,51,59,112,113,120,140,193,148,95,82,82,97,210,37,153,194,225,243,41,240,22,
196,48,26,78,62,24,19,216,240,243,87,95,253,191,8,253,211,15,127,248,227,147,255,241,199,247,254,248,199,231,176,43,
222,196,144,220,188,126,241,35,108,104,12,229,8,74,145,61,203,220,222,91,153,214,83,105,52,102,20,214,230,81,40,175,
185,90,116,160,5,95,150,49,152,82,211,179,119,126,222,217,153,144,16,11,249,53,59,29,8,73,252,150,61,217,165,56,107,
0,43,169,56,249,193,171,7,138,75,75,243,223,210,47,109,188,250,243,70,153,214,215,199,199,39,206,87,203,56,36,21,20,
3,168,132,5,197,197,197,165,164,24,83,166,76,79,136,245,213,133,37,165,155,42,78,150,166,103,167,50,248,99,52,58,13,
126,173,156,70,131,84,160,155,191,189,126,79,61,231,242,55,191,248,170,46,36,98,249,242,229,63,253,31,4,23,112,20,
240,148,155,167,223,217,240,252,24,194,8,212,105,187,189,146,170,1,106,111,55,167,100,24,107,131,141,9,48,255,172,30,
134,221,49,190,219,129,170,149,215,128,26,80,158,158,157,20,230,25,181,125,103,110,246,158,222,222,207,243,29,165,
151,224,2,140,246,224,231,63,15,157,61,251,77,86,171,213,104,181,193,154,190,218,139,98,210,147,98,194,130,82,22,131,
249,121,123,170,21,82,96,198,172,54,208,144,94,114,178,34,39,12,17,96,180,56,215,161,193,112,249,120,7,250,248,63,
111,222,107,191,250,139,255,247,238,201,255,248,175,255,250,236,245,127,131,215,110,248,104,199,71,115,23,191,252,78,
86,74,237,59,79,191,60,22,96,24,179,205,6,244,191,221,154,65,249,65,5,230,169,125,156,232,160,15,101,20,218,172,64,
213,162,19,178,48,37,217,2,233,34,51,41,80,3,51,122,129,147,144,250,251,193,42,194,73,142,213,182,213,188,243,226,2,
25,160,2,200,248,106,253,253,249,111,139,188,13,184,102,7,178,50,38,144,97,53,50,146,68,16,238,26,52,97,134,156,138,
138,120,184,74,70,70,211,4,152,65,9,227,199,55,239,221,188,114,241,206,111,222,125,247,119,171,222,125,247,127,207,
255,1,188,244,227,143,102,190,243,143,222,222,127,252,227,157,127,252,227,111,127,30,83,103,45,183,216,122,172,214,
158,60,10,122,1,91,117,181,181,185,54,195,139,18,21,97,230,240,84,45,69,26,108,76,89,236,155,110,8,215,241,193,145,
85,211,228,224,36,16,73,31,8,181,183,214,102,171,45,72,144,65,233,197,30,163,245,13,34,30,51,103,75,126,118,122,106,
120,152,63,252,28,163,97,93,62,16,103,92,93,140,41,115,174,23,214,82,104,122,200,246,254,250,245,43,127,253,195,143,
78,159,6,92,214,3,46,207,96,92,46,222,187,137,211,238,63,254,118,231,230,95,254,124,111,199,152,10,18,56,140,185,172,
172,12,22,31,216,65,156,182,54,103,232,124,2,163,166,13,118,147,72,29,126,109,123,54,79,213,124,125,252,253,227,140,
89,70,231,253,68,211,10,32,187,148,84,64,131,12,70,106,47,116,134,144,73,75,75,51,163,56,70,198,98,108,176,219,64,
214,216,2,197,217,148,30,238,143,243,8,197,106,80,191,207,97,253,163,163,189,176,171,12,9,139,199,180,143,238,220,
217,180,105,211,63,95,119,195,5,42,244,29,92,165,113,177,190,126,122,76,14,227,151,7,74,109,138,57,11,58,158,218,88,
223,237,159,31,203,201,204,2,106,95,224,213,255,203,2,133,5,6,251,51,7,85,83,204,88,59,229,217,253,191,205,157,227,
248,103,38,25,242,110,73,9,64,146,157,109,130,218,27,146,108,128,42,156,141,145,57,153,157,186,5,40,29,195,178,152,
179,249,210,201,233,166,236,244,240,64,127,150,239,44,7,48,126,136,32,146,109,135,38,82,51,255,176,233,102,239,31,54,
109,250,209,197,119,223,93,255,59,18,71,208,204,126,12,213,136,120,204,205,43,119,174,220,188,50,22,198,11,145,148,
209,12,212,30,230,159,230,216,192,192,152,240,240,204,212,112,66,237,229,174,162,26,80,216,76,83,230,206,220,183,160,
245,181,10,84,13,100,146,109,83,119,207,193,110,20,181,157,20,165,244,156,124,112,3,131,193,144,148,20,255,204,236,
25,139,3,195,161,14,39,37,165,154,76,153,21,37,91,124,49,41,97,101,44,165,49,229,152,146,2,181,194,7,128,87,244,119,
11,4,1,68,139,222,109,250,95,54,253,245,206,117,112,152,255,35,224,242,204,106,208,211,119,64,65,186,73,92,6,147,152,
43,27,208,24,129,177,246,0,181,95,140,24,76,237,195,5,106,111,67,180,3,147,45,59,179,77,73,233,249,165,185,31,228,
188,183,234,213,247,190,114,80,181,216,167,167,76,157,202,112,218,112,19,92,166,6,72,137,33,29,36,132,176,168,40,82,
125,167,79,137,77,240,38,113,195,198,100,155,82,115,74,42,182,7,202,224,85,148,124,117,106,122,152,150,117,104,177,4,
132,254,151,61,12,44,30,232,159,55,109,186,211,11,184,252,8,226,232,79,127,255,175,127,59,248,198,106,92,144,118,156,
190,142,125,6,67,115,253,230,142,49,106,154,84,108,181,189,189,214,132,85,88,45,10,15,15,195,212,190,166,50,77,104,
117,114,178,147,252,235,173,37,38,67,242,170,117,197,197,239,189,126,170,251,47,54,27,80,53,45,166,106,139,129,168,
233,32,14,248,174,199,144,158,20,30,22,100,132,149,96,41,113,177,65,51,148,82,65,152,243,79,207,9,247,12,79,7,34,11,
169,68,30,61,45,38,76,211,183,136,99,16,127,17,215,223,73,57,251,108,211,166,43,119,46,254,232,55,167,191,250,242,
235,47,191,252,242,216,193,40,95,248,145,185,215,33,177,240,161,116,253,230,197,211,99,213,122,121,106,191,115,67,69,
233,201,182,122,160,246,209,216,166,97,76,76,73,97,241,153,185,144,74,179,75,139,15,64,233,133,223,95,79,92,218,216,
241,235,70,157,214,215,223,199,63,37,150,13,139,215,56,190,109,106,106,82,24,112,181,32,31,173,39,204,222,93,46,61,
44,59,83,131,100,129,171,19,96,10,47,151,123,164,134,185,166,218,135,158,157,33,164,56,247,230,95,55,253,166,215,222,
252,21,96,114,233,204,193,61,123,14,30,188,176,199,11,11,84,124,123,116,7,74,248,77,62,144,70,63,157,195,212,94,151,
148,35,80,251,105,89,32,78,205,217,137,99,39,204,144,105,130,98,91,65,106,239,201,63,173,23,100,146,215,67,95,137,
216,171,227,169,26,171,11,143,113,112,146,120,83,42,166,36,62,129,129,90,183,218,11,137,52,38,19,24,137,135,124,26,
33,36,222,134,64,106,244,11,95,145,84,249,212,244,233,83,126,191,233,203,175,190,188,116,225,194,209,131,71,207,96,
112,190,252,242,194,106,116,241,230,31,161,165,254,232,10,244,2,55,79,95,188,8,129,132,18,174,156,126,254,249,231,
103,162,1,239,51,34,122,199,48,169,160,194,102,194,160,175,51,43,229,13,130,73,50,120,75,231,29,44,171,241,186,154,3,
151,146,234,166,130,95,191,240,28,35,80,18,141,214,63,12,247,188,0,101,190,9,226,72,38,211,5,134,105,250,85,24,228,
111,72,245,133,180,65,10,47,154,59,87,142,70,137,202,251,159,124,118,120,239,75,83,166,79,127,174,247,95,46,28,60,
184,253,224,81,18,70,151,176,157,217,19,124,26,180,239,245,75,67,164,27,160,63,186,120,250,244,14,36,159,118,243,222,
204,143,63,222,48,147,70,46,230,129,222,255,251,103,222,35,2,134,167,246,85,53,32,176,38,99,76,114,179,13,129,178,
170,222,222,99,165,68,39,193,255,115,149,73,170,210,100,2,29,1,211,97,190,190,165,52,39,61,38,60,76,39,211,234,2,253,
153,254,215,141,180,113,192,72,104,190,53,154,230,69,143,206,175,63,185,113,251,238,183,247,239,63,248,182,235,151,
170,151,139,47,92,184,116,225,75,30,148,51,151,46,125,121,233,232,158,164,85,120,36,176,126,229,202,165,47,226,206,
241,206,205,29,207,111,120,254,227,153,224,46,211,50,183,111,223,190,197,97,11,191,232,186,118,251,50,26,222,226,10,
109,88,133,13,142,206,42,200,75,219,3,153,54,16,183,108,40,173,166,233,24,166,176,39,177,122,148,159,187,50,49,23,
171,3,64,238,43,11,226,124,57,204,212,120,112,124,125,81,84,118,106,152,78,19,20,198,234,252,53,253,137,26,169,48,
211,166,209,168,175,48,143,10,150,247,187,90,142,191,249,171,189,199,91,110,63,120,112,43,251,40,164,148,11,128,201,
133,75,95,146,63,143,238,57,250,150,32,125,47,95,191,106,249,111,119,0,187,251,120,3,118,21,248,52,121,12,238,220,
147,192,146,147,147,211,63,248,11,102,86,152,118,66,242,200,205,205,197,191,114,119,58,109,187,195,4,21,54,69,226,29,
27,164,91,28,231,73,9,225,135,166,165,29,35,140,21,191,65,246,206,196,200,244,244,116,94,38,121,131,133,105,51,80,23,
80,144,48,58,58,46,59,198,83,67,121,200,53,184,56,105,6,193,197,181,234,140,114,141,2,186,220,152,168,63,114,100,95,
98,104,226,241,91,15,238,95,219,190,243,2,1,4,12,188,230,204,209,131,239,175,92,206,227,2,127,174,92,186,20,84,187,
43,211,102,206,164,77,7,32,41,226,139,221,146,252,218,178,57,138,231,126,255,251,223,255,60,36,32,226,20,113,24,138,
194,194,163,76,198,122,122,122,234,160,231,15,12,12,3,3,222,21,15,38,80,251,96,221,138,40,99,121,65,150,119,95,114,
90,178,51,159,80,88,144,143,210,83,95,138,120,38,42,60,137,200,36,165,166,240,146,138,138,237,171,241,91,195,219,50,
73,169,254,44,4,147,7,171,211,12,209,213,140,125,197,134,119,107,67,232,190,238,134,150,238,238,186,196,208,227,183,
31,220,254,229,153,75,103,72,36,65,214,189,116,230,204,209,220,165,43,35,28,14,179,126,253,170,235,119,110,94,7,125,
117,230,197,211,209,129,68,140,206,189,113,255,246,159,254,19,11,167,248,87,126,49,9,173,213,81,222,131,4,144,76,171,
161,231,253,52,95,160,246,42,160,246,159,254,182,120,9,47,55,194,180,39,39,221,144,77,40,108,82,82,76,252,234,184,
169,83,99,99,181,32,147,152,178,75,42,114,194,49,85,219,153,204,224,206,215,47,57,144,100,90,232,249,116,98,221,222,
216,166,23,159,222,61,31,90,215,18,26,186,177,174,187,49,116,99,203,253,251,231,114,192,83,32,144,0,150,75,23,206,28,
253,229,202,149,48,43,33,179,53,248,5,250,247,245,43,59,164,138,211,23,63,226,175,245,179,91,45,141,183,91,151,135,
168,2,230,207,154,55,239,153,103,193,39,146,146,83,97,133,5,153,120,230,58,34,104,75,114,84,188,33,59,27,134,125,111,
21,215,18,92,100,158,202,41,83,182,77,221,187,134,16,123,72,163,208,41,7,25,210,129,148,68,17,249,200,24,55,229,169,
197,209,94,44,171,11,75,53,37,105,24,79,144,4,242,87,67,143,233,21,61,77,128,130,97,57,26,209,223,209,10,141,133,151,
239,110,12,109,105,212,131,213,117,159,194,46,115,163,228,18,239,47,0,203,153,131,7,86,174,92,185,72,79,134,142,56,
152,94,199,83,2,229,148,167,55,16,217,4,125,214,213,242,74,104,199,173,55,3,102,205,7,123,110,129,194,197,61,40,208,
55,60,125,32,132,32,7,129,188,6,73,231,0,166,246,111,17,106,95,192,106,130,163,159,158,62,117,138,167,22,26,27,31,
134,20,52,95,67,42,232,71,113,198,140,216,197,139,253,181,148,227,125,98,98,252,241,223,41,207,168,104,40,186,114,
185,195,69,48,169,255,206,150,56,161,53,159,254,76,175,239,62,133,129,217,216,209,18,250,74,215,253,219,197,151,4,59,
122,244,224,47,97,228,184,156,68,210,122,72,49,33,17,191,61,125,241,101,149,66,72,149,159,116,53,36,234,245,199,59,
14,99,80,158,123,97,129,26,121,12,186,216,164,166,183,58,221,180,243,173,229,152,218,31,234,62,105,179,87,149,5,2,
181,79,136,157,51,199,95,199,246,169,7,73,24,151,160,24,79,0,84,235,212,230,145,33,73,199,115,73,218,75,78,187,104,
106,144,93,229,232,59,92,157,35,89,164,223,216,157,168,231,93,102,95,104,195,183,119,191,56,118,230,232,153,11,151,
206,0,46,37,145,145,224,48,80,147,8,42,179,103,255,228,179,172,213,51,251,96,137,140,60,175,215,191,52,239,57,64,229,
133,5,51,6,107,215,81,252,150,204,218,218,146,252,210,210,85,239,17,106,191,113,233,169,238,95,55,134,107,49,179,207,
74,99,251,126,0,251,139,33,60,44,12,36,70,45,235,162,30,25,194,181,206,162,235,118,156,194,40,107,240,136,77,17,162,
175,35,145,164,215,191,221,221,0,177,116,255,90,9,176,23,192,6,144,137,212,235,87,70,70,172,92,25,137,81,153,174,150,
200,103,62,191,129,23,122,95,235,106,12,217,216,145,168,143,156,183,224,5,176,5,79,65,40,172,121,255,253,96,183,118,
196,55,51,159,159,152,159,60,64,40,108,110,238,95,222,2,106,255,102,24,102,175,158,177,222,108,80,144,192,226,101,
201,57,80,137,160,205,131,98,236,202,213,180,134,48,7,74,8,125,247,43,150,92,223,126,150,62,178,91,47,88,99,71,232,
175,110,221,191,1,117,9,178,238,209,163,123,158,154,191,40,98,209,83,17,17,128,202,20,254,123,208,51,73,15,224,125,
185,101,221,219,221,111,235,245,4,150,231,230,77,87,120,48,43,174,125,123,255,155,79,156,95,55,161,166,210,84,234,
144,167,75,215,11,19,208,166,242,95,191,240,130,132,37,44,77,163,133,166,216,91,134,179,75,50,8,42,144,118,125,161,
223,113,189,94,16,35,2,191,175,237,170,84,132,190,241,148,3,152,243,221,111,39,182,220,191,187,119,59,68,209,193,163,
7,121,87,149,76,9,152,218,183,56,136,82,79,167,208,103,45,111,110,236,62,162,215,207,95,240,2,132,209,172,121,79,1,3,
217,182,187,232,196,237,174,215,132,235,154,214,9,43,9,8,46,152,218,151,174,76,44,198,141,97,109,91,103,77,121,150,
131,218,251,98,26,27,20,21,68,249,130,162,100,240,215,121,203,116,110,76,13,77,139,10,215,125,95,171,2,81,128,126,95,
135,3,23,253,190,238,35,161,103,239,222,191,182,115,15,198,197,219,53,141,74,164,106,229,148,169,1,1,179,3,84,159,
116,157,8,133,60,173,95,180,96,222,115,179,230,159,175,219,171,246,64,75,118,239,66,92,81,215,23,194,117,164,117,118,
126,14,1,132,229,233,210,138,210,226,229,250,220,28,66,237,143,125,110,78,243,230,120,17,214,95,11,252,207,63,220,16,
149,154,109,138,241,215,210,152,173,185,225,226,55,87,198,120,124,95,54,3,74,146,19,151,200,141,29,13,161,135,110,
221,191,251,197,234,228,228,133,11,21,74,165,10,180,178,169,83,192,166,6,192,92,41,100,118,64,64,192,135,144,92,234,
58,54,234,67,48,44,231,111,125,123,255,193,223,215,160,133,187,139,144,199,146,134,214,53,66,158,76,43,248,60,191,4,
43,246,249,152,206,172,211,255,212,68,168,125,69,69,190,65,23,228,139,201,171,198,71,11,36,150,97,125,162,210,51,195,
181,184,52,81,238,253,49,162,105,250,251,91,68,138,250,2,41,50,146,36,153,141,137,13,119,31,220,46,142,90,189,122,
225,12,192,37,96,54,70,101,106,64,200,114,130,203,212,179,93,141,235,246,117,65,178,158,53,111,254,252,89,141,141,39,
78,180,222,254,2,113,219,138,230,0,85,108,221,207,19,15,127,31,159,61,192,227,137,60,13,41,245,167,33,1,241,64,237,
211,65,158,134,73,95,78,78,20,158,91,232,40,226,136,211,162,195,195,181,12,25,227,211,3,214,113,120,124,127,184,4,
232,15,181,16,80,0,22,140,204,145,238,243,161,191,106,185,255,224,6,32,35,85,41,149,83,103,79,81,1,48,179,67,160,42,
77,157,186,183,11,96,73,108,105,61,162,15,153,7,140,110,86,75,227,75,179,146,90,187,246,163,181,187,56,15,180,191,
245,11,208,243,147,97,32,28,168,139,207,206,231,229,105,80,167,87,207,154,186,56,90,171,243,9,35,211,225,138,138,204,
100,142,210,104,133,166,113,90,88,146,150,47,243,223,113,241,125,56,92,158,34,129,196,99,66,44,177,177,99,95,232,222,
174,7,15,238,54,60,75,41,85,74,21,128,163,132,220,50,101,202,79,26,111,221,106,57,1,21,250,80,71,164,126,17,118,151,
89,13,93,123,103,161,253,93,159,242,43,31,119,158,43,134,57,150,63,150,85,81,84,42,128,2,11,52,162,132,209,240,203,
209,126,28,116,197,186,64,210,241,84,132,11,50,1,232,222,49,49,90,244,125,187,199,144,129,228,128,37,50,50,4,50,113,
99,98,200,222,150,111,31,60,248,246,86,195,241,189,63,1,59,94,215,122,235,54,70,101,93,232,249,238,67,111,183,68,70,
206,199,238,50,235,108,199,225,167,208,154,214,214,133,91,96,73,74,122,210,137,115,148,99,98,30,4,50,108,56,80,123,
99,74,92,220,226,57,26,137,179,73,96,52,62,62,49,233,111,68,11,163,35,104,123,188,229,143,225,34,125,52,95,255,118,7,
9,35,222,66,34,73,197,110,216,24,250,202,241,70,200,170,247,239,127,251,237,183,119,239,222,189,213,213,120,246,205,
136,208,67,29,87,55,134,214,157,215,135,224,190,104,250,172,151,78,252,84,42,163,26,90,139,147,64,67,3,128,206,57,
175,208,55,21,100,216,176,184,56,32,177,158,174,133,6,47,57,129,233,159,83,101,68,94,115,189,232,199,113,243,130,34,
82,223,177,79,200,48,128,138,224,56,231,59,26,79,37,134,70,172,123,115,239,137,179,103,207,158,216,251,230,207,34,66,
66,223,174,235,184,186,47,20,2,111,163,62,2,187,203,244,249,243,102,192,160,212,243,92,235,46,210,254,237,111,248,
208,169,10,5,193,76,57,12,20,9,6,47,215,114,37,194,32,18,32,215,217,13,162,31,75,88,112,230,61,210,66,18,12,15,139,
195,246,213,117,119,52,156,218,183,49,49,20,44,241,237,35,231,91,186,59,234,214,133,192,75,78,65,162,14,0,70,55,157,
211,5,62,141,23,155,124,1,184,224,119,218,223,176,11,57,119,63,129,60,29,166,9,11,99,181,26,55,209,30,177,32,212,186,
213,158,199,116,243,15,154,17,25,10,14,224,142,74,8,88,164,126,227,169,186,198,150,142,110,108,87,27,235,14,65,135,
73,254,161,227,149,200,144,231,136,45,216,181,25,151,146,79,5,92,62,61,183,153,191,198,57,91,74,179,161,42,249,235,
64,141,101,221,139,47,173,241,215,162,199,213,71,220,129,89,164,63,213,168,119,129,133,128,66,76,31,154,120,104,31,
246,23,189,35,208,34,35,67,91,206,135,132,4,224,70,250,185,121,51,182,22,1,245,71,151,27,8,60,175,29,62,188,144,188,
163,166,36,199,16,6,130,189,78,55,16,22,90,166,69,143,173,143,184,227,50,61,18,50,134,35,181,184,160,2,214,120,181,
174,238,42,72,45,142,255,6,205,243,60,244,13,17,207,46,32,250,130,122,25,6,198,187,245,220,50,252,62,155,139,248,48,
66,201,169,97,90,67,42,104,246,180,143,214,189,243,131,37,141,143,19,75,25,214,97,14,93,37,151,125,234,252,145,68,23,
84,18,59,14,225,63,222,110,57,47,160,85,119,62,244,8,8,54,145,79,237,250,16,195,242,52,110,24,139,94,251,164,245,48,
198,99,225,214,195,124,24,249,102,135,107,80,140,78,171,241,96,124,180,253,5,130,241,3,139,7,82,134,68,54,214,129,79,
156,175,59,114,188,177,209,233,29,137,87,215,133,240,118,168,229,8,252,190,174,241,84,200,241,142,141,145,145,179,22,
172,61,119,120,193,139,18,28,16,75,182,125,120,153,164,91,180,166,136,175,70,88,102,131,69,40,254,48,28,146,15,204,
35,200,99,252,24,154,21,25,217,81,23,26,73,146,237,219,87,207,235,73,142,89,215,178,46,36,66,0,38,228,72,203,213,171,
13,175,172,107,108,73,12,137,4,125,225,133,134,219,66,239,12,173,116,235,57,104,23,209,178,109,135,73,215,136,230,
198,249,176,8,214,196,162,239,185,245,123,20,50,204,108,125,228,213,70,33,177,232,143,92,61,133,145,184,186,206,37,
164,244,161,161,145,135,26,59,14,193,63,204,127,241,197,23,159,94,209,122,91,80,161,160,74,99,64,22,110,229,179,11,
146,207,197,51,63,74,231,63,212,50,199,241,100,146,217,16,69,29,167,4,114,23,114,10,188,227,184,75,217,214,135,190,
125,170,165,187,5,180,40,125,200,11,128,10,66,107,139,174,221,126,159,224,240,90,235,217,221,31,174,241,222,188,251,
67,239,62,125,0,8,138,28,61,118,61,207,104,128,9,8,9,217,216,210,93,183,47,146,143,27,161,56,71,134,70,38,238,59,85,
7,148,174,225,8,65,40,96,237,126,188,226,4,173,40,218,117,249,54,150,231,160,72,239,154,179,109,247,218,221,31,46,
115,209,7,198,125,4,185,84,235,16,152,151,156,191,10,12,238,236,217,134,186,186,186,134,186,134,198,150,171,221,221,
29,45,13,199,247,241,190,19,49,75,253,131,15,247,19,47,89,81,180,117,237,181,175,214,192,32,169,245,240,18,180,100,
235,238,162,53,253,69,37,143,137,97,72,17,128,175,62,100,221,175,14,157,58,143,237,212,145,67,191,122,37,145,143,35,
240,156,136,249,74,104,138,151,9,89,4,252,5,109,190,118,121,225,103,93,192,113,151,109,133,72,66,15,179,68,107,156,
33,51,5,228,167,16,125,63,131,57,73,192,44,213,230,79,127,128,163,102,51,223,2,17,124,208,214,107,151,91,207,110,229,
214,236,42,250,112,33,154,216,199,76,110,54,205,10,152,61,123,17,76,71,22,45,2,53,119,214,212,103,215,134,19,237,100,
243,97,146,77,246,11,173,208,50,16,186,113,41,58,187,107,217,230,221,69,187,188,61,38,182,161,93,112,231,177,237,255,
84,208,145,214,240,137,3,173,37,100,214,129,139,199,66,192,197,251,139,174,179,31,110,222,182,123,247,230,9,127,140,
45,106,224,91,63,180,85,104,1,209,46,129,173,173,40,114,195,133,217,182,245,147,107,173,39,118,239,218,93,180,213,
123,226,159,238,11,85,151,199,101,243,225,101,2,107,107,24,128,11,222,131,186,112,119,87,87,195,225,221,224,43,11,
159,132,51,143,157,184,172,229,221,4,167,144,53,66,162,221,76,226,171,117,215,154,53,107,214,30,110,237,194,206,178,
117,51,51,241,67,136,240,49,7,46,43,120,24,16,193,5,121,47,92,182,108,247,138,53,155,55,111,45,106,221,189,237,92,67,
87,23,36,220,205,11,209,19,112,62,54,250,236,179,247,95,147,99,92,8,28,43,138,86,44,92,6,158,177,230,114,235,214,173,
187,192,182,17,59,220,0,107,47,111,119,53,156,216,186,230,201,56,51,220,3,157,187,118,227,198,23,187,26,26,54,99,219,
186,121,247,86,30,140,134,86,140,199,238,19,13,173,215,96,93,235,221,27,55,26,206,30,222,182,118,225,132,71,197,177,
172,29,45,89,187,173,168,104,91,67,195,54,23,43,58,124,174,1,224,248,6,230,36,119,111,223,184,214,112,246,196,238,
173,107,87,112,79,66,248,188,255,245,223,63,89,38,112,21,102,201,138,115,103,119,125,248,197,23,151,191,250,234,155,
111,190,193,99,163,219,24,143,86,0,164,104,27,32,178,132,67,232,9,57,115,127,255,181,111,238,223,255,230,235,175,255,
142,237,155,111,110,99,199,184,125,251,6,1,227,236,137,195,187,1,142,181,43,150,45,68,227,228,56,179,71,102,220,138,
173,69,103,33,121,92,187,214,218,138,161,0,207,224,177,88,177,108,201,156,190,61,0,30,79,224,195,41,16,183,100,197,
10,140,4,96,49,199,117,93,178,135,199,19,255,224,142,73,40,38,109,210,38,109,210,38,109,210,38,109,210,38,159,247,57,
62,97,193,39,106,73,169,73,32,92,12,163,193,104,228,136,213,200,39,61,198,5,22,5,13,174,162,209,40,52,28,61,137,70,
159,179,208,156,154,146,226,221,234,26,217,164,187,56,97,81,209,72,174,81,107,52,82,78,163,158,76,47,196,240,210,19,
90,163,162,1,21,141,18,142,196,144,35,234,137,121,222,167,200,149,210,28,28,95,167,210,104,56,28,66,10,188,153,146,
86,61,1,9,6,49,112,114,144,92,69,137,132,144,70,162,196,33,164,81,145,236,194,209,172,102,130,227,130,221,132,82,104,
36,18,209,156,193,96,48,24,14,123,140,138,197,184,112,19,60,195,32,169,130,242,144,192,149,114,26,169,72,137,161,148,
80,130,36,196,87,84,52,167,225,212,26,37,53,161,157,5,216,8,11,126,0,225,33,226,0,20,5,133,8,131,161,97,248,114,132,
157,7,126,120,162,134,18,98,149,20,190,251,26,149,68,140,145,80,74,181,84,133,61,10,226,135,207,47,26,53,240,59,86,
173,154,128,62,131,111,54,68,7,171,192,151,9,7,12,195,126,253,161,246,22,35,9,39,148,103,53,31,74,184,78,99,218,59,1,
123,1,196,114,12,98,249,123,15,165,87,141,75,204,144,220,30,209,74,146,107,53,156,80,170,225,63,224,191,52,204,4,140,
33,124,210,50,4,15,248,1,185,92,136,12,177,18,3,21,139,47,209,10,33,146,88,64,115,220,134,145,232,177,206,114,28,14,
18,226,0,248,12,42,165,84,163,16,185,78,33,128,228,208,35,9,161,164,25,151,204,14,159,158,73,139,93,168,7,14,11,90,
65,112,81,241,33,130,143,139,164,134,126,53,113,23,138,82,8,176,112,18,106,28,62,239,83,202,49,148,90,36,1,192,49,95,
106,194,90,212,248,138,201,181,194,137,6,82,118,40,40,145,224,48,12,246,48,71,81,146,141,43,100,176,158,6,196,157,83,
136,36,0,74,173,146,113,60,177,119,196,5,108,27,100,52,67,199,18,226,245,5,78,227,72,189,4,25,41,61,126,158,247,41,
133,44,192,146,47,47,17,193,14,255,59,11,55,95,37,220,124,32,176,184,51,148,32,209,132,68,164,23,169,186,15,25,78,58,
62,128,129,231,164,193,229,65,89,101,196,69,18,68,82,11,239,43,172,16,34,50,141,168,12,231,0,70,201,56,216,29,49,122,
60,136,175,176,219,77,198,240,245,148,211,40,68,247,118,81,10,33,42,24,248,33,71,136,136,202,112,78,56,56,23,88,30,
127,65,147,81,210,30,124,203,11,191,73,33,68,164,52,39,65,226,61,50,129,66,72,29,96,82,52,76,239,232,106,156,82,197,
141,135,56,98,52,106,104,235,20,66,96,112,36,48,196,24,41,46,72,56,119,82,180,243,254,115,172,88,241,165,101,174,241,
163,145,80,212,184,216,67,70,194,129,227,85,0,14,195,3,170,163,168,147,51,60,30,44,110,166,89,39,91,19,41,49,244,248,
10,32,87,7,144,210,194,151,38,196,29,190,187,152,60,201,56,174,83,45,119,189,224,161,218,65,202,205,93,20,227,231,
121,159,184,219,129,27,47,5,124,228,42,62,95,80,82,53,61,60,48,50,90,202,186,92,178,123,246,197,209,66,131,4,227,100,
186,66,249,122,92,158,247,73,81,192,58,135,78,115,140,140,113,20,92,199,5,72,16,206,149,244,8,74,12,167,116,189,232,
190,15,129,19,59,105,5,105,43,149,172,59,44,163,8,35,68,75,100,18,234,209,207,250,148,112,98,208,144,156,4,59,11,164,
22,44,149,56,195,131,193,53,71,84,136,101,212,253,106,12,254,81,39,77,134,199,180,40,21,156,102,112,123,200,66,4,199,
29,201,184,71,221,109,98,17,9,19,18,181,136,20,132,24,124,239,37,114,65,82,225,41,172,74,211,239,88,144,1,138,19,231,
238,4,96,248,73,133,20,174,53,140,84,169,25,218,36,232,97,190,191,68,161,126,244,249,154,82,144,46,144,27,230,77,225,
144,90,141,154,215,82,36,156,67,114,26,230,1,104,180,196,245,90,149,4,14,9,180,143,42,53,167,17,183,135,200,47,140,
91,194,126,84,178,13,131,195,129,83,18,17,81,84,57,112,48,18,0,143,114,222,157,97,182,127,185,215,24,149,18,195,193,
169,85,10,185,148,21,7,230,33,174,206,253,51,136,56,252,8,202,15,165,226,24,66,72,165,12,14,106,122,56,6,67,66,95,
214,247,253,101,12,37,242,188,79,214,237,27,43,89,153,132,193,30,163,214,12,231,46,15,129,11,221,255,189,56,102,172,
138,1,79,210,57,76,237,57,90,142,229,15,241,72,226,239,140,26,135,145,220,153,82,149,210,193,30,48,2,99,14,247,234,
140,127,14,71,208,112,136,56,94,204,80,15,135,139,139,3,114,18,102,44,193,4,29,172,28,138,139,18,151,73,66,237,129,
174,137,167,173,190,30,198,173,240,114,253,206,100,162,0,17,86,57,16,0,18,65,224,49,242,17,33,163,24,97,19,192,19,31,
21,229,230,55,99,10,38,44,47,145,1,133,74,173,81,171,9,203,31,38,157,59,128,225,24,137,82,53,72,150,196,110,194,200,
134,42,190,64,223,200,211,92,144,84,61,18,96,56,25,61,252,243,62,129,118,65,221,0,247,242,112,39,134,99,26,178,48,
130,116,72,0,198,18,60,142,107,209,28,67,177,78,110,175,116,87,73,8,36,82,209,56,161,121,38,7,47,83,137,69,144,76,
206,58,224,151,211,195,44,8,128,219,195,96,202,76,245,137,231,130,183,141,37,146,240,237,151,3,204,152,18,57,230,159,
12,43,234,51,253,169,26,201,78,50,184,90,9,11,144,168,149,34,158,0,244,69,34,195,192,65,60,137,249,9,200,17,248,139,
9,156,96,208,251,78,75,240,73,175,188,128,161,96,104,146,250,221,133,138,49,8,20,180,132,118,172,171,80,57,51,57,38,
50,244,200,85,18,53,166,106,18,25,192,193,169,88,169,84,52,171,98,4,213,74,156,96,40,90,52,177,80,36,153,170,105,153,
122,8,37,19,83,110,185,83,216,225,56,181,132,44,44,114,253,94,212,88,156,5,190,169,10,143,204,37,206,59,138,63,75,
116,45,1,37,113,43,50,10,41,30,38,194,115,41,165,242,97,43,13,135,17,225,31,23,69,139,190,150,230,57,129,12,17,42,73,
13,150,23,225,195,36,46,111,162,100,250,225,50,150,244,66,201,8,197,85,186,80,123,150,230,134,91,244,71,185,71,138,
90,33,35,238,50,178,218,139,134,226,98,18,156,155,212,125,179,3,193,111,41,37,55,200,183,193,171,71,228,253,40,16,
237,238,202,156,100,44,207,251,196,152,40,249,225,158,212,169,173,138,151,56,228,94,100,225,98,56,236,46,140,114,68,
200,8,183,145,18,178,148,82,80,139,9,221,192,207,180,150,11,99,88,138,76,148,224,155,80,131,230,23,208,55,184,1,62,
230,254,205,198,214,39,209,206,55,113,58,165,90,172,56,226,83,122,221,111,52,92,26,9,14,217,200,232,26,65,128,86,58,
250,37,132,245,63,23,18,134,169,15,134,6,23,25,165,72,242,28,200,113,233,254,169,111,76,202,176,163,230,51,168,175,
248,171,229,131,82,123,92,97,25,89,63,182,166,166,28,47,69,18,149,8,17,145,57,98,132,83,72,16,213,183,202,5,223,228,
126,119,150,255,103,200,42,12,55,180,231,210,170,65,112,81,105,30,161,195,112,130,236,170,225,133,56,71,215,67,247,
59,62,19,238,163,98,16,6,43,16,58,140,153,68,41,202,93,177,22,32,220,72,185,107,27,195,12,148,20,112,181,193,185,159,
166,70,220,18,17,73,149,213,140,93,241,235,251,8,39,24,238,138,89,95,81,66,131,248,73,223,135,11,110,164,118,142,149,
135,112,25,200,33,128,61,219,7,158,160,32,65,126,237,223,35,226,128,16,79,155,131,148,51,53,213,55,143,121,4,129,212,
7,140,122,48,106,47,138,9,121,149,163,78,51,244,32,55,17,232,138,210,249,166,42,60,166,164,120,181,143,99,101,84,95,
101,98,6,112,199,97,150,29,246,211,130,29,5,201,253,206,140,117,45,189,243,67,212,10,165,171,99,58,48,17,39,167,142,
196,59,224,38,170,229,18,172,103,131,201,5,1,147,100,13,137,144,219,81,159,120,49,144,161,80,212,48,117,84,49,8,153,
118,142,242,198,78,237,134,82,97,49,131,228,49,81,12,39,12,112,78,69,213,125,252,163,232,187,116,226,18,12,203,235,
129,146,254,183,18,209,212,67,235,219,131,125,37,53,221,223,139,72,44,226,126,108,116,235,69,6,161,246,14,76,148,35,
17,75,4,159,167,92,195,91,233,38,128,16,121,92,42,176,12,156,126,233,209,31,63,64,73,134,234,214,213,253,47,68,137,
123,96,165,18,110,114,255,84,131,168,145,220,139,126,212,94,253,16,152,56,51,17,229,42,178,114,253,182,155,225,74,33,
147,227,170,135,132,133,84,163,164,161,82,25,43,194,172,251,51,5,24,112,56,232,31,227,246,188,79,74,170,84,208,35,
156,36,186,50,123,5,65,70,34,31,33,46,10,170,95,34,28,80,76,112,36,201,89,57,241,103,122,180,145,143,164,195,220,169,
1,157,190,75,241,99,89,25,54,9,152,148,16,6,210,240,246,25,229,98,125,143,43,116,127,59,140,9,78,165,82,81,1,86,217,
39,233,203,249,32,17,214,152,14,230,14,88,251,18,162,28,30,124,59,186,89,162,84,51,122,195,101,17,155,26,231,206,126,
169,148,152,154,252,51,126,176,137,82,193,98,195,40,186,15,121,164,180,64,98,145,68,33,246,81,76,159,12,133,53,21,25,
45,35,213,94,61,152,36,132,88,149,179,103,28,229,222,34,154,27,61,44,106,5,190,80,169,84,194,48,78,93,154,56,12,131,
13,59,145,132,184,19,65,68,65,208,81,169,84,154,193,249,51,212,105,137,184,102,143,17,116,208,88,136,29,28,76,172,
116,240,81,27,26,243,26,66,102,212,168,40,228,248,90,251,215,85,142,149,203,164,18,64,170,47,142,28,79,115,164,37,82,
0,81,61,200,164,15,241,250,27,55,204,61,226,20,112,185,228,70,18,44,0,24,181,116,204,68,115,100,250,198,200,77,197,
15,56,101,253,93,72,201,135,21,31,77,106,28,68,130,83,201,6,191,106,169,128,137,74,206,208,108,127,65,31,139,45,252,
182,50,190,19,132,18,72,210,19,237,88,158,44,149,125,87,123,54,153,81,5,146,64,172,251,55,79,192,188,41,50,13,230,
131,9,226,72,14,35,12,128,106,232,15,81,8,152,128,43,32,73,63,98,67,158,242,73,120,21,14,33,34,9,72,201,139,104,135,
108,161,254,206,22,221,246,159,118,143,80,9,67,131,168,70,3,124,218,17,65,148,72,243,43,96,226,170,207,244,107,220,
33,114,84,188,146,68,212,70,120,42,27,227,244,245,239,112,163,25,162,31,58,247,10,147,150,1,234,16,59,216,35,71,128,
214,136,197,170,220,229,137,54,125,190,235,58,178,160,157,185,21,143,44,93,215,227,208,50,250,59,94,228,247,144,198,
177,3,38,40,124,235,68,73,164,110,115,82,138,98,212,35,157,103,81,125,179,77,149,235,128,158,233,243,195,255,238,231,
125,202,71,145,118,7,150,120,134,87,17,92,150,180,49,35,226,247,28,145,236,92,72,172,156,234,55,191,255,190,246,6,61,
60,139,225,232,1,73,67,73,56,43,231,146,102,70,254,182,42,153,139,148,235,150,52,48,31,255,222,86,75,82,138,135,118,
24,217,0,233,89,130,111,45,76,249,250,70,101,162,68,205,177,88,71,72,251,42,18,111,36,21,185,49,88,76,36,190,191,173,
100,146,135,15,164,193,170,148,20,151,80,137,179,149,163,20,34,14,163,98,128,184,224,249,17,172,208,16,116,106,232,
140,113,239,227,254,188,79,118,108,195,223,255,238,64,26,84,146,96,240,189,165,112,207,66,86,164,72,216,97,38,195,56,
22,25,50,132,87,242,253,57,73,117,178,126,207,214,162,190,207,179,80,198,140,10,86,61,96,19,46,81,202,57,90,34,199,
91,13,149,114,149,104,37,98,84,66,204,209,142,165,147,216,229,36,30,143,141,33,201,88,97,193,19,86,53,33,187,100,229,
45,204,213,241,124,120,224,0,12,102,203,50,214,133,209,240,242,60,194,93,2,97,41,72,242,88,109,76,29,115,32,41,40,9,
209,235,85,100,231,24,134,4,13,148,49,88,242,255,147,38,82,233,56,80,131,114,222,152,199,241,120,154,49,7,18,67,228,
73,136,28,6,235,5,244,160,9,221,101,21,62,94,222,64,99,126,43,20,101,34,62,162,199,114,99,203,88,3,9,60,133,37,237,
159,204,69,85,145,12,177,133,129,12,184,240,170,110,7,24,180,250,241,220,170,75,169,198,84,138,96,210,5,239,64,130,2,
92,193,49,211,115,93,8,160,114,155,208,67,220,226,167,175,185,136,179,212,227,185,177,123,108,153,151,172,33,81,242,
67,12,114,201,194,166,51,205,224,220,158,132,45,214,82,198,193,70,203,81,43,84,142,165,38,128,7,121,152,154,212,65,
80,153,33,87,20,225,108,162,164,198,201,243,62,71,175,128,75,200,113,24,12,207,60,40,149,163,246,178,46,155,42,153,1,
141,42,51,158,118,136,141,42,225,194,3,163,32,8,229,50,190,12,57,101,1,248,139,146,198,153,85,53,176,243,67,82,137,
199,184,217,218,62,186,12,67,242,41,34,103,70,96,63,113,174,176,36,127,33,32,13,166,171,161,113,117,48,226,168,244,
239,62,80,165,164,72,243,238,194,239,119,39,141,36,61,222,143,206,123,216,72,34,27,85,29,139,251,248,5,106,120,7,0,
37,100,43,16,165,21,24,17,36,85,73,198,247,97,60,244,195,0,3,59,59,104,167,10,197,7,161,148,113,166,18,26,159,9,38,
72,214,136,26,239,103,20,209,35,102,119,106,76,109,193,193,132,85,88,56,86,24,178,131,198,81,103,240,46,109,102,28,
159,195,51,196,78,5,81,76,100,2,165,133,36,194,18,186,130,83,147,132,52,207,110,17,3,231,14,50,19,230,24,197,97,92,6,
47,44,165,132,227,88,224,79,37,40,108,28,150,22,88,210,238,244,75,36,19,233,68,206,161,215,8,113,120,121,63,25,40,
179,66,118,149,99,181,155,44,18,87,96,210,207,77,236,231,207,225,13,24,74,97,204,204,47,215,0,241,13,180,19,26,159,
87,36,117,197,69,138,253,6,151,49,149,156,27,167,135,87,61,228,130,117,254,128,11,160,31,100,89,2,205,57,89,137,204,
5,23,15,124,64,39,63,52,194,196,118,194,31,99,75,11,34,43,192,193,244,85,93,158,165,16,92,228,2,46,52,104,248,220,
195,109,16,28,215,184,112,60,46,16,33,18,7,227,227,105,10,203,15,161,101,120,215,54,222,73,231,178,192,218,195,227,
201,193,69,37,244,128,142,191,0,32,10,28,96,112,52,54,235,92,242,198,13,88,224,63,17,115,46,22,172,157,184,40,201,
249,120,8,239,186,144,146,77,253,112,168,188,251,174,126,14,22,90,83,19,63,130,96,2,196,18,126,207,231,93,8,27,88,
253,197,226,241,251,160,203,100,84,82,250,201,56,99,158,118,238,35,115,44,7,19,91,119,200,76,120,79,65,125,171,69,7,
110,205,29,8,16,167,82,224,229,145,30,19,255,16,117,188,165,150,95,64,137,119,226,114,152,215,169,185,129,144,240,
155,251,105,154,162,158,140,231,125,178,142,171,30,176,72,89,216,218,163,82,176,176,0,149,118,108,238,127,82,12,13,
216,15,69,232,63,1,131,161,5,56,158,200,231,125,98,150,134,151,149,202,249,37,220,194,170,228,201,135,92,78,62,239,
115,210,38,109,210,38,237,187,183,255,15,68,95,111,54,
};

#elif SANTA_PIX == 3

const uint16_t santa_colors[] PROGMEM = {
    0x0841, 0x1861, 0x1082, 0x2081, 0x10c3, 0x20a2, 0x2882, 0x18c3, 0x20c2, 0x3082, 0x4062, 0x28e2, 0x4862, 0x5062,
    0x2903, 0x6041, 0x3102, 0x40e3, 0x7041, 0x6082, 0x3923, 0x3145, 0x3943, 0x7842, 0x2966, 0x4143, 0x8042, 0x5103,
    0x0a44, 0x3985, 0x4963, 0x4184, 0x6104, 0x41a4, 0x80a3, 0x68ad, 0x9862, 0x78e4, 0x41c6, 0xa062, 0x90a3, 0x6963,
    0x59a4, 0x90c3, 0x612c, 0x3245, 0x12c5, 0x51c5, 0x49e6, 0x59a6, 0x8123, 0xb843, 0xc822, 0x5204, 0xb083, 0x0345,
    0x9104, 0x4229, 0x61e4, 0x1a55, 0xc063, 0x4a28, 0x9125, 0x6205, 0x5a26, 0x8966, 0x6a04, 0x5247, 0x5a47, 0x81c4,
    0x81a7, 0x5a65, 0xb125, 0x6285, 0x7245, 0x6a66, 0xd0e4, 0x3ab3, 0x5aa9, 0xc143, 0x6a88, 0x7268, 0xd8e4, 0x8263,
    0xc145, 0xb1a3, 0x62a9, 0x9a05, 0x5acb, 0x7a86, 0x8249, 0x8285, 0xc167, 0x9a08, 0x72e5, 0x6b07, 0x99b4, 0xd946,
    0x7ac7, 0x6aea, 0xc1e4, 0x7b05, 0x6b0b, 0x82e6, 0x8ac6, 0xa996, 0x7309, 0x2b99, 0xe187, 0x9ac6, 0x8b07, 0xa2c4,
    0x24a9, 0x9306, 0x7b2d, 0x7b4b, 0xda06, 0xc284, 0x9327, 0x8b65, 0x8b48, 0x7b6c, 0xb9d9, 0x9b27, 0x8388, 0x3bf9,
    0x8b87, 0x738f, 0xab24, 0x932c, 0xda29, 0xca87, 0x838a, 0x9388, 0x93a6, 0x83ac, 0xa367, 0xc2e7, 0xa385, 0x9b88,
    0x9bc5, 0x83ce, 0x1daa, 0xcb06, 0xa3a8, 0xa3c8, 0x9bcb, 0xc348, 0x9c07, 0x8c0d, 0x9bea, 0x8410, 0xb3c5, 0xabc8,
    0xcb65, 0xa406, 0xdaec, 0xabe9, 0x8c2f, 0xbba9, 0x942d, 0xcaba, 0xac09, 0xbbad, 0xac46, 0xb409, 0xcbc6, 0xac47,
    0x9c6a, 0x8c72, 0xd38c, 0xac4b, 0xb3b6, 0xb44b, 0xcc26, 0x9c8f, 0xb46a, 0x8498, 0xbc4a, 0x9c90, 0xa48e, 0xaca9,
    0xb46c, 0xb4a7, 0x9cb2, 0xb4ac, 0xbc8c, 0xdbf0, 0xa4d1, 0xd487, 0x9cf4, 0xbd07, 0xccc7, 0xacf0, 0xacf1, 0xb52b,
    0xc493, 0xbd0d, 0xb510, 0xc4f1, 0xd528, 0xc568, 0xb553, 0xbd52, 0xc56f, 0xd589, 0xd56d, 0xb596, 0xa5ba, 0xc592,
    0xcdcc, 0xc5cf, 0xd5ca, 0xc5b3, 0xc5b4, 0xcdd0, 0xd609, 0xd595, 0xde2a, 0xde2b, 0xce14, 0xd612, 0xce15, 0xc618,
    0xce16, 0xe5f5, 0xde8b, 0xd656, 0xe6a9, 0xe68d, 0xde90, 0xe68e, 0xdecc, 0xd677, 0xde92, 0xd69a, 0xde97, 0xdf0d,
    0xe6ef, 0xdeb8, 0xeef0, 0xdefb, 0xe6f9, 0xef33, 0xf755, 0xe75c, 0xf793, 0xf797, 0xf7ba,
};
const uint8_t santa_zip[] PROGMEM = {
120,218,237,125,123,64,84,247,181,46,191,153,217,51,123,102,152,13,85,192,96,175,160,30,5,131,231,94,77,64,110,228,
96,244,128,109,234,163,104,77,36,161,180,182,74,68,106,18,123,56,52,62,74,106,18,163,66,130,156,96,18,76,137,129,112,
108,136,205,241,42,30,37,18,83,18,196,84,107,152,80,15,9,67,44,16,164,78,141,16,81,148,104,210,63,239,183,126,123,
207,11,102,96,70,25,107,100,126,45,74,120,140,176,191,189,214,250,214,183,30,59,40,40,112,2,39,112,2,39,112,2,39,112,
2,39,112,2,39,112,70,226,48,38,255,201,2,151,226,182,133,232,112,171,132,63,139,187,54,5,64,186,13,209,145,255,204,
179,30,103,44,219,106,206,10,96,116,251,65,148,22,46,219,145,213,186,105,78,151,37,47,0,209,109,136,81,103,163,196,
33,50,91,59,91,59,75,103,6,48,186,253,120,2,43,32,39,87,209,107,206,178,244,117,86,167,7,32,186,205,32,42,62,12,72,
36,115,127,69,177,213,82,32,84,91,205,121,82,224,170,220,110,92,174,191,130,5,73,93,125,214,222,206,202,24,118,60,64,
24,110,195,100,40,187,191,39,134,181,246,29,183,146,147,99,157,214,234,84,22,20,72,144,110,19,136,186,200,201,177,57,
125,125,253,141,141,125,230,82,139,185,58,155,109,178,118,22,8,176,173,64,130,116,91,104,4,172,177,191,152,5,205,233,
233,171,238,235,239,235,44,45,53,87,154,251,26,27,173,102,24,83,90,103,128,125,251,39,174,84,144,89,52,246,204,241,
242,242,178,212,190,190,52,64,100,158,217,216,15,7,87,109,169,46,176,244,89,173,157,32,120,199,205,169,1,140,252,129,
81,181,117,19,232,179,181,58,198,107,67,170,238,235,233,233,71,194,90,7,140,42,44,230,210,212,84,179,181,199,90,202,
230,116,86,7,168,157,63,156,156,212,218,211,21,147,102,109,240,62,185,97,19,58,251,251,59,75,25,8,131,165,218,218,97,
46,13,103,51,97,71,233,236,120,64,104,24,225,19,211,37,59,57,107,67,159,185,213,82,16,206,124,48,189,190,190,227,19,
216,156,254,190,134,153,5,13,13,32,116,204,106,109,40,104,237,53,7,178,216,145,61,66,3,57,185,58,107,67,86,167,47,26,
1,225,90,108,109,237,236,217,84,215,103,45,96,225,91,251,45,233,44,188,195,210,208,139,87,154,192,236,246,25,56,55,
107,67,49,20,251,173,125,121,21,189,240,79,190,104,4,225,105,96,128,72,88,205,253,253,125,125,157,135,25,236,176,186,
160,160,161,178,218,220,81,57,95,34,0,89,246,225,0,72,35,16,137,26,123,98,40,195,233,65,24,65,52,57,108,245,58,144,
128,39,116,85,72,173,16,21,192,188,251,251,26,153,100,181,148,86,159,204,203,171,236,168,148,141,168,194,108,169,9,
96,52,2,245,158,186,254,86,38,117,89,143,91,137,43,80,72,74,247,86,35,16,74,251,250,1,237,241,153,12,239,244,21,179,
195,125,13,121,149,121,192,168,217,194,137,97,76,71,67,115,64,20,186,153,19,222,24,195,229,208,126,107,127,29,52,130,
2,139,5,102,20,14,53,39,28,145,201,59,23,197,82,205,125,72,134,230,48,214,215,223,153,142,152,84,154,94,80,144,149,
154,90,105,46,32,79,215,208,124,178,102,66,0,163,155,137,67,224,217,164,180,89,171,225,168,58,11,178,204,213,13,61,
135,139,185,171,139,233,44,240,238,210,50,169,212,210,9,65,129,245,245,89,122,250,123,27,178,82,243,10,10,242,82,83,
243,74,37,212,42,58,106,78,174,13,64,116,83,174,174,180,191,43,38,6,50,142,212,74,26,65,169,165,186,212,10,141,192,
218,201,216,97,139,247,212,174,148,236,175,177,207,106,233,235,168,76,101,194,252,181,5,149,213,169,233,5,233,44,175,
163,185,166,102,126,0,163,155,35,220,230,254,214,158,62,192,1,39,85,61,7,58,78,122,186,25,40,85,51,102,105,240,90,
199,97,169,150,78,124,87,103,131,181,121,45,249,53,113,107,103,111,111,1,64,106,232,109,174,217,58,95,8,92,102,79,68,
192,187,47,77,183,246,247,67,182,97,141,184,196,189,22,51,204,96,2,234,220,121,172,180,195,7,29,135,53,88,172,189,
150,74,115,111,135,196,185,92,87,103,111,13,252,221,201,142,147,91,231,7,130,145,59,116,88,154,47,32,201,26,1,131,38,
154,85,211,220,137,194,28,210,35,75,250,241,94,139,28,142,152,151,206,174,179,161,32,171,192,2,180,137,37,246,90,154,
11,10,10,42,107,106,214,74,129,30,187,1,135,103,139,172,162,175,194,7,29,39,219,218,105,110,12,207,238,239,171,22,38,
172,133,236,38,176,106,88,84,111,115,193,76,158,128,122,165,126,179,153,213,150,142,134,60,56,183,106,112,246,57,214,
230,142,154,9,233,91,107,42,231,27,67,69,81,12,160,228,124,169,242,172,117,40,218,120,173,135,210,61,14,133,219,108,
233,239,239,234,235,235,2,79,232,171,174,76,175,172,172,169,182,158,228,129,5,53,186,14,175,146,27,54,161,166,163,
215,2,214,141,242,158,212,218,219,208,92,32,132,206,221,90,179,174,168,164,48,55,39,99,169,16,64,201,94,151,171,179,
90,139,37,232,161,130,151,205,112,93,141,49,248,30,75,193,113,210,8,90,33,92,91,75,43,27,242,242,10,58,58,100,25,167,
160,179,185,198,187,18,5,155,9,144,58,0,82,105,94,103,175,229,100,229,162,204,117,235,114,51,215,21,21,173,123,119,
94,126,254,250,140,128,49,177,198,58,238,228,172,13,200,248,173,222,234,161,108,78,107,127,127,43,116,156,60,86,208,
11,95,7,49,200,146,87,64,26,129,165,163,146,94,66,178,192,32,188,21,133,230,3,36,120,72,250,163,114,237,132,164,164,
168,168,40,99,198,250,117,235,132,140,162,162,194,93,230,195,115,216,104,79,115,200,201,101,91,45,89,199,251,112,201,
189,37,187,76,40,232,236,239,163,6,30,208,186,158,130,236,158,222,134,249,200,63,83,231,87,54,240,134,145,106,36,160,
222,39,73,28,164,222,222,142,154,165,146,200,4,209,104,20,88,74,78,102,206,186,245,69,69,69,39,187,122,90,239,98,163,
216,205,81,70,98,238,175,139,233,236,44,149,82,173,157,149,62,20,109,216,4,210,8,144,13,29,239,235,4,92,230,130,9,89,
5,164,228,164,231,65,55,8,239,56,121,178,210,123,234,204,221,93,111,243,86,137,25,137,205,49,81,12,77,89,136,147,153,
147,147,83,211,213,211,24,164,27,173,32,177,77,253,155,168,173,205,218,41,235,161,86,31,138,220,28,225,60,228,159,51,
139,251,122,205,36,227,48,54,33,125,109,101,111,245,204,44,136,57,150,14,144,103,95,94,43,124,237,201,142,222,35,229,
37,249,153,25,139,102,235,4,49,44,46,9,39,99,213,198,151,106,44,173,199,85,42,54,90,121,66,69,63,186,67,26,251,142,
119,82,119,40,72,29,201,108,204,167,4,169,211,130,30,145,6,107,111,229,124,206,19,250,173,29,149,5,233,149,39,59,58,
160,17,136,62,188,208,140,109,229,135,246,31,221,255,222,123,251,27,139,202,202,215,69,79,152,48,99,198,188,249,233,
217,197,21,199,143,55,54,30,174,8,31,117,24,177,138,77,114,91,155,181,191,107,19,130,125,67,39,153,17,74,63,48,134,
236,214,9,222,191,78,129,133,234,174,13,189,125,165,92,35,104,236,180,154,41,253,236,104,174,244,77,35,96,37,85,251,
203,11,83,138,246,239,47,154,157,178,255,208,161,247,144,48,229,101,101,103,167,165,165,101,103,111,218,84,156,61,10,
205,168,149,218,218,208,187,91,109,69,220,175,158,80,221,80,106,109,156,211,200,49,58,110,142,241,33,140,152,59,59,
42,73,35,176,132,83,74,219,139,2,234,218,74,148,20,160,17,8,130,15,50,1,139,138,138,139,10,99,235,202,203,203,215,
239,223,191,255,80,51,10,75,197,155,54,81,157,86,10,143,73,141,25,133,209,136,165,247,244,109,2,80,150,212,82,4,251,
60,102,70,135,104,31,105,214,16,223,44,213,190,56,187,2,75,135,165,52,43,175,180,154,188,100,107,71,115,115,214,204,
181,53,39,79,174,90,184,48,37,41,105,238,108,239,155,33,193,19,140,97,249,56,133,37,0,170,185,191,191,71,218,84,28,
195,229,138,81,42,9,161,240,217,135,138,66,49,19,250,250,204,197,18,250,218,38,84,118,242,158,169,98,111,75,63,242,
17,178,154,173,152,70,73,47,69,125,239,120,47,116,28,41,44,46,99,215,145,162,242,162,162,130,117,200,63,163,189,189,
190,128,40,52,46,55,7,132,59,55,191,168,252,100,79,79,103,80,218,40,111,38,22,168,207,3,122,104,76,31,53,194,91,26,
10,64,210,172,86,115,170,100,246,177,175,77,88,219,12,145,160,32,171,178,180,21,233,77,101,122,82,102,198,154,220,20,
136,4,25,143,196,21,21,22,110,171,46,150,188,122,61,81,146,102,188,180,49,99,213,210,181,104,57,177,180,118,117,181,
86,84,100,143,110,140,168,145,135,234,159,21,253,189,165,5,150,230,62,144,110,102,161,190,54,69,176,243,222,189,8,68,
154,123,155,79,202,26,1,75,138,12,139,138,100,36,18,64,35,64,2,218,217,211,24,163,243,226,231,121,169,230,100,179,
185,166,178,96,83,113,113,113,197,225,186,198,198,186,186,226,240,209,46,1,161,103,170,49,155,74,63,121,210,252,206,
62,164,55,19,80,35,232,181,214,164,11,132,80,218,113,201,7,144,122,123,251,250,122,79,110,53,66,89,131,72,0,165,96,
97,38,206,58,200,110,72,64,91,131,60,36,55,204,17,106,216,70,139,181,167,167,171,181,177,162,162,120,66,76,26,81,185,
138,59,147,204,121,237,251,73,179,110,181,30,239,167,58,106,63,250,218,186,58,43,75,225,99,106,160,181,81,229,147,
229,117,54,52,120,127,19,11,178,220,54,63,44,50,44,34,130,17,76,97,16,9,82,82,22,102,174,217,248,146,165,213,172,115,
139,17,19,231,102,100,100,44,154,107,36,160,82,142,116,246,16,70,199,15,215,253,56,120,86,42,97,84,92,156,198,238,56,
77,39,40,166,209,187,32,203,234,234,210,72,84,56,94,138,58,106,127,95,1,75,131,144,83,90,201,203,211,51,73,175,99,
102,239,245,80,135,72,112,232,189,67,135,246,87,149,108,157,203,132,168,185,32,117,75,215,22,84,31,63,110,110,60,94,
60,80,18,37,84,66,51,114,193,225,10,115,243,215,175,95,147,185,174,4,62,17,16,153,15,215,213,133,164,236,216,64,8,21,
23,223,81,189,12,44,173,21,247,28,50,200,98,47,49,234,235,239,106,236,193,0,201,76,115,95,191,21,253,239,189,213,89,
5,89,121,121,13,224,209,92,46,240,69,15,197,215,207,221,9,124,202,145,215,20,125,144,82,117,232,80,249,214,121,75,
215,166,167,43,233,103,113,246,0,159,197,24,114,210,185,57,249,249,69,252,236,220,243,220,115,85,132,81,23,55,163,
226,144,164,29,15,126,63,175,18,24,173,184,163,48,202,182,182,198,208,72,137,151,243,242,44,157,176,233,60,78,237,
112,232,25,105,148,251,218,10,82,215,214,84,150,34,37,97,22,244,181,249,48,122,15,145,160,188,40,39,178,168,188,188,
40,170,72,78,64,187,74,243,178,211,98,194,195,195,99,112,4,87,132,210,186,250,123,78,230,230,22,2,159,170,170,170,
157,47,63,190,236,185,61,85,39,59,1,81,227,241,186,186,249,193,33,33,99,198,221,251,230,230,127,223,154,121,103,96,
20,195,117,44,169,181,19,50,65,167,217,107,214,204,132,60,179,220,215,214,213,103,177,82,231,213,76,104,214,121,232,
153,202,163,158,132,142,154,230,173,190,184,186,200,200,200,48,163,144,91,82,88,136,244,179,124,63,37,160,119,101,
115,145,192,137,21,40,103,198,162,134,142,230,19,85,101,85,128,104,219,174,242,39,54,62,183,108,217,227,111,236,231,
24,193,140,234,194,66,191,3,140,190,183,251,193,241,191,220,205,238,140,250,92,235,28,114,114,86,200,4,168,46,248,48,
248,198,194,75,81,87,16,96,66,16,220,42,103,66,179,222,106,237,232,203,155,137,198,182,106,168,109,91,125,138,5,92,
36,136,204,207,207,69,254,89,88,88,120,178,167,175,43,104,78,118,26,115,130,70,154,181,113,219,182,157,59,119,150,21,
230,231,174,90,42,69,113,51,42,124,110,101,238,161,55,86,62,190,101,203,27,39,45,100,70,135,235,10,162,194,162,103,
222,51,102,28,206,247,86,143,44,70,255,8,193,130,34,71,122,103,87,26,109,6,73,47,64,117,193,167,214,104,146,218,44,
240,116,213,125,29,114,251,65,43,244,130,210,202,130,202,102,52,77,173,245,181,105,74,48,26,147,114,50,51,23,102,188,
244,82,131,217,210,213,211,117,56,59,59,156,174,73,244,34,142,77,25,106,14,11,147,162,146,214,149,193,189,149,65,132,
32,197,103,207,175,150,61,116,240,208,158,231,183,108,217,114,236,235,79,91,91,91,27,15,215,45,141,139,138,6,173,251,
209,68,128,52,150,141,36,64,250,251,126,240,208,15,238,191,181,40,197,200,83,89,253,173,21,40,44,48,193,226,203,244,
156,92,87,128,102,109,169,236,232,235,229,189,213,115,122,65,188,33,135,2,162,181,146,228,227,175,194,36,105,233,75,
47,173,90,155,183,169,152,210,207,86,36,160,75,95,226,102,83,146,155,153,18,23,25,170,38,129,85,92,3,23,119,72,62,
248,251,96,213,202,149,47,31,60,84,181,231,229,45,91,206,92,58,245,167,86,212,32,234,54,71,197,205,227,212,123,83,
246,60,245,8,90,208,196,31,172,92,185,242,241,149,43,31,154,200,110,105,125,174,145,81,23,1,21,7,82,169,229,163,154,
220,158,15,47,144,101,233,180,84,166,215,116,88,40,93,133,191,108,110,94,187,181,6,138,219,124,132,43,209,23,209,58,
136,109,173,49,91,44,230,227,165,197,21,155,136,203,33,1,93,154,185,16,216,24,213,54,95,215,216,211,111,46,42,1,57,
71,137,8,135,99,244,242,227,143,23,2,163,170,61,111,108,249,213,51,75,18,254,252,245,103,239,30,206,9,141,140,158,
153,138,147,189,105,68,82,88,250,183,245,247,255,224,33,66,232,113,96,180,242,161,224,91,1,146,82,159,107,236,71,246,
9,100,44,212,247,129,190,52,12,149,162,46,20,227,131,127,66,123,72,71,41,248,92,53,70,240,210,160,135,54,76,152,176,
182,166,185,121,125,17,98,70,110,230,82,111,229,80,240,128,147,86,158,129,30,62,92,172,22,99,178,138,139,11,138,73,
179,86,78,196,162,141,235,241,195,246,156,44,169,178,65,36,159,151,183,60,190,243,96,85,89,89,249,206,178,231,150,37,
36,52,253,237,216,79,78,213,27,67,195,232,132,134,166,166,134,222,188,99,98,143,156,62,123,118,217,74,126,30,127,156,
163,244,3,237,173,224,9,141,188,143,167,223,130,189,19,40,44,148,66,16,149,64,188,161,133,178,236,78,95,98,146,84,64,
154,117,30,105,214,217,86,234,107,99,81,41,235,118,30,65,48,95,247,246,210,252,194,252,53,121,225,67,94,37,5,3,68,28,
11,135,8,174,234,71,99,35,87,229,241,4,180,152,25,231,42,161,104,125,102,74,23,48,58,82,70,102,228,0,233,224,243,143,
63,190,231,80,89,9,206,206,125,71,30,74,136,127,102,90,236,111,107,141,97,144,43,232,255,208,44,162,165,155,68,137,
189,122,253,250,245,191,44,91,182,120,241,98,5,163,91,3,18,118,235,192,201,101,247,245,20,31,71,125,174,84,170,54,
151,90,123,234,48,161,85,237,243,78,3,105,45,64,234,168,46,104,48,247,246,158,172,76,151,82,82,82,214,172,139,203,44,
90,191,78,77,130,232,145,206,174,58,79,13,57,68,213,162,163,103,108,220,182,103,207,250,66,155,144,83,87,55,49,100,
117,237,214,236,236,236,244,249,209,81,133,133,68,19,66,185,219,60,220,213,213,185,31,24,113,112,56,78,135,222,219,
243,252,202,197,59,171,8,163,178,146,35,13,141,207,254,32,62,118,202,148,187,201,142,136,203,227,127,81,81,209,209,
198,155,2,137,157,37,140,18,146,23,211,177,25,210,202,135,12,126,119,119,98,107,127,163,132,22,235,9,152,43,129,155,
59,142,153,146,78,170,207,21,208,188,66,140,143,133,5,104,56,125,29,40,46,212,172,157,41,176,168,208,176,200,80,182,
16,90,40,154,166,214,23,65,15,237,82,185,107,200,33,7,150,177,46,191,176,170,36,55,37,234,7,47,151,29,177,112,33,167,
174,174,194,240,221,89,51,34,163,226,86,44,205,202,94,40,56,165,71,225,217,21,150,42,184,58,30,139,20,214,176,231,
249,197,139,159,128,171,3,213,219,127,164,161,181,245,112,241,179,63,253,233,119,66,67,101,103,7,164,162,226,194,34,
103,68,223,140,41,133,95,188,122,245,250,245,216,216,196,248,120,187,37,173,188,21,196,1,101,133,126,140,189,201,9,
232,241,108,179,185,58,38,21,253,139,112,115,121,29,213,190,114,230,181,39,173,16,173,59,42,103,170,69,46,90,11,76,4,
133,150,155,166,94,106,237,178,12,164,33,188,177,106,209,182,109,16,219,118,146,144,243,242,175,30,223,3,140,144,128,
146,25,109,10,253,238,216,144,49,99,30,220,189,230,199,181,174,74,14,147,142,151,149,201,174,14,88,129,222,85,149,
237,121,25,24,237,44,171,34,140,144,30,117,53,30,198,9,35,140,66,195,248,95,81,81,145,161,145,113,115,111,28,37,246,
244,213,171,23,175,94,63,27,28,50,110,74,188,205,144,8,164,197,83,125,162,87,55,86,68,237,239,193,244,136,132,26,170,
5,51,37,208,111,36,51,230,21,210,90,59,124,152,87,80,64,154,89,217,12,205,122,99,78,110,102,230,154,85,24,122,20,194,
160,88,39,37,45,90,245,82,77,131,185,213,92,234,16,159,185,81,204,218,184,190,176,36,135,106,165,164,180,237,169,90,
182,12,74,14,199,136,132,156,84,99,104,240,152,49,99,22,238,184,119,220,11,27,152,107,224,42,64,91,9,157,42,238,222,
232,60,145,156,252,48,82,94,100,74,37,37,71,78,90,44,141,21,197,155,34,163,35,230,134,26,249,9,133,179,51,134,162,
101,53,58,194,215,84,128,241,127,18,9,197,197,139,87,47,94,60,251,246,219,134,224,105,201,118,67,90,6,130,98,10,247,
115,239,43,51,247,117,130,139,109,66,15,239,252,154,134,126,226,117,199,173,13,13,214,142,154,116,222,0,144,22,227,
75,106,179,232,72,115,199,33,185,105,170,106,91,138,56,99,209,220,185,104,154,2,127,174,0,79,203,14,183,109,105,98,
209,27,183,237,44,203,95,8,175,244,82,78,126,9,40,115,217,243,57,123,126,5,149,224,249,35,230,214,46,202,137,234,112,
243,67,37,128,37,65,37,72,178,203,12,34,88,197,206,157,37,133,101,164,20,1,155,66,126,208,201,29,31,31,187,62,63,55,
191,164,188,132,127,34,127,213,166,232,200,168,162,67,235,69,249,219,0,82,36,90,86,97,85,64,201,135,223,72,251,207,
255,164,253,249,127,254,231,207,181,65,236,221,179,56,167,63,120,27,4,60,145,188,221,74,0,180,236,245,191,92,191,126,
245,250,213,211,49,254,173,207,117,154,123,26,231,212,245,161,207,26,22,84,93,25,158,101,238,168,233,237,144,155,220,
142,151,118,120,207,238,216,162,157,136,16,185,229,114,211,212,254,67,39,172,61,230,173,121,104,154,154,67,39,109,78,
184,172,228,172,2,60,133,153,73,145,106,86,215,211,211,124,168,172,44,55,51,227,161,101,203,247,236,121,3,66,206,150,
203,151,161,228,180,34,28,17,70,169,217,217,169,19,167,142,27,23,76,151,57,44,101,205,206,178,178,245,25,73,81,208,
138,74,0,6,160,1,177,207,69,227,66,110,206,154,216,196,196,140,204,204,28,222,103,130,127,187,172,100,169,58,52,169,
188,60,63,138,195,43,24,225,237,48,222,98,196,223,113,195,155,146,45,244,177,127,254,79,156,95,255,231,175,127,161,
101,236,145,167,79,191,251,193,7,31,60,2,155,154,150,12,120,150,253,225,226,117,249,192,190,62,96,254,43,21,209,128,
189,25,107,118,122,208,139,128,228,181,19,10,78,65,41,230,21,184,200,198,138,49,70,234,189,148,195,138,74,242,115,82,
140,212,52,85,68,158,8,122,104,127,90,193,166,52,123,118,195,16,124,118,150,228,164,68,161,22,55,99,227,250,162,35,
40,17,101,102,230,150,239,121,99,217,202,194,131,148,127,110,121,254,210,223,222,176,144,146,115,120,3,110,249,84,84,
81,139,139,55,165,69,16,49,139,138,67,34,171,144,135,76,136,121,0,71,14,119,120,203,72,249,94,108,236,119,23,205,77,
201,92,152,147,11,53,22,40,29,202,13,11,195,151,165,200,23,155,12,41,12,61,96,130,49,50,74,146,134,233,38,102,247,
253,228,39,247,81,237,152,253,252,23,191,248,249,47,254,233,159,126,178,229,245,250,239,222,255,211,217,143,60,253,
234,108,186,46,166,132,132,101,175,95,183,33,116,245,250,197,139,167,37,127,117,47,118,53,166,33,117,53,167,99,134,
142,118,26,196,244,89,178,74,243,178,80,159,147,131,17,179,248,84,159,99,228,74,68,49,183,144,223,204,37,37,39,81,
244,11,138,81,52,107,197,187,197,133,170,121,26,180,158,148,28,232,109,120,131,74,240,252,202,149,123,72,36,168,122,
238,241,23,95,75,72,248,186,219,124,248,68,166,49,52,26,26,193,188,25,64,39,42,50,50,84,112,22,190,83,64,67,160,62,
36,197,197,205,197,89,138,51,127,220,184,144,212,212,136,200,184,164,133,57,220,150,64,40,82,226,114,74,214,25,237,
32,69,10,188,176,171,26,14,35,246,151,45,136,54,175,147,98,242,207,255,244,243,95,252,252,203,63,111,249,195,235,175,
227,237,39,193,74,146,197,126,122,245,186,3,162,171,87,225,3,103,251,199,144,88,22,102,74,186,80,67,141,65,31,79,159,
53,143,53,246,54,164,99,166,36,125,107,115,3,53,107,243,250,92,22,243,89,179,166,251,59,183,104,215,17,170,181,149,
162,61,52,2,222,173,4,222,45,140,224,137,94,179,237,72,97,33,72,242,254,67,239,237,151,185,243,193,131,207,61,190,5,
66,14,72,25,248,217,178,228,132,51,103,158,76,252,219,155,198,200,72,2,39,50,125,211,76,113,128,154,68,24,193,134,
146,226,80,160,205,162,147,151,151,245,163,113,227,38,166,167,167,70,135,133,69,37,145,49,193,148,170,10,145,61,39,
49,91,59,87,36,69,34,166,10,210,225,12,241,91,177,119,175,95,124,245,143,87,175,191,203,216,130,47,47,253,250,215,
159,255,237,84,108,98,236,150,197,91,182,44,30,163,64,244,200,85,30,133,174,210,27,120,196,233,211,167,253,231,235,
36,218,194,215,73,170,2,250,69,10,90,49,225,56,19,51,37,89,233,91,105,94,1,116,2,245,57,223,138,204,204,104,76,89,
151,153,177,10,165,237,198,86,52,77,53,214,21,231,150,193,187,69,18,60,28,171,252,158,235,253,205,37,101,46,74,142,
140,17,231,103,59,143,254,14,42,193,195,83,98,223,92,77,185,13,189,69,164,133,134,14,8,33,44,41,39,7,93,14,176,162,
188,172,244,244,249,243,230,165,206,156,57,225,187,99,39,26,12,252,54,129,95,75,130,155,43,193,61,80,94,152,41,218,
122,238,194,34,5,14,146,74,53,164,29,177,211,87,223,149,116,103,175,255,238,145,15,122,254,246,183,255,247,235,63,
126,242,225,159,183,108,89,249,80,124,226,180,55,254,237,255,48,37,157,37,112,200,130,78,19,64,167,223,126,218,127,
204,142,133,23,152,177,21,86,144,90,251,204,253,125,88,68,38,165,102,213,84,246,151,162,76,151,42,53,96,94,97,171,
228,27,232,80,233,106,94,218,42,247,16,16,155,171,200,91,74,94,10,105,208,206,157,28,171,70,174,228,84,185,42,57,207,
173,92,124,144,43,57,101,229,71,204,141,207,222,7,149,32,214,100,180,101,160,209,128,42,90,100,46,21,117,240,123,238,
234,192,168,141,145,73,70,65,141,175,150,228,33,61,38,227,20,151,148,153,79,53,247,242,53,146,92,138,20,67,195,228,
105,243,225,6,39,216,196,123,24,123,118,49,49,130,79,255,246,199,95,255,219,127,252,199,159,95,127,253,63,112,62,92,
185,80,198,136,252,27,81,241,171,103,63,120,251,131,183,223,126,26,100,207,175,162,106,42,106,63,5,173,164,121,55,23,
160,127,71,216,170,204,43,84,154,125,46,254,176,165,152,8,239,180,152,15,87,84,164,75,19,210,54,149,150,150,34,226,
207,0,81,40,203,69,36,226,17,165,181,167,223,202,149,28,194,136,11,57,251,15,237,121,110,241,98,184,191,18,158,129,
154,49,34,84,177,233,217,31,27,21,140,240,71,68,116,116,84,92,180,83,114,21,189,206,22,142,136,68,68,25,1,73,40,189,
231,234,117,141,81,41,57,4,211,58,81,230,118,130,98,64,222,208,186,119,201,155,93,124,181,239,250,217,127,1,70,47,
174,252,21,97,244,127,19,57,70,108,14,65,116,246,44,156,220,7,79,95,188,248,234,179,207,10,26,63,39,72,213,157,157,
152,250,105,232,239,229,54,3,110,103,53,87,54,156,172,233,32,77,71,242,233,223,22,107,172,74,215,84,133,65,156,144,
85,90,81,154,151,58,207,30,137,148,17,152,86,168,109,85,178,218,166,40,57,101,85,80,114,242,33,228,144,80,218,12,189,
206,218,85,87,145,45,58,148,28,8,110,209,113,113,130,221,136,214,87,149,35,230,45,76,74,138,139,162,236,18,22,226,
138,144,67,197,8,141,90,8,159,183,52,92,8,82,156,156,119,243,97,236,52,108,232,236,225,211,255,243,216,233,179,63,
180,99,244,111,192,232,127,241,166,41,80,240,179,103,63,248,224,233,57,105,63,154,247,238,179,127,250,211,188,208,31,
249,21,36,170,253,96,126,20,45,139,102,98,50,105,152,87,168,161,218,79,115,205,124,21,243,161,244,131,175,92,115,82,
110,62,172,171,203,11,49,205,154,63,51,50,50,110,105,86,170,107,93,57,60,109,83,43,216,129,172,133,114,106,71,74,78,
242,226,135,119,194,213,149,203,7,104,109,205,158,32,113,75,178,35,21,29,33,195,192,214,84,33,53,202,205,71,193,47,
41,74,176,241,1,247,122,41,245,117,69,45,92,69,169,153,111,24,157,189,120,250,236,255,252,247,111,126,243,47,63,236,
121,251,63,28,24,197,46,224,24,33,85,194,121,228,158,31,189,244,167,63,253,213,248,163,191,254,245,175,191,251,221,
61,254,5,169,161,179,163,38,43,175,161,26,181,31,240,4,170,207,205,223,122,178,185,121,107,28,148,156,140,148,212,
225,96,82,42,59,224,214,37,205,93,138,102,61,51,44,50,110,225,188,44,68,164,226,159,13,186,191,15,151,148,113,41,231,
144,93,201,201,79,78,94,190,94,25,115,128,115,122,15,217,77,89,238,12,137,59,44,0,165,192,20,129,174,200,32,22,13,
106,143,239,200,205,133,16,174,208,1,50,36,79,154,58,56,119,248,156,24,206,182,217,48,100,193,185,57,10,172,224,55,
143,253,230,55,143,253,203,217,211,206,24,61,32,99,244,238,233,217,179,239,41,254,235,245,235,253,192,231,79,120,251,
203,217,87,253,139,81,106,53,141,203,231,101,149,66,172,43,238,237,104,110,72,21,164,85,71,154,49,176,80,120,124,41,
13,204,207,24,2,38,160,51,151,235,51,79,60,87,86,14,140,186,186,204,192,40,114,236,221,27,30,28,51,113,243,190,138,
77,171,102,177,1,128,230,21,86,17,70,229,168,35,200,66,78,254,250,196,248,196,53,57,114,151,9,201,4,100,101,135,114,
83,214,208,63,204,199,142,67,101,121,20,236,89,92,159,147,9,133,1,85,243,184,56,5,24,78,7,68,230,49,105,147,108,9,
145,183,78,129,189,253,63,255,115,253,250,105,96,244,155,127,249,239,179,64,231,185,149,207,185,96,244,193,117,164,
68,148,27,1,33,196,166,191,252,238,217,171,23,253,219,80,206,38,84,162,127,215,156,149,85,93,122,24,203,71,33,212,
165,100,174,47,202,205,132,212,25,19,196,155,225,27,235,210,60,249,146,185,107,242,11,203,10,115,51,150,175,124,121,
79,249,201,174,46,89,108,83,83,103,219,152,49,187,223,188,255,151,245,146,51,62,148,202,150,228,147,218,70,248,200,
74,78,78,206,154,135,19,19,239,166,134,225,76,26,71,65,82,3,160,74,114,139,14,85,109,140,224,154,166,128,236,24,22,
21,22,38,4,173,203,207,133,154,177,48,142,90,188,152,99,150,197,232,209,66,4,239,93,156,237,229,126,248,155,199,30,
67,234,67,24,193,144,128,206,175,86,190,72,24,253,159,216,7,254,55,179,133,43,74,142,136,87,40,137,236,197,119,253,
76,27,38,108,69,129,174,215,76,235,39,48,123,202,64,105,147,48,179,176,158,138,63,128,104,23,74,58,105,131,216,131,
236,223,10,185,106,93,180,231,185,149,232,108,219,35,119,182,65,108,195,141,111,2,70,15,62,56,110,220,222,73,202,112,
150,93,168,19,81,46,130,41,228,82,142,67,74,14,117,106,79,153,54,6,241,11,114,79,82,18,170,131,64,11,80,173,131,69,
85,109,156,33,143,124,133,241,14,253,160,20,124,107,110,102,82,84,164,81,229,48,10,138,52,30,221,24,121,56,159,49,
250,205,99,48,147,255,230,134,244,182,19,70,83,150,174,229,26,217,187,196,187,169,156,116,241,226,69,25,33,40,13,126,
30,16,196,22,223,102,62,175,128,226,15,101,51,8,194,162,42,42,39,147,223,215,57,235,81,46,200,115,153,152,231,248,
172,47,44,92,72,133,5,244,17,60,177,243,249,101,16,173,169,179,77,166,12,198,176,136,153,115,238,25,75,189,109,247,
18,62,97,25,235,119,150,172,131,80,199,249,119,70,14,217,15,98,62,58,185,185,146,147,158,126,247,184,113,247,64,36,
136,228,135,8,55,192,200,207,44,36,225,109,219,170,80,72,162,161,228,245,130,194,243,115,242,81,11,4,98,206,57,206,
144,108,128,233,124,52,163,160,32,205,99,136,69,0,128,27,210,15,237,24,253,223,255,189,104,235,170,85,132,209,35,192,
134,64,34,69,8,58,3,253,199,197,179,179,253,139,17,146,79,185,138,186,21,158,61,44,42,154,174,135,58,137,230,21,82,
50,214,160,205,13,69,55,123,137,68,225,7,133,11,143,183,30,47,66,100,41,89,243,208,178,39,246,236,129,84,176,229,253,
175,63,129,102,13,140,182,18,70,16,173,179,127,244,253,239,79,148,72,16,141,139,10,117,240,239,12,91,118,179,116,169,
162,228,228,229,65,221,158,120,207,156,24,81,84,228,215,200,156,194,146,204,168,133,57,164,206,150,132,201,196,77,
136,153,147,154,178,48,37,50,116,128,54,52,52,99,243,189,93,145,27,210,69,27,107,160,120,244,242,137,207,63,255,244,
247,71,143,238,226,24,5,177,139,84,240,227,127,200,7,213,137,211,79,251,25,35,42,208,109,197,16,221,103,68,135,143,
148,29,217,56,151,137,40,207,205,157,183,52,175,244,112,221,113,72,58,105,138,199,226,248,100,198,25,209,65,213,188,
31,93,6,25,219,158,95,182,248,32,148,54,180,31,158,250,219,169,255,106,253,220,82,247,238,174,184,208,104,142,81,250,
124,146,68,35,141,46,252,155,236,72,214,67,9,156,244,249,243,231,205,132,176,29,249,29,181,243,87,177,36,16,136,56,
117,104,220,66,140,75,174,11,15,165,49,25,9,4,45,101,97,84,216,160,213,76,195,48,54,95,33,98,149,48,164,255,70,134,
244,24,206,15,63,253,244,115,58,159,125,118,98,223,190,85,139,102,112,140,94,253,0,61,66,87,79,159,189,106,59,0,203,
255,24,33,119,47,127,239,40,228,226,253,167,53,212,92,120,210,82,185,10,3,11,52,49,79,135,23,127,162,183,109,43,35,
124,66,87,21,149,83,243,0,180,209,170,67,7,127,181,242,57,234,62,68,101,225,241,39,151,36,44,249,186,237,119,239,181,
132,26,161,13,68,71,69,45,77,207,78,53,74,113,115,93,168,49,3,133,35,177,13,24,45,157,23,69,66,2,232,64,232,128,11,
207,140,11,243,75,214,9,136,66,145,41,235,210,230,196,0,3,166,11,151,84,153,192,136,121,24,200,25,161,43,241,179,11,
127,123,140,88,195,213,171,191,249,239,191,124,46,159,143,79,156,56,186,113,227,162,25,51,86,241,1,3,221,211,143,188,
74,62,14,98,131,28,152,206,94,189,248,182,223,27,27,230,66,66,43,207,76,1,225,202,200,32,238,139,113,162,195,104,240,
76,11,151,248,145,241,89,8,251,145,86,173,47,228,45,162,85,114,135,232,193,199,31,127,142,139,214,59,209,248,145,144,
176,228,76,125,226,242,191,45,224,253,56,56,105,217,161,161,73,25,153,41,206,243,14,12,74,14,68,130,164,40,40,60,113,
81,40,10,129,88,15,222,90,198,34,51,139,114,147,112,241,85,66,248,156,57,225,74,130,35,2,35,35,243,167,54,166,14,126,
243,222,113,167,97,64,103,123,63,251,236,51,110,65,31,127,12,47,183,109,219,174,19,71,143,126,252,217,137,165,76,81,
190,169,182,119,213,86,156,184,248,129,255,3,18,18,214,184,40,117,28,178,67,158,72,30,233,233,239,175,80,21,103,207,
225,132,121,253,78,59,62,72,32,73,86,147,59,68,81,95,120,143,99,84,197,83,209,93,39,73,180,142,141,141,125,70,84,18,
207,208,136,9,112,87,192,35,210,225,233,196,53,216,37,151,18,151,20,71,245,54,88,19,32,114,155,220,176,184,117,69,57,
97,48,16,149,14,9,142,162,180,205,200,76,137,100,126,28,143,11,30,59,117,234,228,201,227,254,240,216,99,127,253,140,
206,199,159,125,124,116,223,198,85,219,246,125,246,57,255,47,188,237,3,181,99,23,109,197,163,179,228,230,78,127,128,
191,156,13,201,63,29,251,112,42,160,115,11,149,129,133,34,106,161,50,135,111,74,155,99,179,31,65,2,209,46,236,233,
239,59,49,160,69,244,224,202,149,54,140,202,107,204,141,197,63,253,65,108,236,20,18,57,229,218,66,116,132,145,58,167,
226,152,237,135,95,85,94,150,207,73,93,4,21,176,41,19,53,186,255,133,88,232,194,117,153,73,156,87,219,194,13,147,98,
230,76,144,152,191,74,210,6,83,200,84,130,104,242,184,101,255,239,177,63,159,224,248,236,131,249,40,238,14,255,13,
144,62,62,186,85,8,146,192,18,46,254,229,47,196,26,232,156,189,122,253,244,197,211,74,45,150,94,233,174,187,194,135,
74,251,111,20,66,46,232,103,130,112,101,172,194,188,2,106,63,104,128,202,42,145,241,225,66,79,102,146,26,45,162,214,
114,231,194,2,85,232,22,47,126,104,79,25,111,109,59,114,210,76,85,238,195,21,51,21,136,120,253,39,58,130,90,167,228,
32,194,22,173,175,162,149,140,84,159,35,117,32,42,46,41,210,227,114,70,22,150,146,3,57,148,35,164,40,10,152,19,147,
252,176,54,139,177,167,62,252,240,211,79,154,78,253,246,222,49,128,104,242,79,175,159,253,225,137,93,219,54,46,218,
184,111,223,199,156,47,208,219,199,28,162,19,71,119,205,103,179,175,254,133,58,26,150,253,113,246,219,136,72,48,35,
212,40,120,171,3,79,158,206,206,126,4,199,99,203,231,3,159,126,249,197,83,55,8,146,36,45,122,105,35,13,44,80,23,207,
225,58,116,242,172,93,106,36,34,135,42,93,18,200,20,139,129,3,236,44,225,133,5,114,116,251,229,246,195,95,45,78,230,
24,129,16,54,183,202,173,109,169,54,145,45,148,139,214,17,160,109,209,92,122,222,120,168,172,48,39,19,148,14,46,78,
164,152,69,156,207,243,79,20,150,74,100,197,145,173,98,153,76,184,110,228,49,98,191,255,226,171,111,190,249,230,239,
56,223,92,105,127,102,204,152,144,127,255,241,193,19,178,221,124,254,153,28,145,0,142,140,209,209,93,187,86,49,253,
197,101,52,58,177,108,89,172,246,174,183,169,128,116,26,16,157,126,132,12,228,131,235,215,239,122,228,221,119,159,
158,125,151,142,185,61,31,158,191,124,249,171,43,191,119,253,160,183,98,195,188,202,102,115,67,53,116,208,180,212,52,
84,233,42,80,252,121,105,39,217,79,152,34,127,179,198,174,46,11,204,200,102,66,196,26,202,168,248,147,207,61,29,218,
166,208,218,70,51,247,243,162,39,216,68,107,155,106,29,141,42,29,139,130,72,0,25,39,10,140,154,202,162,0,200,232,81,
104,227,233,103,120,76,184,203,70,97,239,101,81,95,32,250,240,202,229,182,51,56,109,231,175,124,67,48,213,134,132,
148,131,31,28,61,241,49,249,59,217,128,64,27,8,34,16,240,93,251,118,77,138,133,172,66,237,117,139,147,19,19,131,31,1,
72,48,163,183,79,191,203,238,154,61,251,213,171,87,239,130,46,254,200,93,119,145,107,169,218,169,156,109,59,105,62,
103,215,174,109,31,158,111,122,249,191,254,124,225,147,85,27,233,44,90,52,107,214,172,25,51,102,48,175,142,84,211,
105,165,89,223,195,135,179,5,99,106,65,117,117,222,252,232,133,57,118,124,228,165,154,155,42,204,101,92,180,126,143,
170,10,37,168,203,149,236,124,158,218,15,109,162,117,57,166,132,242,54,69,70,18,36,130,77,181,150,45,10,124,108,125,
206,194,168,72,208,108,77,18,9,164,232,35,129,187,27,178,108,173,147,6,152,141,31,130,49,110,236,182,250,23,150,47,
79,92,190,252,151,111,126,116,230,242,55,132,210,182,125,187,118,237,227,150,131,183,19,28,39,226,11,8,80,187,118,29,
221,149,162,52,170,162,75,53,126,229,178,248,31,83,49,246,109,80,136,119,103,191,250,42,12,72,62,26,149,154,31,126,
183,70,42,231,222,231,94,255,195,247,190,247,240,195,15,215,22,210,210,137,245,235,215,147,140,140,2,52,7,84,134,116,
207,158,61,28,80,66,86,57,27,149,99,31,88,184,39,56,98,222,188,232,200,25,75,243,138,7,68,62,32,89,93,40,23,22,128,
16,94,156,100,235,220,100,180,31,202,163,145,114,107,91,81,116,104,100,70,121,249,70,165,253,208,38,91,135,137,25,
133,153,145,97,244,81,21,117,233,128,111,171,4,143,69,5,155,221,248,125,105,35,155,117,161,173,118,73,130,237,44,255,
237,153,203,127,255,251,181,43,123,182,201,24,217,143,28,146,246,1,164,125,15,36,46,118,128,68,189,144,63,0,68,196,
244,222,125,228,85,114,114,16,48,215,172,89,131,6,80,209,213,12,38,222,247,250,235,127,248,195,235,241,83,208,195,
210,116,126,146,203,231,4,181,29,81,26,36,136,226,189,106,180,26,17,250,37,73,154,25,153,107,214,228,219,7,22,14,235,
35,35,147,22,241,218,79,241,164,193,235,26,121,97,129,90,65,11,21,225,154,218,15,185,12,138,14,68,234,153,218,95,85,
150,20,70,51,225,229,107,162,149,78,92,129,20,64,99,104,97,78,156,173,237,3,77,63,161,104,209,25,214,117,249,127,158,
17,102,244,17,32,58,119,233,210,165,238,115,167,94,76,72,72,230,40,125,245,201,212,123,201,132,200,134,228,67,113,
233,196,62,80,134,163,63,91,182,216,214,242,189,114,49,70,198,22,47,139,79,76,166,78,161,179,240,117,179,239,210,204,
77,33,33,179,144,172,131,12,163,104,27,8,201,182,117,15,63,255,95,0,232,161,228,248,196,41,227,166,77,249,237,71,179,
92,67,209,240,158,238,238,66,101,96,225,120,93,69,176,105,197,238,7,127,180,169,178,162,248,213,7,93,133,84,52,49,
238,68,126,84,206,123,68,169,168,64,170,107,198,221,177,83,198,146,104,157,148,146,153,75,30,15,92,162,40,147,186,
114,222,59,180,109,145,210,6,2,148,116,185,185,208,188,149,66,14,25,18,243,185,106,224,23,140,94,57,127,254,81,96,
212,253,254,169,22,0,213,221,180,36,33,254,183,103,174,193,148,30,46,66,248,57,241,49,207,140,228,100,233,99,96,116,
98,215,137,194,101,203,18,149,150,239,149,43,249,176,11,216,3,97,116,81,71,62,46,232,131,183,103,107,52,42,126,115,
194,62,180,239,92,198,171,93,128,5,61,177,122,251,158,87,222,121,231,224,193,131,0,239,32,247,96,171,102,205,136,24,
140,134,235,93,138,52,50,50,90,154,248,147,55,248,192,2,47,44,20,7,135,220,253,224,152,49,223,171,223,243,236,59,27,
152,11,62,101,185,41,145,168,23,149,80,22,5,85,20,154,235,162,69,80,173,161,135,206,148,59,219,226,232,6,130,195,43,
201,192,123,249,100,84,229,107,148,142,15,227,156,165,41,145,54,130,192,40,127,53,222,30,24,61,208,126,237,50,244,
145,238,243,228,234,222,106,187,116,169,5,30,239,35,152,210,149,218,239,113,35,250,92,246,117,60,50,225,236,59,250,
50,6,197,18,157,189,29,254,94,70,154,208,197,217,42,128,51,27,189,40,179,237,79,32,102,31,94,190,220,214,118,237,242,
159,127,146,28,63,14,169,227,180,241,147,39,223,123,239,221,119,39,165,44,204,200,92,135,169,4,138,68,59,247,40,193,
135,104,196,44,103,6,33,164,100,82,65,109,253,203,143,175,124,99,143,29,163,108,163,126,44,106,63,180,214,224,153,
189,204,142,15,230,131,34,201,191,162,115,141,3,132,14,209,121,92,183,206,203,202,154,60,110,12,122,220,98,40,115,69,
3,98,46,124,96,18,182,1,243,182,156,114,244,78,113,144,98,32,136,58,210,79,6,101,92,242,11,75,187,17,67,250,6,32,61,
121,233,28,15,72,201,77,151,46,189,159,144,192,77,233,194,189,31,219,19,35,217,146,78,16,175,67,251,197,98,26,112,81,
230,91,228,63,255,66,85,138,183,131,52,186,217,232,184,115,84,206,165,79,46,159,255,232,153,223,158,187,124,46,49,
118,218,184,233,211,232,220,119,223,228,201,6,7,12,20,133,40,207,79,34,216,214,172,39,216,136,60,200,176,161,197,189,
170,124,103,213,193,149,40,254,188,33,15,44,160,176,128,4,52,34,122,226,152,49,247,142,27,127,239,131,84,251,73,89,
79,243,91,70,217,8,89,92,38,185,56,200,214,107,215,202,85,133,172,165,243,163,199,78,12,214,203,255,32,24,66,18,205,
220,241,48,104,140,76,201,44,130,32,42,240,244,83,114,90,200,196,171,58,186,219,99,43,163,184,247,194,215,64,229,45,
50,32,58,143,182,93,58,247,104,194,163,48,165,111,174,188,193,227,209,231,159,203,158,14,194,42,148,135,125,203,105,
224,50,54,217,54,132,36,15,185,252,241,42,148,134,211,111,135,140,9,121,218,169,35,114,230,39,151,219,234,225,74,207,
92,190,92,63,101,218,244,233,4,208,125,247,221,63,117,34,27,52,103,58,224,0,183,188,173,25,240,75,235,214,111,123,
254,123,123,158,3,217,223,114,232,11,139,92,252,81,135,162,248,147,150,118,207,196,113,227,199,143,141,136,180,215,
22,148,23,140,32,45,2,50,65,92,94,222,218,85,51,34,16,87,162,92,248,57,22,95,161,217,32,76,49,64,33,44,90,22,68,153,
206,165,133,215,247,234,168,31,143,84,251,209,47,129,205,49,178,159,132,100,188,29,184,116,233,64,66,194,155,231,190,
129,191,219,255,177,45,24,125,76,218,42,241,186,231,40,4,37,38,218,39,197,200,225,45,78,248,128,90,86,255,125,236,
152,16,45,115,178,162,243,109,111,198,147,15,237,190,220,50,109,218,116,14,208,253,255,58,117,184,225,63,186,116,155,
122,122,44,235,177,31,100,219,203,143,47,169,146,11,116,151,46,255,153,99,244,238,6,35,6,127,48,176,144,157,22,61,0,
31,91,245,71,238,227,157,145,178,48,146,152,98,100,164,107,26,202,50,209,110,96,111,134,67,30,26,174,116,229,56,239,
53,99,42,221,237,131,81,144,248,64,68,44,176,105,185,180,36,33,153,78,66,114,219,165,182,132,132,23,207,124,5,126,
247,222,9,30,134,184,238,176,143,115,239,229,201,68,20,20,111,71,131,72,139,23,35,255,248,49,105,13,166,16,231,125,0,
28,34,188,26,216,98,253,71,47,76,231,0,17,68,99,213,195,203,135,225,61,253,61,13,152,213,217,185,115,229,178,231,247,
84,241,213,19,199,62,90,178,248,207,87,58,222,61,153,143,129,133,153,51,169,248,147,181,41,124,176,55,226,253,240,84,
162,75,74,50,138,60,59,29,160,20,176,76,23,109,154,217,136,193,192,218,233,109,132,17,170,128,250,68,92,75,0,147,44,
131,148,240,254,165,238,215,18,150,192,223,93,187,80,114,244,196,209,125,71,9,164,163,100,71,71,143,62,204,49,138,
143,229,115,177,10,66,83,166,76,169,49,191,93,29,162,103,174,217,241,155,240,157,231,232,5,33,3,222,127,191,12,209,
84,253,48,63,77,196,26,204,149,16,127,230,211,37,203,86,190,129,34,42,230,232,158,35,115,109,234,62,22,223,116,70,
164,226,118,100,106,54,22,46,15,214,164,217,140,117,153,153,188,71,52,78,36,136,66,7,61,9,133,101,46,140,115,86,15,
152,206,109,212,185,205,86,4,51,83,50,249,184,39,237,32,61,122,238,82,19,247,119,223,92,41,219,71,0,81,153,15,38,117,
148,99,68,40,77,73,38,144,108,8,77,123,120,245,238,5,51,145,30,57,220,254,239,207,183,213,38,35,206,189,8,7,26,59,
117,170,12,209,253,83,167,126,135,217,131,144,219,31,101,13,105,162,135,148,26,221,65,44,65,2,70,232,180,222,185,167,
252,121,16,208,103,166,37,62,83,203,199,124,241,22,141,26,106,104,132,203,200,2,51,174,129,40,138,30,81,96,68,205,58,
97,131,119,83,176,80,148,225,92,235,174,65,223,134,195,166,3,152,110,155,33,17,74,77,151,206,45,73,120,166,237,218,
55,87,14,22,113,79,71,248,144,37,173,139,231,24,197,199,210,95,200,73,1,209,116,147,65,171,210,220,117,215,108,82,
234,152,173,158,123,190,62,30,6,137,208,150,144,56,117,234,191,218,32,162,221,69,108,210,43,95,126,249,229,167,91,
221,116,91,177,53,36,183,217,234,10,239,209,10,151,55,14,42,107,13,78,154,81,161,75,76,140,29,39,242,105,108,156,153,
144,60,209,169,234,104,129,100,139,160,199,241,62,222,36,204,210,135,185,45,206,177,168,204,148,40,241,91,184,138,76,
157,72,30,46,217,9,164,215,46,193,4,158,228,65,105,242,9,110,71,196,234,142,238,251,217,180,248,68,130,233,126,236,1,
192,5,155,18,59,94,113,94,26,205,93,40,75,204,150,65,154,240,201,249,143,30,5,17,57,5,43,138,159,108,131,8,24,169,41,
41,91,93,255,213,181,111,254,126,237,211,89,174,236,165,177,171,117,151,115,129,14,250,53,95,133,84,197,69,139,35,39,
49,134,90,241,236,143,159,53,25,29,106,53,200,51,156,90,116,132,226,208,88,17,105,116,188,250,19,133,245,11,110,139,
115,160,117,11,163,190,141,219,226,184,33,209,21,181,159,132,37,231,96,4,60,40,93,121,120,221,62,142,16,157,69,26,
229,24,198,79,131,151,155,18,226,212,246,5,152,238,186,139,63,88,235,195,243,45,191,4,68,109,196,21,167,203,158,14,
148,97,242,100,110,70,43,118,236,173,173,175,191,240,205,133,119,152,235,51,7,168,248,227,90,160,43,91,188,120,57,21,
127,240,81,123,241,71,109,116,12,44,68,68,203,69,160,168,185,51,80,231,97,25,185,57,37,212,223,22,21,21,161,139,138,
116,91,226,102,225,32,230,145,223,202,141,126,90,144,228,182,115,78,24,113,170,215,148,144,204,131,210,59,27,57,62,
187,168,129,203,134,81,144,62,100,220,248,49,46,12,64,165,53,132,140,7,12,20,140,222,132,37,118,19,151,159,38,67,52,
125,250,116,48,7,90,95,195,86,239,221,177,98,193,130,29,45,23,218,157,250,225,89,54,234,220,205,37,85,114,129,110,63,
47,208,129,43,80,17,149,11,227,84,250,65,151,105,99,197,225,8,146,63,109,40,69,81,15,47,106,218,41,25,25,41,66,68,
126,14,117,90,71,69,70,132,235,68,244,148,184,133,40,109,126,84,152,241,91,137,17,155,66,1,254,81,87,144,96,8,201,9,
175,193,223,93,251,98,207,198,93,84,177,56,186,205,110,71,26,39,108,212,90,61,106,237,227,198,147,97,77,102,8,70,109,
245,241,75,186,187,15,36,203,124,225,190,251,39,79,159,214,212,222,222,244,61,206,113,55,236,221,11,77,85,172,189,
112,225,19,230,252,208,187,174,174,230,65,5,186,135,22,39,239,148,119,79,240,153,146,146,124,20,127,102,78,16,69,165,
238,67,91,13,232,63,34,227,82,50,50,103,172,201,183,245,241,162,65,135,86,205,184,195,40,38,92,247,45,125,8,20,155,
58,208,217,17,74,111,93,234,126,18,162,195,249,111,190,249,234,147,85,171,86,241,6,174,73,106,131,1,144,4,7,155,198,
142,13,25,139,67,123,91,199,163,228,144,56,133,159,105,196,23,62,90,158,208,2,14,146,144,156,72,16,221,55,125,250,
185,175,169,212,251,213,73,242,117,171,119,239,197,242,22,182,162,229,66,203,3,206,134,84,81,103,166,150,30,210,163,
105,65,8,47,208,33,29,123,2,187,39,56,74,84,185,43,43,95,20,198,75,166,114,129,142,6,230,229,210,66,24,230,131,209,
56,140,238,54,234,234,229,21,32,183,24,233,110,167,220,212,87,214,16,159,60,192,217,41,65,233,24,21,44,96,74,87,222,
89,180,106,213,34,156,73,19,57,44,0,102,220,56,104,155,232,153,30,63,37,17,57,109,50,113,188,41,227,199,61,117,225,
124,203,51,9,7,206,159,63,128,87,155,62,117,242,116,64,116,236,242,249,182,182,54,188,202,135,4,206,238,218,205,132,
85,109,123,251,43,206,237,68,210,156,6,231,2,29,31,43,121,34,62,126,202,26,234,234,70,189,131,15,149,28,58,84,178,48,
99,93,134,24,36,111,7,225,237,6,114,9,40,124,105,38,53,32,26,229,153,210,32,15,146,53,83,125,107,33,226,206,238,128,
77,107,72,118,38,225,109,75,18,150,215,159,7,15,187,178,17,40,17,78,99,77,166,144,49,227,99,167,40,8,141,143,141,39,
129,136,120,56,96,107,186,124,190,229,5,100,88,231,73,166,77,156,204,33,154,222,114,190,126,199,11,47,212,183,95,104,
127,10,19,235,59,246,110,167,43,251,74,75,251,59,118,133,156,133,161,207,227,37,185,64,39,239,112,161,29,33,180,31,
36,118,238,92,8,174,216,188,196,203,221,180,215,0,131,37,25,76,217,105,96,79,200,208,136,24,13,54,32,27,207,16,147,
10,223,226,167,215,200,206,238,253,1,24,145,191,235,238,134,148,247,12,175,253,93,216,6,132,86,205,8,38,31,55,102,74,
236,56,190,45,103,220,120,144,241,120,25,161,241,207,156,231,16,37,156,107,63,15,194,145,60,13,24,17,91,104,57,223,
242,196,244,233,99,235,207,95,248,68,98,179,54,236,229,118,244,64,75,123,11,47,246,69,100,100,172,225,251,223,230,
242,6,71,91,129,14,115,37,25,139,238,158,50,126,236,252,84,222,54,143,234,33,45,9,225,198,84,52,67,182,163,48,39,140,
194,35,48,24,46,120,209,5,255,173,61,90,114,118,109,131,48,66,206,132,200,242,104,66,252,155,112,120,176,165,87,22,
45,210,106,131,199,132,96,47,216,148,113,112,122,128,105,60,58,63,201,130,198,141,63,134,182,159,182,250,95,18,69,
124,11,114,82,114,188,12,209,244,201,245,231,219,95,152,62,93,191,0,92,110,51,48,153,36,223,236,77,237,45,155,177,82,
36,159,122,113,120,105,61,52,87,46,208,193,105,161,186,61,119,209,82,185,64,119,79,22,175,208,129,197,209,250,9,185,
54,183,127,231,198,185,124,164,196,209,217,165,67,118,106,195,236,246,40,253,248,199,217,37,187,59,47,118,131,77,192,
225,157,185,66,157,67,45,47,168,213,122,148,33,128,206,88,19,231,12,20,151,198,141,251,109,219,215,95,163,94,244,102,
34,162,88,247,107,239,119,3,238,88,5,162,201,111,158,111,175,157,62,149,177,119,218,185,123,83,86,84,189,83,91,69,84,
217,49,181,192,40,240,200,5,58,212,231,150,242,250,79,22,159,42,9,183,21,127,64,19,168,132,74,230,84,18,103,116,98,
209,64,37,9,109,92,236,219,239,210,134,192,104,178,27,102,71,39,62,62,30,181,191,110,168,58,203,223,164,206,161,191,
255,253,235,243,45,111,222,29,98,63,99,198,60,115,234,252,229,175,129,80,219,71,123,151,67,249,235,238,126,43,161,
173,5,106,196,20,27,70,207,156,59,255,209,244,177,140,109,110,63,223,66,22,67,59,17,10,51,95,120,179,126,179,139,112,
167,76,254,160,215,122,109,30,47,207,101,45,157,55,35,236,59,90,151,5,244,34,237,63,138,75,201,201,45,95,59,103,130,
83,154,138,70,222,121,209,210,157,253,168,39,74,99,91,186,19,220,65,148,204,107,127,216,102,148,248,219,143,206,156,
191,198,27,38,175,1,19,126,190,254,250,26,206,87,0,8,93,96,182,42,97,242,165,99,248,206,233,10,68,211,239,59,215,86,
63,25,148,78,108,57,223,190,121,13,150,1,103,196,97,39,194,59,240,117,174,165,29,251,228,79,65,222,218,69,17,162,82,
160,27,56,229,11,159,135,206,183,184,69,105,105,49,78,152,248,171,145,247,182,50,164,105,201,40,154,191,53,8,34,133,
224,189,117,238,82,27,108,41,121,249,51,245,31,157,105,187,12,197,77,62,215,190,186,2,98,221,66,0,1,228,71,155,186,
187,193,214,33,254,45,73,78,78,148,49,34,250,253,196,11,15,143,5,63,86,35,48,237,141,83,102,178,128,81,211,32,140,
248,136,99,220,188,165,113,73,114,125,46,114,144,160,67,24,69,82,10,36,185,98,130,69,51,225,119,60,70,38,64,113,174,
109,176,17,217,101,214,54,185,193,43,33,113,249,47,95,168,173,255,72,57,245,245,123,95,248,229,242,68,0,148,252,126,
75,119,247,169,120,152,34,79,181,18,98,1,208,125,211,39,79,165,10,236,100,94,214,14,229,57,145,205,115,181,180,212,
15,216,68,10,193,141,79,254,68,41,213,159,48,55,154,27,245,10,33,115,85,201,249,40,115,77,79,239,244,167,218,177,88,
82,22,158,76,112,135,144,124,158,132,149,116,55,189,69,50,92,2,177,237,229,232,112,133,254,205,59,33,94,59,214,118,
169,187,237,152,252,45,79,114,22,143,30,6,160,131,113,140,187,191,59,105,82,52,153,4,145,6,91,222,10,238,221,82,59,
201,117,16,44,159,99,20,135,135,67,243,242,207,224,2,157,210,86,5,45,65,53,136,94,143,134,7,119,34,69,74,78,238,110,
73,240,8,17,62,16,255,98,75,55,26,241,218,78,189,255,214,147,143,202,93,42,79,190,118,128,119,231,93,58,119,234,201,
120,249,36,180,117,39,147,171,35,3,186,111,106,228,119,239,190,123,236,68,121,51,235,239,219,219,109,106,55,114,216,
166,189,206,245,57,113,99,25,45,79,76,73,194,18,146,36,140,102,133,133,186,27,43,161,21,116,88,32,194,156,70,74,190,
101,213,186,155,54,36,30,72,220,33,164,92,126,100,81,143,30,107,58,7,160,156,15,64,123,141,107,20,242,215,188,70,114,
106,50,111,3,186,239,126,130,105,245,118,101,45,203,102,39,140,222,169,175,119,214,130,102,236,172,194,246,9,170,253,
24,105,236,39,212,253,142,29,121,63,172,220,240,59,26,159,119,11,250,13,67,106,74,24,2,34,91,108,66,79,222,139,111,
29,56,112,224,125,188,61,73,29,227,206,95,185,228,220,25,124,105,226,116,185,106,132,210,94,220,134,221,175,200,91,
218,64,229,108,184,68,212,215,215,58,40,67,244,182,42,190,31,4,7,79,244,196,227,79,220,26,17,31,57,85,170,14,163,244,
145,196,106,52,159,28,187,164,32,50,24,33,103,29,239,181,99,167,222,114,197,198,241,201,182,238,71,241,213,211,238,
183,157,169,119,175,222,177,151,131,196,62,105,175,87,112,97,155,107,107,247,58,246,192,172,169,194,138,63,140,254,
36,209,96,86,4,66,145,135,77,85,136,65,98,232,104,126,222,45,202,177,201,9,100,72,206,120,196,39,199,15,132,44,249,
181,238,75,231,218,64,198,159,28,128,209,146,83,120,129,83,151,72,241,142,157,58,246,126,91,51,144,126,150,2,18,107,
111,175,95,160,96,180,125,111,173,195,213,69,96,79,85,84,100,82,126,46,96,138,146,84,152,2,114,63,226,200,236,243,
193,163,246,104,185,33,61,106,71,36,97,176,9,209,57,117,233,24,69,159,37,199,160,228,57,97,153,188,164,251,24,9,74,
77,188,139,97,225,43,50,66,255,250,175,122,116,100,161,104,244,138,196,126,214,222,82,171,76,206,66,89,173,181,151,
143,216,154,124,44,0,18,243,215,69,161,178,170,10,18,163,162,60,204,102,141,10,130,61,124,68,74,56,103,43,35,189,214,
210,214,118,236,209,65,8,65,100,125,212,198,32,142,33,31,178,159,39,1,81,242,91,114,127,209,248,239,110,216,253,14,
71,232,251,188,158,46,131,244,97,123,139,242,116,64,116,53,212,218,31,20,200,102,96,245,5,242,210,164,48,62,246,163,
146,162,34,195,216,72,109,110,185,243,34,82,108,114,252,163,151,100,218,240,218,165,182,83,167,90,186,207,184,102,76,
241,241,77,109,14,88,226,19,155,186,15,40,239,30,64,135,34,254,224,89,240,148,169,83,225,222,222,1,68,182,214,97,14,
210,5,91,56,98,11,224,234,236,9,172,184,46,135,70,127,66,161,32,132,209,212,150,36,137,186,209,142,196,16,134,52,22,
217,205,1,42,190,194,115,45,225,94,238,125,42,77,56,97,212,116,134,99,67,201,43,254,130,245,180,64,125,120,244,201,
183,90,206,189,134,79,118,183,208,247,196,78,5,58,27,46,92,169,159,232,232,93,5,72,40,70,212,202,117,9,105,245,110,
71,52,18,102,98,46,5,250,144,81,164,204,71,246,103,170,0,70,67,211,6,222,24,103,11,68,9,8,63,167,28,236,187,229,76,
162,19,64,178,143,35,249,225,220,177,196,248,3,231,206,189,79,31,136,253,87,58,63,109,250,234,202,135,78,151,58,98,
53,24,131,12,12,91,1,51,178,45,96,196,232,207,76,234,28,165,236,148,234,170,152,43,185,35,171,63,35,232,237,166,112,
144,218,156,169,194,146,150,238,247,21,56,206,180,16,64,3,217,54,73,116,75,78,157,235,110,90,110,131,232,167,63,253,
254,119,86,183,92,187,226,180,140,129,61,5,51,226,24,177,7,54,236,182,231,70,140,107,163,52,94,34,146,88,170,84,81,
89,0,163,33,142,62,150,147,107,242,92,78,74,93,91,119,211,129,183,14,180,116,31,27,196,32,56,70,75,222,111,235,238,
110,123,141,91,223,20,2,232,251,223,97,179,86,239,109,185,230,180,49,3,201,81,83,45,149,201,1,209,142,189,123,69,167,
197,19,202,116,137,164,212,85,3,196,192,27,144,226,97,58,142,236,135,91,208,41,108,113,56,181,196,29,62,111,53,157,
35,181,142,139,65,9,241,211,191,255,253,239,223,195,159,241,180,122,111,109,251,87,159,216,26,29,161,213,181,212,110,
223,13,144,38,129,78,212,206,98,3,166,75,110,171,177,172,219,63,75,154,70,160,188,213,125,169,237,253,37,246,12,41,
158,11,220,3,123,187,222,58,198,135,157,91,142,61,170,124,46,246,238,87,54,171,229,97,237,73,192,104,115,203,181,79,
20,109,123,18,69,35,129,154,235,0,209,222,21,108,32,159,14,96,228,91,76,154,76,33,39,225,192,57,18,75,15,60,105,71,
72,57,201,164,117,31,131,216,221,77,92,161,233,216,147,74,10,155,28,63,101,236,164,237,142,64,67,89,234,134,118,5,36,
244,128,55,161,63,85,92,189,155,172,104,5,27,129,229,175,163,156,221,153,98,101,59,57,214,66,56,116,159,57,115,206,
126,168,54,193,193,105,107,58,117,224,69,39,25,34,113,252,68,53,154,231,28,24,173,38,143,182,253,194,181,15,37,185,
77,159,62,195,72,22,218,187,217,189,164,29,128,200,39,144,96,74,74,32,122,244,197,183,142,29,107,106,227,167,5,184,
156,58,117,224,192,91,79,46,113,230,125,168,248,37,142,31,171,103,142,38,84,153,96,239,174,253,25,99,59,46,124,241,
33,99,191,71,250,186,91,66,238,186,193,19,68,163,86,201,190,9,148,180,83,99,109,129,72,46,71,36,123,56,120,240,206,
19,187,31,80,86,95,45,112,248,49,194,136,26,187,119,95,248,226,29,130,104,199,36,38,173,216,176,123,239,222,5,1,40,
70,110,117,167,105,124,236,128,154,132,51,159,75,160,49,190,241,99,76,6,245,230,221,54,121,148,237,104,183,247,40,
176,5,178,77,137,187,175,124,65,86,244,0,91,176,26,188,110,247,172,0,68,35,10,211,3,171,31,188,119,10,61,187,215,89,
177,163,249,189,105,227,190,247,96,146,65,43,55,248,192,96,148,52,136,138,120,14,140,148,216,36,52,1,162,189,179,102,
173,216,176,3,154,221,164,0,68,35,11,210,130,237,187,209,166,40,104,245,122,131,33,101,195,238,213,134,239,232,245,
122,142,204,3,219,119,175,96,14,13,123,133,27,140,30,144,49,146,62,36,136,158,34,132,144,29,73,129,171,58,242,24,109,
183,53,255,174,32,25,212,214,247,75,211,15,142,192,99,39,115,46,24,205,218,94,187,157,177,73,159,156,7,68,155,55,111,
135,17,109,15,24,209,200,99,180,185,158,207,161,216,92,151,163,112,202,86,56,242,80,39,194,77,125,141,142,146,195,
246,189,171,65,232,64,186,247,110,39,132,236,134,23,56,35,186,109,181,189,201,142,209,44,23,140,94,113,34,7,179,220,
98,196,144,196,238,254,228,50,137,116,59,224,230,118,111,22,3,8,249,197,142,28,125,60,12,18,130,19,70,206,96,76,34,
167,102,247,117,11,148,29,25,179,102,109,104,191,124,161,165,126,239,94,32,180,125,133,20,64,200,239,24,81,151,200,
110,103,140,236,129,7,159,169,181,69,173,119,90,90,86,76,122,96,193,138,21,171,55,236,110,185,112,161,189,105,239,
222,221,59,118,111,158,21,240,114,183,6,163,213,238,48,226,38,179,122,239,6,52,39,206,2,54,248,240,246,13,116,234,
219,175,92,129,155,219,253,202,234,21,147,2,2,130,159,30,109,224,14,163,189,142,57,32,142,17,121,180,73,11,22,44,88,
189,119,197,138,205,219,113,54,212,158,111,130,218,211,210,126,129,108,168,126,247,230,73,129,90,144,159,142,244,202,
239,159,154,64,87,247,41,5,35,153,124,195,142,148,72,243,192,3,239,156,111,217,188,121,243,43,219,229,179,195,118,
106,219,91,90,174,124,245,213,21,32,244,230,142,213,147,2,248,248,111,133,231,23,95,126,241,197,135,191,127,234,103,
79,201,179,40,210,3,179,38,253,108,214,130,189,27,22,172,80,112,217,80,127,190,101,135,235,169,109,106,191,112,229,
43,204,35,93,57,223,210,84,143,175,13,88,144,95,195,80,109,125,203,23,95,124,241,201,110,120,173,119,94,121,69,177,
150,13,59,28,246,178,163,190,189,201,142,77,11,7,135,143,243,181,183,3,31,88,208,138,0,75,240,207,178,65,39,125,97,
245,142,55,107,107,107,119,239,109,111,223,187,195,205,217,176,1,78,173,254,147,79,190,32,108,104,154,15,230,131,105,
62,180,217,239,221,206,241,9,32,228,151,24,244,51,215,173,232,179,22,172,222,176,29,118,228,128,101,3,136,93,253,59,
0,230,211,47,191,188,70,208,92,227,163,150,23,218,219,96,59,245,181,111,238,216,0,120,196,0,62,254,131,232,75,108,
148,251,253,83,146,235,134,96,204,218,109,216,252,206,135,88,118,207,113,177,205,192,94,251,138,120,27,232,1,199,102,
247,246,213,171,87,44,152,37,177,0,60,254,94,199,254,21,141,139,127,249,233,167,159,126,168,156,79,191,248,244,139,
47,0,204,181,175,48,161,12,92,200,100,8,23,0,3,100,246,238,32,104,128,205,4,159,158,145,19,56,55,1,210,6,240,132,118,
90,208,8,164,200,84,56,5,184,114,229,202,133,243,196,3,184,193,188,41,3,3,163,89,48,43,194,199,231,23,5,206,136,60,
39,23,69,56,44,104,172,111,82,78,125,189,140,203,110,197,96,22,204,154,37,178,0,50,255,112,113,65,156,69,82,27,157,
21,43,100,88,102,249,254,200,175,192,241,59,78,236,70,30,197,22,56,129,19,56,129,19,56,129,19,56,129,19,56,129,19,56,
129,19,56,129,19,56,129,19,56,129,19,56,129,19,56,129,19,56,163,253,168,248,83,164,152,38,80,92,184,125,33,18,77,26,
218,226,43,5,230,233,131,110,215,62,57,149,24,18,172,102,186,144,16,189,42,112,73,110,191,161,125,238,228,84,250,144,
16,81,27,18,34,105,2,151,228,182,59,66,8,57,57,130,8,0,133,132,4,92,221,237,102,67,240,107,106,35,156,28,65,20,76,40,
5,171,3,87,229,246,130,72,67,193,71,144,66,12,34,57,57,35,48,210,6,174,202,109,198,229,244,33,162,42,72,35,241,71,71,
233,96,80,1,51,186,141,142,70,37,111,191,134,225,168,77,28,34,131,138,176,194,40,119,96,123,236,109,2,145,137,156,28,
3,141,11,49,25,57,85,128,25,193,223,133,8,176,173,64,22,235,31,167,197,205,66,45,48,175,49,34,39,135,64,196,221,156,
196,57,93,48,236,201,68,25,146,33,144,32,249,3,34,157,94,38,104,90,47,65,34,39,167,19,136,105,147,163,19,193,232,100,
135,103,210,168,131,67,2,171,43,252,113,248,133,37,250,236,45,70,244,29,100,67,122,181,129,48,162,64,36,202,24,105,3,
212,110,196,19,80,149,226,186,66,180,48,13,163,218,123,113,65,134,68,99,82,30,8,170,37,211,10,209,107,130,3,66,195,8,
31,45,87,215,200,40,66,36,201,7,51,194,247,24,56,48,4,21,165,69,120,29,129,200,157,228,11,208,129,227,149,25,73,228,
228,112,185,233,138,123,127,117,25,151,80,129,171,206,64,185,171,104,243,114,156,64,104,153,34,64,4,206,205,243,103,
65,142,253,20,73,76,154,96,78,156,189,180,33,173,70,165,54,218,30,123,108,84,243,247,245,114,38,107,34,110,168,210,
104,3,234,247,136,240,4,73,80,194,10,37,162,134,16,46,141,122,169,46,72,162,128,64,164,231,10,157,164,17,36,251,115,
170,13,106,185,148,36,121,13,120,224,184,189,198,182,128,130,144,47,95,93,189,138,98,63,110,125,149,202,7,82,39,171,
63,176,35,189,226,229,66,148,136,166,13,9,68,165,155,52,32,131,192,31,123,74,119,189,81,86,171,5,30,240,181,136,76,
162,119,32,137,28,91,29,163,111,19,21,136,66,244,10,52,92,28,10,148,40,110,142,203,41,78,142,95,103,19,143,253,122,
174,91,227,83,94,106,162,140,92,29,0,17,20,243,209,219,40,56,137,65,252,21,3,4,252,166,92,157,1,32,145,140,195,195,8,
89,129,18,78,4,124,198,235,80,207,249,186,160,16,7,81,165,145,236,12,66,39,123,207,192,133,190,41,66,39,133,152,72,
25,144,83,28,92,107,131,40,199,126,141,228,189,142,195,83,86,27,219,150,139,72,242,49,201,201,109,224,50,15,185,32,
201,187,203,11,105,205,70,159,245,42,250,136,137,132,107,173,47,72,219,37,6,151,255,164,56,23,128,200,13,77,83,105,
125,112,46,28,28,45,179,5,19,37,195,49,25,108,41,18,243,250,69,184,198,64,126,77,165,119,130,200,168,9,120,58,215,
107,165,87,243,75,228,67,4,224,134,100,16,232,79,129,187,57,129,71,151,16,94,162,67,141,206,43,188,21,197,78,230,7,
242,127,216,77,9,233,83,128,122,59,183,30,194,12,232,18,121,137,17,195,61,174,220,244,18,93,94,254,190,81,161,101,68,
152,85,224,120,94,49,112,71,68,18,121,122,21,98,212,58,249,59,83,0,37,50,32,181,205,229,232,53,196,210,188,37,205,6,
45,53,135,4,203,176,8,118,225,90,81,218,120,222,228,93,114,195,191,84,6,137,131,19,28,226,124,36,131,160,30,245,79,
40,14,54,170,109,113,192,228,189,25,209,189,78,172,78,207,187,120,28,74,40,39,13,65,50,63,147,188,23,133,156,48,209,
133,12,60,6,173,122,212,215,229,140,188,119,151,59,42,201,91,121,140,41,57,141,94,69,114,128,73,167,184,167,96,69,27,
80,233,125,209,113,156,64,130,150,170,51,154,164,1,40,141,98,69,136,145,184,140,59,158,71,0,30,251,125,96,12,106,173,
28,232,41,61,162,107,26,172,183,27,146,134,115,61,31,116,28,7,72,146,94,80,171,53,3,49,26,189,185,44,172,7,151,209,
174,135,10,62,202,99,76,195,11,220,162,237,86,87,57,226,10,143,250,190,232,56,142,239,197,43,137,250,144,0,70,65,242,
230,48,186,48,188,154,192,157,28,231,87,80,224,52,65,55,144,127,134,232,213,3,226,138,247,110,147,135,55,99,200,144,
71,203,70,159,1,241,103,56,107,121,10,34,19,41,61,111,181,134,151,210,250,112,109,21,124,109,237,217,106,103,70,102,
18,124,234,199,119,127,36,201,169,156,52,234,148,54,145,59,57,249,18,104,229,172,196,68,77,162,224,224,222,251,59,57,
229,12,150,100,97,129,185,48,178,96,157,198,251,78,83,181,123,51,10,214,104,4,173,78,111,208,169,71,101,32,130,20,26,
172,212,108,76,14,151,101,160,160,36,248,68,10,21,145,0,119,186,156,128,58,220,159,164,215,121,157,217,168,5,193,52,
24,35,110,237,76,53,58,243,35,114,82,212,112,200,11,55,122,78,22,36,57,52,139,190,149,108,28,169,171,18,216,4,23,99,
50,234,188,149,220,108,213,118,23,79,167,25,237,117,5,123,207,20,247,120,130,76,210,112,205,125,171,7,216,65,146,248,
59,250,129,78,203,36,10,42,31,233,135,35,119,29,221,146,42,143,29,50,93,150,20,21,148,174,146,209,214,215,198,212,
190,91,18,189,138,155,224,47,121,19,240,213,38,119,100,46,104,180,79,44,144,58,64,241,196,72,229,57,135,154,195,167,
186,5,193,120,35,32,233,53,232,248,54,120,155,128,170,212,106,181,66,43,84,6,55,16,221,145,5,62,111,99,43,83,217,50,
87,147,220,204,35,57,245,181,105,184,145,73,190,84,233,130,157,104,130,160,241,82,36,80,11,162,193,96,208,139,90,141,
70,173,22,221,177,186,59,43,111,149,23,78,104,140,222,205,148,48,173,94,171,17,108,205,187,184,20,218,1,247,174,70,
242,45,94,187,92,98,211,96,145,96,96,225,28,247,136,202,145,180,74,38,147,201,45,243,22,85,119,148,236,102,66,30,206,
197,81,111,147,17,185,88,202,201,156,104,203,68,37,69,188,228,186,140,15,89,35,211,153,134,212,8,6,248,44,166,17,69,
81,12,25,254,220,81,180,14,5,24,73,160,43,235,101,246,169,180,181,41,180,78,111,235,232,49,42,205,135,220,89,249,32,
220,121,18,9,244,58,81,111,48,154,244,26,87,21,74,43,133,120,119,238,144,120,164,225,222,141,106,53,38,173,15,191,
148,74,80,122,231,109,177,67,103,116,20,127,100,213,205,151,68,214,32,73,110,47,49,83,113,90,160,248,55,188,79,178,
129,232,45,68,119,136,29,105,76,146,236,228,36,126,129,125,112,224,42,126,55,219,250,218,116,76,109,143,34,122,131,
207,241,90,173,209,152,60,132,124,38,99,3,69,7,54,101,146,188,198,199,15,69,35,21,200,137,234,214,247,241,112,225,
154,238,123,242,87,190,221,119,206,226,26,137,202,174,87,217,87,74,165,117,151,221,112,179,209,137,6,185,100,39,153,
130,13,6,159,48,26,73,94,199,212,130,222,36,153,196,91,59,7,173,18,149,150,104,61,31,57,240,249,119,114,80,100,251,
104,183,83,161,193,183,95,197,109,6,106,8,86,176,49,130,96,107,5,65,35,24,125,65,104,4,195,145,74,173,209,25,156,167,
154,110,29,79,144,251,120,28,34,1,237,52,240,181,170,166,87,10,61,106,215,70,15,232,108,62,192,164,210,187,139,38,
193,6,189,78,7,104,16,145,84,26,88,144,111,142,110,132,48,98,8,136,130,232,36,244,222,154,74,148,202,169,143,199,54,
133,205,193,162,54,118,149,79,179,119,182,78,120,149,236,249,116,146,243,37,214,122,41,135,50,149,206,221,37,214,17,
54,54,119,103,10,185,129,19,44,176,155,31,116,55,14,76,190,110,5,19,81,25,236,57,12,73,215,134,96,250,101,212,220,
225,225,74,251,14,18,191,183,180,114,27,130,107,214,98,210,15,221,53,197,168,108,160,17,116,122,183,6,34,104,181,162,
222,22,138,66,110,232,72,186,155,172,74,168,196,127,12,165,135,1,201,78,78,110,56,20,248,156,48,221,168,193,212,201,
235,211,78,3,123,201,70,214,133,220,196,11,147,39,204,153,90,163,213,233,116,122,227,80,14,140,135,34,157,86,112,75,
251,188,243,119,218,155,226,13,110,227,36,181,5,4,249,127,62,216,72,38,160,229,99,110,244,235,75,74,185,90,240,117,
164,202,249,218,153,52,238,202,3,110,235,3,48,31,173,29,28,79,97,38,88,43,135,34,230,114,55,248,124,244,55,211,243,
237,33,187,246,63,113,80,88,179,129,39,160,193,20,67,116,162,252,1,49,196,215,233,81,39,144,64,19,4,81,28,100,74,3,
134,189,20,239,102,242,149,57,107,180,210,13,130,36,137,55,140,18,243,168,56,193,221,48,191,23,81,9,13,251,93,162,
227,25,105,48,254,144,3,162,15,255,188,198,224,92,232,209,13,118,74,14,59,82,224,49,122,121,177,157,4,63,70,105,172,
193,251,220,213,128,148,202,169,13,82,242,178,76,232,244,239,81,237,93,237,148,80,232,6,102,102,58,173,86,227,247,34,
42,98,18,213,231,228,126,2,181,109,250,151,211,9,223,230,83,92,72,153,201,67,211,20,67,146,174,21,141,190,120,44,30,
201,24,103,118,58,113,112,231,233,80,150,131,46,72,48,102,233,6,211,89,6,119,64,170,122,176,198,158,3,162,81,83,123,
139,185,3,79,102,140,90,234,73,80,115,190,172,213,57,212,19,149,65,239,3,187,99,58,201,83,215,20,14,152,21,231,110,
232,205,193,69,150,130,245,58,193,235,107,173,227,10,144,204,236,144,43,121,165,116,187,168,72,252,119,178,221,255,
195,11,4,42,69,25,116,8,40,90,181,237,125,92,143,1,9,160,95,27,148,49,83,194,28,30,201,164,230,239,75,78,16,137,62,
137,214,158,52,107,81,67,71,32,35,208,163,55,75,50,25,116,90,36,235,222,155,131,73,207,173,14,204,142,136,29,184,131,
224,3,155,179,103,128,152,228,83,216,137,105,152,56,175,209,155,100,133,221,1,134,41,24,166,15,144,77,58,213,192,198,
50,219,92,180,159,8,131,132,153,18,201,54,129,109,116,182,97,233,6,234,115,88,83,225,238,186,35,215,34,51,224,9,186,
201,72,181,82,239,136,130,243,133,182,161,163,60,77,87,227,131,183,147,241,224,54,43,64,105,51,12,223,246,42,223,182,
146,102,16,24,146,160,149,77,208,205,191,239,167,189,2,220,55,241,250,142,70,158,76,80,136,152,73,169,253,112,51,242,
101,25,169,74,237,174,255,208,168,213,81,202,37,225,58,67,103,211,234,141,190,115,103,157,218,181,5,82,109,242,85,
241,182,255,46,178,144,49,148,33,169,28,77,231,3,3,143,162,61,186,41,91,249,77,113,96,242,93,5,218,196,103,74,148,55,
57,218,155,148,40,233,155,184,234,62,196,240,224,3,162,160,51,220,104,106,51,64,152,85,123,34,118,162,32,224,46,48,
185,241,66,220,56,8,26,94,57,214,12,19,161,181,60,105,28,36,122,152,228,14,2,55,183,136,31,27,148,213,114,43,128,109,
114,78,114,234,240,20,229,246,15,173,239,76,126,224,117,211,218,35,17,176,10,30,9,145,192,69,120,53,5,59,218,239,228,
245,90,106,23,103,106,20,236,249,13,239,27,87,139,162,102,24,122,42,50,79,119,1,199,98,112,56,244,235,234,99,198,123,
60,140,38,251,116,130,131,67,72,238,90,60,188,174,35,57,37,226,122,57,18,129,40,168,85,190,68,18,79,93,35,76,158,86,
82,106,232,130,146,45,25,181,78,85,55,70,91,182,130,237,97,68,101,195,149,7,162,97,119,164,49,166,246,84,225,53,168,
220,182,193,250,185,237,200,9,20,97,144,29,251,182,134,212,3,153,150,64,20,4,165,62,161,190,97,33,199,206,156,212,78,
182,104,80,43,99,126,146,86,61,168,97,8,133,4,147,77,94,176,5,122,47,119,15,25,135,188,83,180,183,186,239,72,14,145,
146,130,145,171,41,192,123,120,93,18,70,234,227,246,55,51,112,62,230,190,21,117,232,244,115,128,122,103,144,127,22,
103,47,36,243,51,222,130,161,118,95,210,22,28,157,126,252,194,123,71,191,60,91,187,168,242,80,227,242,239,190,40,254,
3,113,167,14,139,229,247,185,243,101,12,214,15,55,138,141,46,3,74,77,69,15,194,206,192,248,172,246,86,19,149,116,74,
24,115,81,206,157,29,141,66,161,85,6,207,249,137,237,114,234,120,9,95,242,178,235,91,37,250,140,145,127,151,241,51,
187,33,161,159,65,148,5,40,151,203,104,20,135,40,164,194,241,139,226,144,194,155,203,29,70,74,131,222,107,162,0,206,
173,118,10,44,164,92,59,223,226,202,43,115,216,60,221,199,138,221,106,229,126,22,149,151,43,64,134,142,138,110,187,
149,133,91,33,126,219,251,66,141,131,72,141,4,33,219,131,127,27,190,125,74,235,20,200,125,21,234,140,20,102,84,78,
254,209,169,18,106,178,195,162,25,106,171,173,214,247,214,36,227,48,204,197,237,23,248,121,92,221,149,168,24,221,222,
70,131,82,138,161,252,219,160,68,223,85,168,243,169,200,141,169,35,174,119,8,3,104,187,201,161,186,241,123,202,163,
33,73,190,114,31,149,97,24,253,207,61,136,126,46,36,57,39,206,88,216,162,53,73,166,33,127,4,175,241,145,23,255,184,8,
117,195,243,111,201,149,45,152,68,121,207,38,40,183,253,195,38,131,115,199,42,199,200,83,64,80,137,62,203,210,218,97,
232,37,211,13,235,211,253,162,56,72,206,141,60,130,70,235,209,223,250,132,15,31,127,112,8,117,42,54,36,107,146,120,
53,92,224,10,108,176,155,94,124,155,207,67,111,130,106,80,74,235,209,215,168,180,58,205,13,212,2,134,74,1,132,127,
204,104,134,107,221,204,104,112,231,235,152,13,31,202,120,188,71,137,43,65,78,252,219,61,70,18,190,8,154,41,115,206,
181,130,29,247,130,224,40,133,14,238,33,0,120,67,201,164,204,215,114,128,56,76,23,152,219,4,194,255,243,234,76,107,
26,186,86,38,51,44,194,71,167,213,155,124,146,11,176,178,137,13,151,125,12,156,165,225,254,68,18,52,58,163,173,231,
223,142,145,27,139,81,11,35,167,105,170,134,188,18,18,181,139,186,5,201,239,59,110,152,167,64,46,234,248,113,224,163,
21,125,107,17,29,188,3,195,13,70,198,193,91,203,120,144,161,40,36,218,239,82,196,106,201,207,142,31,213,11,209,11,33,
221,237,229,242,119,247,137,74,239,233,7,114,182,31,159,2,145,7,103,173,26,220,214,37,185,221,153,160,140,197,8,78,
47,192,203,63,254,107,60,36,128,130,189,250,93,220,186,130,96,181,203,116,163,31,64,210,138,90,183,162,181,29,31,157,
241,134,245,80,199,133,101,110,18,42,131,251,218,53,115,122,100,132,36,59,18,249,33,97,106,191,192,131,86,22,157,209,
91,229,80,24,66,81,68,22,168,209,137,90,207,5,121,42,121,170,110,112,237,143,206,131,34,170,216,15,138,116,55,1,146,
108,72,106,113,176,35,215,169,134,234,58,12,38,215,111,208,168,29,153,139,31,48,82,105,48,79,235,253,45,168,87,105,
61,117,113,145,71,146,83,7,143,141,119,136,119,210,141,106,176,238,36,105,73,212,218,137,156,187,126,24,31,35,146,
219,50,173,122,104,73,222,164,209,217,81,228,30,121,228,55,45,168,125,188,249,36,141,39,140,32,226,58,130,6,210,8,57,
145,160,163,182,29,133,64,235,85,252,48,229,220,68,147,159,201,142,143,106,136,166,146,161,54,40,57,19,183,65,150,58,
140,4,32,127,189,224,244,27,168,141,82,240,136,135,35,181,207,36,200,3,109,50,104,6,247,105,72,202,49,201,199,104,47,
69,139,252,104,181,156,146,113,56,221,66,42,31,25,80,149,219,226,143,3,159,33,155,179,220,249,3,20,173,93,181,86,73,
171,236,8,208,219,238,66,189,56,140,22,73,223,224,170,17,168,53,234,127,60,68,33,158,200,185,52,96,168,135,174,190,
78,6,3,163,135,116,76,131,208,115,11,169,201,14,169,124,148,215,112,251,239,106,93,203,71,204,151,54,94,170,247,32,
58,58,1,197,93,23,94,82,80,68,39,190,123,99,200,107,46,24,244,26,191,39,134,33,126,58,162,78,49,12,217,20,192,143,93,
58,92,181,178,197,40,6,164,216,211,0,72,13,24,142,147,207,96,56,61,109,112,97,42,189,15,238,206,64,99,71,92,156,176,
59,124,73,195,247,12,203,125,176,226,240,12,64,165,186,5,179,35,254,57,146,205,48,100,131,208,15,12,122,90,181,28,
143,28,211,61,252,40,110,77,53,192,219,17,89,28,190,64,71,1,81,231,99,116,53,201,139,207,153,157,8,41,237,196,84,178,
149,52,134,219,225,121,239,42,131,63,0,162,109,216,176,14,88,134,232,41,229,226,30,76,137,69,118,99,115,129,205,94,
160,211,27,60,57,58,39,140,100,124,76,110,55,143,12,167,214,241,68,65,185,91,109,36,142,179,1,62,162,241,15,95,64,
194,116,254,192,72,105,175,192,245,118,223,65,128,72,47,59,176,16,135,181,5,203,129,71,171,115,246,145,154,97,173,
130,55,107,58,240,33,109,212,163,152,133,30,71,167,138,169,163,115,222,196,167,10,4,215,98,37,159,165,65,182,116,27,
236,241,81,7,143,60,68,142,132,194,83,103,128,86,113,96,60,20,105,229,0,228,12,155,236,35,141,94,76,207,155,52,206,
248,168,152,167,153,98,218,167,4,101,155,58,219,228,87,197,19,88,52,246,102,68,106,107,19,92,227,155,252,156,93,149,
90,117,155,172,13,243,27,68,210,240,19,85,74,16,178,133,29,13,39,16,4,155,119,59,40,36,23,124,60,185,6,148,5,237,250,
20,147,43,219,228,194,28,221,83,248,153,185,179,115,72,109,42,241,54,90,16,35,72,35,10,144,214,33,16,123,42,149,13,
167,145,19,108,94,39,58,72,102,4,215,125,179,194,112,130,47,255,185,180,246,136,23,108,123,34,158,168,215,11,174,81,
224,182,89,226,35,136,218,145,130,201,69,31,246,100,161,195,254,226,8,47,218,27,109,134,119,247,239,14,156,20,25,48,
109,65,79,112,83,30,161,171,114,165,188,210,237,243,12,67,22,52,66,89,146,75,253,209,83,164,27,110,163,182,74,235,83,
99,252,160,49,95,213,128,59,110,240,76,189,48,128,81,107,220,75,192,40,203,177,219,109,225,232,8,156,96,199,4,154,
199,92,146,175,72,230,161,135,249,216,58,230,205,152,175,109,210,98,136,186,130,188,35,77,117,227,165,234,127,20,189,
27,169,92,86,174,212,14,129,58,31,191,211,5,147,114,48,104,58,128,198,73,111,164,134,170,247,72,24,220,21,231,152,
248,45,125,18,235,200,49,7,153,17,120,122,61,242,116,118,19,27,16,153,52,6,233,6,127,10,89,212,25,76,83,76,238,22,72,
240,251,241,219,248,208,105,149,126,196,168,29,221,162,30,211,46,242,49,142,11,233,162,179,220,92,22,128,38,55,245,
160,223,194,157,181,112,105,229,219,185,209,79,24,49,140,144,121,120,110,25,183,53,127,25,68,253,128,218,204,205,199,
68,211,160,202,150,224,73,253,250,118,62,116,122,228,4,7,73,227,89,77,15,182,77,153,233,228,122,144,211,253,236,3,70,
40,138,59,213,125,156,68,29,123,11,162,222,35,203,87,155,190,189,139,154,85,226,136,25,210,80,217,13,61,57,136,79,
138,171,6,197,110,31,120,11,118,111,217,123,81,241,156,86,185,47,200,185,160,170,210,137,146,123,40,184,59,252,182,
62,96,104,4,157,221,48,235,8,40,240,24,213,131,166,9,208,46,173,247,158,202,169,169,103,216,214,204,70,37,32,187,52,
206,153,37,191,1,220,54,22,168,68,195,183,246,25,80,254,80,87,221,247,61,144,92,105,82,203,161,65,217,249,163,82,15,
28,183,26,214,148,20,144,29,109,222,122,151,254,158,96,143,205,179,254,105,45,251,182,57,59,207,188,92,178,61,103,
205,96,219,198,161,165,202,130,125,127,133,15,236,18,11,54,5,231,152,99,163,133,90,7,53,16,239,184,71,161,8,254,199,
72,43,202,203,50,181,90,123,54,163,119,218,95,161,86,105,125,24,63,69,187,137,179,64,171,132,51,27,11,65,131,206,29,
248,180,154,145,175,82,12,38,199,124,21,134,70,126,94,150,70,126,186,128,228,60,181,32,120,94,127,64,133,63,44,181,
50,4,123,170,115,168,57,193,115,96,118,39,62,163,125,4,211,88,143,153,19,119,168,52,147,165,181,177,103,131,235,80,
183,219,254,44,84,212,21,93,148,150,195,9,46,99,3,206,196,80,123,231,63,183,211,223,206,142,30,117,207,243,87,163,73,
217,137,96,26,24,215,221,97,52,72,208,145,235,63,74,13,213,9,19,94,58,189,195,31,10,233,111,102,39,210,196,169,243,
76,150,102,16,70,238,154,17,6,49,101,153,42,168,228,94,9,39,57,73,29,124,231,219,145,127,26,80,156,232,178,164,236,
101,178,121,55,97,16,247,26,28,19,221,172,114,227,182,168,60,205,195,217,215,145,188,33,9,65,65,119,252,35,209,252,
200,24,248,198,23,131,163,171,144,75,70,90,207,187,52,229,53,21,204,237,173,132,44,139,15,45,184,32,200,4,221,157,14,
145,127,83,36,145,147,3,149,222,65,143,157,223,183,55,30,14,191,60,94,86,115,228,191,6,106,163,108,180,60,164,211,63,
132,65,176,223,6,246,20,38,216,37,156,12,110,69,21,213,30,215,0,240,50,148,81,55,10,159,119,235,79,250,45,11,2,206,
11,244,92,31,191,50,216,209,186,221,56,44,7,77,158,5,141,210,71,18,11,126,108,255,182,15,165,43,84,142,223,16,130,
103,213,219,61,67,227,80,6,171,131,70,239,81,27,252,228,232,180,202,160,142,224,40,236,201,221,186,65,30,87,119,184,
87,167,57,70,58,54,138,49,242,143,33,33,22,241,61,37,38,141,44,163,58,117,189,51,231,220,198,164,149,156,6,153,4,143,
91,105,140,163,217,140,252,51,72,97,114,44,218,147,71,70,236,6,97,103,117,114,87,40,23,178,209,49,199,55,96,120,106,
149,100,26,97,116,67,52,210,173,197,182,210,171,29,36,187,90,195,163,145,61,129,21,228,162,133,86,46,204,169,132,209,
30,115,110,244,241,31,55,189,175,87,144,156,119,142,15,170,253,136,140,255,219,90,91,63,124,0,163,91,165,218,57,179,
51,65,114,112,240,96,39,86,192,33,50,170,237,73,45,19,3,118,116,139,18,89,185,38,231,36,200,57,174,189,203,19,168,
101,211,165,103,191,26,149,79,211,67,96,181,44,0,133,191,67,18,150,156,138,3,214,59,107,148,70,30,25,21,187,252,201,
108,163,62,142,164,246,54,235,135,191,35,65,10,198,40,176,125,35,133,205,34,228,61,215,246,103,123,56,146,28,26,35,
209,42,123,176,13,1,23,119,75,64,10,150,23,93,203,3,10,14,109,155,239,59,162,186,94,240,192,237,233,178,217,200,189,
60,170,192,229,247,50,38,221,240,28,133,201,201,22,120,67,170,222,230,213,20,154,160,232,114,110,122,118,84,226,168,
151,16,124,99,119,162,116,131,243,11,146,3,35,122,95,103,83,81,229,74,182,74,25,48,114,43,198,169,116,134,0,68,190,8,
14,62,79,2,201,3,38,28,35,149,131,83,163,24,103,228,165,87,229,65,240,178,133,122,168,104,127,139,219,19,255,65,166,
164,245,9,37,157,60,168,69,229,81,155,31,83,222,231,189,195,50,147,83,201,219,0,196,64,208,25,185,205,144,94,60,242,
12,253,113,34,113,12,197,75,185,96,100,80,6,142,108,45,164,242,83,2,2,169,207,8,239,31,52,120,120,184,48,255,160,252,
76,26,21,115,2,198,25,35,242,111,78,207,76,210,234,36,143,195,117,129,115,115,5,37,147,134,118,255,232,248,210,30,
147,109,203,15,127,44,183,168,196,15,10,57,238,48,18,101,140,228,7,126,233,141,74,211,99,224,170,250,1,35,181,242,
216,123,3,127,230,146,178,185,209,5,12,131,157,40,56,127,152,146,88,176,5,231,170,208,77,62,55,61,112,134,192,200,
102,22,14,165,211,157,193,184,154,20,247,113,38,231,39,213,72,98,64,226,241,79,23,138,73,237,108,22,238,48,162,207,
40,197,81,2,213,254,97,96,228,252,240,14,131,16,48,34,63,181,220,57,247,44,58,170,163,36,27,216,193,208,218,191,74,
198,136,63,88,93,208,233,7,111,243,11,28,191,98,68,174,203,209,179,232,108,48,178,83,147,71,86,232,195,180,24,208,
229,137,15,146,81,171,9,216,208,173,192,8,26,130,27,140,104,185,25,255,12,216,31,176,145,220,36,80,90,141,58,16,135,
252,64,22,228,237,122,3,49,82,186,117,64,237,56,70,242,190,57,32,51,104,47,177,99,89,154,70,29,80,120,252,180,64,40,
152,47,206,182,99,196,201,183,137,15,120,201,184,80,182,36,13,179,60,6,18,94,192,128,252,219,84,76,50,15,97,36,8,78,
73,172,201,235,165,62,38,49,224,226,110,235,198,111,236,103,12,176,132,32,127,44,27,116,2,201,228,205,67,134,221,58,
59,137,246,155,6,130,144,95,142,224,180,57,54,136,63,155,62,216,5,2,218,22,108,255,159,251,71,214,153,140,3,30,109,
23,56,35,222,196,96,66,157,193,249,49,43,216,79,79,113,5,79,21,48,12,25,136,8,28,60,242,81,19,128,231,214,76,195,194,
90,140,182,103,61,12,205,15,240,149,193,6,254,56,78,13,109,185,15,160,115,187,52,168,210,122,116,35,86,218,19,50,26,
117,0,155,91,93,28,247,244,196,65,25,23,88,140,206,246,116,136,0,50,255,184,234,184,134,235,57,193,182,167,15,241,
138,158,19,46,1,96,110,15,156,156,158,108,51,248,65,42,129,19,56,129,19,56,129,19,56,129,19,56,129,19,56,129,19,56,
119,226,249,255,155,66,108,164,
};

#elif SANTA_PIX == 4

const uint16_t santa_colors[] PROGMEM = {
    0x0862, 0x1861, 0x2062, 0x18a2, 0x20a2, 0x20c2, 0x3082, 0x20c3, 0x28c2, 0x3882, 0x28e3, 0x30e2, 0x4882, 0x2903,
    0x6041, 0x3102, 0x5862, 0x3123, 0x3903, 0x2945, 0x7042, 0x3144, 0x7842, 0x4123, 0x4903, 0x4143, 0x8042, 0x48e9,
    0x4164, 0x3985, 0x4184, 0x4983, 0x6123, 0x4984, 0x70e4, 0x9862, 0x80c3, 0x39c7, 0x9083, 0x1a0d, 0x78e4, 0x41c6,
    0x12a5, 0x19f3, 0xc002, 0x59a4, 0xa083, 0x90c4, 0x49e6, 0x3a44, 0x51e4, 0xa883, 0x5204, 0xb863, 0x0b25, 0x9105,
    0x7186, 0x61e4, 0xc063, 0xc843, 0x5a05, 0x79a3, 0x5228, 0x9145, 0x4a49, 0x6a04, 0x5247, 0x6207, 0xc883, 0x7950,
    0x2295, 0x5a65, 0x6247, 0x6a45, 0x8933, 0x99a4, 0x7245, 0x91c7, 0x6288, 0xd0e4, 0x91e5, 0x6a86, 0x5aa9, 0x7a65,
    0x8263, 0xc10a, 0x6a8a, 0xb1a4, 0x7a86, 0x6ac6, 0x5acc, 0x72c4, 0x8285, 0xc965, 0xd925, 0xc1a4, 0x6ae9, 0x8aa6,
    0x72e9, 0xa264, 0x7ae7, 0x6b0a, 0x82c7, 0x2b78, 0x14a8, 0xd987, 0x7b08, 0x7b26, 0x8ae6, 0x9aa6, 0xb197, 0x732b,
    0x8345, 0xd9c8, 0x92cb, 0xa2e4, 0x6b6e, 0x736c, 0xc284, 0xb2c4, 0x9327, 0x7b88, 0x8b48, 0x3bd9, 0x7b6b, 0x8b2b,
    0x8387, 0xd267, 0x9b47, 0x9385, 0xda49, 0xcaa8, 0x3c3a, 0x938a, 0x9b88, 0x83cc, 0x7bcf, 0x93c7, 0x83cd, 0x9bc5,
    0xa388, 0xcb05, 0x258a, 0xda8b, 0xaba5, 0x8bec, 0x9bc9, 0xcb28, 0xabc8, 0x5cec, 0x8c0e, 0xbb88, 0xa406, 0x9429,
    0xca99, 0x9c27, 0x8430, 0xabe9, 0x942e, 0xcb6b, 0xac09, 0xcba6, 0x6c79, 0xac46, 0xb409, 0x944f, 0xa42d, 0xa44b,
    0xb42a, 0x9c6e, 0x9c6f, 0xe34e, 0xb44a, 0x8c93, 0x9491, 0xcc26, 0xb487, 0xbc4a, 0xbc6b, 0x9cb1, 0xacc9, 0xb48d,
    0xa4b0, 0xcc87, 0xb4cc, 0xbcac, 0xacd0, 0xbce8, 0x9cf4, 0xdc11, 0xa4f2, 0xc4ca, 0xbcef, 0x7e0d, 0xb510, 0xb54c,
    0xccb2, 0xd508, 0xc548, 0xb531, 0xb532, 0xa538, 0xd4d0, 0xc56a, 0xc54e, 0xcd69, 0xad76, 0xbd71, 0xb574, 0xd589,
    0xbd92, 0xbd93, 0xcd90, 0xd5ca, 0xc5d4, 0xd60a, 0xc5d5, 0xcdd3, 0xbdf8, 0xd5f2, 0xde2b, 0xd62e, 0xd611, 0xd5d7,
    0xde69, 0xce35, 0xde6b, 0xce36, 0xd635, 0xe5f5, 0xe66d, 0xd676, 0xd677, 0xdecd, 0xe6af, 0xce9a, 0xde97, 0xdeb8,
    0xeef1, 0xdefb, 0xef31, 0xe6f9, 0xef34, 0xe73c, 0xf756, 0xf778, 0xf7ba,
};
const uint8_t santa_zip[] PROGMEM = {
120,218,236,125,123,64,148,117,186,63,95,24,152,97,134,97,132,66,194,5,9,111,71,206,2,242,19,57,197,37,86,136,93,101,
35,76,232,28,53,73,193,212,61,42,45,150,209,78,70,133,117,4,69,220,194,56,72,107,176,186,64,2,107,133,161,88,216,154,
199,86,97,55,175,16,55,211,205,65,151,241,2,42,90,251,247,239,243,124,191,239,59,204,32,120,25,52,211,222,103,55,68,
209,65,121,63,60,215,207,243,121,28,28,20,83,76,49,197,20,83,76,49,197,20,83,76,49,197,20,83,76,49,197,20,83,76,177,
59,106,140,177,1,239,40,166,216,117,240,178,40,153,227,132,5,22,123,41,128,81,236,134,120,233,56,237,199,8,46,29,230,
124,5,47,138,221,16,47,101,230,38,132,34,125,75,91,77,140,130,23,197,134,204,90,152,244,78,157,217,92,204,88,147,169,
33,83,73,96,20,27,10,47,71,155,244,140,195,165,169,183,205,108,10,172,55,55,231,41,233,139,98,67,226,165,198,92,15,
119,194,88,37,128,98,50,155,204,109,101,201,10,92,20,27,52,20,209,27,191,54,115,37,98,82,49,128,226,87,111,54,183,
213,100,170,20,188,40,54,8,92,252,252,56,96,178,77,230,76,192,197,84,147,204,210,76,166,198,236,64,5,46,138,13,134,
151,179,167,41,115,97,126,189,125,29,245,102,158,229,198,152,76,205,74,178,171,216,224,120,105,234,59,74,213,209,209,
222,54,83,175,169,17,89,46,203,71,56,82,178,23,197,6,175,159,139,251,250,178,24,219,211,219,86,111,50,55,151,161,231,
194,154,144,196,80,113,164,184,24,197,100,188,236,217,35,242,92,86,217,215,219,119,218,171,178,207,92,159,221,217,
214,80,166,103,204,203,76,225,200,146,217,40,118,95,61,120,59,255,216,209,190,58,94,63,47,234,51,55,33,115,233,53,55,
102,38,55,55,150,181,157,206,162,164,183,33,153,62,214,209,162,224,229,254,10,39,76,159,108,95,208,96,201,189,125,
249,140,224,210,219,20,215,210,215,215,219,92,166,47,110,110,200,107,238,237,109,233,48,181,229,193,179,176,252,182,
60,5,47,247,9,94,42,43,25,79,48,142,246,218,55,20,100,172,190,247,108,50,91,212,219,219,150,197,242,241,22,9,110,61,
194,81,96,131,185,23,221,151,30,234,197,180,52,167,41,120,185,95,138,26,154,241,96,214,195,35,135,93,175,16,104,234,
59,141,84,215,84,166,130,175,233,53,97,184,216,220,92,147,199,244,101,103,204,0,12,202,233,100,83,131,50,112,188,63,
178,21,42,121,79,35,18,45,66,243,222,222,54,44,43,235,237,235,67,150,27,200,88,86,111,111,115,163,185,165,173,185,6,
48,81,149,153,204,230,70,252,106,83,91,153,94,193,203,61,141,22,175,64,41,109,201,234,53,153,91,188,2,77,109,101,113,
246,62,82,166,66,218,98,110,66,33,132,160,102,110,200,108,104,107,107,44,67,0,98,126,24,31,213,160,204,62,195,139,36,
197,238,229,40,116,154,71,31,22,131,6,137,201,220,212,50,44,206,1,203,50,247,118,148,17,213,229,108,175,169,76,31,87,
216,208,208,128,224,228,192,48,108,204,11,108,233,57,211,160,164,47,247,56,94,50,77,38,234,167,5,118,152,26,226,234,
205,61,166,230,188,56,251,31,41,181,253,155,204,71,99,40,221,109,1,238,2,11,251,122,107,224,192,216,25,83,99,179,217,
220,89,157,166,16,26,238,237,250,153,177,26,83,75,32,168,111,104,150,176,56,184,129,154,52,187,220,139,244,106,197,
230,150,122,115,95,223,30,52,95,144,217,50,36,52,77,120,193,192,134,198,230,178,158,51,205,133,113,82,102,196,20,226,
247,189,135,151,172,44,38,13,5,91,252,168,93,239,199,168,107,159,103,223,16,153,237,161,214,11,94,160,163,62,211,132,
222,75,159,169,183,24,110,171,195,92,83,147,157,135,34,41,175,161,179,97,65,168,148,42,161,242,54,41,142,230,158,35,
97,99,198,67,46,161,215,212,97,22,211,64,214,98,178,179,128,97,49,189,125,103,43,245,236,180,185,173,158,197,180,160,
76,234,237,69,30,19,211,219,86,86,211,112,164,48,59,187,186,173,115,129,151,4,151,100,83,125,103,181,82,39,221,107,
120,41,238,59,27,72,143,212,84,79,67,228,108,21,159,242,52,242,132,244,214,159,37,139,3,72,206,30,53,155,91,0,19,175,
198,222,190,94,83,50,185,155,198,236,178,26,192,37,187,186,185,179,65,246,46,205,205,205,71,148,58,233,94,27,34,199,
160,85,210,161,215,159,238,109,202,107,134,91,65,24,66,117,35,77,121,2,111,57,189,96,76,91,102,234,237,51,155,154,
224,180,0,66,228,187,104,218,161,138,78,203,3,92,66,3,211,170,155,165,214,46,43,59,83,221,89,29,170,224,229,30,33,97,
159,13,20,100,201,179,189,240,8,245,160,168,148,169,26,208,38,41,230,217,135,192,205,34,179,29,223,254,140,197,53,
154,76,109,45,53,52,115,236,237,53,215,232,247,244,245,182,229,197,101,102,23,230,165,121,197,164,85,55,148,241,124,
41,176,243,200,190,35,217,74,190,123,143,224,165,190,143,118,199,152,190,163,175,45,179,3,105,134,185,62,141,53,54,
148,53,244,118,228,179,54,83,51,61,72,214,212,104,79,77,13,23,3,79,101,162,62,46,240,210,214,124,182,175,7,240,211,
38,101,102,231,229,101,199,197,164,101,115,44,178,198,206,234,35,213,73,10,92,238,17,188,56,119,244,29,5,33,229,104,
159,185,76,149,133,0,210,152,167,215,163,107,159,215,214,219,123,26,238,193,140,42,41,208,212,224,103,231,196,49,175,
185,13,45,92,253,158,222,222,70,184,152,198,108,164,184,250,56,2,76,94,76,92,102,30,58,50,44,239,204,145,234,35,133,
74,117,116,207,0,38,205,12,192,212,129,115,128,254,8,218,36,168,139,98,128,151,180,192,6,204,120,144,239,226,9,151,
181,149,217,59,64,138,107,110,107,203,75,59,221,107,110,110,236,65,119,142,218,45,76,27,183,32,187,179,151,0,147,29,
163,111,60,211,89,93,93,168,184,151,123,40,225,173,71,33,211,215,219,66,253,18,106,171,53,45,202,71,250,18,199,180,
133,109,102,62,229,1,233,192,222,234,133,49,140,140,224,169,76,13,13,102,115,161,220,110,73,235,109,238,233,204,203,
139,75,43,172,238,132,119,201,78,10,85,178,151,123,105,194,136,161,96,159,169,6,65,73,79,164,131,54,52,94,27,145,90,
96,138,140,54,12,242,151,252,51,141,118,79,121,88,89,115,155,185,167,173,166,166,217,212,211,40,215,207,45,230,51,
103,208,181,67,81,125,164,115,95,97,82,168,151,2,151,187,86,22,219,53,50,50,99,136,76,117,115,22,10,152,204,108,164,
28,13,53,52,69,78,6,57,59,147,213,247,180,53,216,63,161,78,110,70,210,92,152,148,76,153,175,120,21,150,223,211,216,
115,36,155,114,152,234,125,213,217,147,85,42,5,46,63,52,78,88,204,209,74,251,241,130,111,248,211,245,52,221,105,66,
74,26,167,79,42,108,238,107,3,231,5,227,35,83,67,53,13,145,51,245,204,78,121,31,140,163,192,97,168,206,244,74,67,230,
91,195,255,170,122,211,153,230,51,213,161,73,217,133,213,213,217,113,78,14,42,173,86,165,140,143,126,32,184,36,119,
36,243,33,97,147,169,105,24,83,228,22,83,83,75,31,166,200,200,75,107,240,236,252,204,230,6,76,145,245,245,109,157,53,
61,24,34,39,121,9,154,63,75,206,98,183,30,237,10,155,207,156,105,200,79,78,203,171,105,224,245,115,83,79,227,153,35,
217,42,191,56,0,166,48,34,53,61,37,194,223,215,87,173,86,0,243,195,20,55,167,233,33,20,155,236,34,146,48,105,138,140,
174,61,146,94,48,248,123,205,103,145,76,248,129,106,139,2,169,166,166,186,26,143,182,48,137,15,145,153,87,93,96,115,
243,173,215,189,204,175,176,243,12,150,142,210,0,24,206,254,238,57,179,239,12,144,227,233,19,61,179,112,165,49,55,55,
7,102,204,88,224,171,248,152,59,174,255,70,187,235,230,22,61,88,38,205,121,246,116,72,88,241,209,69,228,54,204,230,
166,124,154,34,163,93,135,230,29,43,238,105,44,171,169,62,146,151,153,221,96,238,204,150,171,154,154,182,198,206,60,
123,218,188,4,152,158,206,178,228,204,50,56,173,186,158,158,230,35,251,178,125,82,140,70,99,174,49,5,120,201,53,30,
31,159,97,204,201,153,29,160,32,230,78,193,37,95,36,20,104,212,183,181,244,214,35,158,212,216,85,193,160,185,219,119,
182,206,47,31,83,158,52,22,218,216,3,188,52,9,210,1,166,130,128,75,225,145,51,103,170,37,184,120,181,53,116,238,75,
178,203,137,133,162,108,62,131,34,43,179,166,161,173,167,231,8,218,45,158,169,169,9,193,17,9,177,222,0,77,238,108,7,
7,35,121,153,220,194,100,5,49,119,134,169,98,230,202,59,44,240,180,169,172,6,30,198,78,247,130,230,110,102,27,226,
208,105,224,37,14,83,228,166,94,78,58,72,6,117,50,51,15,112,73,74,194,20,185,89,170,106,26,58,49,21,180,239,179,112,
192,244,244,96,172,136,55,251,10,65,123,113,246,241,241,246,244,246,214,177,116,184,25,99,236,108,120,153,220,130,
157,205,29,71,179,20,196,220,1,188,168,26,8,48,32,193,129,110,224,213,214,139,169,160,157,13,18,128,4,83,100,188,64,
19,213,207,216,20,50,229,177,252,190,158,230,204,180,76,112,14,226,244,105,213,251,164,169,96,220,153,125,251,246,
101,219,251,89,226,8,42,61,189,61,232,241,46,165,250,153,49,103,141,70,203,84,186,148,244,244,212,244,12,2,77,110,
238,190,142,211,167,155,166,42,60,152,219,159,185,48,191,102,26,250,52,241,85,143,60,52,237,179,237,222,66,6,225,165,
190,173,205,196,251,184,216,17,106,41,59,138,30,76,77,160,95,26,13,5,51,3,105,56,24,51,236,169,32,60,12,229,48,189,
103,246,225,47,234,225,171,227,121,54,211,106,52,62,177,137,41,48,64,6,152,217,119,250,244,233,163,14,78,10,94,110,
103,253,124,52,80,236,28,246,157,110,170,4,9,14,97,196,143,119,213,134,129,64,85,166,52,69,174,67,251,165,175,183,
167,25,20,76,22,152,134,142,90,77,77,92,92,26,159,10,150,241,169,224,48,80,233,149,189,15,73,204,190,196,244,244,196,
224,0,95,15,242,48,206,26,157,127,112,44,89,98,74,234,226,197,198,15,218,58,58,106,236,222,214,86,108,176,175,123,
126,31,41,239,96,55,168,13,189,53,83,35,61,74,80,240,135,183,149,193,167,200,109,153,122,172,8,97,214,35,134,200,128,
97,82,115,94,15,77,5,211,178,211,244,13,52,21,204,30,206,162,0,211,68,111,61,114,230,235,109,159,124,178,173,162,162,
168,192,152,233,133,62,157,111,128,127,112,68,112,244,244,5,75,11,11,107,106,26,26,91,154,154,22,41,154,83,183,81,33,
1,29,123,82,222,241,59,107,174,111,52,163,169,65,204,21,210,247,226,33,195,238,76,145,79,145,155,177,212,220,208,216,
107,174,150,218,45,172,161,183,173,167,49,47,47,109,65,53,77,5,11,179,23,248,13,99,228,16,144,75,72,41,45,173,250,
228,147,170,210,227,89,69,69,21,21,139,67,67,253,66,167,79,159,158,148,156,188,40,43,191,184,174,190,169,169,105,79,
101,229,34,5,47,195,79,90,98,164,162,54,6,124,38,136,100,28,237,109,201,203,68,159,61,147,245,43,239,176,252,163,122,
187,95,31,77,123,115,239,153,134,154,51,189,189,13,42,73,149,193,220,6,167,66,77,251,234,206,78,52,237,66,61,134,3,
151,138,109,4,148,156,216,210,170,170,170,197,107,28,10,42,182,109,219,246,201,7,201,113,105,153,105,139,22,45,2,98,
96,89,249,176,44,165,209,123,27,234,231,62,174,188,195,64,174,109,105,233,235,61,10,74,118,76,76,99,99,77,61,53,76,
77,146,242,78,75,163,253,233,5,102,140,102,83,117,118,118,163,169,231,140,8,8,172,222,220,216,211,152,13,188,236,59,
130,254,90,40,211,12,103,162,233,155,146,154,154,18,27,225,195,10,74,97,17,139,63,1,108,182,237,53,247,157,174,203,
203,202,202,66,12,210,123,5,198,196,196,0,57,138,98,230,237,96,28,156,38,192,80,150,107,202,195,162,70,175,185,41,
143,197,52,55,160,20,238,200,95,100,50,153,234,249,48,185,198,254,231,233,213,216,118,166,177,48,78,95,8,166,183,152,
10,6,154,207,52,131,133,189,128,240,82,157,164,70,13,63,140,177,32,114,106,141,193,211,83,163,242,204,41,40,200,1,
102,0,151,170,207,58,207,162,91,184,6,94,37,153,89,153,242,184,111,199,152,168,151,0,83,7,169,3,47,208,155,122,73,
118,63,171,173,185,44,175,141,148,84,76,52,107,68,72,25,134,242,14,75,107,64,244,169,201,138,67,73,84,111,51,21,76,
202,174,222,183,111,97,6,38,60,169,41,179,19,226,198,219,141,24,198,116,6,207,136,28,106,181,228,16,100,74,171,218,
128,151,211,78,129,197,249,138,36,217,157,224,192,237,129,78,19,237,32,99,55,195,84,70,36,73,144,154,66,5,105,50,143,
86,203,134,87,84,39,53,96,42,216,152,79,83,193,98,203,84,16,213,186,46,120,225,7,123,115,168,255,106,92,138,71,189,
56,65,107,167,15,96,90,157,193,59,197,152,145,193,27,116,4,153,35,103,207,158,109,114,112,42,206,82,224,114,219,1,
163,39,14,28,23,222,97,129,240,47,45,71,243,235,65,130,243,99,170,236,54,161,188,19,55,12,18,156,0,76,53,159,10,198,
101,150,65,165,189,178,151,79,5,89,240,98,52,94,11,50,104,42,152,27,122,220,128,167,156,147,179,52,206,30,196,48,103,
15,15,143,232,197,139,83,83,103,207,158,189,122,245,7,213,251,26,155,209,207,237,72,142,41,86,100,85,239,0,96,226,
204,164,164,18,71,117,16,186,176,53,38,236,103,52,144,142,45,43,67,190,139,13,246,142,97,144,224,172,0,3,212,101,55,
52,128,35,213,88,141,101,248,136,244,132,224,132,217,41,193,17,212,175,247,119,136,32,216,160,109,127,180,248,150,75,
107,166,157,238,23,186,244,131,15,86,47,93,186,32,51,51,191,178,174,233,104,11,193,229,232,158,186,98,101,2,112,39,
34,82,25,194,80,49,213,207,71,137,60,153,221,220,216,214,75,109,58,150,118,198,212,176,96,17,56,107,114,247,213,222,
120,33,0,131,56,180,79,158,10,50,127,127,76,5,125,60,153,143,209,40,70,60,176,157,205,167,79,159,205,191,197,60,134,
177,15,246,29,193,218,107,99,67,77,94,190,176,226,202,186,61,123,234,234,246,40,225,232,206,0,38,6,106,79,156,52,121,
22,36,56,166,138,43,236,49,55,82,120,202,66,69,211,9,127,144,29,42,147,224,22,49,251,61,76,15,31,11,118,86,47,80,57,
139,169,160,78,231,204,156,131,211,81,14,75,115,193,13,192,203,233,124,118,75,109,18,198,150,30,49,153,240,231,58,90,
154,42,139,139,139,147,253,226,208,163,203,66,151,174,178,56,95,17,176,187,51,147,35,40,29,244,130,52,137,116,151,
206,194,160,100,106,193,120,135,165,53,54,55,54,194,31,8,90,19,243,42,6,9,110,24,83,193,35,240,48,61,71,10,67,29,144,
110,104,121,125,171,194,156,39,54,53,37,37,17,67,158,116,152,177,177,163,163,35,243,250,99,193,129,245,49,139,222,
217,118,26,217,45,0,211,84,87,89,151,233,166,245,139,73,203,202,167,6,93,113,190,210,113,185,189,36,126,137,51,137,
221,247,38,200,28,244,157,5,73,229,52,226,80,93,111,83,25,150,50,170,11,11,179,65,177,149,154,245,172,254,76,67,103,
222,48,166,130,11,104,42,216,185,58,163,32,135,215,207,227,245,192,139,198,51,34,54,49,54,34,34,98,246,236,165,171,
63,248,0,99,30,56,186,235,212,192,140,249,38,44,206,49,162,116,94,60,59,218,151,154,54,1,5,123,219,4,92,90,234,43,
235,234,30,117,15,94,182,52,83,68,165,124,165,255,63,36,137,159,21,239,177,99,239,147,213,237,161,134,86,37,240,18,
195,233,77,125,189,245,130,4,151,7,105,12,140,145,17,141,10,197,10,143,253,36,56,75,95,205,107,245,222,206,51,104,
222,99,44,184,179,170,168,212,56,83,165,210,6,68,71,71,68,68,79,79,202,204,43,171,175,231,99,158,161,162,8,151,243,
54,204,70,224,162,198,28,117,90,114,140,185,207,231,20,149,30,33,255,66,225,168,190,110,79,157,251,195,115,215,149,
128,145,133,200,148,159,175,28,41,25,228,137,231,115,23,177,200,108,178,227,187,9,199,61,250,206,238,137,217,99,54,
161,147,6,173,99,180,119,243,168,170,230,36,56,98,29,128,52,41,241,176,89,77,231,112,164,49,24,155,156,139,185,142,
52,22,156,126,33,186,2,99,30,154,11,78,95,176,96,65,50,31,242,32,231,200,47,46,70,11,127,144,167,12,80,7,34,193,242,
207,224,29,185,130,130,92,234,229,22,20,188,241,70,69,81,21,240,34,210,23,100,184,175,17,94,86,77,124,141,187,151,
252,213,211,20,188,12,252,66,182,153,73,4,69,143,85,98,59,106,71,166,207,131,144,74,159,25,202,94,240,34,42,144,38,
77,89,144,83,232,105,203,6,88,64,130,243,42,60,210,220,152,39,220,11,73,99,20,218,63,167,158,73,142,165,170,32,117,
49,53,236,81,63,99,200,179,237,147,78,44,39,101,231,101,98,182,19,19,72,67,158,152,152,228,228,24,213,96,112,41,62,
125,246,116,227,6,52,227,10,168,144,42,5,216,182,111,223,184,100,201,198,205,2,47,29,194,189,236,241,113,119,127,248,
233,7,71,142,122,170,118,19,28,204,227,115,21,188,12,148,185,238,48,159,198,55,222,30,59,121,42,130,52,105,134,148,
74,26,167,190,64,68,37,6,155,66,13,113,92,232,32,45,48,169,48,47,175,140,223,115,134,123,57,178,207,254,182,29,155,
109,52,166,167,196,6,235,130,105,42,88,154,75,83,158,79,62,53,161,109,223,84,156,159,181,40,89,47,165,176,250,65,54,
18,73,8,28,41,138,105,111,78,65,81,65,1,135,75,145,49,117,246,179,243,230,205,123,203,10,47,112,47,117,158,186,17,15,
62,8,188,60,93,82,254,216,163,25,229,222,10,94,36,191,160,183,236,11,55,246,182,4,146,80,182,159,189,165,174,31,246,
144,105,174,200,136,100,219,200,55,216,33,147,145,68,44,219,188,50,153,4,23,211,73,164,73,251,219,118,224,211,122,
122,122,123,170,52,177,104,227,34,148,16,104,170,118,210,158,201,251,234,228,172,69,150,62,172,21,90,44,101,208,228,
232,133,71,142,28,252,108,251,246,162,162,130,156,92,106,213,108,168,218,152,176,153,240,178,228,221,109,59,143,180,
117,0,47,112,47,117,123,178,189,61,61,30,2,94,70,62,182,170,100,20,156,140,226,95,100,253,192,14,193,157,220,3,77,21,
40,31,119,180,213,216,253,173,79,109,149,70,16,94,226,24,60,139,169,173,175,247,12,201,156,162,11,147,212,88,216,211,
155,22,152,156,153,21,131,206,93,231,190,106,137,238,100,127,98,238,140,177,96,58,82,213,12,138,43,176,42,211,217,
179,189,101,14,126,89,89,214,96,151,97,226,49,121,230,194,13,27,54,111,219,94,81,96,76,95,60,123,186,193,144,66,80,3,
92,54,190,49,239,177,138,109,27,1,151,23,222,220,184,117,31,154,255,194,189,236,9,246,247,246,13,13,125,8,128,129,
143,25,245,212,186,209,10,94,36,105,2,83,135,16,129,131,194,87,13,73,169,228,249,13,231,81,102,147,148,10,69,163,26,
52,212,10,227,120,6,173,106,236,227,36,184,152,204,234,234,26,162,55,101,135,14,179,157,65,99,65,31,12,5,209,161,75,
197,220,104,231,206,189,205,200,74,90,2,99,22,101,49,43,156,4,76,94,184,114,195,230,205,219,9,39,169,137,17,41,70,32,
107,231,206,213,75,67,23,115,148,229,110,120,119,222,188,200,138,237,21,155,223,88,242,38,236,139,147,71,90,40,28,
161,161,91,25,28,236,227,27,26,183,104,209,227,15,142,26,5,192,76,252,129,224,242,35,38,76,72,229,179,170,161,23,203,
170,129,38,210,12,196,41,93,187,151,62,228,189,82,56,24,164,49,109,53,166,190,158,106,177,116,200,73,112,103,106,10,
171,27,170,209,105,67,23,38,105,216,112,113,246,208,121,36,24,23,167,160,215,178,180,176,166,161,9,143,153,143,121,
178,146,105,19,210,89,184,19,0,161,40,39,3,153,142,143,65,227,172,114,94,88,80,1,219,86,81,68,63,20,149,22,33,209,
221,188,100,222,188,231,81,92,1,48,128,203,187,151,47,183,3,46,71,49,45,170,203,11,14,14,14,0,94,208,222,77,126,212,
125,228,40,119,246,3,61,146,49,33,8,142,207,78,114,249,241,33,134,101,9,9,126,144,109,155,98,90,144,182,144,32,49,88,
182,195,26,8,74,82,42,205,53,68,154,108,147,82,163,74,146,198,40,36,78,19,56,147,213,11,60,134,251,253,131,212,218,
139,143,5,87,47,205,204,164,118,61,5,144,163,71,145,164,70,175,150,221,73,122,98,132,191,183,206,217,89,254,126,245,
205,37,160,108,147,173,98,251,246,109,219,183,85,204,91,178,36,151,227,101,243,91,111,190,185,229,212,169,221,127,4,
92,8,47,213,115,253,131,39,199,197,241,202,60,63,75,104,68,255,0,174,101,12,207,164,240,191,103,199,253,232,0,3,117,
63,174,66,122,218,220,196,29,2,177,177,235,77,109,101,195,227,5,145,148,10,40,222,73,113,141,103,76,66,32,12,238,197,
212,124,166,129,40,77,71,64,177,141,179,144,224,236,207,120,23,172,174,222,71,99,193,250,50,180,89,242,249,51,165,
209,96,229,236,167,211,83,99,35,252,61,225,78,250,91,253,201,71,65,96,217,89,0,180,160,142,146,108,155,64,206,198,37,
47,188,80,180,77,0,230,221,23,150,108,121,103,86,84,212,103,151,79,238,249,168,238,181,229,158,62,1,161,161,113,201,
212,208,25,188,145,115,187,193,226,50,49,132,163,5,134,31,230,77,248,145,1,6,52,91,174,124,92,135,84,195,36,174,45,
131,206,68,82,77,195,210,245,33,86,182,169,185,33,211,43,27,143,179,158,223,86,173,236,105,62,211,153,231,21,186,128,
72,182,171,99,49,223,73,73,156,61,59,122,170,189,159,132,133,238,53,153,204,210,88,176,178,216,79,227,17,152,44,88,
216,232,212,89,226,191,252,14,46,97,245,157,237,44,2,119,251,19,192,229,179,207,62,163,55,132,153,207,62,219,246,238,
11,111,190,64,112,41,34,192,108,124,118,198,140,25,241,241,221,151,79,253,241,47,95,28,10,70,17,38,153,193,115,209,
34,195,157,123,122,252,111,233,58,129,176,34,193,69,0,230,199,225,97,44,195,53,90,38,195,250,97,12,230,130,201,141,
152,30,83,210,75,247,80,169,123,194,134,163,235,227,7,41,149,158,206,154,180,236,76,33,141,161,135,78,11,209,164,84,
136,33,213,157,91,11,74,33,142,177,120,53,177,224,38,219,129,24,74,79,48,124,54,139,57,15,141,5,93,53,30,16,177,44,
46,230,20,132,126,146,109,64,52,229,186,21,219,137,193,101,222,91,64,233,74,21,71,73,191,1,47,47,60,75,112,41,40,130,
193,197,68,197,199,199,239,111,63,16,18,178,229,212,114,48,121,189,189,189,169,114,247,244,12,13,53,120,56,223,153,
199,199,216,212,195,23,174,94,125,115,222,60,107,188,16,96,158,29,241,99,0,12,59,122,148,103,21,184,158,123,26,147,
228,166,14,44,125,32,231,104,44,163,71,75,74,217,68,118,90,100,42,27,198,116,199,43,251,8,46,217,225,202,42,228,19,
98,144,73,247,116,162,157,171,103,1,179,51,80,194,102,80,83,117,246,113,7,35,145,224,140,121,49,183,0,25,81,26,207,
92,153,179,179,205,124,86,204,121,234,104,44,232,54,119,101,102,94,62,141,121,138,243,3,81,59,139,154,136,231,186,17,
254,153,103,169,63,183,147,86,67,208,20,174,178,0,134,255,248,214,146,37,225,192,75,1,154,119,104,223,109,222,185,
247,143,81,241,145,207,61,49,118,236,138,3,9,6,130,139,100,158,158,190,190,124,219,241,14,60,143,53,87,97,223,70,205,
152,49,111,30,253,247,99,3,12,230,60,29,180,123,152,12,81,12,63,58,135,74,107,100,53,141,53,121,189,167,43,245,72,95,
76,148,211,212,183,13,71,40,95,0,6,218,146,201,121,184,59,133,119,170,171,113,180,33,33,101,54,104,147,169,193,196,
104,90,236,192,132,214,65,203,233,163,56,247,192,110,174,198,116,142,94,185,97,219,54,212,193,123,5,237,128,26,107,
123,42,221,221,99,203,107,151,242,180,52,45,46,212,59,177,162,162,32,35,85,212,68,188,203,123,20,19,161,182,79,138,
56,94,250,67,209,103,248,233,182,205,111,205,155,23,207,253,75,1,65,166,116,231,190,166,188,71,34,35,195,198,142,29,
251,132,179,129,66,145,5,49,62,1,62,190,1,30,119,224,249,177,227,132,151,191,70,1,48,220,100,188,112,192,140,185,251,
128,193,34,51,1,6,151,196,160,140,157,204,149,143,65,179,167,251,185,102,82,62,54,153,168,5,219,214,56,44,182,170,88,
67,38,153,131,198,78,161,164,162,101,158,177,254,222,254,104,130,57,96,206,183,216,184,152,147,224,114,247,118,156,
62,219,52,254,1,118,3,180,76,158,189,120,113,1,92,70,81,70,172,247,164,167,138,138,8,47,242,88,48,203,125,196,228,
185,115,163,67,189,125,124,252,253,253,167,39,250,120,106,156,109,72,45,201,149,123,90,218,170,80,14,125,34,156,10,
79,116,63,225,53,210,230,183,144,176,108,166,88,132,4,166,168,162,106,231,190,150,163,117,249,47,62,18,50,118,236,4,
157,193,32,33,134,255,31,47,238,227,19,60,249,182,139,30,50,253,37,194,203,165,168,160,200,248,25,241,132,23,139,131,
89,242,227,200,97,132,242,49,232,146,245,42,146,14,36,186,36,107,164,4,181,12,156,236,94,19,132,84,232,30,234,48,139,
106,45,24,42,68,130,3,213,22,180,38,134,39,168,210,233,104,183,135,57,167,83,147,77,144,224,140,164,141,209,225,228,
52,36,171,137,63,245,232,116,62,73,166,93,145,197,169,207,190,181,173,168,116,47,141,145,209,41,161,177,96,160,206,
59,0,251,205,15,63,28,187,106,53,34,210,99,163,7,68,13,12,41,98,138,91,170,224,95,164,88,212,95,82,11,188,228,8,188,
32,187,217,185,183,177,165,227,104,93,101,101,101,126,113,28,79,119,189,229,148,151,240,226,109,240,246,159,124,187,
245,200,216,71,151,174,18,98,254,26,18,18,18,30,14,204,204,176,201,121,231,61,114,215,1,131,2,134,179,83,248,88,112,
15,22,215,155,178,160,172,78,229,81,82,35,234,36,172,31,162,194,169,25,230,178,13,83,37,113,192,144,54,134,86,37,145,
224,84,196,130,243,73,37,22,92,10,103,193,45,254,128,218,169,122,135,65,89,147,60,2,205,92,185,161,200,200,105,42,
160,29,20,108,120,119,9,141,5,57,94,58,248,156,103,79,157,193,211,205,221,157,230,60,203,215,173,27,243,98,109,201,
96,35,70,85,19,186,115,85,124,46,249,217,54,222,173,227,111,138,54,191,59,99,70,148,145,103,187,232,227,85,241,241,
209,105,14,152,202,52,95,79,201,193,208,143,6,79,114,94,6,131,79,112,68,244,237,213,35,99,135,47,93,186,64,128,249,
47,119,247,145,19,194,0,24,139,131,17,152,9,113,188,235,128,81,53,81,218,66,2,59,164,148,93,15,177,131,102,126,63,23,
122,45,104,215,121,33,219,237,44,83,13,251,147,8,214,100,103,97,112,10,175,159,103,6,140,231,226,24,193,137,137,196,
130,139,157,189,16,219,26,68,130,107,186,118,119,93,140,6,23,110,40,218,94,192,151,128,104,177,168,52,183,116,243,
187,244,189,183,113,115,213,94,122,174,34,28,21,107,12,30,15,1,47,15,62,56,119,213,242,145,163,222,169,29,148,240,82,
83,32,225,165,138,203,46,80,182,82,68,255,109,68,61,244,124,1,255,121,105,41,38,151,59,233,149,59,234,144,56,251,120,
83,134,11,94,48,192,162,195,91,114,48,158,58,68,212,96,255,128,219,227,99,164,246,250,225,11,23,46,209,255,15,63,243,
204,127,141,112,15,137,156,97,13,24,74,129,1,152,187,60,30,0,41,187,183,151,43,31,147,82,118,94,102,163,169,177,87,
44,195,35,223,173,9,45,54,159,105,204,28,246,193,66,8,237,196,85,3,49,146,54,70,85,81,81,238,194,0,68,165,136,4,144,
224,160,141,193,89,112,32,193,53,85,218,112,29,69,41,188,112,3,146,21,99,74,97,225,204,244,12,242,45,185,155,65,82,
121,126,243,70,194,203,155,27,171,246,138,177,224,30,132,163,76,124,239,251,250,113,196,60,6,39,243,244,170,107,166,
141,206,0,222,134,28,9,47,165,0,14,199,11,25,234,179,248,200,200,39,72,249,50,135,240,130,57,55,125,204,184,58,63,63,
201,199,219,59,161,160,32,90,74,132,104,79,214,199,223,71,67,33,213,19,72,242,80,13,107,137,138,204,241,103,63,251,
25,125,199,190,116,225,18,60,204,133,227,135,63,255,112,42,115,28,17,110,83,35,205,136,138,138,10,122,114,205,225,
143,244,119,19,49,212,246,55,211,221,6,206,82,201,132,39,104,236,235,160,52,6,120,105,110,104,54,159,105,88,224,37,
53,237,234,178,236,199,139,199,226,28,240,82,56,9,46,247,210,3,196,75,218,86,186,122,250,76,88,146,164,116,64,141,89,
204,103,250,55,76,120,185,140,82,56,39,53,194,59,20,237,196,142,157,233,198,162,237,232,239,27,159,123,54,220,88,1,
222,1,198,200,111,190,123,144,143,5,121,53,29,135,39,136,185,96,242,227,35,128,150,145,35,71,141,97,253,143,196,35,
122,33,53,96,138,114,210,83,114,10,42,136,246,64,84,186,28,97,98,247,36,60,60,60,68,12,185,5,49,162,170,20,229,85,
206,130,69,72,88,34,114,171,42,140,58,233,175,230,172,163,136,228,169,209,16,100,224,108,2,156,135,209,111,248,217,
47,127,249,179,95,254,1,246,75,224,69,253,209,225,195,199,9,46,159,127,78,141,175,9,114,6,131,55,51,162,254,242,237,
85,110,151,142,175,185,155,30,6,156,168,150,250,62,136,148,66,170,201,140,14,151,170,197,92,95,3,205,176,50,92,159,
59,211,211,38,157,207,101,139,234,211,58,203,134,195,130,67,65,82,144,78,36,56,163,131,3,197,2,210,58,56,219,84,104,
195,130,139,137,209,75,216,164,114,185,98,123,65,70,172,191,14,153,184,186,227,236,217,142,189,160,190,229,164,196,
198,18,161,41,157,66,201,179,128,203,155,251,175,116,29,65,250,130,129,81,93,221,116,250,126,7,94,240,138,143,63,140,
81,242,8,225,83,60,131,103,23,0,41,198,212,88,60,100,21,243,165,12,168,148,123,20,164,205,36,43,150,142,55,25,233,
139,159,8,15,11,139,128,42,67,186,180,47,77,13,26,180,99,162,81,77,199,230,150,22,24,131,101,40,107,40,34,249,208,22,
2,16,227,131,89,228,45,85,74,86,126,154,253,236,15,178,253,246,215,220,193,172,249,252,248,71,64,203,231,4,9,230,22,
206,107,36,128,229,175,151,174,202,6,255,115,225,238,156,210,145,130,102,11,88,147,164,124,124,186,183,183,143,238,
161,146,128,101,77,90,33,212,73,27,250,133,178,245,109,141,205,118,179,178,89,0,121,120,99,74,48,227,36,56,99,41,79,
54,185,214,193,75,212,184,143,81,89,111,115,200,17,40,49,216,83,35,156,140,49,119,223,78,116,220,18,131,19,211,11,74,
41,16,205,128,219,169,216,92,68,115,228,83,151,79,109,71,33,195,231,130,229,62,158,158,1,161,49,201,178,46,11,173,63,
123,7,248,147,32,148,191,65,35,125,18,7,21,165,65,84,97,209,90,116,98,98,42,229,220,248,127,74,194,99,40,75,30,142,
142,78,160,95,162,208,71,156,96,74,114,50,12,26,255,84,96,40,65,150,16,6,71,203,219,223,95,71,41,24,54,17,124,130,61,
244,55,31,34,16,124,254,235,69,55,185,190,255,53,199,202,175,127,253,235,95,254,231,127,62,58,13,223,24,83,159,121,6,
152,249,252,37,241,104,66,226,209,138,137,250,235,213,126,3,110,16,175,238,142,131,97,249,116,70,12,172,253,182,178,
228,22,94,38,145,127,161,123,168,121,101,13,96,218,150,65,88,29,205,18,49,104,182,91,154,148,254,180,6,132,0,212,160,
42,29,79,20,4,9,174,170,153,240,162,118,202,207,74,14,180,208,84,124,45,17,72,122,188,1,70,43,222,1,222,65,235,4,125,
53,234,219,139,57,242,11,91,14,212,206,143,250,227,197,243,71,246,212,85,62,157,64,120,137,227,241,45,57,46,128,202,
24,52,74,60,45,72,145,41,156,228,78,0,150,148,196,8,74,182,19,184,205,156,57,125,250,168,81,163,30,12,141,11,69,225,
19,155,152,154,33,162,82,21,186,51,21,179,13,17,169,25,5,25,190,76,254,247,32,34,249,120,243,100,70,229,172,83,169,
245,55,13,24,198,198,189,128,57,213,11,207,8,64,252,18,72,249,217,175,127,249,203,255,124,243,207,127,126,123,203,59,
143,188,253,246,147,46,83,95,122,70,122,53,246,96,80,212,95,162,46,89,161,229,18,10,238,227,23,46,124,206,238,74,166,
11,109,138,186,64,198,239,161,234,233,210,101,111,27,141,28,123,154,65,152,4,92,50,171,59,77,157,53,210,90,73,115,51,
177,178,237,247,100,164,69,10,173,64,74,21,68,126,128,198,44,245,230,213,14,152,11,170,228,114,25,249,66,122,172,143,
78,244,216,232,23,54,23,89,241,14,182,131,119,176,125,219,182,55,150,44,153,197,59,38,64,204,198,103,151,96,48,24,31,
116,229,220,161,63,254,181,125,55,17,237,64,132,227,72,153,60,61,116,32,82,164,191,76,66,42,145,171,128,150,224,96,
36,219,100,73,176,5,73,73,143,35,233,121,40,57,46,142,58,44,193,177,41,233,188,118,175,162,20,221,24,145,154,83,0,7,
99,81,182,211,161,205,171,225,177,83,165,114,0,94,110,246,152,0,251,232,47,68,223,91,242,246,51,76,100,47,191,254,
237,31,254,240,143,115,31,191,240,103,216,11,127,254,203,95,222,126,161,255,47,204,92,172,226,16,15,69,248,223,165,
227,199,143,127,126,119,252,75,158,80,62,54,183,16,219,37,205,140,165,120,63,232,41,155,27,147,56,139,223,43,109,31,
88,2,130,22,147,61,60,86,54,247,30,120,150,137,60,8,32,65,200,221,176,115,95,35,53,218,154,22,101,197,36,83,185,76,
13,219,68,127,131,212,142,157,188,48,103,231,167,57,233,5,28,45,50,237,64,226,29,188,241,194,11,111,81,223,94,140,5,
223,226,115,228,83,237,229,97,33,199,218,241,20,125,184,121,123,135,102,101,133,122,14,90,185,176,104,224,37,149,188,
75,68,48,109,157,44,72,131,101,146,165,141,1,225,50,20,63,139,243,245,197,43,17,100,50,120,240,220,70,137,111,78,78,
186,78,126,144,84,35,121,123,51,145,108,57,56,169,213,55,137,23,230,135,120,242,209,95,191,189,116,245,2,90,41,44,
243,155,203,223,254,225,15,127,61,117,234,88,24,146,237,183,81,239,189,253,194,12,55,203,43,177,151,172,227,16,245,
102,144,11,35,35,62,252,254,93,202,95,188,232,228,161,25,249,174,158,95,134,233,109,138,91,116,22,51,36,47,174,100,
155,236,151,93,141,31,85,148,169,55,83,56,26,158,152,130,10,201,196,98,35,158,19,88,112,101,245,77,45,146,214,65,229,
34,227,54,42,151,131,45,17,136,176,83,208,76,188,131,42,174,25,87,245,137,60,17,228,180,3,194,203,187,219,182,21,137,
190,73,233,214,157,127,156,17,21,63,127,197,132,144,144,119,118,83,183,222,83,234,197,134,46,66,177,52,216,28,153,77,
70,60,2,92,98,17,36,167,115,152,112,139,139,139,11,245,29,3,27,225,38,115,130,1,25,208,54,121,234,11,31,83,154,99,
140,96,253,254,18,31,22,240,97,78,14,212,149,190,57,188,124,116,245,194,135,207,140,127,31,97,101,36,99,211,78,157,
58,245,207,223,254,246,151,167,222,125,235,141,103,159,13,139,28,59,114,236,216,81,115,254,253,223,229,60,201,239,18,
143,65,72,112,209,197,227,117,246,97,148,78,248,255,84,118,183,138,105,32,6,44,254,182,52,142,23,83,115,11,106,234,
178,80,174,100,155,157,221,156,151,148,156,153,151,108,145,178,245,26,150,127,241,242,240,93,74,36,56,176,224,56,157,
169,142,107,29,212,229,207,78,141,245,145,160,98,169,159,13,123,136,167,114,45,239,128,143,124,16,143,222,226,115,
100,14,152,170,189,141,13,79,134,7,69,134,132,88,230,130,2,47,190,190,212,141,25,100,42,200,124,251,241,18,157,228,
75,45,56,164,197,42,242,25,6,29,20,95,156,153,156,78,209,238,129,79,68,34,2,83,41,143,74,5,139,157,45,41,47,138,106,
111,79,233,119,222,52,92,48,128,254,22,201,42,99,199,47,189,253,226,97,196,150,83,167,190,254,237,111,255,246,127,
191,255,253,255,253,241,237,183,151,172,216,254,46,136,90,47,236,248,111,233,147,188,47,240,194,179,22,52,241,8,45,
84,106,127,184,230,238,53,96,104,237,3,120,193,9,33,104,180,180,245,224,191,66,74,130,189,146,170,219,170,123,219,
146,99,32,178,238,135,13,231,97,74,217,210,67,242,91,240,193,62,104,99,64,28,163,56,223,194,130,163,119,243,109,235,
103,3,93,51,162,84,152,120,7,21,21,22,188,112,172,124,66,254,101,222,188,89,188,51,75,1,9,93,216,198,142,163,149,175,
61,73,120,25,167,49,200,125,123,222,73,243,245,196,56,73,55,240,139,203,116,192,11,210,151,88,84,77,212,215,215,105,
84,41,17,26,103,222,76,225,169,211,128,221,3,52,91,18,211,141,188,188,222,86,26,45,19,134,224,96,116,8,66,253,132,
242,91,98,112,63,41,138,158,11,237,167,218,127,251,219,255,253,253,239,127,255,213,219,127,126,251,247,220,182,197,
63,245,31,18,94,14,115,176,92,224,254,133,122,120,31,126,254,225,251,207,124,248,249,251,119,183,95,231,69,28,184,
184,74,12,143,26,73,40,59,148,211,209,188,122,232,96,97,89,102,92,97,117,89,3,151,178,29,214,129,75,230,251,1,45,35,
181,161,175,86,92,92,153,175,117,246,136,65,79,183,172,140,152,42,89,182,245,51,125,250,24,206,83,169,178,240,14,68,
2,195,199,131,232,211,205,152,241,172,52,71,166,57,15,245,119,65,132,168,196,90,179,179,174,31,46,194,197,96,248,24,
237,201,108,31,88,64,46,105,54,80,250,130,132,87,124,70,111,66,139,97,0,90,250,41,89,232,183,4,167,100,24,11,208,18,
206,9,176,0,70,133,48,164,182,79,141,224,35,49,135,62,156,212,115,245,234,159,126,69,120,249,98,201,146,249,28,46,
255,241,255,34,31,147,241,66,236,6,68,161,227,244,31,106,236,11,87,143,191,255,218,107,143,179,7,238,238,16,9,82,217,
38,120,22,115,115,67,111,239,153,108,73,52,129,14,22,54,131,148,13,22,63,41,31,47,72,242,27,22,92,216,234,54,243,105,
73,28,163,174,242,113,103,157,111,82,118,89,101,89,89,254,162,228,153,60,2,201,33,73,252,126,253,81,96,160,173,10,
221,220,109,86,188,3,62,71,46,218,252,134,196,59,168,224,209,106,111,51,150,141,250,192,127,1,98,80,230,122,246,3,
134,232,7,0,76,68,176,202,250,225,71,163,64,71,131,14,82,169,193,192,139,175,248,215,114,184,104,134,210,210,164,191,
151,198,224,19,145,106,204,201,45,48,250,169,36,167,66,89,139,147,29,210,187,44,230,2,239,210,126,244,254,241,11,127,
187,112,252,243,159,255,55,96,178,125,201,146,55,8,46,255,253,31,255,30,98,193,11,82,91,1,150,195,31,174,89,243,82,
242,51,49,129,175,125,240,193,7,14,14,154,187,58,66,34,101,82,210,84,47,107,134,236,78,189,244,197,104,49,117,158,
105,224,164,108,174,124,172,29,214,152,139,177,4,139,56,6,225,101,196,8,239,201,144,248,74,139,67,17,226,63,115,178,
84,20,217,124,73,139,235,154,90,170,120,113,244,153,204,59,168,224,69,116,145,196,59,224,209,168,130,250,56,59,119,
210,188,176,0,131,30,95,29,31,9,26,56,205,86,98,80,122,250,6,244,127,121,217,100,172,188,66,217,29,4,138,84,42,143,
252,37,103,161,34,207,116,61,142,37,31,27,121,71,36,102,228,162,23,45,9,75,56,56,216,137,151,227,188,73,91,124,252,
111,127,122,245,87,191,234,59,206,241,178,101,48,188,172,249,112,205,251,31,30,6,88,166,250,62,254,248,107,175,189,
182,230,163,215,254,249,193,7,175,61,254,226,227,119,119,228,88,214,108,50,55,22,134,230,117,98,225,57,78,116,255,
137,149,93,152,84,136,235,185,116,160,131,190,162,118,178,248,69,121,44,137,169,8,218,1,88,77,35,162,125,209,33,141,
94,144,201,89,147,131,208,14,188,98,22,17,79,133,15,6,63,179,240,14,248,32,249,57,62,71,166,30,78,17,111,23,115,101,
92,124,124,245,2,207,80,47,13,159,34,115,218,129,4,25,111,132,37,41,206,48,29,159,60,23,240,65,0,240,226,47,79,132,
168,26,50,232,216,13,254,33,200,138,99,167,99,113,223,143,131,228,86,202,162,1,120,185,112,248,163,11,127,251,211,
255,188,250,234,255,252,234,231,23,142,255,237,247,54,120,249,127,253,120,97,47,189,180,6,142,101,106,232,227,175,
125,176,183,241,159,255,252,192,225,181,127,194,254,254,226,139,206,119,213,193,196,225,188,101,99,89,154,87,53,45,
101,240,244,165,165,103,223,153,35,153,184,111,9,192,28,89,154,72,237,80,48,84,18,110,233,152,152,148,218,17,111,178,
2,98,42,103,45,98,42,49,68,5,152,27,11,26,63,87,83,89,54,4,225,165,190,160,96,0,239,64,12,146,197,28,89,16,97,36,188,
80,134,67,253,60,227,100,15,49,65,214,89,50,25,225,99,124,125,249,63,107,49,92,11,13,157,209,6,2,75,51,216,210,158,
225,253,20,3,187,97,71,192,219,23,154,222,126,94,234,91,45,139,108,95,103,252,84,164,47,127,122,21,246,63,191,249,
213,159,46,28,30,128,151,176,196,255,144,203,246,227,107,166,142,31,255,248,127,237,61,123,245,106,31,33,229,159,123,
57,94,142,31,126,233,174,226,133,75,31,159,105,204,207,204,198,189,66,194,68,22,152,112,103,26,252,152,214,107,74,
225,190,206,170,92,98,241,39,128,197,159,99,76,184,57,162,51,15,249,190,190,209,168,143,55,27,223,194,115,149,196,84,
160,219,179,167,206,247,225,17,17,203,215,61,230,254,232,210,247,202,176,48,148,48,101,112,192,100,91,120,7,165,69,
60,226,20,72,163,100,244,182,194,8,193,82,163,152,3,134,147,183,63,169,200,136,72,144,105,7,206,188,88,146,81,227,67,
60,149,232,156,244,68,18,5,194,154,35,82,221,224,254,68,152,7,36,207,27,241,18,168,86,210,123,121,201,189,92,102,167,
191,77,62,252,55,180,223,46,252,134,240,66,14,70,198,203,70,25,47,115,44,120,185,122,245,248,231,107,14,95,237,163,
124,135,128,114,233,210,217,191,255,253,239,127,188,112,245,243,187,155,193,208,49,49,176,37,235,33,125,92,6,238,75,
190,56,112,201,136,197,95,32,177,248,163,143,59,112,41,219,13,53,197,129,55,250,58,81,121,12,58,119,17,138,158,216,
232,113,75,222,133,56,134,204,130,3,77,165,78,3,18,220,195,143,129,6,247,116,109,249,139,47,238,46,247,96,131,133,
176,149,27,140,130,119,80,74,18,62,253,180,131,140,12,204,145,195,35,64,203,227,109,125,177,98,95,202,203,221,42,200,
238,150,86,228,250,202,85,46,79,75,168,238,65,36,241,214,59,249,98,228,137,127,66,70,70,74,48,245,128,61,173,43,103,
64,193,83,115,67,170,185,150,50,22,251,138,34,203,139,252,219,223,254,231,213,227,0,204,171,194,193,252,252,240,183,
132,147,245,86,120,153,246,239,50,94,40,49,190,112,150,122,48,87,47,253,253,159,127,255,22,127,236,210,183,47,254,23,
234,236,103,238,110,6,35,0,67,71,237,106,26,235,235,225,93,184,104,66,194,108,98,241,167,112,22,255,108,135,96,174,
168,67,15,126,207,248,161,211,60,254,176,19,210,249,183,62,61,99,76,7,223,144,240,34,133,163,74,157,206,133,147,224,
30,132,196,215,168,81,43,118,143,102,131,50,164,18,141,18,211,13,233,70,78,6,167,28,164,210,255,82,82,194,66,66,30,
140,134,224,24,216,121,252,208,25,125,140,195,38,39,99,49,69,175,149,130,244,38,154,106,6,141,142,90,43,206,14,14,57,
20,140,140,124,135,218,199,211,195,134,131,128,41,144,234,198,209,69,164,44,195,186,59,205,30,248,31,228,45,127,194,
131,63,206,29,204,171,191,250,57,199,203,27,54,120,145,134,188,83,47,93,18,51,70,105,122,100,153,14,92,184,112,248,
46,179,236,176,88,6,141,176,158,158,198,125,32,189,64,202,22,202,199,44,32,2,44,120,48,1,28,104,157,76,146,178,205,
197,5,186,179,71,135,248,146,73,249,202,230,138,28,73,176,169,148,150,52,160,190,179,77,98,77,54,113,18,63,158,158,
160,77,186,63,253,216,40,72,240,120,48,27,134,84,5,175,175,65,123,193,231,228,249,10,133,30,98,249,66,239,18,66,219,
9,9,211,199,77,24,53,42,52,46,206,151,24,145,193,40,139,35,248,156,57,133,104,227,233,185,165,148,202,228,70,75,33,
137,154,246,148,207,104,28,104,23,161,128,86,169,129,22,111,231,1,216,16,72,112,186,161,131,225,112,25,22,94,156,8,
38,191,33,30,157,112,48,191,250,249,97,91,188,4,135,68,36,45,240,16,218,91,232,211,209,132,241,130,160,189,28,23,237,
94,122,247,240,221,205,96,100,192,208,121,75,174,124,60,218,73,69,69,3,181,60,157,209,15,69,123,43,53,93,208,248,249,
133,75,135,107,89,217,22,172,20,16,119,4,177,163,0,9,168,177,136,179,38,151,188,133,54,73,11,185,151,38,132,35,193,
130,11,12,117,35,98,54,244,49,30,19,235,170,206,112,43,82,135,87,26,58,206,166,11,137,70,34,30,196,146,212,101,130,
24,38,99,148,60,29,115,228,17,201,73,113,161,158,210,120,145,79,24,125,98,193,89,49,242,78,44,33,102,166,135,184,48,
194,203,58,149,147,195,244,156,116,186,30,29,129,223,169,115,24,232,74,100,188,220,208,193,112,184,12,171,209,253,
111,4,19,202,96,254,38,101,188,255,38,225,101,133,132,151,216,165,16,20,23,223,66,32,219,73,144,225,94,134,160,114,
28,131,1,162,248,190,207,238,246,166,128,95,54,113,178,209,179,219,183,0,165,128,182,159,197,239,159,154,34,180,108,
83,83,113,177,176,25,228,199,52,39,54,8,123,31,99,194,167,151,22,78,95,140,78,40,152,7,155,51,222,32,214,228,27,130,
53,217,125,178,69,102,193,133,74,172,73,137,4,55,10,131,55,103,15,207,128,216,20,4,10,185,195,107,225,169,16,75,133,
26,247,209,2,41,152,38,211,128,240,81,0,198,45,25,51,194,80,76,136,116,56,194,169,209,128,185,228,147,74,14,132,120,
8,5,165,159,84,109,43,53,234,8,47,34,151,209,7,198,44,142,197,139,5,123,123,27,6,105,12,72,221,55,118,19,14,70,61,76,
57,9,142,151,223,80,159,255,55,194,193,8,188,204,155,183,246,247,95,254,223,239,255,251,255,77,95,186,122,233,204,
165,2,47,31,193,169,208,172,241,194,37,49,161,6,87,147,40,13,212,244,253,232,238,175,150,104,69,18,211,185,58,54,3,
223,213,233,198,197,180,5,15,45,91,228,9,244,13,158,0,117,149,106,146,87,1,139,191,159,201,107,193,10,246,199,12,245,
168,153,247,2,43,120,63,97,214,188,121,79,113,49,21,82,223,57,245,221,169,131,178,154,202,235,58,98,77,134,38,115,
206,110,86,218,227,161,68,129,243,247,241,214,169,108,43,14,224,37,93,204,5,81,204,8,160,72,150,150,246,240,196,137,
99,70,184,186,216,208,242,152,42,2,14,38,39,197,224,31,11,178,19,242,223,34,35,240,162,19,186,54,224,123,122,249,227,
165,104,176,200,6,247,28,55,211,124,187,13,234,61,140,7,36,202,120,229,146,154,240,242,238,198,207,190,254,230,155,
111,190,252,223,131,7,63,221,96,193,203,26,154,75,195,163,92,184,202,255,19,209,8,63,220,53,10,204,64,23,147,68,44,
254,131,219,120,10,128,182,105,233,202,153,76,101,72,72,224,82,182,105,153,92,92,165,126,79,93,190,164,11,215,143,
149,244,88,176,135,88,254,233,182,189,219,192,120,138,77,49,150,150,34,16,109,230,156,38,232,30,188,121,236,84,251,
203,127,252,251,55,255,104,217,83,247,209,134,8,131,240,47,139,210,64,130,227,28,56,79,231,65,30,4,178,102,106,147,
208,24,57,56,154,227,4,17,104,250,244,0,15,103,148,59,190,131,57,9,207,20,34,90,6,32,109,241,143,69,198,93,90,58,221,
79,20,61,228,94,252,212,17,41,177,62,62,67,116,186,120,106,242,67,220,5,102,194,193,188,138,231,78,25,239,111,94,253,
205,207,255,247,203,127,124,35,217,215,7,63,253,116,235,194,153,51,39,75,9,239,231,159,11,151,114,248,248,165,171,
210,156,154,222,34,64,29,254,49,224,133,179,248,63,171,32,22,255,226,11,14,212,142,223,254,217,190,154,153,136,167,
18,139,95,50,137,112,43,249,21,144,39,81,211,228,22,80,255,21,251,202,57,156,228,244,46,109,35,111,23,36,184,55,95,
120,246,119,191,195,58,196,149,115,39,154,234,78,126,225,175,51,192,191,112,22,220,228,233,73,139,226,64,34,240,159,
124,237,76,132,199,35,206,130,227,60,149,5,211,253,125,116,212,126,211,16,147,96,176,94,9,116,116,211,81,37,205,230,
149,52,38,132,57,105,104,222,11,61,1,189,151,159,222,41,37,53,209,127,40,101,203,31,72,248,139,177,41,95,158,123,213,
146,241,254,230,55,175,254,237,159,255,144,208,242,245,215,7,15,30,220,186,97,195,194,153,1,30,210,112,151,141,127,
127,205,75,107,40,93,1,171,238,146,108,112,57,87,175,30,86,223,253,128,196,89,252,208,178,229,23,46,29,188,233,98,
225,39,71,232,162,88,30,103,241,7,250,5,10,243,179,194,138,15,101,28,147,141,130,54,9,116,108,151,88,147,239,130,44,
38,72,147,36,191,131,237,25,98,193,157,58,16,30,126,236,212,100,3,209,224,192,172,245,14,133,132,229,34,180,212,98,
113,98,200,243,90,188,100,144,127,161,49,178,255,244,233,228,134,104,13,149,58,112,67,141,122,16,145,0,152,140,0,1,
102,159,128,24,244,238,5,94,152,90,237,228,4,221,85,31,195,93,46,67,95,57,119,226,185,159,19,94,80,82,159,237,248,
182,243,31,50,90,184,107,249,116,195,194,133,51,39,79,158,185,117,235,82,47,65,222,27,255,204,75,196,170,67,154,139,
228,69,74,123,175,114,122,195,51,119,29,47,147,169,219,145,145,24,172,178,146,178,229,44,254,142,241,139,192,202,142,
177,36,10,34,183,77,39,191,130,110,9,209,110,109,213,189,232,237,91,130,213,84,36,104,147,85,239,130,4,23,255,187,
242,21,97,97,187,14,68,120,163,70,161,137,32,81,14,22,5,234,12,56,88,52,59,54,120,96,201,226,76,73,20,101,47,17,254,
180,32,70,100,21,255,235,161,133,15,136,18,105,131,95,199,184,126,170,30,248,246,146,123,177,78,78,1,169,40,165,239,
226,165,8,82,141,122,108,5,138,194,62,138,67,127,51,255,227,31,50,88,190,230,97,232,211,13,43,55,108,216,122,16,63,
249,26,255,173,246,19,142,241,184,220,124,161,136,68,12,94,120,23,98,124,31,62,238,117,151,1,195,60,233,59,217,223,
147,121,10,22,191,160,241,115,22,191,147,3,103,241,95,131,149,201,139,241,219,82,185,115,169,178,208,84,62,225,172,
38,129,23,73,28,131,88,112,127,127,22,114,42,216,216,24,187,194,89,103,225,27,32,145,209,56,227,100,60,245,80,12,182,
60,149,128,92,244,115,33,60,135,143,105,144,177,248,83,175,197,27,32,211,93,119,140,236,147,98,204,205,136,192,95,
141,10,100,125,63,15,27,191,18,154,50,116,56,250,33,192,226,232,54,102,34,217,200,191,254,242,213,223,124,11,172,124,
13,160,124,253,245,55,200,112,183,174,92,184,112,229,202,131,64,206,55,252,215,40,52,173,166,30,12,59,222,191,26,64,
62,134,106,35,48,236,200,217,28,127,233,174,59,24,244,67,193,226,55,240,11,151,92,81,31,204,213,189,160,173,152,226,
28,242,23,45,210,219,98,133,122,45,69,167,33,215,4,53,56,153,101,43,177,38,137,217,4,188,196,75,172,73,0,166,106,103,
99,203,158,204,39,195,194,209,154,29,171,149,199,58,98,20,168,195,10,15,26,131,17,254,214,109,94,231,149,88,56,162,
78,29,198,200,62,42,21,223,40,132,170,233,245,89,7,244,79,64,162,155,158,98,16,233,171,117,51,150,82,222,80,15,45,
187,107,96,25,193,193,50,113,220,184,113,81,255,249,155,87,255,65,72,225,49,8,104,217,176,242,32,253,76,194,202,65,
254,246,211,173,212,131,97,151,132,98,3,111,218,93,18,205,152,195,32,114,34,54,125,110,85,33,177,91,201,191,110,95,
150,38,93,68,77,145,89,252,171,193,160,108,161,70,254,209,226,172,192,213,182,88,161,154,57,224,44,87,131,147,89,182,
159,244,179,38,63,161,45,161,25,18,107,82,82,83,1,109,178,178,24,44,142,135,52,58,43,188,16,65,197,23,109,88,160,193,
194,190,199,64,1,132,124,116,247,211,73,177,48,194,89,108,44,211,132,240,134,76,33,230,141,13,197,244,201,106,9,47,
234,254,221,12,30,156,126,232,36,81,90,143,118,29,129,118,182,132,150,113,19,222,254,246,213,87,41,89,161,32,180,21,
25,203,167,223,88,202,35,11,94,128,162,213,232,128,77,5,76,190,125,59,42,234,237,191,94,160,54,29,181,99,142,95,160,
41,36,42,234,195,227,45,174,115,42,83,143,31,63,117,234,77,92,144,195,111,158,150,116,251,34,25,83,121,232,56,139,
127,246,204,165,217,96,241,31,229,93,54,28,44,204,46,178,193,138,49,209,31,239,115,86,246,17,177,244,81,85,37,203,7,
126,70,204,38,82,199,152,49,64,77,133,239,56,215,213,209,40,216,138,4,71,44,56,98,218,194,199,72,69,129,118,33,88,77,
5,70,108,58,83,175,46,194,155,75,190,19,94,124,110,76,44,3,75,37,98,113,26,149,69,3,250,111,119,3,47,248,106,189,242,
229,151,39,79,158,239,62,209,218,250,206,131,35,57,92,198,61,137,105,225,75,7,63,93,185,114,225,204,232,13,91,63,61,
40,67,197,26,47,20,163,54,44,0,16,46,92,120,51,138,70,42,81,207,190,56,126,42,39,219,189,255,249,225,15,193,228,197,
158,192,75,204,194,238,60,142,189,72,216,84,245,141,6,193,163,191,188,248,253,197,47,167,176,219,70,230,149,88,252,
217,153,252,10,76,49,201,159,84,214,85,230,103,18,33,211,130,21,169,181,118,148,56,45,123,121,56,18,234,94,219,170,
44,234,59,27,129,151,231,57,107,178,136,240,194,213,84,58,246,208,171,133,106,12,253,114,42,86,12,21,111,169,120,97,
70,132,49,220,190,130,102,46,44,216,31,43,167,72,144,169,229,239,121,19,174,20,100,220,192,228,100,226,192,217,250,
103,156,70,184,249,173,178,219,244,213,212,190,119,242,226,247,176,127,193,190,255,238,114,247,137,21,35,199,77,156,
248,224,251,107,22,127,138,210,89,196,29,91,215,194,177,242,53,197,41,120,158,165,112,48,87,95,224,2,13,180,111,63,
209,241,129,151,128,148,15,215,124,126,152,184,223,124,132,68,255,198,143,16,174,198,63,243,254,71,31,189,4,178,12,
187,142,225,119,191,215,125,254,226,197,43,23,79,222,38,192,48,173,95,18,177,248,113,226,18,88,201,18,183,131,4,171,
41,127,166,13,86,196,141,36,226,180,236,45,170,216,110,197,154,148,88,182,69,5,192,203,19,98,73,136,107,33,96,130,68,
147,109,32,208,39,192,67,102,166,136,183,222,156,57,233,27,16,192,213,119,152,47,216,9,98,136,236,131,38,138,15,205,
152,137,125,160,211,121,222,84,49,204,212,126,49,129,126,250,129,200,16,163,194,31,114,170,203,166,156,188,120,177,
27,214,133,135,116,229,59,194,204,149,203,231,39,210,160,149,7,35,130,204,167,7,69,30,243,13,135,10,101,51,28,67,28,
47,91,55,76,97,19,254,60,99,158,172,253,18,57,210,221,117,42,16,243,254,154,15,177,85,242,33,95,178,86,141,31,63,30,
241,233,253,169,192,203,251,192,203,3,165,27,36,91,40,27,234,115,97,1,76,251,229,185,174,93,91,62,59,121,177,251,43,
118,99,187,25,184,124,208,8,22,63,169,230,147,14,151,179,51,180,73,203,106,234,235,203,178,192,202,6,151,197,10,43,
194,197,87,98,239,108,175,92,29,137,64,36,196,154,80,66,131,53,25,198,25,13,130,54,201,203,36,227,234,226,252,52,104,
5,134,114,181,32,157,53,161,73,100,50,132,152,197,232,186,68,80,119,198,83,237,148,30,161,227,112,241,214,56,203,189,
253,27,59,24,43,78,211,53,169,196,15,10,151,110,196,161,221,187,119,215,238,62,112,160,189,189,171,251,10,28,205,119,
132,152,199,56,28,56,96,14,74,126,229,160,64,9,255,57,135,11,34,213,214,165,174,22,193,32,18,105,8,159,55,99,148,43,
0,179,230,165,247,225,95,48,38,120,230,129,169,136,67,83,167,30,255,8,201,11,126,28,63,254,129,196,20,126,179,50,67,
148,43,252,100,11,101,144,21,162,223,177,89,116,61,190,248,226,139,210,205,220,54,92,15,94,55,182,213,157,167,33,102,
107,197,226,95,144,87,150,159,134,49,176,127,194,116,221,181,29,120,166,79,78,174,223,43,203,53,17,203,150,19,108,5,
109,114,86,124,100,56,159,47,203,136,1,201,182,32,103,105,22,233,75,6,39,68,59,75,218,59,86,160,49,112,26,92,2,6,10,
152,38,209,84,208,73,29,172,227,20,92,29,163,18,201,251,230,154,39,108,40,142,10,251,97,131,209,73,160,165,246,157,
89,16,162,139,12,159,53,235,185,146,3,128,12,188,204,149,203,39,83,55,160,141,187,97,171,28,148,240,230,32,5,161,175,
57,104,190,150,156,11,250,49,115,102,245,227,5,29,207,72,160,38,106,210,75,180,133,244,225,135,23,104,252,56,254,153,
53,220,173,140,127,224,129,241,244,230,1,39,7,219,137,154,48,254,190,203,132,103,223,254,243,159,31,121,104,212,19,
176,221,181,208,20,136,149,248,67,156,62,100,148,177,197,193,181,221,218,54,75,86,181,97,32,188,118,18,203,246,172,
133,197,255,16,68,208,145,104,130,150,141,123,186,140,13,126,179,198,130,23,226,92,75,82,77,116,7,241,185,200,240,
200,167,140,156,1,103,81,83,65,63,102,41,80,17,145,91,81,81,58,83,214,221,86,201,174,134,176,161,211,22,228,164,250,
19,247,141,209,131,215,66,105,69,250,9,232,149,55,189,19,230,116,247,111,122,32,85,56,209,90,18,25,213,111,145,179,
222,57,208,222,13,31,115,229,226,23,43,55,200,14,70,160,69,228,45,95,75,141,94,124,8,31,222,186,208,119,134,149,70,
38,28,12,87,253,142,250,5,37,49,135,57,109,74,78,91,2,141,70,200,75,76,119,114,32,162,198,160,54,230,145,183,177,204,
255,151,183,159,13,27,5,54,107,72,87,215,43,215,254,30,60,8,97,26,29,215,163,244,246,22,58,163,18,197,136,240,149,
146,34,123,47,142,47,174,101,43,182,62,246,100,185,62,68,69,201,244,76,228,188,197,164,149,61,212,85,239,2,193,226,
175,34,108,230,8,172,16,107,50,3,127,175,9,179,1,97,34,197,129,226,192,213,84,0,41,163,193,48,187,148,244,130,114,
103,58,91,173,7,58,115,26,156,206,33,35,39,61,194,199,219,178,104,74,24,50,240,167,127,11,227,192,31,195,9,24,118,
178,187,189,28,242,45,243,143,181,119,181,183,238,255,120,62,135,204,138,3,237,231,191,255,215,247,23,79,110,88,105,
44,61,120,80,138,72,82,143,78,206,125,191,166,236,6,128,122,101,194,188,25,241,86,128,153,17,201,181,131,162,66,70,
61,250,162,96,195,60,64,101,17,220,139,111,1,9,111,109,71,156,217,46,5,25,52,0,23,34,166,76,11,165,175,133,219,35,
111,18,88,254,252,66,36,92,221,4,44,105,143,61,214,190,137,93,247,164,242,205,216,226,254,147,168,160,217,38,123,251,
71,204,93,183,92,102,241,191,50,122,240,79,16,96,204,41,178,200,123,9,130,45,232,85,232,223,204,126,2,205,220,224,
232,233,80,198,136,5,213,86,136,169,148,130,45,89,154,18,155,35,188,77,213,74,139,190,36,143,77,26,141,67,108,14,4,
61,228,192,195,132,148,147,55,147,136,144,247,208,149,42,54,229,68,119,235,122,64,164,253,92,247,57,97,173,31,227,
167,241,43,14,116,93,228,46,102,228,131,7,121,221,124,240,107,169,154,22,255,167,176,180,117,235,193,131,136,71,175,
64,94,42,60,222,162,218,44,28,12,185,28,192,80,224,229,153,241,220,30,112,152,170,198,252,68,235,225,67,157,242,88,
44,124,115,213,217,47,206,95,252,238,226,201,141,111,189,245,199,237,96,137,111,124,247,221,119,223,154,245,196,19,
19,70,77,152,48,97,69,237,178,91,202,108,7,193,212,152,231,37,45,91,142,151,61,117,143,131,148,189,124,221,211,15,
130,197,191,21,181,210,227,177,236,90,172,128,17,87,65,123,29,69,66,222,11,162,184,169,92,174,41,5,119,160,163,35,
198,78,24,229,30,199,73,112,254,17,56,44,33,100,225,32,241,5,53,6,193,130,35,214,196,66,95,11,98,160,17,227,181,24,
252,58,111,103,102,125,110,207,199,71,119,239,225,197,129,125,213,221,125,12,0,89,127,174,123,203,203,187,246,183,
115,200,236,39,31,243,78,59,210,152,239,47,159,31,55,145,151,69,7,15,90,42,234,111,164,220,23,254,133,98,210,123,128,
70,120,100,191,204,55,28,204,179,146,64,217,60,65,236,253,232,1,110,78,14,199,63,127,230,25,222,111,178,178,175,206,
163,40,251,238,252,73,184,150,63,63,150,50,119,229,242,205,155,69,174,11,47,180,253,139,126,39,52,104,102,59,20,88,
52,52,200,243,241,245,240,14,177,214,178,69,56,218,227,33,179,248,87,236,174,125,241,197,218,67,193,182,172,108,62,
102,164,242,218,155,83,173,41,2,129,180,153,136,24,71,98,77,156,12,247,48,201,239,128,227,18,74,154,216,254,17,137,
148,201,208,14,114,145,49,216,159,164,85,114,184,222,23,137,30,200,227,8,191,152,56,228,186,206,214,159,137,55,95,
238,69,188,236,56,113,229,202,22,224,99,255,185,174,120,138,69,243,247,119,1,49,4,161,89,7,186,46,255,235,95,23,47,
23,76,60,40,199,33,169,247,34,56,13,50,94,74,73,22,62,204,198,193,88,210,223,111,137,160,119,233,184,131,250,129,7,
48,121,127,134,36,18,109,219,77,83,78,158,63,223,13,100,94,233,250,251,219,136,66,35,195,194,66,198,78,152,48,137,
154,204,143,61,246,24,114,17,248,124,122,112,69,34,183,221,38,197,49,169,66,242,24,180,123,163,73,224,126,11,255,109,
124,150,88,252,155,101,22,63,223,250,208,25,70,112,22,255,211,37,96,241,63,113,96,46,187,22,43,60,243,38,154,138,81,
200,123,65,28,149,19,39,57,27,46,45,109,34,1,38,41,41,57,206,143,24,250,4,153,84,174,28,151,74,98,164,16,202,224,94,
6,194,118,98,253,144,150,26,177,12,166,181,145,246,98,24,53,250,120,56,217,189,28,118,23,3,210,161,238,239,46,191,12,
120,180,74,128,137,138,122,185,21,136,65,84,10,122,167,189,11,223,250,151,79,62,152,203,35,208,55,82,69,45,122,47,
194,195,160,64,218,72,80,9,179,137,72,150,92,230,91,46,54,117,124,60,207,235,158,33,97,152,53,54,226,177,211,168,169,
124,160,228,64,247,249,238,86,192,37,100,20,101,45,19,200,38,77,122,100,220,56,87,153,105,0,227,122,194,36,193,70,
171,22,20,44,164,242,72,170,183,201,9,69,3,66,196,46,50,138,251,152,5,27,57,139,127,243,102,174,117,32,240,82,76,44,
126,111,142,152,167,159,6,201,182,100,46,179,138,65,137,254,22,22,172,36,239,149,74,59,96,209,92,175,105,65,154,196,
155,76,26,51,113,204,24,55,249,239,70,100,90,159,216,116,26,33,122,139,4,215,27,2,134,240,50,75,3,3,57,70,152,23,90,
246,122,181,13,46,72,7,129,247,217,126,156,103,12,175,7,152,185,173,231,191,231,128,105,63,215,37,215,72,243,17,151,
186,144,250,206,218,77,89,204,229,139,207,61,223,63,103,148,141,123,24,170,143,54,242,179,19,19,40,34,89,52,155,229,
31,255,194,133,27,14,127,62,213,197,197,21,18,31,159,31,94,99,163,67,50,135,156,75,237,239,162,94,238,58,127,190,235,
119,64,202,168,81,147,38,9,176,60,242,200,184,137,35,216,208,41,46,234,111,103,141,128,16,201,248,9,8,21,89,42,108,
222,189,231,120,1,139,127,39,177,248,65,179,5,203,54,139,88,217,210,81,84,144,178,71,61,5,213,37,103,131,63,82,41,43,
172,240,79,73,191,134,241,36,199,139,76,176,5,135,127,50,170,98,107,249,56,81,177,5,19,171,59,88,37,13,84,157,177,
195,158,186,84,166,53,73,141,182,1,92,242,97,175,112,220,53,6,195,218,214,243,151,41,99,137,239,226,97,72,216,22,145,
198,196,191,67,165,245,149,203,95,60,117,208,170,48,226,249,47,121,23,142,151,231,56,94,194,172,34,82,191,214,247,11,
92,110,10,128,113,135,0,254,163,107,222,127,201,6,46,175,208,196,170,132,74,178,67,112,48,39,198,2,39,147,36,176,60,
242,11,80,159,175,175,44,112,173,5,230,231,45,165,106,58,21,27,61,207,191,241,88,17,177,248,137,198,127,226,100,115,
135,24,48,214,45,210,113,188,128,133,25,247,232,24,98,241,63,228,203,105,217,98,217,195,250,19,24,100,57,56,12,144,
179,51,151,46,156,237,175,17,45,252,107,251,107,180,201,70,231,101,152,21,87,220,199,47,16,146,7,66,119,151,160,225,
116,159,224,133,3,166,117,5,247,42,60,10,73,22,127,76,184,152,151,15,116,93,161,152,244,148,136,68,253,196,23,56,23,
1,152,39,196,89,155,177,225,54,128,225,53,245,140,168,23,129,22,12,146,222,167,201,183,155,45,79,30,222,5,177,232,
157,120,48,212,200,193,116,119,61,65,120,225,96,121,228,23,4,151,91,187,66,192,244,123,206,158,109,219,201,179,157,
220,210,55,230,133,85,112,22,63,177,178,175,156,251,74,102,241,111,5,169,205,151,31,209,165,171,168,62,62,1,22,90,
246,53,175,151,66,52,126,142,23,255,233,177,169,137,158,60,89,241,30,148,90,141,100,7,44,55,79,155,212,89,239,231,
231,165,239,95,97,191,102,147,76,173,190,55,241,130,127,206,220,215,167,132,68,241,34,233,220,124,58,215,70,6,164,
116,113,252,68,214,162,23,131,58,233,41,75,195,238,160,76,125,225,233,203,134,39,196,81,155,200,177,145,86,99,1,158,
245,162,117,30,2,105,50,204,29,221,70,184,143,112,28,240,21,19,112,33,104,226,179,29,106,111,221,61,193,2,22,130,203,
68,151,91,44,160,49,86,62,221,152,75,219,234,185,27,222,160,27,186,232,227,211,245,194,55,247,159,58,181,229,205,191,
119,254,163,243,232,158,143,86,207,229,210,164,113,40,111,0,149,201,73,161,206,67,101,16,130,199,47,214,132,130,99,
35,116,66,88,223,211,123,176,117,100,96,11,42,219,54,115,32,166,238,7,196,96,234,167,204,233,94,197,11,255,231,184,
132,197,243,34,169,61,170,31,48,228,98,90,241,227,10,170,172,47,94,220,190,89,10,66,162,123,71,165,17,240,242,233,
214,141,145,241,148,187,204,8,9,145,29,140,240,45,64,11,138,157,255,34,25,240,143,220,31,116,29,248,5,155,34,195,101,
254,49,124,178,248,21,37,79,141,147,193,194,225,242,208,45,221,176,11,136,94,10,101,202,150,125,180,75,12,25,127,252,
5,10,4,139,191,0,42,194,156,197,127,254,242,169,191,238,249,234,68,172,198,192,73,6,184,59,149,73,46,70,53,100,81,30,
145,74,249,11,233,239,68,36,248,59,75,112,209,13,138,46,70,191,207,223,54,158,49,167,235,45,129,49,14,24,118,207,30,
148,103,110,145,4,24,242,40,241,241,22,196,192,225,156,91,207,43,235,43,255,186,114,254,139,92,206,157,18,128,33,224,
208,79,14,126,250,60,218,177,51,44,41,175,184,35,64,254,134,208,2,113,199,125,95,127,244,225,123,238,46,215,192,229,
164,4,151,245,231,94,166,79,21,6,202,205,47,44,54,113,226,136,91,144,34,143,38,170,109,133,56,33,70,90,217,219,41,
209,45,144,180,143,55,191,251,44,253,117,226,143,157,58,48,43,124,253,169,85,58,190,108,234,77,119,186,161,79,136,35,
151,131,35,0,203,1,34,221,197,90,89,132,55,141,145,49,108,54,12,229,139,128,151,96,111,118,43,131,227,123,176,52,178,
253,235,143,192,55,57,1,36,202,26,48,241,237,188,23,131,152,116,241,251,239,206,127,245,252,167,146,123,145,252,12,
135,204,243,116,101,45,30,190,37,60,36,94,186,35,96,65,203,132,81,171,150,149,175,27,61,101,234,212,7,108,251,46,232,
19,10,184,236,63,183,133,18,152,72,106,185,88,193,101,12,99,55,183,63,67,173,123,137,198,79,88,65,145,141,27,221,27,
129,217,130,109,21,178,248,241,70,112,178,227,95,46,127,39,36,236,185,3,203,189,189,45,23,197,226,178,146,13,6,143,
65,142,92,98,101,201,136,149,35,244,95,132,190,23,135,139,231,144,180,73,230,1,92,249,123,222,187,79,223,46,192,76,
136,226,69,181,112,48,82,210,27,21,245,177,72,123,223,161,36,230,252,249,167,182,10,46,131,240,46,28,46,27,86,226,
196,26,225,37,62,126,108,164,116,208,81,66,203,216,81,15,142,113,243,26,77,28,204,103,94,122,102,188,85,177,202,190,
164,202,40,40,42,234,24,170,48,10,71,99,109,225,50,209,81,36,138,30,239,237,216,177,227,189,56,118,157,117,172,4,206,
141,36,250,126,255,141,238,119,129,151,205,150,155,168,184,113,249,193,91,96,241,135,133,132,141,93,241,176,44,102,
75,176,73,246,67,148,9,78,72,24,112,179,144,105,23,211,144,49,35,35,7,36,107,224,69,40,199,233,134,60,215,129,13,68,
236,0,233,126,82,120,129,170,123,56,119,48,93,81,22,192,144,199,137,154,223,197,99,210,239,144,196,124,79,157,24,14,
24,41,28,125,74,19,234,87,102,113,192,208,84,32,36,146,27,167,203,143,29,235,238,200,95,216,201,9,52,6,156,167,120,
137,124,140,244,185,94,233,70,223,37,158,154,132,173,60,221,13,153,56,198,6,46,92,60,156,141,158,83,251,29,120,127,
223,93,60,56,152,140,37,21,208,201,113,184,233,82,33,88,182,159,244,139,101,195,191,44,217,108,125,19,181,165,41,255,
197,16,2,113,136,155,206,74,209,43,0,42,42,62,164,165,145,96,125,187,133,49,236,189,226,207,209,144,17,196,236,96,
106,221,67,103,114,104,55,7,41,246,196,8,31,231,159,22,94,112,54,130,64,210,197,75,164,40,254,77,31,21,37,167,189,
187,228,36,230,242,23,227,170,100,180,108,21,182,208,109,44,46,236,132,131,23,242,230,147,33,36,170,69,190,37,36,100,
164,163,229,149,157,212,15,112,166,212,120,137,233,205,70,99,42,190,123,22,117,124,186,56,92,194,172,224,130,62,157,
136,70,204,99,238,242,90,34,102,162,1,116,241,149,65,196,3,43,207,90,29,233,182,108,125,108,35,188,32,40,230,200,55,
186,137,197,223,76,18,237,149,249,144,121,149,196,108,249,69,84,18,63,214,248,243,205,212,128,128,254,176,196,2,248,
158,18,184,182,92,224,203,159,255,214,235,44,124,96,118,128,223,233,243,19,131,139,3,115,36,7,179,11,249,138,192,139,
136,73,244,195,46,158,196,132,239,110,191,136,1,228,201,113,207,91,129,5,63,206,196,32,81,54,215,81,19,198,10,115,
179,121,109,242,49,220,152,28,141,14,252,142,176,217,197,193,25,62,110,140,28,141,80,32,33,241,21,238,101,202,242,
117,229,187,119,31,58,212,126,229,95,231,91,175,161,242,114,26,191,233,147,2,158,187,244,139,171,127,66,228,73,98,
101,63,39,118,16,241,179,170,189,116,171,12,221,23,80,188,99,52,253,18,147,156,43,233,27,64,34,43,244,11,1,147,3,156,
197,0,106,113,70,42,159,7,69,208,174,170,175,26,238,133,50,221,235,156,113,36,181,133,159,28,94,28,120,6,19,207,51,
94,41,233,149,17,131,52,24,97,42,168,156,154,189,151,47,62,255,240,134,173,22,188,96,239,158,70,137,146,57,184,142,4,
15,97,236,216,145,131,138,75,184,186,187,50,153,163,245,78,16,130,209,128,92,151,119,95,0,151,137,98,130,51,109,85,
201,186,85,115,151,45,175,69,247,247,196,142,129,5,86,32,109,9,181,85,201,120,145,197,178,133,248,49,240,50,107,115,
81,1,60,12,145,112,33,126,76,4,152,61,149,197,149,49,26,157,5,48,130,94,235,19,160,35,169,125,172,26,70,32,50,69,171,
72,63,48,21,211,74,234,168,248,248,248,122,233,157,64,163,188,142,8,28,137,106,204,14,246,241,214,253,244,240,226,26,
207,51,222,245,148,184,216,24,79,98,144,245,254,78,196,164,147,43,183,110,224,144,193,27,236,82,123,245,227,5,158,
198,117,196,8,55,199,107,92,151,139,155,251,131,240,61,227,40,206,76,161,228,37,146,188,86,107,144,37,215,165,214,
203,35,212,223,5,94,196,220,136,45,91,87,94,78,252,151,209,235,90,209,171,153,54,0,47,249,196,177,108,43,229,52,126,
73,84,221,194,226,39,188,132,111,230,180,77,162,60,21,65,252,120,231,206,230,198,186,226,202,164,80,15,131,206,90,
142,31,30,4,130,83,116,155,193,63,34,97,246,226,212,4,149,142,15,183,145,232,2,39,122,181,94,173,34,87,52,52,199,150,
198,207,129,190,222,58,246,147,195,11,14,165,1,41,31,243,128,52,192,162,226,185,51,136,154,207,99,210,197,139,219,86,
174,220,74,152,1,104,86,206,116,126,192,26,47,3,112,226,234,234,134,51,149,82,152,154,48,1,125,24,222,121,121,25,211,
135,238,115,243,113,241,60,62,132,22,228,184,103,153,244,92,107,87,87,87,247,23,162,179,203,230,174,34,188,80,34,179,
251,196,121,218,21,176,149,31,199,204,249,116,115,105,197,246,138,109,82,226,34,196,178,249,209,229,89,248,59,139,
179,151,146,248,113,41,81,182,141,89,249,62,1,113,126,253,28,126,3,199,11,49,224,160,217,132,93,196,216,217,41,233,
161,139,141,57,146,30,156,39,53,221,28,180,228,135,174,211,72,193,254,187,215,189,220,122,27,6,94,198,17,52,16,144,
174,193,75,124,16,26,37,242,0,18,28,135,139,39,19,22,242,101,106,112,8,162,39,107,29,93,136,175,237,72,232,128,123,
177,152,251,131,52,3,30,27,34,138,107,14,24,55,230,65,112,89,17,21,212,213,141,44,26,175,28,62,78,120,151,73,147,222,
57,119,25,36,80,192,241,107,94,64,179,57,171,202,107,249,237,92,182,172,181,187,187,117,160,131,89,84,89,215,212,92,
202,143,186,83,121,196,187,115,5,69,226,232,50,137,101,63,149,35,14,92,22,9,173,108,58,220,146,155,132,195,135,1,42,
137,88,43,110,46,211,254,33,147,22,65,112,75,106,250,244,28,80,255,113,140,198,219,91,136,136,129,156,125,125,188,
240,51,100,234,159,32,92,80,82,19,94,16,144,226,7,49,26,89,119,137,152,132,86,204,197,139,95,204,156,9,188,240,189,
142,209,206,35,220,221,197,5,118,97,156,144,196,9,3,99,81,56,193,100,196,76,24,161,69,163,174,21,140,225,253,221,221,
231,120,216,155,64,222,133,2,209,164,115,151,207,195,80,14,125,119,241,61,202,59,167,45,47,169,45,231,120,209,238,62,
113,162,117,237,192,254,169,31,196,213,75,37,113,117,234,188,244,31,93,54,26,241,57,67,140,146,248,49,241,37,73,126,
29,100,236,138,12,127,239,224,132,201,253,218,199,158,210,250,161,196,36,55,248,120,161,134,70,234,226,109,185,2,4,
23,227,172,117,190,94,163,214,201,233,167,233,94,248,229,78,10,72,251,163,6,5,12,37,49,91,130,136,169,137,44,6,136,
217,64,119,150,23,210,155,41,193,194,157,192,159,140,29,37,225,133,224,50,33,4,173,25,121,146,68,221,222,145,107,105,
125,165,124,62,134,153,224,129,34,123,137,15,25,55,113,28,71,203,164,119,240,145,67,135,14,181,34,226,93,164,108,133,
141,38,188,112,62,54,219,212,122,226,196,87,236,154,126,186,51,137,171,87,200,91,31,178,88,54,177,179,177,31,19,150,
144,66,44,254,116,249,40,106,21,39,99,111,227,242,163,1,76,186,87,8,26,173,202,154,101,227,21,152,76,199,233,125,44,
249,200,141,37,73,239,241,206,254,112,3,18,42,164,174,1,120,137,148,199,3,210,0,114,214,110,90,31,64,80,2,88,136,25,
9,227,120,65,74,59,54,108,172,228,102,224,92,38,132,201,112,9,15,33,46,212,168,81,135,206,35,176,0,46,136,70,148,189,
144,123,65,126,43,240,114,168,251,68,237,42,227,211,198,218,86,41,91,97,168,167,203,121,29,205,230,0,47,150,146,90,
64,197,155,214,71,86,147,74,88,41,105,171,163,191,38,196,178,197,145,212,167,194,194,194,72,252,56,152,243,97,100,
137,117,82,228,167,223,94,176,88,197,133,143,193,133,243,241,182,217,70,6,105,69,159,136,220,197,219,210,90,188,41,9,
219,159,168,161,66,2,44,186,250,89,13,214,112,137,151,10,235,45,68,6,151,214,7,78,206,156,185,148,224,50,211,197,221,
157,123,24,220,27,28,41,199,162,81,99,195,195,69,187,55,76,160,101,5,177,92,90,107,195,80,74,119,181,118,183,83,113,
20,102,129,203,56,224,101,247,211,120,103,204,218,86,212,207,104,208,177,101,72,120,133,196,47,59,4,192,188,46,29,
253,86,5,160,144,73,167,85,100,131,175,81,94,75,205,225,58,25,68,89,161,255,37,204,68,130,205,197,143,185,194,10,237,
34,100,8,90,54,15,93,21,57,1,98,13,17,249,139,117,106,194,169,147,182,2,95,204,201,233,94,227,100,255,144,128,9,67,
106,187,127,176,10,201,170,78,58,6,255,48,171,156,130,18,249,152,149,209,112,50,46,46,208,66,7,98,220,233,180,35,101,
50,220,199,140,13,35,35,215,66,240,121,231,4,177,47,15,148,204,15,10,106,61,119,226,227,46,30,245,198,90,224,50,110,
119,87,119,123,9,222,115,211,242,114,8,91,252,218,185,203,37,159,194,118,180,159,160,22,12,93,114,198,121,8,58,233,
46,88,217,139,121,66,203,151,62,48,27,20,98,217,68,228,79,122,124,20,23,63,78,14,229,155,167,222,150,227,203,57,5,
226,132,131,113,166,175,16,86,215,217,248,23,80,39,61,80,74,247,55,247,111,192,75,248,169,227,101,18,158,225,124,235,
128,20,57,160,78,10,90,143,44,102,87,80,80,16,130,18,237,205,126,119,241,252,182,153,62,142,4,152,145,15,82,210,59,
106,20,247,52,252,93,145,179,144,179,25,187,255,220,229,203,231,225,92,86,196,19,92,206,129,83,254,50,252,75,228,164,
126,188,188,211,133,128,132,119,192,223,162,114,104,14,115,176,34,201,190,142,120,180,105,101,46,134,58,41,92,84,93,
102,101,67,60,144,7,33,186,68,7,53,221,4,153,200,159,70,71,116,71,186,225,64,106,114,168,135,135,188,6,201,49,195,
111,22,146,155,201,245,167,237,101,141,205,216,92,205,5,225,34,124,216,128,61,84,5,26,67,208,96,164,128,52,4,92,8,49,
145,168,172,187,94,14,138,138,255,221,1,238,99,32,231,112,162,214,17,230,70,105,174,59,247,51,18,96,164,68,134,131,
229,242,249,19,173,7,74,102,5,5,69,2,46,235,131,186,186,40,123,9,147,241,130,176,244,28,240,114,0,225,8,15,104,199,
137,110,120,19,43,54,108,244,230,47,182,23,144,91,25,112,180,140,147,224,104,237,48,145,211,248,105,63,200,34,129,60,
102,228,184,113,238,110,253,226,199,42,78,168,244,161,141,33,35,199,76,105,1,246,222,109,59,113,228,76,34,6,112,89,
126,178,217,236,205,6,36,105,134,52,184,81,66,66,76,205,99,243,81,41,253,174,22,213,12,233,198,64,53,166,181,54,214,
101,4,7,140,108,60,40,189,115,172,11,96,185,114,145,52,32,74,158,19,254,169,107,125,208,150,115,199,130,34,35,81,29,
77,146,221,203,184,39,128,151,214,167,38,97,100,192,214,2,47,178,150,7,29,253,198,169,6,99,73,237,166,65,104,141,209,
124,73,85,92,185,180,18,203,78,75,154,30,224,253,144,171,173,78,135,40,153,117,252,254,178,192,76,82,96,160,231,192,
42,93,21,56,61,218,215,67,65,200,205,7,36,62,67,26,220,185,112,184,136,9,228,185,253,104,226,197,63,87,14,39,115,254,
187,127,9,217,152,115,93,173,199,14,189,35,108,63,54,178,207,157,191,124,229,202,119,87,32,65,212,126,96,55,249,150,
160,72,148,88,237,200,96,142,157,251,152,94,106,66,63,92,38,77,106,7,94,158,159,200,39,6,34,32,249,46,228,98,62,116,
244,251,149,246,214,214,175,6,225,52,112,188,36,242,163,203,193,28,41,11,112,158,155,154,112,80,65,30,156,55,71,26,
131,62,124,73,40,99,1,93,161,27,136,64,164,188,215,202,242,40,54,100,203,14,32,65,221,76,172,169,200,193,209,194,131,
18,145,28,8,49,200,99,86,212,66,54,166,251,226,119,92,159,234,95,160,171,200,70,212,149,43,23,49,250,105,63,180,187,
100,5,161,37,232,99,120,166,253,244,14,198,81,120,181,240,73,50,94,168,9,83,126,224,80,237,35,98,13,236,43,10,72,57,
69,210,5,24,82,179,67,254,178,123,80,188,80,158,203,225,2,188,44,72,76,52,104,52,188,105,59,132,40,28,223,92,246,167,
150,174,179,33,216,15,147,31,175,1,208,32,65,56,5,47,183,0,152,177,180,222,113,14,217,197,117,224,66,121,239,124,90,
56,217,63,159,30,254,44,120,25,96,166,253,4,151,17,251,238,10,217,69,0,5,72,105,111,61,176,187,118,157,0,75,252,46,
160,165,157,210,220,160,245,231,218,69,250,34,217,196,7,105,130,244,124,193,83,24,77,51,173,78,87,14,188,212,250,24,
44,103,61,216,43,39,78,28,26,12,47,116,212,61,61,145,171,101,79,79,194,238,154,160,241,123,123,15,37,10,39,54,221,
189,25,39,232,123,97,229,99,96,39,159,52,214,189,212,10,94,110,26,47,35,8,13,152,9,4,13,2,150,200,72,235,74,137,16,
115,174,117,11,65,33,40,124,214,115,239,128,172,114,224,64,43,112,211,78,111,90,15,0,41,128,202,115,179,194,249,239,
88,127,172,171,235,92,187,120,89,132,163,93,244,206,88,217,189,140,153,72,3,164,71,30,153,136,101,85,210,71,47,129,
59,41,183,206,61,118,180,182,238,30,76,219,195,151,223,134,225,226,234,232,179,68,104,36,26,255,144,242,199,124,113,
153,186,43,232,195,57,240,141,143,1,147,103,177,7,162,100,184,55,207,227,165,22,204,22,78,53,184,6,46,3,107,107,44,
231,3,4,173,31,199,7,9,208,132,65,160,234,185,21,239,172,32,123,238,185,89,179,208,223,21,31,217,130,172,183,171,171,
117,125,144,228,182,206,241,230,110,184,72,95,0,147,49,143,76,194,155,135,3,2,164,179,30,112,39,173,59,172,107,148,
175,128,151,181,131,112,236,102,163,148,22,103,46,113,51,45,34,152,79,132,188,175,71,181,117,214,137,149,51,222,183,
29,228,104,33,95,244,80,224,114,75,180,76,64,161,75,116,235,7,11,69,54,136,9,218,2,10,2,2,211,177,45,243,131,6,183,
249,91,132,74,72,251,254,249,145,146,143,162,142,160,28,142,56,71,10,148,25,239,209,163,3,130,31,150,14,75,81,186,
114,194,58,252,176,214,214,67,181,115,174,221,67,93,76,119,237,136,195,31,225,73,243,1,127,177,246,113,61,238,36,141,
0,168,187,50,228,233,49,166,212,207,183,74,203,4,16,118,137,39,58,164,111,177,4,40,36,173,31,183,118,113,217,152,174,
99,251,119,173,95,255,178,128,73,228,250,245,91,118,237,63,38,62,2,176,188,28,36,134,3,100,24,92,190,204,195,209,35,
143,72,148,186,135,252,31,30,51,230,225,137,242,10,228,64,188,176,105,132,151,209,3,75,223,0,34,101,139,107,31,193,
26,20,201,72,142,73,205,244,186,91,63,90,131,24,25,217,125,151,91,177,107,75,106,184,128,115,231,226,131,174,235,92,
36,176,0,5,200,79,230,239,146,48,115,173,117,181,239,223,2,71,68,127,34,60,92,96,230,88,23,111,190,132,77,146,240,
194,137,152,19,231,110,74,176,12,249,6,226,229,189,67,135,118,239,96,3,220,192,108,154,72,147,230,6,252,139,183,129,
240,2,229,219,235,106,171,211,241,70,79,9,47,76,129,203,109,91,44,225,67,164,253,65,22,96,132,15,196,74,63,90,194,
229,192,20,20,244,50,57,20,98,200,73,118,236,216,174,143,215,243,194,200,242,231,72,132,51,124,75,87,23,255,211,178,
123,17,251,245,193,203,215,109,154,38,251,151,87,108,202,103,52,124,161,247,186,201,118,221,116,102,1,63,221,144,72,
197,81,112,48,177,227,232,110,195,208,153,139,152,5,169,116,92,153,82,137,59,183,149,247,45,82,210,33,99,81,191,107,
137,28,144,205,92,99,131,228,60,243,187,186,182,208,31,133,123,17,28,111,190,24,64,183,225,75,118,72,128,97,239,161,
124,238,199,7,155,70,242,192,54,233,11,87,87,167,163,203,254,84,79,249,99,54,68,172,108,195,245,165,213,201,165,104,
188,125,60,21,156,220,246,93,106,139,131,1,46,34,135,66,203,53,229,210,174,214,99,199,168,37,19,127,29,67,173,222,26,
68,127,124,194,47,136,182,203,87,72,224,94,198,140,153,11,186,139,4,24,12,144,172,203,33,182,169,22,102,179,79,27,80,
128,125,85,162,100,131,66,233,207,101,89,180,68,248,191,62,73,159,107,34,232,117,10,92,238,64,207,142,59,152,160,107,
157,139,140,150,65,170,165,99,114,198,178,107,80,196,4,237,159,207,223,66,247,140,38,211,33,227,248,18,137,228,94,
160,246,162,157,187,170,68,2,12,163,112,180,204,66,41,240,40,47,175,173,125,221,198,189,224,232,119,58,161,37,197,
104,140,32,249,93,95,181,154,164,214,175,191,99,248,19,166,218,254,32,14,134,178,210,200,155,242,45,248,237,24,66,
182,82,98,59,255,99,8,155,125,124,45,98,80,114,65,136,33,232,227,115,162,21,24,62,105,204,242,167,126,241,136,188,
213,8,113,32,102,1,12,27,77,154,227,150,13,53,226,77,213,218,84,71,56,222,0,253,48,144,38,23,23,100,208,186,170,143,
6,36,91,255,27,94,250,184,13,119,185,21,27,124,247,158,158,48,170,222,126,184,72,85,242,32,105,11,207,127,209,225,
199,212,153,227,139,55,126,65,120,136,180,49,192,133,88,51,32,232,125,204,195,220,132,49,115,215,109,122,74,128,229,
201,39,197,2,172,118,153,4,24,74,95,106,251,25,75,175,3,47,155,108,24,6,184,34,20,76,194,96,25,41,60,24,57,227,23,
117,240,47,6,118,167,239,114,43,54,180,131,217,114,174,221,130,136,151,143,241,174,220,250,65,35,17,208,176,254,92,
171,53,58,64,135,58,102,11,151,99,50,92,68,217,53,118,162,15,229,183,18,94,30,149,79,74,17,3,115,199,20,140,27,173,
186,255,108,206,242,146,114,155,108,151,37,228,100,36,210,208,208,51,2,251,137,92,127,208,201,201,215,199,251,70,120,
81,106,162,59,232,96,168,79,98,153,10,160,29,3,170,2,8,10,215,228,38,2,14,91,4,60,36,190,46,189,93,223,213,181,43,
220,242,75,243,91,207,237,2,104,182,116,1,46,132,183,176,113,99,198,112,103,242,36,156,203,147,15,89,250,46,90,218,
105,220,52,167,27,238,69,78,95,152,199,235,235,202,177,87,98,213,141,209,161,48,34,253,99,230,235,41,116,213,137,182,
130,76,86,171,164,38,119,173,201,27,70,161,165,75,140,5,121,174,202,99,17,73,243,110,9,10,26,216,227,229,112,9,31,96,
187,56,98,120,248,250,184,171,107,61,126,3,166,77,187,120,70,4,184,76,252,197,83,203,75,78,158,248,226,201,39,31,181,
210,53,100,90,128,163,156,154,117,181,90,153,138,201,179,151,57,204,102,104,148,18,76,114,43,204,160,225,178,234,124,
172,76,18,148,10,141,255,174,1,102,12,101,34,243,9,48,65,50,46,194,105,122,136,220,164,93,170,152,45,193,102,215,185,
67,215,160,5,22,6,124,224,132,197,174,67,248,97,126,120,228,250,118,52,94,120,193,21,62,137,175,215,63,85,222,13,205,
42,151,1,82,61,0,12,101,187,114,53,77,42,13,181,68,173,235,103,36,248,37,129,22,227,201,143,193,16,94,68,5,206,225,
162,224,229,238,166,188,65,243,57,189,201,186,132,14,162,66,232,88,100,80,63,90,8,46,18,66,8,12,150,174,63,217,199,
52,106,236,58,132,254,220,44,160,166,125,62,255,72,248,164,39,121,24,122,242,249,214,243,223,117,191,55,96,47,154,
205,221,77,217,174,188,24,160,125,221,182,56,162,181,198,192,64,177,31,4,166,140,24,30,42,107,31,119,31,48,170,16,9,
48,237,3,74,232,32,170,137,247,91,208,18,222,138,176,51,88,209,36,85,85,243,105,112,189,30,99,130,246,93,2,83,97,147,
158,20,246,168,231,170,214,139,223,117,191,50,16,48,148,237,238,24,45,233,215,45,163,100,119,25,179,89,41,243,147,
238,210,17,153,69,186,213,61,152,198,173,98,63,236,24,41,76,116,239,81,27,15,168,138,248,138,192,254,151,57,140,144,
165,124,60,4,88,228,50,92,58,97,33,101,56,50,92,30,117,193,130,116,121,235,197,43,221,182,60,5,81,76,215,110,26,205,
135,130,115,208,244,181,142,70,66,14,65,175,22,151,28,24,184,149,58,57,207,113,82,106,159,187,188,236,200,1,19,4,94,
220,177,240,129,57,46,97,160,11,44,58,164,38,47,15,217,254,231,180,58,14,150,174,93,210,180,59,50,132,71,162,71,31,
162,202,22,133,114,109,235,149,43,39,109,90,113,163,169,183,91,139,42,105,52,241,96,80,116,151,215,90,107,75,49,149,
229,128,46,81,18,212,122,39,166,172,125,252,72,82,152,135,66,56,56,182,0,21,150,169,80,127,28,2,15,170,189,125,255,
250,193,167,69,130,130,41,152,82,104,219,72,191,41,42,114,2,7,139,74,92,122,129,127,169,133,82,171,245,221,96,218,61,
130,123,89,187,142,3,102,218,242,85,182,209,72,110,210,138,28,215,225,94,213,224,191,95,1,227,50,86,228,46,251,41,
158,16,53,193,138,199,192,115,145,65,38,208,162,17,188,254,99,233,246,22,71,148,252,155,66,38,166,150,39,56,90,182,
22,9,47,155,214,182,94,185,248,149,71,127,115,14,238,5,1,104,46,0,179,118,138,4,23,54,168,28,130,16,210,80,240,242,
163,106,195,140,34,221,75,100,49,132,152,174,253,91,230,7,89,225,37,114,48,30,195,252,245,187,246,115,238,20,237,2,
236,223,18,41,134,8,220,51,133,141,123,120,110,137,85,112,17,120,209,110,106,253,238,162,44,30,69,231,106,91,119,67,
148,129,0,179,142,58,122,40,172,153,50,14,186,119,92,204,152,176,72,14,137,248,93,34,182,180,30,251,120,203,203,47,
191,28,30,110,133,16,216,174,93,187,142,29,67,58,131,223,65,124,222,115,237,199,118,173,15,10,146,103,72,52,95,28,59,
230,33,199,105,171,172,147,17,180,86,104,105,81,91,114,226,187,139,59,152,69,57,243,16,141,162,1,152,85,171,0,151,
242,181,215,225,226,14,117,145,89,177,187,25,147,38,68,202,244,150,143,143,89,184,115,215,210,46,197,175,118,181,31,
2,137,119,190,213,228,72,184,150,81,35,104,145,25,78,195,26,47,36,8,4,160,104,169,111,199,21,165,184,114,38,92,14,
222,213,138,220,101,211,141,111,32,41,15,233,199,118,89,32,164,63,211,13,127,121,203,199,251,247,247,227,134,91,251,
49,208,164,118,237,218,98,141,147,126,5,16,25,44,164,96,104,131,23,8,2,149,128,6,5,220,212,118,95,233,126,157,17,92,
16,141,106,73,91,10,90,205,168,140,202,55,105,217,13,230,135,202,3,250,241,1,198,113,68,136,96,236,74,105,238,64,210,
165,101,8,125,13,189,42,50,108,236,243,15,187,88,18,220,101,131,226,133,0,115,158,218,48,175,16,92,184,132,234,148,
101,171,214,93,63,24,41,246,99,70,140,106,196,132,48,25,48,145,182,227,233,33,133,28,112,189,211,61,113,121,173,117,
0,90,14,26,174,53,94,150,173,19,31,102,83,118,159,191,114,130,123,151,114,242,51,115,94,231,112,89,166,192,229,158,
69,12,115,113,135,28,93,248,160,68,76,43,253,41,40,174,2,84,97,99,71,186,187,185,58,138,217,114,127,251,150,237,70,
43,206,26,47,115,37,188,8,192,144,228,7,185,148,41,175,83,234,82,94,62,77,129,203,189,13,153,101,169,79,77,192,69,
137,120,113,139,194,114,233,81,114,52,225,225,92,122,236,177,199,220,92,93,228,91,208,144,92,182,106,183,97,50,116,
98,247,96,254,5,47,142,187,198,144,199,4,92,60,150,45,231,206,133,250,187,202,87,253,158,70,12,30,228,186,41,16,101,
118,35,41,76,200,230,62,241,196,19,79,77,156,72,10,65,35,220,220,128,18,76,132,150,173,43,89,107,117,231,104,206,245,
241,50,109,149,196,108,97,30,59,56,92,54,105,121,40,162,212,69,171,160,229,158,199,11,158,228,148,254,243,189,218,
181,229,181,7,108,47,250,66,98,185,196,106,45,158,227,101,237,245,240,82,94,59,151,39,188,95,65,252,99,55,152,117,
175,47,231,112,217,164,196,162,251,3,47,229,214,143,123,173,40,111,172,111,190,34,241,176,198,203,232,229,215,197,
203,104,238,126,196,73,1,228,46,59,36,180,148,47,211,42,112,185,15,240,82,187,187,220,6,47,203,74,106,109,102,199,
220,159,148,207,189,14,94,186,109,241,226,193,47,74,80,219,5,93,221,242,77,171,164,80,52,69,65,203,125,129,151,175,
78,28,42,31,52,93,237,255,149,67,135,106,231,90,179,15,86,149,88,109,130,12,196,11,62,12,120,205,57,121,190,187,149,
224,178,14,104,65,40,154,163,160,229,190,193,203,137,218,129,229,176,205,213,16,146,201,221,109,131,151,229,182,120,
177,137,71,84,113,149,212,66,197,153,98,81,185,64,203,218,57,74,40,186,159,240,98,19,78,230,0,47,203,6,226,229,144,
13,94,150,217,224,101,71,171,80,233,16,201,241,232,41,83,230,182,158,23,206,165,188,132,236,245,209,74,135,255,126,
194,203,128,244,99,142,84,222,92,7,47,115,165,147,52,86,120,65,97,53,101,218,156,101,203,214,46,95,133,67,123,60,209,
229,104,217,164,184,150,251,220,191,140,94,85,126,35,255,130,144,85,210,95,128,131,59,87,187,236,245,181,107,87,145,
33,18,93,60,79,77,23,192,101,221,235,115,20,215,242,147,192,203,218,33,240,34,55,100,214,213,46,159,50,122,26,249,
147,215,215,46,63,4,188,112,172,172,42,129,107,161,196,229,80,109,201,38,129,21,5,44,247,203,24,192,178,173,58,0,47,
84,222,212,46,183,197,11,194,203,92,254,71,60,166,140,158,51,109,217,28,12,4,112,225,117,149,100,232,249,151,32,175,
221,125,130,192,210,205,209,178,110,154,130,149,251,9,46,218,181,239,81,94,193,233,43,59,6,226,5,213,207,114,171,238,
174,118,10,240,114,232,245,185,175,35,228,172,149,49,130,25,130,197,14,225,202,192,137,110,104,196,95,20,121,75,201,
218,105,10,88,238,47,188,236,0,125,255,171,29,2,51,59,120,190,107,101,203,74,202,231,142,150,162,13,97,100,121,121,
119,247,161,117,54,16,233,183,218,67,39,186,187,161,255,125,133,142,79,180,147,107,81,202,161,251,15,47,135,78,156,
196,19,62,249,213,87,155,214,46,163,120,244,202,28,110,175,44,131,205,157,91,82,50,119,249,114,43,47,82,75,120,185,6,
40,187,91,17,128,46,115,161,120,64,5,97,8,251,69,37,74,167,229,190,196,203,166,218,221,187,129,153,147,112,50,171,
112,20,111,247,166,85,235,128,13,142,144,85,215,58,18,68,155,67,150,95,44,231,56,225,39,74,96,87,174,32,189,109,21,
88,89,181,108,154,135,226,90,238,75,188,128,72,11,218,53,233,83,150,175,67,121,179,155,119,237,215,149,72,54,16,47,
229,64,84,249,142,175,190,234,62,121,254,164,192,201,247,132,20,158,174,64,66,23,25,203,58,9,43,10,88,238,183,114,
200,242,11,163,167,45,35,38,67,9,199,203,96,153,201,242,85,203,118,236,0,74,190,58,121,242,196,249,43,4,19,58,101,35,
112,130,84,165,149,160,82,91,82,178,106,249,235,115,166,104,21,172,220,87,238,228,189,47,95,241,27,240,72,121,121,76,
57,45,218,179,181,171,150,115,91,69,253,148,77,64,201,201,47,17,171,40,139,37,144,124,199,97,114,209,114,203,6,209,
135,194,79,201,170,85,203,230,10,175,162,64,229,254,194,203,151,252,230,235,151,175,132,178,65,236,245,214,214,242,
105,175,188,247,222,151,253,24,33,79,242,189,132,18,4,29,100,179,237,173,220,159,8,156,44,95,182,108,206,148,209,202,
162,208,125,139,151,19,23,233,182,222,247,192,204,201,47,191,252,242,61,201,240,238,151,39,191,58,121,254,4,157,195,
226,247,176,190,147,2,14,129,132,123,18,58,77,15,144,16,74,0,19,194,201,52,75,233,173,124,93,239,223,114,104,247,161,
118,228,32,223,255,139,95,215,179,220,214,187,242,189,124,103,143,146,18,138,54,22,63,34,129,100,221,38,138,81,115,
231,76,153,226,193,20,156,252,116,218,185,40,135,106,15,181,226,180,30,191,173,71,169,8,55,66,72,171,141,31,161,41,
33,165,176,240,36,0,201,104,171,176,165,124,25,127,82,245,145,118,10,47,161,169,239,34,155,228,69,40,214,172,43,65,
182,187,236,245,57,8,55,214,24,81,64,242,211,46,169,167,96,88,56,119,185,100,175,191,78,205,92,130,136,85,176,81,48,
162,216,64,233,131,65,76,249,218,40,166,152,98,138,41,166,152,98,138,41,166,152,98,138,41,166,152,98,138,41,166,152,
98,138,41,166,152,98,138,41,166,152,98,138,41,166,152,98,138,41,166,152,98,138,41,166,152,98,138,41,166,152,67,255,
197,69,89,12,202,73,161,218,42,118,67,115,116,213,56,242,31,213,90,149,2,24,197,110,100,46,6,3,1,198,81,237,110,208,
169,148,47,135,98,55,48,149,155,193,221,133,142,91,25,12,90,71,229,203,161,216,224,89,139,202,217,81,122,71,103,48,
232,156,156,245,6,131,222,89,137,71,138,13,229,85,4,58,24,220,11,76,163,51,136,176,164,152,98,131,25,252,9,1,134,57,
1,40,238,6,110,58,39,229,203,162,216,96,155,171,84,13,105,0,16,21,115,210,146,95,225,128,65,18,163,124,109,20,187,
182,126,86,171,41,238,80,218,162,85,105,185,95,161,183,6,87,37,26,41,54,104,253,236,174,38,233,109,13,65,197,192,179,
92,87,197,189,40,118,253,204,133,81,65,196,77,237,200,253,139,210,123,81,204,58,105,113,146,154,183,60,101,209,58,82,
56,226,134,158,11,135,142,134,73,153,141,98,138,57,56,56,105,117,28,48,34,195,53,168,181,82,52,114,119,113,228,145,
201,221,197,146,217,40,118,95,57,10,59,163,16,117,251,81,63,59,186,114,175,66,21,145,27,127,215,93,235,172,19,225,
136,90,188,46,202,23,248,62,9,39,98,120,140,83,241,246,77,145,9,39,90,39,1,23,87,209,112,81,75,33,201,157,126,234,
202,224,130,184,151,81,236,126,8,39,174,58,194,9,35,55,97,87,91,141,231,183,174,78,174,220,149,240,144,164,229,105,
139,171,220,172,83,145,123,81,146,222,251,165,168,33,156,48,105,214,99,159,135,210,80,236,17,133,51,15,68,26,23,122,
235,162,118,151,240,194,61,144,146,191,220,23,217,10,111,219,187,58,242,104,162,182,51,131,145,43,34,141,163,85,14,
163,119,118,116,113,23,221,58,114,55,26,165,64,186,151,205,209,89,35,200,111,252,9,187,171,213,20,70,236,157,242,48,
181,60,37,178,180,94,144,243,170,248,100,0,40,116,214,26,148,244,229,222,111,173,241,46,189,120,164,6,189,251,176,
218,176,78,82,52,226,192,113,215,72,73,47,115,224,56,210,232,149,158,221,189,159,229,234,56,201,128,168,111,6,173,
120,190,90,251,135,200,34,109,209,107,196,208,72,229,162,19,237,58,71,181,236,108,220,213,74,56,186,103,73,216,20,
136,168,100,113,87,243,12,67,239,44,186,37,118,81,154,152,138,94,77,116,234,0,21,94,63,59,242,228,25,175,43,57,26,
196,38,23,153,65,165,180,237,238,185,204,69,227,74,143,152,242,22,119,141,27,207,82,93,220,237,30,34,171,116,90,23,
39,193,140,178,140,1,228,52,70,254,5,131,232,255,194,153,1,71,74,222,123,143,25,192,65,208,144,93,2,101,169,28,47,
118,61,72,94,74,235,212,252,5,212,174,114,162,203,52,6,107,147,250,128,72,149,220,148,58,233,158,204,92,212,142,142,
242,35,165,44,85,195,163,135,93,19,1,71,14,59,55,30,207,28,69,195,5,19,71,55,75,222,210,79,103,224,180,111,241,105,
20,187,7,72,216,82,10,225,40,70,128,60,113,145,184,76,142,130,218,132,204,70,115,203,19,1,230,168,214,247,215,207,
220,195,168,85,174,50,92,180,174,253,137,180,147,78,161,78,57,220,67,36,108,119,158,106,74,62,64,71,30,128,191,139,
244,67,116,239,29,233,113,219,81,35,49,103,41,178,185,72,245,51,31,30,185,233,69,89,228,46,103,210,194,161,41,212,
169,123,104,21,8,128,225,65,65,39,245,233,69,251,213,93,235,34,117,75,128,27,123,106,106,217,197,32,141,86,203,49,
200,160,17,184,116,119,147,156,138,68,162,82,218,48,247,74,60,82,115,66,10,101,22,238,46,90,241,173,174,54,88,8,252,
148,135,82,26,227,202,236,158,56,34,32,185,200,21,145,59,38,3,106,203,75,19,233,78,114,66,74,182,123,207,148,209,212,
148,231,161,194,85,212,207,90,49,81,118,181,224,133,39,194,246,46,74,27,172,6,210,162,221,98,13,24,173,148,228,40,
238,229,222,113,48,228,3,220,69,185,43,42,21,87,45,71,141,90,94,249,160,14,158,157,83,30,230,98,93,63,75,237,22,75,
197,62,240,3,138,221,43,17,73,36,42,76,109,213,27,113,116,116,113,227,33,131,122,249,110,42,251,211,35,139,201,245,
179,213,236,209,166,15,163,216,15,57,86,118,26,222,80,144,50,90,49,146,150,191,229,165,159,242,220,195,238,61,68,137,
199,160,179,90,55,114,28,232,94,52,138,119,249,225,112,226,194,217,7,142,46,122,251,87,75,69,24,194,83,227,206,192,
85,163,151,221,141,171,204,156,148,167,130,22,157,159,91,124,109,188,128,193,210,250,179,74,95,228,112,164,86,41,107,
2,63,80,44,113,167,111,90,238,226,213,14,195,152,4,80,254,162,17,221,123,71,103,201,223,184,184,89,134,200,142,156,
64,229,168,185,117,50,156,212,47,22,245,51,170,32,105,217,222,77,99,131,26,157,70,153,55,254,80,197,13,190,210,78,
118,166,24,204,145,79,145,229,180,69,111,157,198,184,91,158,168,158,119,128,49,91,134,103,184,245,186,215,209,213,96,
69,149,98,78,226,167,174,46,174,3,147,24,149,163,226,99,238,24,117,223,106,17,12,221,19,141,157,29,12,71,181,206,21,
83,100,122,116,110,186,254,250,217,54,193,112,19,124,6,149,206,96,23,27,142,89,3,198,213,89,124,26,253,53,37,18,237,
154,56,43,136,185,67,112,209,138,161,143,120,20,122,138,35,118,85,48,132,1,119,157,70,212,207,82,151,196,69,10,79,3,
171,26,181,189,125,18,27,252,185,15,9,23,250,32,129,87,121,188,119,34,10,185,139,206,151,8,34,246,179,14,4,33,219,93,
34,189,73,108,108,139,63,112,179,154,4,138,180,195,174,54,239,64,135,101,208,57,107,12,131,27,102,16,138,143,185,19,
89,46,95,42,229,51,31,141,60,4,182,111,58,45,85,67,84,49,139,250,217,89,107,97,52,185,169,45,252,58,1,34,59,219,118,
204,178,57,45,183,91,32,140,169,29,194,199,40,138,83,183,151,126,192,164,56,228,238,194,191,229,213,226,89,216,61,
127,65,53,36,247,113,69,253,44,94,78,60,76,119,157,101,42,232,62,156,182,189,45,96,220,137,121,231,232,52,132,143,81,
22,6,110,39,92,92,220,212,114,253,204,31,38,246,77,53,195,251,34,227,123,93,66,133,229,161,162,70,151,66,136,12,37,
233,67,174,204,238,140,203,213,54,236,168,93,156,116,67,196,36,181,242,152,29,110,159,228,1,207,92,44,41,6,98,5,199,
139,155,106,184,19,36,131,94,109,213,110,97,54,57,135,155,244,161,97,124,22,199,129,41,139,187,118,8,184,40,68,187,
219,168,144,64,64,1,9,192,210,34,69,168,224,223,167,232,163,49,71,103,123,35,191,148,156,88,2,130,99,191,136,229,109,
154,10,58,186,234,13,55,105,138,4,226,109,216,244,144,70,44,162,89,170,179,68,35,146,155,148,149,119,240,72,156,135,
53,16,176,105,230,58,88,207,30,101,122,63,27,222,26,210,77,153,66,180,187,29,114,251,212,25,149,158,171,187,96,81,
187,186,74,153,163,90,74,95,136,222,207,134,65,245,182,110,218,91,173,62,247,127,223,187,12,199,189,92,31,36,90,181,
198,85,171,115,163,114,207,69,41,143,110,11,227,0,128,225,121,134,155,180,184,238,44,253,200,153,211,240,44,244,45,
108,119,166,40,237,121,232,212,150,44,133,13,82,189,232,52,206,118,66,6,14,82,231,230,54,116,8,194,191,205,209,73,
165,114,81,187,40,163,234,219,53,38,114,83,113,47,160,150,26,103,98,51,185,191,166,128,63,24,70,145,36,121,19,209,
160,67,7,68,158,10,14,152,37,235,117,26,59,131,18,83,169,212,67,226,69,33,99,222,9,14,28,247,44,58,39,73,137,148,131,
199,85,234,225,187,59,83,56,26,70,101,33,103,183,122,169,232,146,167,130,78,46,250,107,157,140,125,29,88,39,237,208,
41,139,242,132,239,64,71,215,122,137,12,19,24,177,235,33,248,175,110,92,121,103,56,69,181,77,57,164,149,166,130,238,
206,58,247,65,10,94,187,166,60,142,106,165,34,250,97,83,94,73,137,212,250,251,84,131,34,218,141,227,133,203,41,56,57,
220,38,192,184,75,236,236,33,90,106,238,68,112,26,70,9,166,132,163,31,96,14,224,38,141,114,248,59,110,182,164,73,189,
171,85,247,149,217,23,47,174,105,184,232,84,206,250,235,165,168,183,222,18,84,26,116,63,32,96,120,218,130,62,140,36,
1,231,38,145,38,251,217,176,220,189,128,4,167,182,115,181,116,0,96,116,200,83,156,181,110,110,250,161,0,115,75,227,0,
221,117,138,105,37,28,221,41,188,16,143,81,236,192,51,33,56,41,233,78,90,218,105,248,101,68,38,245,237,152,10,34,69,
114,113,66,145,235,106,135,87,192,101,44,53,204,197,69,37,41,48,104,175,211,124,81,20,131,110,40,144,110,199,159,178,
253,146,171,229,22,155,174,127,255,131,137,186,216,254,101,33,154,10,218,102,25,208,112,81,233,110,57,73,5,73,66,202,
147,221,221,180,174,128,141,250,122,237,58,119,37,28,13,161,124,204,100,129,244,91,214,193,117,117,17,205,23,87,157,
165,2,29,144,63,10,184,216,79,130,27,40,170,112,195,177,224,224,65,143,145,156,183,102,64,34,228,126,221,222,174,114,
145,111,144,118,59,15,22,66,239,218,193,14,29,92,34,77,242,33,128,147,32,97,163,126,214,216,62,14,235,38,190,221,210,
24,240,47,55,59,22,28,76,164,140,57,185,104,224,78,180,134,91,51,69,128,119,160,169,197,0,153,106,94,59,130,181,99,
127,89,139,250,89,45,86,87,169,143,38,173,30,107,250,155,248,234,225,37,4,78,55,122,212,110,122,119,119,27,221,57,
219,48,164,117,55,216,97,74,251,229,154,86,149,59,53,217,169,252,176,43,84,216,146,38,181,156,171,226,222,191,198,
238,234,38,53,241,37,247,98,127,125,234,124,131,231,173,86,57,187,184,32,143,117,29,100,35,145,57,170,116,6,187,204,
85,137,71,146,95,144,152,1,206,98,69,208,213,254,214,20,115,150,201,251,86,219,25,162,73,39,231,188,8,16,82,140,178,
191,62,197,198,180,187,187,251,117,122,46,214,215,24,229,119,249,160,16,41,173,171,214,62,184,40,245,180,131,188,53,
200,169,36,188,74,117,23,139,165,118,119,236,153,20,148,180,78,150,45,50,164,206,142,214,73,175,86,170,124,135,163,
104,11,113,50,23,215,155,114,4,32,224,57,193,219,16,15,1,61,26,119,195,48,76,105,239,58,88,43,55,241,0,34,149,29,154,
225,60,74,157,77,185,162,229,69,182,53,96,220,172,233,78,195,82,61,28,194,92,56,112,133,59,225,124,21,189,251,255,
111,239,74,215,28,5,129,224,128,7,10,202,190,255,219,110,67,3,2,2,158,25,147,12,252,217,111,55,155,153,68,203,62,171,
171,189,237,52,167,207,47,241,117,193,97,130,47,125,75,194,4,49,201,173,86,62,214,59,46,145,12,127,169,212,16,50,82,
144,236,182,38,193,201,139,124,35,146,111,11,78,96,78,148,219,1,94,147,197,201,52,113,62,14,76,92,129,203,212,254,
206,45,233,198,73,39,154,236,253,70,226,232,168,135,104,244,176,234,136,2,252,186,127,114,205,83,7,45,24,116,58,43,
99,32,47,94,141,82,159,71,46,230,100,18,124,28,161,124,11,8,234,251,225,146,117,249,13,254,37,105,186,126,169,68,242,
183,51,49,12,57,71,206,89,64,50,173,123,51,215,60,181,169,240,162,80,152,104,211,198,0,10,53,93,115,126,68,176,212,
231,1,192,40,156,12,172,239,218,182,81,35,4,170,90,115,205,23,253,2,94,32,38,27,248,28,90,52,242,102,67,66,218,17,
185,107,175,106,91,154,121,219,171,79,127,218,0,88,41,21,124,158,149,129,193,223,16,15,35,75,113,122,112,157,14,133,
58,172,194,9,20,170,137,139,97,248,191,59,206,212,209,23,66,5,178,255,53,135,71,188,133,75,34,29,126,115,67,61,232,
213,181,183,178,74,86,41,27,94,27,155,171,172,105,97,30,18,106,183,11,197,69,124,213,42,60,254,12,169,128,80,150,202,
106,94,78,180,196,48,215,143,28,94,115,251,84,99,66,230,154,25,228,29,54,7,161,80,138,169,146,234,232,74,179,153,160,
207,107,149,178,225,150,159,15,122,225,2,72,127,10,217,148,95,64,54,123,78,169,99,28,96,193,41,139,1,181,124,81,194,
192,24,224,4,98,152,233,46,192,252,123,205,144,125,169,41,254,14,128,233,36,206,30,106,49,22,83,122,69,74,9,4,229,
194,133,49,87,242,1,95,138,212,180,166,129,18,51,157,102,193,129,73,129,138,173,170,182,137,205,26,138,203,137,108,
12,195,110,195,11,100,5,47,8,41,250,34,250,159,119,73,10,40,0,24,117,75,69,107,228,12,130,207,12,22,189,191,216,46,
161,177,248,27,196,73,5,178,64,185,253,0,253,65,48,41,210,132,172,114,203,195,152,156,72,199,186,187,186,77,135,162,
152,219,149,95,72,25,207,111,144,37,233,252,89,199,18,12,123,0,162,209,97,174,245,34,156,158,236,80,231,1,163,70,157,
11,41,112,62,35,3,15,212,245,199,250,131,67,148,119,29,232,102,239,49,49,252,102,196,52,27,85,33,241,56,143,194,221,
57,48,33,24,243,114,28,62,236,173,186,129,170,209,94,108,175,209,208,204,2,89,31,184,108,3,155,14,224,5,8,88,202,3,
205,242,96,226,155,168,129,221,232,147,238,70,76,187,21,95,205,143,143,82,18,39,137,237,183,122,221,56,15,174,238,
102,151,219,152,209,131,35,198,161,201,249,106,182,134,74,199,70,126,170,225,195,82,117,176,147,22,6,162,101,160,70,
196,46,80,242,91,202,245,132,144,104,160,55,253,104,168,181,9,207,134,49,212,174,245,33,254,202,134,193,144,250,57,
95,30,83,114,190,168,70,218,49,254,250,98,7,201,86,199,182,3,23,242,116,97,45,204,167,32,177,30,207,255,52,142,129,
118,220,221,132,24,253,194,67,15,31,171,33,13,244,44,20,223,194,15,175,198,110,72,121,39,49,10,248,125,228,105,143,4,
202,160,26,56,194,52,86,132,81,66,150,182,29,8,183,174,17,195,121,22,220,238,134,141,249,29,58,88,129,116,25,167,23,
79,222,99,196,139,206,188,225,103,113,211,108,148,23,187,210,171,160,249,66,191,148,246,208,44,71,96,64,160,239,79,
60,177,66,163,227,209,69,93,102,236,24,101,67,57,53,37,18,182,40,55,225,110,42,96,228,158,175,195,108,229,37,18,77,
189,90,227,75,195,96,5,232,215,3,235,134,115,55,88,52,234,39,13,46,243,86,137,245,192,198,179,120,49,169,155,17,58,
147,227,178,169,239,208,44,28,224,151,164,82,1,40,127,47,245,23,245,187,242,146,34,207,204,39,96,79,186,243,59,252,
118,97,230,191,41,18,202,86,43,135,78,231,213,91,90,42,146,153,154,74,223,81,21,10,99,176,34,103,1,201,112,55,112,
113,146,172,50,143,124,65,138,174,192,232,188,154,93,237,27,153,22,196,216,50,151,173,237,247,73,202,249,240,193,84,
251,124,11,34,193,37,181,118,246,27,73,246,217,114,204,51,124,45,10,159,187,65,129,22,190,112,14,162,103,25,47,132,
89,88,72,174,141,82,255,43,217,87,244,64,38,188,152,193,16,244,157,234,209,94,204,127,1,116,128,20,213,70,114,78,191,
63,237,144,172,31,104,45,61,176,233,236,96,193,94,202,151,17,77,147,88,173,141,60,206,36,228,12,222,73,90,73,137,172,
89,126,100,160,5,247,231,14,152,63,155,126,206,232,141,245,201,133,84,111,28,107,127,197,77,143,83,97,252,203,120,32,
12,86,20,84,218,229,31,46,20,237,71,221,112,140,22,67,180,211,85,222,139,193,191,94,131,96,35,249,157,182,215,65,64,
191,153,142,50,129,5,151,163,147,225,173,228,33,22,229,99,105,151,204,141,218,163,226,5,29,132,51,125,248,45,175,76,
13,19,154,127,172,165,173,237,67,124,1,119,184,85,249,179,152,228,29,21,88,154,23,142,217,211,73,200,213,134,48,206,
208,54,197,82,144,247,225,197,171,224,6,225,74,154,67,154,173,131,79,237,51,3,241,110,76,139,17,67,143,210,159,208,
236,231,24,236,69,49,230,229,154,152,194,70,204,10,193,202,160,160,114,37,127,78,41,41,147,227,35,40,66,205,55,38,63,
134,109,86,152,144,23,47,72,59,237,231,173,106,235,45,180,169,21,109,159,190,36,112,29,232,70,123,224,169,4,201,141,
125,64,159,200,229,207,70,8,202,106,195,169,151,196,101,150,115,145,5,103,131,149,37,127,190,173,106,207,215,37,244,
141,232,123,194,190,158,162,74,64,224,29,123,78,131,63,171,29,174,3,47,144,156,153,119,222,65,229,128,112,93,32,60,
32,114,163,110,148,5,246,131,236,41,59,246,193,150,15,7,161,88,32,85,60,24,41,158,75,70,176,244,80,179,54,206,159,
111,172,217,207,43,19,19,49,172,20,90,165,183,62,194,187,23,42,172,10,171,102,146,83,127,65,159,73,30,219,126,47,219,
11,220,50,131,220,104,43,132,98,107,54,235,187,144,237,12,133,73,248,112,9,23,186,152,161,196,75,159,178,200,130,11,
242,103,85,238,38,227,191,27,79,240,232,131,217,240,25,57,114,100,93,235,116,164,100,130,229,7,96,24,125,110,164,97,
21,184,37,108,103,86,242,244,124,87,31,35,23,241,61,60,93,25,109,86,208,87,108,109,14,46,193,133,108,53,109,116,244,
178,176,120,239,236,9,250,93,36,120,188,195,52,13,103,22,250,44,90,108,207,137,45,144,225,204,237,67,56,119,239,182,
170,11,206,31,101,51,132,225,209,22,82,16,137,162,244,0,89,141,153,78,87,218,106,164,24,98,78,58,127,14,110,213,173,
60,149,127,11,179,41,78,56,76,5,174,17,91,226,206,170,210,34,66,161,170,254,44,94,182,27,158,6,47,249,68,238,217,249,
74,227,77,241,201,27,105,58,145,147,90,161,131,156,105,168,117,229,18,124,130,55,70,154,225,92,146,36,56,79,196,202,
98,232,211,179,79,131,159,136,108,148,11,60,105,34,125,187,78,47,89,217,174,23,218,6,111,30,89,143,10,22,81,171,3,
101,31,57,187,10,70,196,93,158,67,116,15,66,16,43,91,201,78,178,88,73,218,83,101,88,69,47,208,41,121,172,9,163,168,
70,113,152,185,244,9,241,133,126,175,29,70,101,137,22,210,162,51,29,88,58,236,244,71,5,49,129,71,67,24,123,29,49,127,
6,179,108,210,163,97,205,66,144,246,81,221,49,110,53,140,227,190,10,237,72,142,234,199,21,17,3,81,8,213,37,191,144,
165,213,209,184,60,182,88,117,12,176,183,108,133,243,146,88,134,1,110,232,137,185,18,165,27,190,173,84,179,21,198,61,
187,178,32,84,129,179,169,181,236,146,44,126,61,94,70,182,122,106,124,62,63,189,110,186,3,167,89,47,40,221,161,18,
155,176,251,56,230,71,122,122,185,227,161,117,207,213,21,111,64,199,253,125,135,126,103,210,247,196,54,78,31,16,6,
194,217,42,129,228,121,94,160,246,65,7,89,182,36,201,144,58,95,229,157,80,208,219,180,246,166,76,17,215,7,61,62,48,
91,56,176,138,194,205,235,202,220,193,190,149,225,109,119,162,68,203,196,80,190,157,31,85,252,219,23,175,100,240,98,
251,211,75,211,241,210,180,71,111,203,210,80,119,79,117,245,194,235,141,223,117,171,34,105,226,229,43,106,100,100,87,
169,0,45,88,17,91,15,75,208,144,200,78,66,171,174,88,39,88,249,122,19,51,204,167,234,35,107,134,84,75,73,127,109,40,
158,15,152,94,12,68,9,29,4,63,107,146,83,196,87,49,207,198,86,4,99,22,90,147,87,114,186,61,86,106,41,243,126,166,229,
24,0,38,140,15,57,83,33,43,155,119,48,169,83,241,229,129,211,59,134,212,100,43,188,59,243,78,224,96,43,121,14,115,86,
193,185,180,185,70,224,111,97,38,110,85,76,50,21,229,45,130,15,232,221,77,23,215,29,237,172,93,179,173,249,18,209,62,
174,0,19,99,99,230,99,46,171,93,8,24,30,86,228,185,46,161,148,75,127,218,167,148,151,165,233,128,190,41,20,247,65,
203,46,232,147,238,57,196,170,16,114,72,22,30,217,62,29,32,48,132,87,155,55,157,220,143,23,126,100,86,230,247,235,48,
221,186,11,192,75,232,246,177,2,150,129,157,37,34,205,235,10,239,166,229,86,76,40,146,204,119,121,144,155,113,26,94,
248,76,197,68,55,142,127,35,233,32,45,223,237,143,138,1,12,123,3,141,230,189,119,92,237,168,9,177,50,28,157,37,139,
123,196,235,33,137,18,94,146,148,124,219,52,238,33,65,155,130,184,112,193,75,174,136,107,26,199,191,176,214,114,87,
89,201,56,189,82,242,253,184,38,61,217,100,241,11,216,80,167,14,239,2,172,92,103,217,38,43,10,121,188,192,48,3,45,
229,47,176,90,188,117,3,44,125,208,226,123,54,173,32,237,120,136,233,69,10,128,25,233,123,236,43,42,228,208,224,188,
213,9,177,50,220,68,110,138,211,14,154,75,207,10,202,8,166,130,203,168,71,160,96,248,195,204,50,198,7,149,45,149,150,
184,56,248,252,20,89,172,15,27,152,173,82,18,167,145,15,234,174,51,178,179,34,235,164,205,117,89,74,249,137,241,72,
208,100,119,169,168,237,221,225,102,164,199,22,23,233,6,247,49,143,173,34,173,82,70,253,184,8,48,172,33,226,5,207,50,
188,16,43,81,104,145,159,135,156,203,220,15,227,145,70,247,92,74,27,223,82,254,32,81,154,118,3,63,124,181,84,77,148,
237,155,246,37,122,202,188,221,23,127,17,114,223,247,106,10,69,143,21,86,228,116,47,96,172,71,6,195,205,179,116,92,
186,107,230,97,192,63,249,232,98,88,252,98,191,93,181,0,139,172,101,243,230,115,243,183,229,98,141,241,173,202,207,
65,190,49,205,19,223,46,13,145,22,102,181,239,83,121,40,250,164,0,43,170,96,47,238,197,139,89,32,66,186,172,225,222,
86,253,179,85,225,81,201,170,249,255,157,61,96,195,149,186,209,116,94,54,15,40,141,195,246,214,11,63,77,217,154,228,
6,94,209,116,131,64,246,46,222,164,8,177,114,185,96,159,141,96,218,233,74,14,105,61,17,107,89,192,188,232,229,175,39,
21,148,93,156,140,25,202,221,38,192,139,178,95,34,156,44,54,167,177,199,150,51,149,74,168,173,253,220,5,152,82,138,
196,3,172,236,35,22,30,78,145,32,243,41,60,83,187,162,85,147,35,197,150,68,179,148,196,111,50,235,41,187,250,60,137,
50,7,136,195,226,75,152,16,15,47,209,100,14,183,199,118,75,96,126,124,41,175,73,173,76,162,198,72,11,240,186,202,68,
246,177,178,187,55,159,155,8,27,147,35,140,112,67,151,204,198,187,20,114,220,237,77,108,200,75,214,51,185,195,103,
193,5,204,192,70,141,134,39,251,36,251,154,48,234,56,116,165,225,101,78,111,79,12,175,98,69,53,196,138,121,102,207,
78,173,130,236,25,213,90,27,241,20,225,100,66,93,213,94,94,252,29,239,199,3,51,132,60,147,8,17,242,192,186,246,107,
128,57,254,36,246,122,221,19,158,193,221,124,190,226,53,163,86,150,220,3,47,247,63,29,188,4,98,75,20,109,35,73,178,
108,199,243,10,182,106,210,72,77,17,6,154,79,102,122,93,189,104,61,51,108,24,208,70,103,103,139,13,130,58,62,62,46,
37,217,220,156,12,236,205,49,141,25,80,143,191,243,44,234,54,77,171,203,111,79,26,94,6,17,22,33,7,224,85,172,14,17,
118,129,161,130,147,60,100,61,122,138,195,78,214,53,1,245,118,60,212,146,189,160,156,118,219,233,255,61,115,140,25,
16,198,181,12,202,157,140,98,23,127,198,193,139,186,104,198,57,160,46,1,175,249,232,142,40,205,234,190,98,118,23,69,
111,168,55,241,181,48,79,135,159,137,25,13,233,231,91,248,247,242,46,111,63,214,18,36,248,34,235,72,113,49,66,199,
246,6,227,27,91,62,29,50,48,26,43,215,75,188,138,61,78,131,202,73,192,57,48,106,140,6,47,159,180,246,249,247,237,11,
244,248,173,37,80,143,255,70,15,216,51,66,131,137,105,77,32,75,179,16,82,149,65,237,162,224,141,211,129,254,241,130,
21,32,79,94,30,69,180,162,178,46,153,247,76,37,130,104,66,219,243,81,91,19,219,233,183,29,81,80,110,218,200,206,214,
129,136,212,100,197,137,7,16,234,60,8,41,66,221,145,122,146,185,91,1,86,20,35,110,251,65,82,146,96,161,37,10,63,173,
100,154,206,239,166,90,252,170,28,134,141,140,114,41,121,243,73,91,19,127,221,33,249,173,14,178,53,19,55,152,72,196,
230,78,147,42,67,175,252,152,134,144,141,132,142,110,233,86,18,189,49,86,200,102,213,14,126,37,87,226,113,77,64,240,
21,93,56,96,52,235,41,127,203,84,244,35,37,188,236,16,241,118,125,243,89,75,54,239,157,1,223,211,60,200,146,247,243,
227,145,54,184,93,252,216,96,210,163,36,132,142,41,239,172,177,178,145,56,74,198,22,158,37,102,65,14,17,81,82,164,90,
1,214,132,179,117,28,240,129,11,229,73,43,126,213,186,248,112,225,91,76,0,82,154,98,214,16,82,158,168,119,16,18,199,
129,51,37,176,82,38,188,207,171,46,133,153,16,180,117,125,143,6,167,98,89,83,226,10,51,61,140,130,231,238,231,3,1,
243,75,33,140,28,131,29,178,155,214,229,96,247,136,118,211,73,1,253,21,86,202,83,190,9,106,53,58,47,111,240,148,52,
118,129,129,14,210,160,10,25,245,120,66,132,125,154,133,153,185,124,189,105,137,120,199,155,19,183,135,68,2,128,187,
51,159,155,49,205,201,121,116,114,63,193,52,209,37,198,175,103,123,243,109,60,155,109,50,106,250,243,137,128,105,186,
134,189,24,48,171,249,24,58,28,37,74,151,176,162,250,124,39,123,95,153,120,51,227,167,211,91,17,250,53,45,129,148,
115,31,176,174,243,204,233,199,46,148,167,227,107,225,18,95,230,205,54,231,254,205,161,244,26,143,63,45,254,146,88,
61,162,172,81,6,93,44,81,119,3,20,151,4,31,212,203,159,11,151,237,169,139,171,213,171,64,161,49,161,12,150,142,117,
137,46,211,146,114,27,78,222,190,29,10,232,125,211,129,205,113,152,29,63,62,202,249,204,74,178,215,5,48,139,141,217,
78,202,112,123,8,144,207,85,101,37,75,240,128,36,233,14,156,203,80,5,3,126,175,72,231,69,164,52,60,252,153,193,200,
139,37,25,46,29,247,124,110,122,63,93,117,165,174,85,40,82,126,64,149,253,207,134,45,185,166,114,225,209,225,249,236,
190,17,15,207,0,125,43,181,193,36,149,148,237,161,72,7,0,94,55,89,128,181,121,107,140,190,52,149,147,104,46,172,189,
53,45,69,246,183,224,242,27,6,6,109,246,182,235,195,33,56,94,228,29,220,95,103,84,42,118,138,105,155,250,120,133,218,
33,197,226,220,39,209,18,94,161,112,252,146,163,107,42,155,134,12,137,34,248,113,102,51,240,30,223,176,215,52,190,36,
84,137,146,17,81,190,137,108,25,138,31,213,102,254,148,222,163,202,57,55,43,47,166,202,133,61,255,206,114,151,70,250,
43,125,47,216,153,228,215,126,55,215,71,219,167,140,55,228,175,225,229,167,127,125,149,119,32,59,8,230,120,115,116,
201,92,117,93,48,220,137,6,215,79,139,241,195,120,90,68,67,8,55,227,121,45,40,209,219,207,90,112,54,150,36,247,247,
224,242,27,17,239,72,119,128,18,167,137,27,97,111,148,89,155,71,239,97,238,64,209,45,208,47,148,125,155,212,29,83,
130,9,208,250,209,67,159,133,1,101,12,179,68,243,247,224,242,27,14,137,239,107,60,168,234,46,122,28,230,66,132,168,
30,6,21,216,147,99,31,74,55,85,107,94,138,197,251,161,70,131,92,9,38,64,57,112,99,160,93,43,48,79,221,31,52,47,191,
225,144,246,202,53,129,49,65,244,14,100,17,112,140,197,8,79,179,178,81,222,192,36,132,46,52,81,122,3,50,174,21,97,
120,82,18,64,128,58,16,107,255,36,92,158,154,46,201,164,72,204,13,244,209,96,174,75,111,234,30,46,9,111,224,142,194,
241,95,164,175,191,84,94,100,23,8,32,76,237,79,61,239,50,46,176,154,30,48,233,169,174,131,160,196,111,111,29,135,145,
180,53,58,165,252,252,88,25,244,2,17,47,62,7,101,137,137,92,60,98,168,45,21,47,79,101,72,219,174,200,172,162,135,93,
157,98,50,36,24,28,4,236,162,165,223,109,115,254,243,42,241,74,30,67,97,169,64,57,39,165,179,255,199,69,178,254,112,
201,110,243,24,197,118,40,5,19,171,10,139,93,69,25,44,253,166,100,159,150,130,84,84,240,228,30,95,179,184,132,166,
236,107,239,149,111,57,103,180,66,227,138,76,243,139,123,76,218,106,56,54,172,246,64,147,147,82,96,190,64,213,102,82,
173,54,93,106,166,56,12,193,143,201,149,190,65,37,14,116,65,39,25,57,41,152,125,171,214,229,125,29,18,220,63,12,187,
65,12,183,81,73,46,183,182,65,178,21,119,178,24,160,171,225,18,143,147,100,194,228,178,160,52,48,95,106,124,251,73,
14,73,221,41,116,11,163,219,241,13,193,10,79,119,128,75,93,129,100,133,222,228,208,94,110,197,82,8,172,120,249,148,
12,73,237,221,192,48,86,122,75,191,49,209,61,132,151,52,1,129,12,78,43,91,38,119,192,213,252,249,231,230,53,159,47,
54,47,58,93,54,42,255,163,13,86,104,198,190,228,227,173,204,162,96,124,3,192,193,17,243,34,188,116,178,230,207,71,14,
229,207,70,187,40,111,42,163,73,107,44,240,118,251,241,146,147,116,107,236,136,187,139,124,162,206,51,126,255,161,70,
184,123,29,210,211,17,175,78,151,99,115,210,201,228,67,159,227,1,139,220,148,200,66,157,52,95,115,181,10,21,6,61,38,
49,212,252,249,35,122,2,210,164,203,36,14,87,88,146,80,77,211,82,185,5,37,254,101,197,174,17,58,94,11,37,43,45,207,
106,93,222,139,150,185,53,60,22,227,37,185,24,55,55,73,50,21,170,107,104,61,85,14,221,138,234,119,62,61,165,118,51,
106,49,94,76,65,38,234,10,139,242,16,66,126,171,147,170,198,157,222,203,93,207,251,164,212,35,245,25,250,44,180,10,
193,112,122,110,58,0,23,236,100,103,172,38,143,241,210,116,93,181,46,31,169,57,181,2,76,19,242,93,18,195,233,185,207,
88,236,244,152,55,77,53,62,249,130,38,210,44,23,192,116,33,7,210,4,169,100,251,35,150,105,145,108,83,86,166,158,215,
237,250,188,155,32,213,47,128,233,131,1,13,140,192,131,108,58,103,94,202,162,14,236,223,31,156,91,253,124,177,134,52,
92,40,117,128,49,253,35,146,29,55,53,35,41,114,181,128,167,204,83,185,97,47,119,61,201,184,240,183,13,204,164,234,32,
14,48,77,80,174,91,71,187,166,166,56,217,81,33,201,189,241,166,215,238,229,174,231,29,12,140,157,171,70,28,12,93,0,
16,52,47,190,23,65,60,1,197,118,52,203,28,154,1,251,8,91,109,31,32,72,84,46,203,39,107,218,153,28,216,222,68,4,76,
184,229,133,172,166,213,204,184,62,100,206,163,141,95,205,216,71,109,19,254,129,34,175,240,114,96,111,154,205,132,34,
102,250,157,251,255,199,254,11,154,65,29,227,34,192,43,13,225,231,219,101,121,35,97,59,7,24,123,235,233,24,229,192,
212,74,145,186,137,54,82,105,43,127,64,110,42,67,131,179,178,168,38,59,50,234,7,3,137,99,113,133,18,109,84,48,198,93,
41,154,214,243,117,188,6,233,22,134,39,126,49,182,118,76,32,229,225,192,240,115,116,164,226,177,28,112,236,163,166,
202,15,230,72,47,110,35,129,158,147,76,21,217,140,39,212,106,205,134,223,226,227,192,188,60,56,1,42,243,110,53,246,
209,213,84,249,75,147,106,0,75,75,93,149,199,111,19,187,72,91,73,176,26,112,140,171,17,33,237,132,16,76,182,172,247,
14,219,199,254,182,71,162,227,107,92,210,12,226,130,148,120,69,125,79,249,221,56,32,137,108,152,212,14,93,245,143,82,
23,221,50,27,83,235,121,12,48,175,80,253,86,155,199,200,82,136,155,167,127,246,254,123,233,80,63,45,101,219,40,32,86,
114,8,218,241,152,106,221,88,157,208,251,184,36,118,127,150,180,216,3,28,114,197,18,157,201,151,93,176,187,20,12,243,
236,3,246,175,82,228,222,13,48,157,184,83,126,50,196,139,182,37,166,47,109,86,167,186,116,200,85,152,11,100,21,141,
55,94,83,232,247,234,12,220,19,196,128,106,92,223,178,16,47,24,186,50,44,192,169,22,18,105,92,58,68,251,41,212,97,73,
118,131,216,56,212,126,208,187,153,152,94,220,2,22,242,243,19,225,5,255,206,204,238,9,8,83,150,116,200,70,78,178,220,
77,38,164,162,229,13,87,81,48,113,45,192,181,171,38,98,188,244,134,182,128,232,24,93,58,228,152,255,83,173,168,124,
166,83,58,180,114,117,177,43,115,8,144,21,94,164,249,59,214,6,173,252,160,179,104,188,18,109,63,214,198,244,199,54,
59,128,74,207,8,131,242,115,208,90,142,241,162,99,90,79,160,14,227,91,23,49,141,53,54,249,108,35,179,119,72,17,246,
66,131,82,11,84,89,52,32,150,12,198,217,147,0,47,212,95,230,56,185,205,67,146,213,122,237,103,31,52,15,32,211,164,
183,248,206,40,132,141,251,195,149,230,151,90,254,140,146,220,52,96,222,230,241,178,36,196,46,29,114,193,245,92,121,
147,223,129,23,80,125,210,91,124,59,100,207,50,189,92,222,108,151,119,18,238,62,32,22,210,91,140,23,106,241,226,210,
33,27,38,201,177,14,125,124,11,94,226,116,248,39,26,243,240,72,145,186,100,63,101,241,162,95,134,194,203,106,16,58,
222,37,91,207,55,224,37,190,253,63,113,188,130,21,185,2,94,240,229,184,192,51,215,34,220,87,226,69,103,63,33,94,68,
84,161,103,193,92,235,10,96,76,83,27,100,20,46,215,162,203,207,247,104,103,38,211,155,108,71,71,189,101,193,75,4,48,
146,216,85,2,139,20,171,43,250,82,188,52,177,53,217,194,139,6,24,179,210,166,160,213,45,214,92,135,234,138,190,23,47,
124,19,47,14,33,222,223,122,6,154,186,9,193,237,96,71,107,61,223,135,23,76,111,202,120,17,154,202,79,33,5,135,252,91,
179,105,146,27,109,96,117,196,208,87,211,242,229,120,25,226,145,31,15,47,4,235,52,92,235,108,171,10,95,118,243,145,
198,74,157,83,253,249,150,206,145,43,215,166,211,155,53,94,218,190,87,106,253,128,146,105,123,3,154,22,248,175,88,
249,249,30,130,157,176,170,201,75,123,208,51,56,48,103,168,214,57,104,140,48,45,219,46,39,41,15,173,198,171,87,249,
231,203,228,190,245,182,161,14,241,210,232,163,27,2,58,251,65,111,115,0,35,41,234,119,61,63,95,84,163,51,123,118,181,
115,129,198,162,58,194,53,28,207,107,237,214,116,168,74,147,237,37,104,242,90,105,249,86,246,238,81,196,72,56,255,
228,63,89,192,74,223,86,63,244,117,233,144,165,73,245,3,223,72,115,148,171,154,103,57,203,13,15,165,22,116,178,138,
149,175,146,241,16,98,85,13,33,122,47,153,45,201,74,60,138,35,53,205,16,231,238,137,99,164,161,103,214,204,249,231,
27,165,154,181,203,128,187,219,54,141,203,134,84,194,108,139,111,251,99,93,181,108,83,177,51,145,158,89,207,183,157,
222,51,9,243,100,114,33,77,191,156,228,129,170,138,126,47,208,51,1,39,21,40,85,10,62,235,116,52,74,148,57,233,42,78,
254,74,252,34,143,97,100,70,170,247,192,208,152,40,22,111,189,140,127,105,106,4,54,248,150,49,163,48,50,57,140,116,
21,36,127,94,246,69,111,125,230,58,100,241,178,33,61,49,82,49,82,79,18,51,42,41,130,14,17,158,206,77,140,84,140,212,
83,79,61,245,212,83,79,61,245,212,83,79,61,245,212,83,79,61,245,212,83,79,61,245,212,83,207,71,157,255,62,68,85,143,
};

#else
#error SANTA_PIX must be 1, 2, 3 or 4
#endif

const int santa_nzip = sizeof(santa_zip);

#endif // !_AUTO_SIZE
