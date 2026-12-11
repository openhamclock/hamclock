/* manage PSKReporter, WSPR and RBN records and drawing.
 */

#include "HamClock.h"



// global state for webserver
uint8_t psk_mask;                               // one of PSKModeBits
uint32_t psk_bands;                             // bitmask of HamBandSetting
uint16_t psk_maxage_mins;                       // query period, minutes
uint8_t psk_showdist;                           // show max distances, else count
uint8_t psk_showpath;                           // show paths, else not
uint8_t psk_showonmap;                          // show spots on map at all, else suppress
char psk_call[NV_CALLSIGN_LEN];                 // call to watch instead of DE, "" means DE's own call

// query urls
static const char psk_page[] PROGMEM = "/fetchPSKReporter.pl";
static const char wspr_page[] PROGMEM = "/fetchWSPR.pl";
static const char rbn_page[] PROGMEM = "/fetchRBN.pl";

// color config
#define LIVE_COLOR      RGB565(80,80,255)       // title color

// private state
static DXSpot *reports;                         // malloced list of all reports, not just TST_PSKBAND
static int n_reports;                           // count of reports used in psk_bands, might be < n_malloced
static int n_malloced;                          // total n malloced in reports[]
static int spot_maxrpt[HAMBAND_N];              // indices into reports[] for the farthest spot per band
static PSKBandStats bstats[HAMBAND_N];          // band stats

// PSK fetch scheduling with per-endpoint failure backoff. This is deliberately
// independent of the generic nextWiFiRetry() so that a slow or unresponsive PSK
// endpoint backs off exponentially instead of being retried every ~15 s forever.
#define PSK_TIMEOUT_MS  15000                   // socket timeout for the PSK endpoint, ms
#define PSK_RETRY_BASE  30                      // initial retry backoff after a failure, secs
#define PSK_RETRY_MAX   (20*60)                 // cap on the backoff, secs
#define PSK_RETRY_MULT  2                       // backoff multiplier per consecutive failure
static time_t psk_next_fetch;                   // wall time when the next network fetch is allowed
static time_t psk_backoff;                      // current failure backoff, secs (0 when healthy)
static bool psk_last_ok;                        // result of the last real fetch

// the background thread fetches into PSK_FN; checkPSKReporter() installs it.
#define PSK_FN          "/psk-reports.txt"      // in our_dir
#define PSK_WAIT_MAX    120                     // secs to wait for a background fetch before calling it failed
#define PSK_BG_MAX_AGE  (24*3600)               // > any fetch period, so only our bgFetchNow() calls fetch
static time_t psk_asked;                        // when we asked the background thread, time(NULL), 0 if not
static time_t psk_asked_my;                     // same, but myNow() for scheduling

// Failure tolerance: a failed poll keeps the last good reports[]/bstats[] on display. Only after
// PSK_MAX_FAILS successive failed polls do we discard them and show -1 for every band.
#define PSK_MAX_FAILS   3                       // successive failed polls before we show -1
static int psk_fail_count;                      // successive failed polls since the last good one

#if defined(_PSK_TEST)
// test hook, compiled in only with -D_PSK_TEST (make PSKTEST=1). see set_psktest? in webserver.cpp
static int psk_test_fail;                       // 0 = off, >0 = fail next N polls, <0 = fail all polls
static int psk_test_polls;                      // total polls attempted since boot
static int psk_test_forced;                     // total polls failed by the hook
#endif

// layout
#define SUBHEAD_DYUP 15                         // distance up from bottom to subheading
#define TBLHGAP (PLOTBOX123_W/20)               // table horizontal gap
#define TBLCOLW (43*PLOTBOX123_W/100)           // table column width

// handy test and set whether a band is in use -- defined here (moved up) since pskGridCount()
// below needs TST_PSKBAND
#define SET_PSKBAND(b)  (psk_bands |= (1 << (b)))               // record that band b paths are displayed
#define TST_PSKBAND(b)  ((b) != HAMBAND_NONE && (psk_bands & (1 << (b))) != 0)  // test if band b displayed

// display order for the 2-column band summary grid -- deliberately NOT the same as HamBandSetting's
// own enum order. HamBandSetting order has to stay append-only (160..2, then 630/4/2200/23cm tacked
// on at the end) because its values double as bit positions in persisted filter bitmasks -- see
// SUPPORTED_BANDS in HamClock.h. But there's no reason the on-screen GRID has to mirror that storage
// order, and grouping the exclusive-group bands with their nearest neighbor by wavelength (160m)
// reads better than leaving them stranded as trailing cells. This is the fixed set of 12 "always
// shown" bands; 2200m, 630m, 4m and 23cm are handled separately below since at most one of them is
// ever active (see checkPSKTouch()) and whichever one is active takes a single leading slot above
// 160m.
static const HamBandSetting psk_grid_order[HAMBAND_N-4] = {
    HAMBAND_160M, HAMBAND_80M, HAMBAND_60M, HAMBAND_40M, HAMBAND_30M, HAMBAND_20M,
    HAMBAND_17M,  HAMBAND_15M,  HAMBAND_12M, HAMBAND_10M, HAMBAND_6M,  HAMBAND_2M,
};

/* return whichever of 2200m/630m/4m/23cm is currently active, or HAMBAND_NONE if none is.
 * checkPSKTouch() enforces that at most one of these four is ever selected at a time (they share
 * a single MENU_01OFN group), so there is never a need to disambiguate more than one hit here.
 */
static HamBandSetting pskExclusiveBand (void)
{
    if (TST_PSKBAND(HAMBAND_2200M))
        return (HAMBAND_2200M);
    if (TST_PSKBAND(HAMBAND_630M))
        return (HAMBAND_630M);
    if (TST_PSKBAND(HAMBAND_4M))
        return (HAMBAND_4M);
    if (TST_PSKBAND(HAMBAND_23CM))
        return (HAMBAND_23CM);
    return (HAMBAND_NONE);
}

/* how many bands the summary grid currently shows. Whichever of 2200m/630m/4m/23cm is active (if
 * any) only claims a grid slot -- and shrinks every row height slightly to make room, since the
 * pane's total height is fixed -- once the user has actually enabled it; otherwise the grid
 * quietly stays exactly as tall and roomy as it was before these bands existed. This is why row
 * count/height below are runtime functions rather than compile-time HAMBAND_N-based macros: they
 * now depend on user state, not just band count.
 */
static int pskGridCount (void)
{
    return (pskExclusiveBand() != HAMBAND_NONE ? HAMBAND_N-3 : HAMBAND_N-4);
}

/* rows needed per column for the current grid count, given the fixed 2-column layout. N.B. must
 * be ceil(n/2): with n always even before 630m existed, floor and ceil were identical, which is
 * how a plain "/2" went unnoticed for years. Shared by drawPSKPane() and getMaxDistPSK() so their
 * row/column math can never drift apart the way two independent copies of this once did.
 */
static int pskBandRows (void)
{
    return ((pskGridCount() + 1) / 2);
}

/* pixel height of one grid row -- the fixed vertical pane budget divided across however many
 * rows pskBandRows() currently needs, so adding a row (630m enabled) shrinks every row slightly
 * rather than overflowing the pane, and removing it (630m disabled) grows them back to normal.
 */
static int pskRowHeight (void)
{
    return ((PLOTBOX123_H-LISTING_Y0-SUBHEAD_DYUP) / pskBandRows());
}


/* draw a distance target marker at Raw s with the given fill color.
 */
static void drawDistanceTarget (const SCoord &s, ColorSelection id)
{
    // ignore if no dots
    if (getSpotLabelType() == LBL_NONE)
        return;

    // get radius
    uint16_t dot_r = getRawSpotRadius(id);

    // get colors
    uint16_t fill_color = getMapColor (id);
    uint16_t cross_color = getGoodTextColor (fill_color);

    // raw looks nicer

    tft.fillCircleRaw (s.x, s.y, dot_r, fill_color);
    tft.drawCircleRaw (s.x, s.y, dot_r, cross_color);
    tft.drawLineRaw (s.x-dot_r, s.y, s.x+dot_r, s.y, 1, cross_color);
    tft.drawLineRaw (s.x, s.y-dot_r, s.x, s.y+dot_r, 1, cross_color);
}

/* return whether the given age, in minutes, is allowed.
 */
bool maxPSKageOk (int m)
{
    return (m==15 || m==30 || m==60 || m==360 || m==1440);
}

