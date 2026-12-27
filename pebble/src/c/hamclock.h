// What the watch knows, as the phone sent it (src/pkjs/index.js), and the screens that show it.
#pragma once
#include <pebble.h>

enum { SCR_SCOPE, SCR_PASSES, SCR_SPACEWX, SCR_BANDS, SCR_ONTA, SCR_LIVE, N_SCREENS };
enum { C_NONE, C_GREEN, C_YELLOW, C_RED, C_CYAN };

#define MAX_ROWS 10
#define TRACK_POINTS 32

typedef struct {
    char title[16], right[12], sub[32];
    uint8_t color;
} Row;

typedef struct {
    Row rows[MAX_ROWS];
    uint8_t count;
    bool has_data;
    char status[32];
} Screen;

typedef struct {
    char name[16];
    int32_t rise, set;          // the track runs evenly from rise to set
    uint8_t track[2 * TRACK_POINTS];    // azimuth / 2, elevation
} Scope;

extern Screen g_screens[N_SCREENS];
extern Scope g_scope;
extern const char *const g_screen_names[N_SCREENS];

/// ask the phone for a screen's data again; index picks a pass for the scope
void hc_request(int screen, int index);

/// copy text, showing @<unix time> as a time in the watch's style
void hc_expand(const char *in, char *out, size_t size);

/// 4:05, or 2h05 from an hour up
void hc_countdown(int seconds, char *out, size_t size);

GColor hc_color(uint8_t c);
bool hc_big(Layer *layer);

void screen_push(int screen, int index);
void screen_changed(int screen);         // new data: redraw if it's showing
int hc_next_screen(int screen, int delta);  // prev (-1) or next (+1) enabled screen in order