/* return the call Live Spots uses: the watched call if set and allowed, else DE's own call.
 */
const char *getPSKCall (void)
{
    return (liveSpotsOtherCall() && psk_call[0] ? psk_call : getCallsign());
}

/* return whether Live Spots is showing spots of or by some call other than DE, eg a remote receiver
 * such as KC4AAA-2 at the South Pole. Then DE is at neither end of the reports.
 */
bool getPSKWatching (void)
{
    return (strcasecmp (getPSKCall(), getCallsign()) != 0);
}

/* set the call to watch from the given string, which may be modified.
 * blank, "DE" or DE's own call all mean go back to DE's own call.
 * return whether ok, else with a short reason in ynot.
 * N.B. caller must still call savePSKState() and arrange for a new query.
 */
bool setPSKCall (char *call, char *ynot, size_t ynot_len)
{
    // clean up
    if (call) {
        strTrimAll (call);
        strtoupper (call);
    }

    // back to DE?
    if (!call || call[0] == '\0' || strcmp (call, "DE") == 0 || strcasecmp (call, getCallsign()) == 0) {
        psk_call[0] = '\0';
        return (true);
    }

    // sanity check. N.B. the backends key on the exact receiver name, so keep any -1 style suffix
    size_t len = strlen (call);
    if (len < 3 || len >= NV_CALLSIGN_LEN) {
        snprintf (ynot, ynot_len, "call must be 3..%d chars", NV_CALLSIGN_LEN-1);
        return (false);
    }
    if (strspn (call, "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/-") != len) {
        snprintf (ynot, ynot_len, "call may only contain A-Z 0-9 / -");
        return (false);
    }
    if (!strHasDigit (call)) {
        snprintf (ynot, ynot_len, "call must contain a digit");
        return (false);
    }

    quietStrncpy (psk_call, call, sizeof(psk_call));
    return (true);
}

/* get NV settings related to PSK
 */
void initPSKState()
{
    if (!NVReadUInt8 (NV_PSK_MODEBITS, &psk_mask)) {
        // default PSK of grid
        psk_mask = PSKMB_PSK | PSKMB_OFDE;
        NVWriteUInt8 (NV_PSK_MODEBITS, psk_mask);
    }
    if (!NVReadUInt32 (NV_PSK_BANDS, &psk_bands)) {
        // default all ham_bands -- except 4m, 2200m and 23cm, which start off since they're
        // mutually exclusive with 630m (see checkPSKTouch()) and 630m already defaulted on before
        // any of them existed; leaving all four on here would violate that "at most one" invariant
        // on every fresh install
        psk_bands = 0;
        for (int i = 0; i < HAMBAND_N; i++)
            if (i != HAMBAND_4M && i != HAMBAND_2200M && i != HAMBAND_23CM)
                SET_PSKBAND(i);
        NVWriteUInt32 (NV_PSK_BANDS, psk_bands);
    }
    if (!NVReadUInt16 (NV_PSK_MAXAGE, &psk_maxage_mins) || !maxPSKageOk(psk_maxage_mins)) {
        // default 30 minutes
        psk_maxage_mins = 30;
        NVWriteUInt16 (NV_PSK_MAXAGE, psk_maxage_mins);
    }
    if (!NVReadUInt8 (NV_PSK_SHOWDIST, &psk_showdist)) {
        psk_showdist = 0;
        NVWriteUInt8 (NV_PSK_SHOWDIST, psk_showdist);
    }
    if (!NVReadUInt8 (NV_PSK_SHOWPATH, &psk_showpath)) {
        psk_showpath = 1;                                       // default on
        NVWriteUInt8 (NV_PSK_SHOWPATH, psk_showpath);
    }
    if (!NVReadUInt8 (NV_PSK_SHOWONMAP, &psk_showonmap)) {
        psk_showonmap = 1;                                      // default on -- matches prior behavior
        NVWriteUInt8 (NV_PSK_SHOWONMAP, psk_showonmap);
    }
    if (!NVReadString (NV_PSK_CALL, psk_call)) {
        psk_call[0] = '\0';                                     // default DE's own call -- matches prior behavior
        NVWriteString (NV_PSK_CALL, psk_call);
    }
}

/* save NV settings related to PSK
 */
void savePSKState()
{
    NVWriteUInt8 (NV_PSK_MODEBITS, psk_mask);
    NVWriteUInt32 (NV_PSK_BANDS, psk_bands);
    NVWriteUInt16 (NV_PSK_MAXAGE, psk_maxage_mins);
    NVWriteUInt8 (NV_PSK_SHOWDIST, psk_showdist);
    NVWriteUInt8 (NV_PSK_SHOWPATH, psk_showpath);
    NVWriteUInt8 (NV_PSK_SHOWONMAP, psk_showonmap);
    NVWriteString (NV_PSK_CALL, psk_call);
}

/* draw a target at the farthest spot in each active band as needed.
 */
void drawFarthestPSKSpots ()
{
    // proceed unless not wanted or not in use, or user has disabled spots on the map entirely
    if (!psk_showonmap || getSpotLabelType() == LBL_NONE || findPaneForChoice(PLOT_CH_PSK) == PANE_NONE)
        return;

    // draw each that are enabled
    for (int i = 0; i < HAMBAND_N; i++) {
        PSKBandStats &pbs = bstats[i];
        if (pbs.maxkm > 0 && TST_PSKBAND(i)) {
            int tw = getRawSpotRadius (findColSel((HamBandSetting)i));
            SCoord s;
            ll2s (pbs.maxll, s, tw);
            if (overMap(s)) {
                ll2sRaw (pbs.maxll, s, tw);
                drawDistanceTarget (s, findColSel((HamBandSetting)i));
            }
        }
    }
}

/* draw the PSK pane in the given box
 */
static void drawPSKPane (const SBox &box)
{
    // clear
    prepPlotBox (box);

    // handy
    bool use_call = (psk_mask & PSKMB_CALL) != 0 || getPSKWatching();    // a grid query can't watch a call
    bool of_de = (psk_mask & PSKMB_OFDE) != 0;
    bool ispsk = (psk_mask & PSKMB_SRCMASK) == PSKMB_PSK;
    bool iswspr = (psk_mask & PSKMB_SRCMASK) == PSKMB_WSPR;

    // title
    static const char *title = "Live Spots";
    selectFontStyle (LIGHT_FONT, SMALL_FONT);
    uint16_t tw = getTextWidth(title);
    tft.setTextColor (LIVE_COLOR);
    tft.setCursor (box.x + (box.w - tw)/2, box.y + PANETITLE_H);
    tft.print (title);

    // set name to call or 4x grid
    char name[20];
    if (use_call) {
        strcpy (name, getPSKCall());
    } else {
        char de_maid[MAID_CHARLEN];
        getNVMaidenhead (NV_DE_GRID, de_maid);
        snprintf (name, sizeof(name), "%.4s", de_maid);
    }

    // show how and when. N.B. tapping here edits the call, see askPSKCall().
    // yellow when watching some other call, so it's not mistaken for DE's own spots.
    selectFontStyle (LIGHT_FONT, FAST_FONT);
    tft.setTextColor (getPSKWatching() ? RA8875_YELLOW : RA8875_WHITE);
    char where_how[100];
    snprintf (where_how, sizeof(where_how), "%s %s - %s %d %s",
                of_de ? "of" : "by", name,
                (ispsk ? "PSK" : (iswspr ? "WSPR" : "RBN")),
                psk_maxage_mins < 60 ? psk_maxage_mins : psk_maxage_mins/60,
                psk_maxage_mins < 60 ? "mins" : (psk_maxage_mins == 60 ? "hour" : "hrs"));
    uint16_t whw = getTextWidth(where_how);
    tft.setCursor (box.x + (box.w-whw)/2, box.y + SUBTITLE_Y0);
    tft.print (where_how);

    // table
    const int n_show = pskGridCount();                 // 12, or 13 if a long-wave band is enabled
    const HamBandSetting lwb = pskExclusiveBand();
    const int n_rows = pskBandRows();
    const int row_h = pskRowHeight();
    for (int gi = 0; gi < n_show; gi++) {
        // gi==0 is the single leading slot for whichever of 2200m/630m/4m/23cm is active, if any;
        // otherwise every gi indexes straight into the fixed 12-entry psk_grid_order
        HamBandSetting i = (lwb != HAMBAND_NONE) ? (gi == 0 ? lwb : psk_grid_order[gi-1])
                                                  : psk_grid_order[gi];
        int row = gi % n_rows;
        int col = gi / n_rows;
        uint16_t x = box.x + TBLHGAP + col*(TBLCOLW+TBLHGAP);
        uint16_t y = box.y + LISTING_Y0 + row*row_h;
        char report[30];
        if (psk_showdist) {
            float d = bstats[i].maxkm;
            if (!showDistKm())
                d *= MI_PER_KM;
            snprintf (report, sizeof(report), "%4s %5.0f", findBandUnitName((HamBandSetting)i), d);
        } else
            snprintf (report, sizeof(report), "%4s %5d", findBandUnitName((HamBandSetting)i), bstats[i].count);
        if (TST_PSKBAND(i)) {
            uint16_t map_col = getMapColor(findColSel((HamBandSetting)i));
            uint16_t txt_col = getGoodTextColor(map_col);
            tft.fillRect (x, y-LISTING_OS+1, TBLCOLW, row_h-3, map_col);      // leave black below
            tft.setTextColor (txt_col);
            tft.setCursor (x+2, y);
            tft.print (report);
        } else {
            // disabled, always show but diminished
            tft.fillRect (x, y-LISTING_OS+1, TBLCOLW, row_h-3, RA8875_BLACK);
            tft.setTextColor (GRAY);
            tft.setCursor (x+2, y);
            tft.print (report);
        }
    }

    // caption
    const char *label = psk_showdist ? (showDistKm() ? "Max distance (km)" : "Max distance (mi)")
                                     : "Counts";
    uint16_t lw = getTextWidth (label);
    uint16_t lx = box.x + (box.w-lw)/2;
    uint16_t ly = box.y + box.h - SUBHEAD_DYUP;
    tft.setTextColor (RA8875_WHITE);
    tft.setCursor (lx, ly);
    tft.print (label);
}

/* build the query url for the current settings in query[].
 */
static void pskQuery (char *query, size_t qsize)
{
    bool ispsk = (psk_mask & PSKMB_SRCMASK) == PSKMB_PSK;
    bool iswspr = (psk_mask & PSKMB_SRCMASK) == PSKMB_WSPR;
    bool use_call = (psk_mask & PSKMB_CALL) != 0 || getPSKWatching();    // a grid query can't watch a call
    bool of_de = (psk_mask & PSKMB_OFDE) != 0;

    char de_maid[MAID_CHARLEN];
    getNVMaidenhead (NV_DE_GRID, de_maid);
    de_maid[4] = '\0';

    if (ispsk)
        strcpy_P (query, psk_page);
    else if (iswspr)
        strcpy_P (query, wspr_page);
    else
        strcpy_P (query, rbn_page);
    int qlen = strlen (query);
    snprintf (query+qlen, qsize-qlen, "?%s%s=%s&maxage=%d",
                                        of_de ? "of" : "by",
                                        use_call ? "call" : "grid",
                                        use_call ? getPSKCall() : de_maid,
                                        psk_maxage_mins*60 /* wants seconds */);
}

/* download url and save it in fn_path: the url on the first line, then OK or FAIL, then the body if OK.
 * a BGDownload, so it runs on the background thread, except the first fetch for a query runs on the main.
 * return whether the whole body arrived and was saved.
 */
static bool pskDownload (const char *fn_path, const char *url, int min_size, int to_ms)
{
    (void) min_size;
    (void) to_ms;

    WiFiClient psk_client;
    psk_client.setTimeout (PSK_TIMEOUT_MS);             // bound the wait for a slow endpoint
    std::string body;
    bool ok = false;

    if (psk_client.connect(backend_host, backend_port)) {
        if (!onBGThread())
            updateClocks(false);

        httpHCGET (psk_client, backend_host, url);

        // only the main thread may update remote_addr
        bool hdr_ok = onBGThread() ? httpSkipHeader (psk_client, (int *)NULL, NULL, NULL, 0)
                                   : httpSkipHeader (psk_client);
        if (hdr_ok) {
            char line[100];
            while (getTCPLine (psk_client, line, sizeof(line), NULL)) {
                body += line;
                body += '\n';
            }

            // We asked for "Connection: close", so a complete response ends with the
            // server closing the socket (connected() now false). If it is still open
            // the read loop above ended on a timeout -- the endpoint didn't respond in
            // time -- so treat that as a failure rather than keeping a partial result.
            // N.B. an empty-but-complete response (0 reports) still counts as success.
            ok = !psk_client.connected();
            if (!ok)
                Serial.print ("PSK: response stalled, endpoint too slow\n");
        } else
            Serial.print ("PSK: no header\n");
    } else
        Serial.print ("PSK: Spots connection failed\n");

    psk_client.stop();

    std::string out = std::string(url) + (ok ? "\nOK\n" + body : "\nFAIL\n");
    return (bgWriteFile (fn_path, out.c_str()) && ok);
}

/* parsePSK() results */
typedef enum {
    PSKP_OK,                                            // reports[] etc now hold the new reports
    PSKP_FAIL,                                          // fetch or parse failed, reports[] etc unchanged
    PSKP_OTHER,                                         // file answers some other query, ignore it
} PSKParse;

/* parse a file written by pskDownload() into reports[] etc if it answers the current settings.
 */
static PSKParse parsePSK (const char *fn_path)
{
    // Parse into private staging storage and only replace the live reports[]/bstats[] once the whole
    // file is good. A failure of any kind thus leaves the previous good data untouched;
    // the caller decides when enough successive failures have piled up to discard it.
    DXSpot *new_reports = NULL;                         // staged reports
    int n_new = 0;                                      // count of staged reports
    int n_new_malloced = 0;                             // allocated size of new_reports[]
    PSKBandStats new_bstats[HAMBAND_N] = {};            // staged band stats
    int new_maxrpt[HAMBAND_N] = {};                     // staged farthest-spot indices
    PSKParse result = PSKP_FAIL;

    // query type
    bool ispsk = (psk_mask & PSKMB_SRCMASK) == PSKMB_PSK;
    bool iswspr = (psk_mask & PSKMB_SRCMASK) == PSKMB_WSPR;
    bool isrbn = (psk_mask & PSKMB_SRCMASK) == PSKMB_RBN;
    bool use_call = (psk_mask & PSKMB_CALL) != 0 || getPSKWatching();    // a grid query can't watch a call
    bool of_de = (psk_mask & PSKMB_OFDE) != 0;
    bool watching = getPSKWatching();

    // handy 4x DE maid if needed
    char de_maid[MAID_CHARLEN];
    getNVMaidenhead (NV_DE_GRID, de_maid);
    de_maid[4] = '\0';

    char query[100];
    pskQuery (query, sizeof(query));

    char line[200];
    FILE *fp = fopen (fn_path, "r");
    if (!fp) {
        Serial.printf ("PSK: %s: %s\n", fn_path, strerror(errno));
        goto out;
    }

    // first line is the query this file answers, then whether its fetch worked
    if (!fgets (line, sizeof(line), fp)) {
        result = PSKP_OTHER;                            // being replaced?
        goto out;
    }
    chompString (line);
    if (strcmp (line, query) != 0) {
        result = PSKP_OTHER;
        goto out;
    }
    if (!fgets (line, sizeof(line), fp) || strncmp (line, "OK", 2) != 0)
        goto out;                                       // pskDownload() already logged why

    // N.B. result is set only after every line parsed; a malformed line goes to out as a failure,
    // which lets the backoff engage instead of keeping a bad response.
    // Nothing parsed here touches the live data unless result ends up PSKP_OK.

    // read lines -- anything unexpected is considered an error message
    while (fgets (line, sizeof(line), fp)) {

        chompString (line);

        // parse.
        // N.B. match sscanf sizes with array sizes
        // N.B. first grid/call pair is always TX, second always RX; which is DE depends on PSKMB_OFDE
        DXSpot new_sp = {};
        long posting_temp;
        long Hz_temp;
        char txcall_temp[64], rxcall_temp[64]; // Large enough to hold long calls prior to trim
        int count = sscanf(line, "%ld,%6[^,],%63[^,],%6[^,],%63[^,],%7[^,],%ld,%f",
                        &posting_temp,
                        new_sp.tx_grid,
                        txcall_temp,
                        new_sp.rx_grid,
                        rxcall_temp,
                        new_sp.mode,
                        &Hz_temp,
                        &new_sp.snr);
        if (count == 8) {
            strncpy(new_sp.tx_call, txcall_temp, 10);
            new_sp.tx_call[10] = '\0';
            strncpy(new_sp.rx_call, rxcall_temp, 10);
            new_sp.rx_call[10] = '\0';
        } else {
            Serial.printf ("PSK: %s\n", line);
            goto out;
        }
        new_sp.spotted = posting_temp;
        new_sp.kHz = Hz_temp * 1e-3F;

        // RBN does not provide tx_grid but it must be us. N.B. this will be blank from rbndaemon
        // but when watching another call it is not us, so then use what the backend says.
        if (isrbn && !watching)
            strcpy (new_sp.tx_grid, de_maid);

        // convert grids to ll
        if (!maidenhead2ll (new_sp.tx_ll, new_sp.tx_grid)) {
            Serial.printf ("PSK: RX grid? %s\n", line);
            continue;
        }
        if (!maidenhead2ll (new_sp.rx_ll, new_sp.rx_grid)) {
            Serial.printf ("PSK: RX grid? %s\n", line);
            continue;
        }

        // check for unknown or unsupported band
        const HamBandSetting band = findHamBand (new_sp.kHz);
        if (band == HAMBAND_NONE) {
            Serial.printf ("PSK: band? %s\n", line);
            continue;
        }

        // DXCC
        if (!call2DXCC (new_sp.tx_call, new_sp.tx_dxcc)) {
            Serial.printf ("PSK: no DXCC for %s\n", new_sp.tx_call);
            continue;
        }
        if (!call2DXCC (new_sp.rx_call, new_sp.rx_dxcc)) {
            Serial.printf ("PSK: no DXCC for %s\n", new_sp.rx_call);
            continue;
        }

        // update stats for this band
        PSKBandStats &pbs = new_bstats[band];

        // update count of this band
        pbs.count++;

        // dither ll for unique selection
        ditherLL (new_sp.tx_ll);
        ditherLL (new_sp.rx_ll);

        // finally! save new report, grow array if out of room
        if ( !(n_new < n_new_malloced) ) {
            new_reports = (DXSpot *) realloc (new_reports, (n_new_malloced += 100) * sizeof(DXSpot));
            if (!new_reports)
                fatalError ("Live Spots: no mem %d", n_new_malloced);
        }
        new_reports[n_new] = new_sp;         // N.B. do not inc yet, used last

        // find the far end and its distance
        bool tx_gt_rx;
        float max_dist;
        if (watching) {
            // DE is at neither end, so rank by path length and take the end that is not the watched
            // call: the receiver when spots are of it, the transmitter when spots are by it
            max_dist = new_sp.tx_ll.GSD (new_sp.rx_ll) * KM_PER_MI * ERAD_M;
            tx_gt_rx = !of_de;
        } else {
            // check each end for farthest from DE
            float tx_dist, rx_dist, bearing;
            propDEPath (false, new_sp.tx_ll, &tx_dist, &bearing);
            propDEPath (false, new_sp.rx_ll, &rx_dist, &bearing);
            tx_dist *= KM_PER_MI * ERAD_M;                         // convert core angle to surface km
            rx_dist *= KM_PER_MI * ERAD_M;                         // convert core angle to surface km
            tx_gt_rx = (tx_dist > rx_dist);
            max_dist = tx_gt_rx ? tx_dist : rx_dist;
        }
        if (max_dist > pbs.maxkm) {

            // update pbs for this band with farther spot
            LatLong max_ll = tx_gt_rx ? new_sp.tx_ll : new_sp.rx_ll;
            const char *call = tx_gt_rx ? new_sp.tx_call : new_sp.rx_call;
            pbs.maxkm = max_dist;
            pbs.maxll = max_ll;
            if (getSpotLabelType() == LBL_PREFIX)
                findCallPrefix (call, pbs.maxcall);
            else
                strcpy (pbs.maxcall, call);

            // newest spot is now farthest for this band
            new_maxrpt[band] = n_new;
        }

        // ok, another report
        n_new++;
    }

    result = PSKP_OK;

out:
    if (fp)
        fclose (fp);

    // commit the staged data only if the whole file was good, else keep what we had
    if (result == PSKP_OK) {
        free (reports);
        reports = new_reports;
        n_reports = n_new;
        n_malloced = n_new_malloced;
        memcpy (bstats, new_bstats, sizeof(bstats));
        memcpy (spot_maxrpt, new_maxrpt, sizeof(spot_maxrpt));
    } else
        free (new_reports);

    if (result != PSKP_OTHER)
        Serial.printf ("PSK: %s: %d %s reports %s %s\n",
                        result == PSKP_OK ? "found" : "fetch failed, keeping",
                        n_reports,
                        (ispsk ? "PSK" : (iswspr ? "WSPR" : "RBN")),
                        of_de ? "of" : "by",
                        use_call ? getPSKCall() : de_maid);

    return (result);
}

/* discard all held reports and mark every band as failed (-1), the display for "backend is down".
 */
static void markPSKFailed (void)
{
    n_reports = 0;
    for (int i = 0; i < HAMBAND_N; i++) {
        bstats[i] = {};
        bstats[i].count = -1;
        bstats[i].maxkm = -1;
    }
}

/* call after a successful fetch that started at myNow() time started: clear any backoff and resume
 * the normal cadence.
 */
static void resetPSKRetry (time_t started)
{
    if (psk_backoff)
        Serial.printf ("PSK: recovered, backoff cleared\n");
    psk_backoff = 0;
    psk_next_fetch = started + PSK_INTERVAL;     // from the start, to stay in step with the pane
}

/* call after a failed fetch: schedule the next attempt using exponential backoff
 * with +/-25% jitter so a fleet of clients doesn't resynchronize on the backend.
 */
static void schedulePSKRetry (void)
{
    if (psk_backoff < PSK_RETRY_BASE)
        psk_backoff = PSK_RETRY_BASE;

    long jitter = psk_backoff / 4;
    long delay  = psk_backoff + (random(2*jitter + 1) - jitter);
    if (delay < PSK_RETRY_BASE)
        delay = PSK_RETRY_BASE;
    psk_next_fetch = myNow() + delay;

    Serial.printf ("PSK: fetch failed, backing off %ld s (cur %ld, max %d)\n",
                        delay, (long)psk_backoff, PSK_RETRY_MAX);

    psk_backoff *= PSK_RETRY_MULT;
    if (psk_backoff > PSK_RETRY_MAX)
        psk_backoff = PSK_RETRY_MAX;
}

/* record the result of a fetch that started at myNow() time started: reschedule, normal cadence on success, exponential backoff on failure.
 * on failure the previous good data stays up until PSK_MAX_FAILS successive failures.
 */
static void finishPSKPoll (bool ok, time_t started)
{
    psk_last_ok = ok;
    if (ok) {
        psk_fail_count = 0;
        resetPSKRetry (started);
        if (findPaneForChoice(PLOT_CH_PSK) != PANE_NONE)
            scheduleMapRedraw();
    } else {
        psk_fail_count++;
        Serial.printf ("PSK: failed poll %d of %d\n", psk_fail_count, PSK_MAX_FAILS);
        if (psk_fail_count >= PSK_MAX_FAILS)
            markPSKFailed();
        schedulePSKRetry();
    }
}

/* query PSK reporter etc for new reports, draw results and return whether all ok.
 * the background thread does the fetch, so this returns at once and checkPSKReporter() later installs
 * and draws the new reports; except the first fetch after startup or a settings change, which has
 * nothing to show meanwhile, so it is done here.
 */
bool updatePSKReporter (const SBox &box, bool force)
{
    // settings used for the reports[] we currently hold
    static uint8_t my_psk_mask;                         // setting used for reports[]
    static uint32_t my_psk_bands;                       // setting used for reports[]
    static uint16_t my_psk_maxage_mins;                 // setting used for reports[]
    static char my_psk_call[NV_CALLSIGN_LEN];           // setting used for reports[]
    static bool fetch_here = true;                      // next fetch is the first for these settings

    // A change of query settings invalidates our cached reports[] and means the
    // user is actively asking for new data, so fetch now and cancel any backoff.
    // N.B. keyed on settings, NOT on force: force can stay set across failures, so
    // resetting on force would let it defeat the backoff and hammer the backend.
    bool new_call = strcmp (my_psk_call, psk_call) != 0;
    if (my_psk_mask != psk_mask || my_psk_maxage_mins != psk_maxage_mins
                                || my_psk_bands != psk_bands || new_call) {

        // held data answers a different question if the source/identity/age changed (a band-only
        // change does not alter the query), so don't present it as a stand-in for the new one
        if (my_psk_mask != psk_mask || my_psk_maxage_mins != psk_maxage_mins || new_call) {
            n_reports = 0;
            for (int i = 0; i < HAMBAND_N; i++)
                bstats[i] = {};
            psk_fail_count = 0;
            psk_asked = 0;                              // a background fetch on its way is for the old query
            fetch_here = true;
        }
        my_psk_mask = psk_mask;
        my_psk_maxage_mins = psk_maxage_mins;
        my_psk_bands = psk_bands;
        quietStrncpy (my_psk_call, psk_call, sizeof(my_psk_call));
        psk_backoff = 0;                                // healthy again
        psk_next_fetch = 0;                             // allow a fetch right now
    }

    // Decide whether to fetch now. An active failure backoff (psk_backoff > 0) is
    // ALWAYS honored so a slow or down endpoint can't be hammered -- in particular
    // force does not override it, since force can stay set across the dispatcher's
    // ~15 s retries. When healthy we still honor the normal PSK_INTERVAL unless the
    // caller forced a refresh (e.g. the pane was just selected). Otherwise, or while a
    // background fetch is under way, just redraw what we have and report the last real result.
    if (psk_asked || (myNow() < psk_next_fetch && (psk_backoff > 0 || !force))) {
        drawPSKPane (box);
        return (psk_last_ok);
    }

    // time to fetch fresh
    char query[100];
    pskQuery (query, sizeof(query));
    Serial.printf ("PSK: query: %s\n", query);
    std::string fn_path = our_dir + PSK_FN;

#if defined(_PSK_TEST)
    // test hook: pretend the backend is unreachable without touching the network
    psk_test_polls++;
    if (psk_test_fail != 0) {
        if (psk_test_fail > 0)
            psk_test_fail--;
        psk_test_forced++;
        Serial.print ("PSK: TEST forced failure\n");
        finishPSKPoll (false, myNow());
        drawPSKPane (box);
        return (psk_last_ok);
    }
#endif

    if (fetch_here) {
        fetch_here = false;
        time_t started = myNow();
        (void) pskDownload (fn_path.c_str(), query, 0, 0);
        finishPSKPoll (parsePSK (fn_path.c_str()) == PSKP_OK, started);
    } else {
        bgFetchNow (fn_path.c_str(), query, pskDownload, PSK_BG_MAX_AGE);
        psk_asked = time(NULL);
        psk_asked_my = myNow();
    }

    // display whatever we have regardless
    drawPSKPane (box);

    // reply
    return (psk_last_ok);
}

/* install and draw the reports from a background fetch once it is done. called from the main poll loop.
 */
void checkPSKReporter (void)
{
    static time_t seen_mtime;                           // mtime of the file we last looked at

    if (!psk_asked)
        return;

    std::string fn_path = our_dir + PSK_FN;
    struct stat sbuf;
    PSKParse r = PSKP_OTHER;
    if (stat (fn_path.c_str(), &sbuf) == 0 && sbuf.st_mtime >= psk_asked && sbuf.st_mtime != seen_mtime) {
        seen_mtime = sbuf.st_mtime;
        r = parsePSK (fn_path.c_str());
        if (r == PSKP_OTHER) {
            // eg DE grid changed since we asked: ask again for the current one
            Serial.print ("PSK: reply is for an old query, asking again\n");
            psk_asked = 0;
            psk_next_fetch = 0;
            return;
        }
    }
    if (r == PSKP_OTHER) {
        if (time(NULL) - psk_asked < PSK_WAIT_MAX)
            return;
        Serial.printf ("PSK: no reply in %d s\n", PSK_WAIT_MAX);
        r = PSKP_FAIL;
    }

    psk_asked = 0;
    finishPSKPoll (r == PSKP_OK, psk_asked_my);

    PlotPane pp = findPaneChoiceNow (PLOT_CH_PSK);
    if (mainpage_up && pp != PANE_NONE)
        drawPSKPane (plot_b[pp]);
}

/* let the user choose whose spots to show, eg a remote receiver such as KC4AAA-2, or blank for DE.
 * a watched call is used in Grid mode too, so blank goes back to whichever mode the user chose.
 */
static void askPSKCall (const SBox &box)
{
    char call[NV_CALLSIGN_LEN];
    quietStrncpy (call, psk_call, sizeof(call));
    if (!askModalText ("Live Spots Call", "Show spots of or by this call, blank for DE:",
                                                call, sizeof(call), true, " ,;:&=?\"'")) {
        drawPSKPane (box);
        return;
    }

    char ynot[60];
    if (!setPSKCall (call, ynot, sizeof(ynot))) {
        plotMessage (box, RA8875_RED, ynot);
        wdDelay (3000);
        drawPSKPane (box);
        return;
    }

    savePSKState();
    updatePSKReporter (box, true);
}

/* check for tap at s known to be within a PLOT_CH_PSK box.
 * return whether it was ours.
 */
bool checkPSKTouch (const SCoord &s, const SBox &box)
{
    // done if tap title
    if (s.y < box.y + PANETITLE_H)
        return (false);

    // tap the "of/by call" subtitle, above the first band row, to choose whose spots to show
    if (liveSpotsOtherCall() && s.y < box.y + LISTING_Y0 - LISTING_OS) {
        askPSKCall (box);
        return (true);
    }

    // handy menu entry indices
    // N.B. must be in column-major order
    // N.B. keep in sync!
    // N.B. band checkboxes fill a dedicated 4-column x 4-row block (rows 7-10) instead of being
    // folded 1-per-row into the 3 control columns. Control rows above (0-6) still only use columns
    // 1-3, exactly as before -- column 4 is left MENU_BLANK there so no unrelated control row (eg
    // "Age:", "Path:") ever gets a stray band checkbox tacked onto its end -- except row 0, which
    // now carries its own self-contained "Map:" On/Off control (group 9) entirely within column 4,
    // so it still can't be mistaken for a trailing band checkbox on any column-1-3 row. Rows 1-6 of
    // column 4 remain MENU_BLANK. Rows 7-9 hold the 12
    // ordinary MENU_AL1OFN bands (160 through 2); row 10 holds the 4-way mutually-exclusive
    // MENU_01OFN group -- 2200m, 630m, 4m and 23cm -- ordered left to right by increasing
    // frequency, same convention as every other ordered row in this menu (15m/30m/1hr/6hr/24hr
    // etc). 12 + 4 = 16 = exactly HAMBAND_N, so this block needs no blank filler cells at all.
    // Band checkbox menu_b.w below is explicitly padded a couple px past the tightest fit -- see
    // that comment for why (a zero-gap column boundary was letting one row's checkboxes overlap).
    // 2200m, 630m, 4m and 23cm are declared MENU_01OFN (not MENU_AL1OFN like the other bands) so
    // that selecting any one of them automatically clears the other three -- see the "at most one
    // of 2200/630/4/23cm" comment down by mitems[_M_2200] below.
    enum {
        _M_RBN,  _M_SPOT, _M_WHAT, _M_SHOW, _M_PATH, _M_AGE, _M_1HR, _M_160, _M_30, _M_12, _M_2200,
        _M_PSK,  _M_OFDE, _M_CALL, _M_DIST, _M_PON,  _M_15M, _M_6HR, _M_80,  _M_20, _M_10, _M_630,
        _M_WSPR, _M_BYDE, _M_GRID, _M_CNT,  _M_POFF, _M_30M, _M_24H, _M_60,  _M_17, _M_6,  _M_4,
        _M_MAP,  _M_MON,  _M_MOFF,_M_PADC3,_M_PADC4,_M_PADC5,_M_PADC6,_M_40, _M_15, _M_2,  _M_23CM,
        _M_N
    };

    // handy current state
    bool ispsk = (psk_mask & PSKMB_SRCMASK) == PSKMB_PSK;
    bool iswspr = (psk_mask & PSKMB_SRCMASK) == PSKMB_WSPR;
    bool isrbn = (psk_mask & PSKMB_SRCMASK) == PSKMB_RBN;
    bool use_call = (psk_mask & PSKMB_CALL) != 0;
    bool of_de = (psk_mask & PSKMB_OFDE) != 0;
    bool show_dist = psk_showdist != 0;
    bool show_path = psk_showpath != 0;
    bool show_onmap = psk_showonmap != 0;

    // menu
    #define PRI_INDENT 2
    #define SEC_INDENT 8            // was 12 -- see width-gutter comment above
    // 2200m/630m/4m/23cm use PRI_INDENT instead of SEC_INDENT (see mitems[_M_2200] below for why)
    // -- reusing the constant name would be misleading since it's not primary-vs-secondary that
    // motivates it here, so a dedicated alias makes the intent explicit at each use site.
    #define EXGRP_INDENT PRI_INDENT
    #define MI_N (4*11)                        // 4 cols x 11 rows -- see enum comment above
    MenuItem mitems[MI_N];

    if (MI_N != _M_N)
        fatalError ("busted live spots menu size: %d != %d", MI_N, _M_N);

    // runMenu() expects column-major entries

    mitems[_M_RBN]  = {MENU_1OFN,  isrbn,    1, PRI_INDENT, "RBN", 0};
    mitems[_M_SPOT] = {MENU_LABEL, false,    0, PRI_INDENT, "Spt:", 0};   // was "Spot:" -- see below
    mitems[_M_WHAT] = {MENU_LABEL, false,    0, PRI_INDENT, "Wht:", 0};   // was "What:"
    mitems[_M_SHOW] = {MENU_LABEL, false,    0, PRI_INDENT, "Shw:", 0};   // was "Show:"
    mitems[_M_PATH] = {MENU_LABEL, false,    0, PRI_INDENT, "Pth:", 0};   // was "Path:"
    mitems[_M_AGE]  = {MENU_LABEL, false,    0, PRI_INDENT, "Age:", 0};
    mitems[_M_1HR]  = {MENU_1OFN,  false,    6, 5, "1hr", 0};    // was "1 hr" -- see width-gutter comment
    mitems[_M_160]  = {MENU_AL1OFN, TST_PSKBAND(HAMBAND_160M), 4, SEC_INDENT, findBandName(HAMBAND_160M), 0};
    mitems[_M_30]   = {MENU_AL1OFN, TST_PSKBAND(HAMBAND_30M),  4, SEC_INDENT, findBandName(HAMBAND_30M), 0};
    mitems[_M_12]   = {MENU_AL1OFN, TST_PSKBAND(HAMBAND_12M),  4, SEC_INDENT, findBandName(HAMBAND_12M), 0};
    // 2200m/630m/4m/23cm share group 5 as MENU_01OFN (round selector, exactly 0 or 1 set) instead
    // of group 4's MENU_AL1OFN (square checkbox, at least 1 of the group set) that every other
    // band uses -- picking one of these four automatically clears whichever of the other three was
    // set (see updateMenu()'s MENU_01OFN case), enforcing "at most one of 2200/630/4/23cm" without
    // any extra validation code here. Group 4's "at least 1 band selected" requirement
    // (menuStateOk()) still applies to the other 12 bands only, since these four are not group
    // 4/AL1OFN.
    // These four also use EXGRP_INDENT (2px), not SEC_INDENT (8px) like the other 12 bands: at
    // this font's fixed 6px/char width, "2200" and "23cm" (4 chars) are exactly as wide as every
    // other band label was before them, PROVIDED their indent is shrunk to match -- get this
    // wrong (eg leave them at SEC_INDENT) and they become the single widest item in the whole
    // menu, which runMenu() then multiplies out across all 4 columns (see its own widest*n_cols
    // comment in menu.cpp), inflating the total menu width past this 160px-wide pane's right edge
    // and clipping whatever lands in the last column. Shrinking just these four back down to
    // EXGRP_INDENT keeps the overall widest item back at 35px (tied with "160" etc, same as
    // before 2200/4/2200/23cm existed) and, as a side effect that also happens to be exactly what
    // was wanted here, visually pulls this whole row a little left of the other band rows.
    mitems[_M_2200] = {MENU_01OFN, TST_PSKBAND(HAMBAND_2200M), 5, EXGRP_INDENT, findBandName(HAMBAND_2200M), 0};

    mitems[_M_PSK]  = {MENU_1OFN, ispsk,     1, PRI_INDENT, "PSK", 0};
    mitems[_M_OFDE] = {MENU_1OFN, of_de,     2, PRI_INDENT, "ofDE", 0};   // was "of DE" -- see enum comment
    mitems[_M_CALL] = {MENU_1OFN, use_call,  3, PRI_INDENT, "Call", 0};
    mitems[_M_DIST] = {MENU_1OFN, show_dist, 7, PRI_INDENT, "MaxD", 0};   // was "MaxDst" -- shortened,
                                                                          // see enum comment above
    mitems[_M_PON]  = {MENU_1OFN, show_path, 8, PRI_INDENT, "On", 0};
    mitems[_M_15M]  = {MENU_1OFN, false,     6, PRI_INDENT, "15m", 0};    // was "15 min" -- shortened
                                                                          // to keep 4-col width in bounds
    mitems[_M_6HR]  = {MENU_1OFN, false,     6, PRI_INDENT, "6hr", 0};    // was "6 hrs"
    mitems[_M_80]   = {MENU_AL1OFN, TST_PSKBAND(HAMBAND_80M),  4, SEC_INDENT, findBandName(HAMBAND_80M), 0};
    mitems[_M_20]   = {MENU_AL1OFN, TST_PSKBAND(HAMBAND_20M),  4, SEC_INDENT, findBandName(HAMBAND_20M), 0};
    mitems[_M_10]   = {MENU_AL1OFN, TST_PSKBAND(HAMBAND_10M),  4, SEC_INDENT, findBandName(HAMBAND_10M), 0};
    mitems[_M_630]  = {MENU_01OFN, TST_PSKBAND(HAMBAND_630M), 5, EXGRP_INDENT, findBandName(HAMBAND_630M), 0};

    mitems[_M_WSPR] = {MENU_1OFN, iswspr,    1, PRI_INDENT, "WSPR", 0};
    mitems[_M_BYDE] = {MENU_1OFN, !of_de,    2, PRI_INDENT, "byDE", 0};   // was "by DE"
    mitems[_M_GRID] = {MENU_1OFN, !use_call, 3, PRI_INDENT, "Grid", 0};
    mitems[_M_CNT]  = {MENU_1OFN, !show_dist,7, PRI_INDENT, "Cnt", 0};    // was "Count"
    mitems[_M_POFF] = {MENU_1OFN, !show_path,8, PRI_INDENT, "Off", 0};
    mitems[_M_30M]  = {MENU_1OFN, false,     6, PRI_INDENT, "30m", 0};    // was "30 min"
    mitems[_M_24H]  = {MENU_1OFN, false,     6, PRI_INDENT, "24hr", 0};   // was "24 hrs"
    mitems[_M_60]   = {MENU_AL1OFN, TST_PSKBAND(HAMBAND_60M),  4, SEC_INDENT, findBandName(HAMBAND_60M), 0};
    mitems[_M_17]   = {MENU_AL1OFN, TST_PSKBAND(HAMBAND_17M),  4, SEC_INDENT, findBandName(HAMBAND_17M), 0};
    mitems[_M_6]    = {MENU_AL1OFN, TST_PSKBAND(HAMBAND_6M),   4, SEC_INDENT, findBandName(HAMBAND_6M), 0};
    mitems[_M_4]    = {MENU_01OFN, TST_PSKBAND(HAMBAND_4M),   5, EXGRP_INDENT, findBandName(HAMBAND_4M), 0};

    // 4th column: row 0 holds a self-contained "Map:" On/Off control -- group 9, new and unused by
    // anything else in this menu -- that gates whether Live Spots are drawn on the map at all
    // (paths, dot labels and farthest-spot targets), independently of the pane itself continuing
    // to show band counts/distances above and of "Pth:" On/Off, which only toggles path lines
    // within that map display. Rows 1-6 stay MENU_BLANK alongside the other control rows so no
    // control row picks up a stray band checkbox, then real band entries fill every row from here
    // down -- see the enum comment above for why this column still comes out even (12+4 ==
    // HAMBAND_N) despite the 3 cells now spent on "Map:"/"On"/"Off".
    mitems[_M_MAP]   = {MENU_LABEL, false,   0, PRI_INDENT, "Map:", 0};
    mitems[_M_MON]   = {MENU_1OFN, show_onmap, 9, PRI_INDENT, "On", 0};
    mitems[_M_MOFF]  = {MENU_1OFN, !show_onmap,9, PRI_INDENT, "Off", 0};
    mitems[_M_PADC3] = {MENU_BLANK, false,   0, PRI_INDENT, NULL, 0};
    mitems[_M_PADC4] = {MENU_BLANK, false,   0, PRI_INDENT, NULL, 0};
    mitems[_M_PADC5] = {MENU_BLANK, false,   0, PRI_INDENT, NULL, 0};
    mitems[_M_PADC6] = {MENU_BLANK, false,   0, PRI_INDENT, NULL, 0};
    mitems[_M_40]    = {MENU_AL1OFN, TST_PSKBAND(HAMBAND_40M),  4, SEC_INDENT, findBandName(HAMBAND_40M), 0};
    mitems[_M_15]    = {MENU_AL1OFN, TST_PSKBAND(HAMBAND_15M),  4, SEC_INDENT, findBandName(HAMBAND_15M), 0};
    mitems[_M_2]     = {MENU_AL1OFN, TST_PSKBAND(HAMBAND_2M),   4, SEC_INDENT, findBandName(HAMBAND_2M), 0};
    mitems[_M_23CM]  = {MENU_01OFN, TST_PSKBAND(HAMBAND_23CM), 5, EXGRP_INDENT, findBandName(HAMBAND_23CM), 0};

    // set age
    switch (psk_maxage_mins) {
    case 15:   mitems[_M_15M].set = true; break;
    case 30:   mitems[_M_30M].set = true; break;
    case 60:   mitems[_M_1HR].set  = true; break;
    case 360:  mitems[_M_6HR].set = true; break;
    case 1440: mitems[_M_24H].set = true; break;
    default:   fatalError ("Bad psk_maxage_mins: %d", psk_maxage_mins);
    }

    // create a box for the menu
    SBox menu_b;
    menu_b.x = box.x+2;                 // was +9; trimmed for headroom now menu is 4 cols wide
    menu_b.y = box.y + 1;               // was +5; trimmed to claw back a few px against
                                        // the map border now that 630m makes this 12 rows tall
    // runMenu() sizes each column to EXACTLY the widest item in the whole menu, with zero gap
    // to the next column. That's invisible almost everywhere because most items are shorter
    // than whatever item is driving the max -- but several items are tied for that max (eg
    // "160" at SEC_INDENT, "2200"/"23cm" at EXGRP_INDENT, "Spt:"/"ofDE"/etc at PRI_INDENT --
    // see EXGRP_INDENT's own comment by mitems[_M_2200] for why 2200m/630m/4m/23cm need a
    // smaller indent than the other 12 bands to stay tied at this max instead of exceeding it),
    // and whenever two tied-for-widest items sit side by side that pair has zero slack, so the
    // checkbox for the next column visibly notches into the previous column's last character.
    // Fix: explicitly request 2px more per column than the tightest possible fit (runMenu()
    // only ever grows menu_b.w from what's requested here, never shrinks it), so every column
    // gets a small real gap. Verified against real content widths: 35px is the true widest item
    // at the labels/indents below, so 37px/col (150px total, comfortably under this 160px-wide
    // pane) is requested. If any label or indent here changes, recompute
    // (label_chars*6 + indent + 9) for every item and make sure this stays a couple px above the
    // new max before assuming it still fits -- and if a label needs to be wider than 35px, look
    // at giving it EXGRP_INDENT (or shortening it) rather than just letting the whole menu grow,
    // since this pane is only 160px wide and runMenu() does NOT know that -- it only guards
    // against overflowing the full screen (tft.width()), not this specific pane's own box.
    menu_b.w = 150;

    // run
    SBox ok_b;
    MenuInfo menu = {menu_b, ok_b, UF_CLOCKSOK, M_CANCELOK, 4, MI_N, mitems};

    // indent here is layout only. Without this runMenu() treats the nearest preceding item with a
    // smaller indent as a band checkbox's "parent" and forces it on -- so tapping a band silently
    // selected the Age radio above it (1hr/6hr/24hr) or Map Off, see MenuInfo.no_parent.
    menu.no_parent = true;

    if (runMenu (menu)) {

        // handy
        bool psk_set  = mitems[_M_PSK].set;
        bool wspr_set = mitems[_M_WSPR].set;
        bool rbn_set  = mitems[_M_RBN].set;
        bool ofDE_set = mitems[_M_OFDE].set;
        bool call_set = mitems[_M_CALL].set;

        // RBN only works with ofcall
        if (rbn_set && (!ofDE_set || !call_set)) {

            // show error briefly then restore existing settings
            plotMessage (box, RA8875_RED, "RBN requires \"of DE\" and \"Call\"");
            wdDelay (5000);
            drawPSKPane(box);

        } else {

            // query settings, to see whether they change
            uint8_t old_mask = psk_mask;
            uint16_t old_maxage = psk_maxage_mins;

            // set new mode mask;
            psk_mask = psk_set ? PSKMB_PSK : (wspr_set ? PSKMB_WSPR : PSKMB_RBN);
            if (ofDE_set)
                psk_mask |= PSKMB_OFDE;
            if (call_set)
                psk_mask |= PSKMB_CALL;

            // set new ham_bands
            psk_bands = 0;
            if (mitems[_M_160].set) SET_PSKBAND(HAMBAND_160M);
            if (mitems[_M_80].set)  SET_PSKBAND(HAMBAND_80M);
            if (mitems[_M_60].set)  SET_PSKBAND(HAMBAND_60M);
            if (mitems[_M_40].set)  SET_PSKBAND(HAMBAND_40M);
            if (mitems[_M_30].set)  SET_PSKBAND(HAMBAND_30M);
            if (mitems[_M_20].set)  SET_PSKBAND(HAMBAND_20M);
            if (mitems[_M_17].set)  SET_PSKBAND(HAMBAND_17M);
            if (mitems[_M_15].set)  SET_PSKBAND(HAMBAND_15M);
            if (mitems[_M_12].set)  SET_PSKBAND(HAMBAND_12M);
            if (mitems[_M_10].set)  SET_PSKBAND(HAMBAND_10M);
            if (mitems[_M_6].set)   SET_PSKBAND(HAMBAND_6M);
            if (mitems[_M_2].set)   SET_PSKBAND(HAMBAND_2M);
            if (mitems[_M_630].set) SET_PSKBAND(HAMBAND_630M);
            if (mitems[_M_4].set)   SET_PSKBAND(HAMBAND_4M);
            if (mitems[_M_2200].set) SET_PSKBAND(HAMBAND_2200M);
            if (mitems[_M_23CM].set) SET_PSKBAND(HAMBAND_23CM);

            // get new age
            if (mitems[_M_15M].set)
                psk_maxage_mins = 15;
            else if (mitems[_M_30M].set)
                psk_maxage_mins = 30;
            else if (mitems[_M_1HR].set)
                psk_maxage_mins = 60;
            else if (mitems[_M_6HR].set)
                psk_maxage_mins = 360;
            else if (mitems[_M_24H].set)
                psk_maxage_mins = 1440;
            else
                fatalError ("PSK: No menu age");

            // get how to show
            psk_showdist = mitems[_M_DIST].set;

            // get whether to show paths
            psk_showpath = mitems[_M_PON].set;

            // get whether to show spots on the map at all
            psk_showonmap = mitems[_M_MON].set;

            // persist
            savePSKState();

            // fetch only for a new query; bands and how to show are applied when drawing, so show
            // them now instead of after a fetch and the map redraw that follows it
            if (psk_mask != old_mask || psk_maxage_mins != old_maxage)
                updatePSKReporter (box, true);
            else {
                drawPSKPane (box);
                scheduleMapRedraw();
            }
        }
    }

    // ours alright
    return (true);
}

/* return the report list IFF it holds reports of DE (DE is the transmitter), ie. evidence of who hears us.
 * false if Live Spots is not in any rotation set or is showing reports of someone else.
 */
bool getPSKReportsOfDE (const DXSpot* &rp, int &n_rep)
{
    if (findPaneForChoice(PLOT_CH_PSK) == PANE_NONE || !(psk_mask & PSKMB_OFDE) || getPSKWatching())
        return (false);
    rp = reports;
    n_rep = n_reports;
    return (true);
}

/* return current stats, if active
 */
bool getPSKBandStats (PSKBandStats stats[HAMBAND_N], const char *names[HAMBAND_N])
{
    if (findPaneForChoice(PLOT_CH_PSK) == PANE_NONE)
        return (false);

    // copy but zero out entries with 0 count
    memcpy (stats, bstats, sizeof(PSKBandStats) * HAMBAND_N);
    for (int i = 0; i < HAMBAND_N; i++) {
        if (bstats[i].count == 0) {
            stats[i].maxkm = 0;
            stats[i].maxll = {};
        }
        names[i] = findBandName((HamBandSetting)i);
    }

    return (true);
}



/* draw the current set of spot paths in reports[] if enabled
 */
void drawPSKPaths ()
{
    // ignore if not in any rotation set, or user has disabled spots on the map entirely
    if (!psk_showonmap || findPaneForChoice(PLOT_CH_PSK) == PANE_NONE)
        return;

    // which end to mark
    LabelOnMapEnd lom = (psk_mask & PSKMB_OFDE) ? LOME_RXEND : LOME_TXEND;

    if (psk_showdist) {

        // just show the longest path in each band
        for (int i = 0; i < HAMBAND_N; i++) {
            if (bstats[i].maxkm > 0 && TST_PSKBAND(i)) {
                if (psk_showpath)
                    drawSpotPathOnMap (reports[spot_maxrpt[i]]);
                drawSpotLabelOnMap (reports[spot_maxrpt[i]], lom, LOMD_ALL);
            }
        }

    } else {

        // show all paths first
        if (psk_showpath) {
            for (int i = 0; i < n_reports; i++) {
                DXSpot &s = reports[i];
                if (TST_PSKBAND(findHamBand(s.kHz)))
                    drawSpotPathOnMap (s);
            }
        }

        // then label all without text
        for (int i = 0; i < n_reports; i++) {
            // N.B. we know band in all reports[] are ok
            DXSpot &s = reports[i];
            if (TST_PSKBAND(findHamBand(s.kHz)))




                drawSpotLabelOnMap (s, LOME_BOTH, LOMD_JUSTDOT);
        }

        // then finally label only the farthest with text
        for (int i = 0; i < HAMBAND_N; i++)
            if (bstats[i].maxkm > 0 && TST_PSKBAND(i))
                drawSpotLabelOnMap (reports[spot_maxrpt[i]], lom, LOMD_ALL);
    }
}

/* report spot closest to ll and which end to mark on map, if any within MAX_CSR_DIST.
 */
bool getClosestPSK (LatLong &ll, DXSpot *sp, LatLong *mark_ll)
{
    // ignore if not in any rotation set
    if (findPaneForChoice(PLOT_CH_PSK) == PANE_NONE)
        return (false);

    // which way?
    bool of_de = (psk_mask & PSKMB_OFDE) != 0;

    if (psk_showdist) {

        // just check bstats if only showing farthest spots

        float min_d = 0;
        int min_i = -1;
        for (int i = 0; i < HAMBAND_N; i++) {
            if (TST_PSKBAND(i)) {
                float d = ll.GSD(bstats[i].maxll);
                if (min_i < 0 || d < min_d) {
                    min_d = d;
                    min_i = i;
                }
            }
        }

        if (min_i >= 0 && min_d*ERAD_M < MAX_CSR_DIST) {
            *sp = reports[spot_maxrpt[min_i]];
            *mark_ll = of_de ? sp->rx_ll : sp->tx_ll;
            return (true);
        }
    
    } else {

        // check all spots in displayed ham_bands.
        // N.B. can't use getClosestSpot() because of TST_PSKBAND

        float min_d = 0;
        int min_i = -1;
        for (int i = 0; i < n_reports; i++) {
            DXSpot &s = reports[i];
            if (TST_PSKBAND(findHamBand(s.kHz))) {
                float d = ll.GSD(s.rx_ll);
                if (min_i < 0 || d < min_d) {
                    min_d = d;
                    min_i = i;
                }
                d = ll.GSD(s.tx_ll);
                if (min_i < 0 || d < min_d) {
                    min_d = d;
                    min_i = i;
                }
            }
        }

        if (min_i >= 0 && min_d*ERAD_M < MAX_CSR_DIST) {
            *sp = reports[min_i];
            *mark_ll = of_de ? sp->rx_ll : sp->tx_ll;
            return (true);
        }
    }

    // none
    return (false);
}

/* if ms is over one of the bands in our pane report its info and where to mark on map.
 * return whether ms is really over any of our bands.
 */
bool getMaxDistPSK (const SCoord &ms, DXSpot *sp, LatLong *mark_ll)
{
    // ignore if not currently up
    PlotPane pp = findPaneChoiceNow(PLOT_CH_PSK);
    if (pp == PANE_NONE)
        return (false);

    // which way?
    bool of_de = (psk_mask & PSKMB_OFDE) != 0;

    // find band where ms is located
    const SBox &box = plot_b[pp];
    SBox band_box;
    band_box.w = TBLCOLW;
    band_box.h = pskRowHeight();
    const int n_show = pskGridCount();
    const HamBandSetting lwb = pskExclusiveBand();
    const int n_rows = pskBandRows();
    for (int gi = 0; gi < n_show; gi++) {
        HamBandSetting i = (lwb != HAMBAND_NONE) ? (gi == 0 ? lwb : psk_grid_order[gi-1])
                                                  : psk_grid_order[gi];
        int row = gi % n_rows;
        int col = gi / n_rows;
        band_box.x = box.x + TBLHGAP + col*(TBLCOLW+TBLHGAP);
        band_box.y = box.y + LISTING_Y0 + row*band_box.h;
        if (TST_PSKBAND(i) && inBox (ms, band_box) && bstats[i].maxkm > 0) {
            // report farthest spot on this band
            *sp = reports[spot_maxrpt[i]];
            *mark_ll = of_de ? sp->rx_ll : sp->tx_ll;
            return (true);
        }
    }

    return (false);
}


/* return PSKReports list
 */
void getPSKSpots (const DXSpot* &rp, int &n_rep)
{
    rp = reports;
    n_rep = n_reports;
}

/* return drawing color for the given frequency, or black if not found.
 */
uint16_t getBandColor (float kHz)
{
    HamBandSetting b = findHamBand (kHz);
    return (b != HAMBAND_NONE ? getMapColor(findColSel(b)) : RA8875_BLACK);
}

/* return whether the path for the given freq should be drawn dashed
 */
bool getBandPathDashed (float kHz)
{
    HamBandSetting b = findHamBand (kHz);
    return (b != HAMBAND_NONE ? getPathDashed(findColSel(b)) : false);
}

/* return width to draw a map path for the given frequency.
 * returns 0 if band is turned off.
 */
int getRawBandPathWidth (float kHz)
{
    HamBandSetting b = findHamBand (kHz);
    return (b != HAMBAND_NONE ? getRawPathWidth(findColSel(b)) : false);
}

/* return width to draw a map spot for the given frequency.
 * always returns the size even if the path color is turned off.
 */
int getRawBandSpotRadius (float kHz)
{
    HamBandSetting b = findHamBand (kHz);
    return (b != HAMBAND_NONE ? getRawSpotRadius (findColSel(b)) : RAWWIDEPATHSZ);
}


#if defined(_PSK_TEST)

/* test hook for set_psktest? -- all args optional.
 *   fail: 0 = stop forcing failures, >0 = fail the next fail polls, <0 = fail every poll until reset
 *   poll_now: allow the very next pane update to poll immediately instead of waiting out PSK_INTERVAL
 *             or a backoff delay
 *   reset_stats: clear counters
 * fill buf with a human readable status.
 */
void pskTestControl (bool have_fail, int fail, bool poll_now, bool reset_stats, char *buf, size_t buf_len)
{
    if (have_fail)
        psk_test_fail = fail;
    if (poll_now)
        psk_next_fetch = 0;
    if (reset_stats) {
        psk_test_polls = 0;
        psk_test_forced = 0;
    }

    int n = snprintf (buf, buf_len,
                "force_fail=%d (0=off, N=next N polls, -1=all)\n"
                "polls=%d forced_failures=%d\n"
                "consecutive_failures=%d (show -1 at %d)\n"
                "backoff_s=%ld next_poll_in_s=%ld\n"
                "held_reports=%d\n"
                "# band count\n",
                psk_test_fail, psk_test_polls, psk_test_forced,
                psk_fail_count, PSK_MAX_FAILS,
                (long)psk_backoff, (long)(psk_next_fetch > myNow() ? psk_next_fetch - myNow() : 0),
                n_reports);
    for (int i = 0; i < HAMBAND_N && n > 0 && (size_t)n < buf_len; i++)
        n += snprintf (buf+n, buf_len-n, "%-6s %d\n", findBandName((HamBandSetting)i), bstats[i].count);
}

#endif // _PSK_TEST
