// The six screens. Lists (Next Passes, On The Air, Live Spots) are menus; Space Weather, HF Bands and the
// Satellite Scope are drawn. Select asks the phone for new data; on Next Passes it opens that pass's scope.
#include "hamclock.h"

typedef struct {
    int screen, index;
    Window *window;
    Layer *canvas;
    MenuLayer *menu;
} View;

#define MAX_VIEWS 3
static View *s_views[MAX_VIEWS];

static GFont font(const char *key) { return fonts_get_system_font(key); }

static GColor gray(void) { return PBL_IF_COLOR_ELSE(GColorLightGray, GColorWhite); }

static void text(GContext *ctx, const char *s, GFont f, GRect r, GTextAlignment a, GColor c) {
    graphics_context_set_text_color(ctx, c);
    graphics_draw_text(ctx, s, f, r, GTextOverflowModeTrailingEllipsis, a, NULL);
}

/// the part of the screen to draw in, clear of a round screen's edge
static GRect content(Layer *layer) {
    GRect b = layer_get_bounds(layer);
    return PBL_IF_ROUND_ELSE(grect_inset(b, GEdgeInsets(b.size.h / 9, b.size.w / 8)), grect_inset(b, GEdgeInsets(2, 4)));
}

static void centered_message(GContext *ctx, Layer *layer, const char *msg) {
    GRect r = content(layer);
    char buf[40];
    hc_expand(msg, buf, sizeof buf);
    text(ctx, buf, font(hc_big(layer) ? FONT_KEY_GOTHIC_24_BOLD : FONT_KEY_GOTHIC_18_BOLD),
         GRect(r.origin.x, r.origin.y + r.size.h / 3, r.size.w, r.size.h), GTextAlignmentCenter, GColorWhite);
}

// ---- lists

static uint16_t list_rows(MenuLayer *m, uint16_t section, void *data) {
    View *v = data;
    return 1 + g_screens[v->screen].count;          // the status line first
}

static int16_t list_row_height(MenuLayer *m, MenuIndex *idx, void *data) {
    bool big = hc_big(menu_layer_get_layer(m));
    return idx->row == 0 ? (big ? 32 : 26) : (big ? 56 : 44);
}

static void list_row(GContext *ctx, const Layer *cell, MenuIndex *idx, void *data) {
    View *v = data;
    Screen *s = &g_screens[v->screen];
    GRect b = layer_get_bounds(cell);
    bool big = hc_big((Layer *)cell), hl = menu_cell_layer_is_highlighted(cell);
    GColor fg = hl ? PBL_IF_COLOR_ELSE(GColorWhite, GColorBlack) : GColorWhite;
    GFont bold = font(big ? FONT_KEY_GOTHIC_24_BOLD : FONT_KEY_GOTHIC_18_BOLD);
    GFont small = font(big ? FONT_KEY_GOTHIC_18 : FONT_KEY_GOTHIC_14);
    int pad = PBL_IF_ROUND_ELSE(8, 4), w = b.size.w - 2 * pad;
    char buf[40];

    if (idx->row == 0) {
        hc_expand(s->status, buf, sizeof buf);
        text(ctx, buf, small, GRect(pad, 2, w, b.size.h), GTextAlignmentCenter, hl ? fg : gray());
        return;
    }
    Row *r = &s->rows[idx->row - 1];
    hc_expand(r->right, buf, sizeof buf);
    int line = big ? 28 : 22;
#ifdef PBL_ROUND
    char top[48];
    snprintf(top, sizeof top, "%s  %s", r->title, buf);
    text(ctx, top, bold, GRect(pad, -2, w, line + 4), GTextAlignmentCenter, fg);
    text(ctx, r->sub, small, GRect(pad, line - 2, w, line), GTextAlignmentCenter, hl ? fg : gray());
#else
    text(ctx, r->title, bold, GRect(pad, -2, w * 3 / 5, line + 4), GTextAlignmentLeft, fg);
    text(ctx, buf, bold, GRect(pad + w * 2 / 5, -2, w * 3 / 5, line + 4), GTextAlignmentRight, fg);
    text(ctx, r->sub, small, GRect(pad, line - 2, w, line), GTextAlignmentLeft, hl ? fg : gray());
#endif
}

static void list_select(MenuLayer *m, MenuIndex *idx, void *data) {
    View *v = data;
    if (v->screen == SCR_PASSES && idx->row > 0) screen_push(SCR_SCOPE, idx->row - 1);
    else hc_request(v->screen, 0);
}

// ---- Space Weather

static void draw_spacewx(GContext *ctx, Layer *layer) {
    Screen *s = &g_screens[SCR_SPACEWX];
    if (s->count < 5) return centered_message(ctx, layer, s->status);
    GRect r = content(layer);
    bool big = hc_big(layer);
    GFont label = font(big ? FONT_KEY_GOTHIC_18 : FONT_KEY_GOTHIC_14);
    GFont value = font(big ? FONT_KEY_GOTHIC_28_BOLD : FONT_KEY_GOTHIC_24_BOLD);
    GFont line = font(big ? FONT_KEY_GOTHIC_24_BOLD : FONT_KEY_GOTHIC_18_BOLD);
    int lh = big ? 20 : 16, vh = big ? 32 : 28, y = r.origin.y, half = r.size.w / 2;

    text(ctx, "Space Weather", label, GRect(r.origin.x, y, r.size.w, lh), GTextAlignmentCenter, gray());
    y += lh + 2;
    for (int i = 0; i < 4; i++) {
        Row *row = &s->rows[i];
        GRect cell = GRect(r.origin.x + (i % 2) * half, y + (i / 2) * (lh + vh), half, lh + vh);
        text(ctx, row->title, label, GRect(cell.origin.x, cell.origin.y, half, lh), GTextAlignmentCenter, gray());
        text(ctx, row->right, value, GRect(cell.origin.x, cell.origin.y + lh - 4, half, vh + 4), GTextAlignmentCenter,
             hc_color(row->color));
    }
    y += 2 * (lh + vh) + 2;
    text(ctx, s->rows[4].title, line, GRect(r.origin.x, y, r.size.w, lh + 8), GTextAlignmentCenter, GColorWhite);
    if (s->count > 5)
        text(ctx, s->rows[5].title, label, GRect(r.origin.x, y + lh + 6, r.size.w, lh + 4), GTextAlignmentCenter,
             hc_color(s->rows[5].color));
}

// ---- HF Bands

static uint8_t rating(const char *r) {
    return !strcmp(r, "Good") ? C_GREEN : !strcmp(r, "Fair") ? C_YELLOW : !strcmp(r, "Poor") ? C_RED : C_NONE;
}

static void badge(GContext *ctx, const char *r, GRect box, GFont f) {
    uint8_t c = rating(r);
    GColor fg = GColorWhite;
#ifdef PBL_COLOR
    if (c != C_NONE) {
        graphics_context_set_fill_color(ctx, hc_color(c));
        graphics_fill_rect(ctx, box, 4, GCornersAll);
        fg = GColorBlack;
    }
#else
    // black and white: Good filled, Fair outlined, Poor plain
    graphics_context_set_fill_color(ctx, GColorWhite);
    graphics_context_set_stroke_color(ctx, GColorWhite);
    if (c == C_GREEN) { graphics_fill_rect(ctx, box, 4, GCornersAll); fg = GColorBlack; }
    else if (c == C_YELLOW) graphics_draw_round_rect(ctx, box, 4);
#endif
    text(ctx, r, f, GRect(box.origin.x, box.origin.y - 3, box.size.w, box.size.h + 3), GTextAlignmentCenter, fg);
}

static void draw_bands(GContext *ctx, Layer *layer) {
    Screen *s = &g_screens[SCR_BANDS];
    if (s->count < 4) return centered_message(ctx, layer, s->status);
    GRect r = content(layer);
    bool big = hc_big(layer);
    GFont label = font(big ? FONT_KEY_GOTHIC_18 : FONT_KEY_GOTHIC_14);
    GFont bold = font(big ? FONT_KEY_GOTHIC_24_BOLD : FONT_KEY_GOTHIC_18_BOLD);
    int lh = big ? 20 : 16, rh = big ? 34 : 26, y = r.origin.y, col = r.size.w / 3;

    text(ctx, "HF Bands", label, GRect(r.origin.x, y, r.size.w, lh), GTextAlignmentCenter, gray());
    y += lh;
    text(ctx, "Day", label, GRect(r.origin.x + col, y, col, lh), GTextAlignmentCenter, gray());
    text(ctx, "Night", label, GRect(r.origin.x + 2 * col, y, col, lh), GTextAlignmentCenter, gray());
    y += lh + 2;
    for (int i = 0; i < 4; i++, y += rh) {
        Row *row = &s->rows[i];
        text(ctx, row->title, bold, GRect(r.origin.x, y - 3, col + 6, rh), GTextAlignmentLeft, GColorWhite);
        badge(ctx, row->right, GRect(r.origin.x + col + 2, y, col - 4, rh - 5), bold);
        badge(ctx, row->sub, GRect(r.origin.x + 2 * col + 2, y, col - 4, rh - 5), bold);
    }
    text(ctx, "HamQSL N0NBH", label, GRect(r.origin.x, y, r.size.w, lh), GTextAlignmentCenter, gray());
}

// ---- Satellite Scope

/// where the satellite is on its track at t, by interpolating between the phone's points
static void track_at(time_t t, int *az, int *el) {
    int span = g_scope.set - g_scope.rise;
    int32_t f = span > 0 ? (int32_t)(t - g_scope.rise) * 1000 * (TRACK_POINTS - 1) / span : 0;
    if (f < 0) f = 0;
    if (f > 1000 * (TRACK_POINTS - 1)) f = 1000 * (TRACK_POINTS - 1);
    int i = f / 1000, frac = f % 1000, j = i + 1 < TRACK_POINTS ? i + 1 : i;
    int a0 = g_scope.track[2 * i] * 2, a1 = g_scope.track[2 * j] * 2;
    if (a1 - a0 > 180) a0 += 360;           // across north
    if (a0 - a1 > 180) a1 += 360;
    *az = (a0 + (a1 - a0) * frac / 1000) % 360;
    *el = g_scope.track[2 * i + 1] + (g_scope.track[2 * j + 1] - g_scope.track[2 * i + 1]) * frac / 1000;
}

static GPoint dome(GPoint c, int radius, int el, int az) {
    int r = radius * (90 - (el < 0 ? 0 : el)) / 90;
    int32_t a = DEG_TO_TRIGANGLE(az);
    return GPoint(c.x + r * sin_lookup(a) / TRIG_MAX_RATIO, c.y - r * cos_lookup(a) / TRIG_MAX_RATIO);
}

static void draw_scope(GContext *ctx, Layer *layer) {
    if (!g_scope.name[0]) return centered_message(ctx, layer, g_screens[SCR_SCOPE].status);
    GRect b = layer_get_bounds(layer);
    bool big = hc_big(layer);
    GFont small = font(big ? FONT_KEY_GOTHIC_18 : FONT_KEY_GOTHIC_14);
    GFont bold = font(big ? FONT_KEY_GOTHIC_24_BOLD : FONT_KEY_GOTHIC_18_BOLD);
    int head = big ? 26 : 20;
    GPoint c = grect_center_point(&b);
#ifdef PBL_ROUND
    int radius = b.size.h / 2 - head - b.size.h / 12;      // room for the name above and the countdown below
#else
    int radius = (b.size.w < b.size.h - 2 * head ? b.size.w : b.size.h - 2 * head) / 2 - 3;
#endif

    GColor grid = PBL_IF_COLOR_ELSE(GColorDarkGreen, GColorWhite);
    graphics_context_set_stroke_color(ctx, grid);
    for (int az = 0; az < 360; az += 30) graphics_draw_line(ctx, c, dome(c, radius, 0, az));
    graphics_draw_circle(ctx, c, radius / 3);
    graphics_draw_circle(ctx, c, radius * 2 / 3);
    graphics_context_set_stroke_color(ctx, gray());
    graphics_draw_circle(ctx, c, radius);
    static const char *const nesw[] = { "N", "E", "S", "W" };
    for (int i = 0; i < 4; i++) {
        GPoint p = dome(c, radius, 12, i * 90);
        text(ctx, nesw[i], small, GRect(p.x - 10, p.y - 10, 20, 18), GTextAlignmentCenter, gray());
    }

    // the track, green where it rises and red where it sets
    graphics_context_set_stroke_color(ctx, GColorWhite);
    graphics_context_set_stroke_width(ctx, 2);
    GPoint prev = dome(c, radius, g_scope.track[1], g_scope.track[0] * 2);
    int max_el = 0;
    for (int i = 1; i < TRACK_POINTS; i++) {
        GPoint p = dome(c, radius, g_scope.track[2 * i + 1], g_scope.track[2 * i] * 2);
        graphics_draw_line(ctx, prev, p);
        prev = p;
        if (g_scope.track[2 * i + 1] > max_el) max_el = g_scope.track[2 * i + 1];
    }
    graphics_context_set_stroke_width(ctx, 1);
    graphics_context_set_fill_color(ctx, PBL_IF_COLOR_ELSE(GColorGreen, GColorWhite));
    graphics_fill_circle(ctx, dome(c, radius, g_scope.track[1], g_scope.track[0] * 2), 3);
    graphics_context_set_fill_color(ctx, PBL_IF_COLOR_ELSE(GColorRed, GColorWhite));
    graphics_fill_circle(ctx, prev, 3);

    time_t now = time(NULL);
    bool up = now >= g_scope.rise && now < g_scope.set;
    char status[24], left[16], right[16], cd[12];
    if (now < g_scope.rise) {
        hc_countdown(g_scope.rise - now, cd, sizeof cd);
        snprintf(status, sizeof status, "Rise in %s", cd);
        snprintf(left, sizeof left, "Rise\n%d\u00b0", g_scope.track[0] * 2);
        snprintf(right, sizeof right, "Max\n%d\u00b0", max_el);
    } else if (up) {
        int az, el;
        track_at(now, &az, &el);
        graphics_context_set_fill_color(ctx, PBL_IF_COLOR_ELSE(GColorYellow, GColorWhite));
        graphics_fill_circle(ctx, dome(c, radius, el, az), 5);
        hc_countdown(g_scope.set - now, cd, sizeof cd);
        snprintf(status, sizeof status, "Set in %s", cd);
        snprintf(left, sizeof left, "Az\n%d\u00b0", az);
        snprintf(right, sizeof right, "El\n%d\u00b0", el);
    } else {
        snprintf(status, sizeof status, "Pass over");
        left[0] = right[0] = '\0';
    }

    text(ctx, g_scope.name, bold, GRect(0, PBL_IF_ROUND_ELSE(b.size.h / 14, -4), b.size.w, head + 4), GTextAlignmentCenter,
         GColorWhite);
    text(ctx, status, bold, GRect(0, b.size.h - head - PBL_IF_ROUND_ELSE(b.size.h / 12, 2), b.size.w, head + 4),
         GTextAlignmentCenter, PBL_IF_COLOR_ELSE(GColorOrange, GColorWhite));
#ifdef PBL_ROUND
    text(ctx, left, small, GRect(2, c.y - head, b.size.w / 6 + 4, 2 * head), GTextAlignmentCenter, GColorWhite);
    text(ctx, right, small, GRect(b.size.w - b.size.w / 6 - 6, c.y - head, b.size.w / 6 + 4, 2 * head),
         GTextAlignmentCenter, GColorWhite);
#else
    text(ctx, left, small, GRect(2, head - 2, 40, 2 * head), GTextAlignmentLeft, GColorWhite);
    text(ctx, right, small, GRect(b.size.w - 42, head - 2, 40, 2 * head), GTextAlignmentRight, GColorWhite);
#endif
}

// ---- windows

static void canvas_update(Layer *layer, GContext *ctx) {
    View *v = *(View **)layer_get_data(layer);
    graphics_context_set_fill_color(ctx, GColorBlack);
    graphics_fill_rect(ctx, layer_get_bounds(layer), 0, GCornerNone);
    if (v->screen == SCR_SPACEWX) draw_spacewx(ctx, layer);
    else if (v->screen == SCR_BANDS) draw_bands(ctx, layer);
    else draw_scope(ctx, layer);
}

static void canvas_select(ClickRecognizerRef rec, void *context) {
    View *v = context;
    if (v->screen == SCR_SCOPE) {
        int n = g_screens[SCR_PASSES].count;
        if (n > 1) v->index = (v->index + 1) % n;
    }
    hc_request(v->screen, v->index);
}

static void canvas_refresh(ClickRecognizerRef rec, void *context) {
    View *v = context;
    hc_request(v->screen, v->index);
}

static void canvas_step(View *v, int delta) {
    int next = hc_next_screen(v->screen, delta);
    if (next < 0) return;
    Window *old = v->window;
    // Push before removing old so Back returns straight to the menu without flashing it
    screen_push(next, 0);
    window_stack_remove(old, false);
}

static void canvas_up(ClickRecognizerRef rec, void *context) { canvas_step(context, -1); }
static void canvas_down(ClickRecognizerRef rec, void *context) { canvas_step(context, 1); }

static void canvas_clicks(void *context) {
    window_single_click_subscribe(BUTTON_ID_SELECT, canvas_select);
    window_long_click_subscribe(BUTTON_ID_SELECT, 500, canvas_refresh, NULL);
    window_single_click_subscribe(BUTTON_ID_UP, canvas_up);
    window_single_click_subscribe(BUTTON_ID_DOWN, canvas_down);
}

static void tick(struct tm *t, TimeUnits units) { screen_changed(SCR_SCOPE); }

static void view_load(Window *w) {
    View *v = window_get_user_data(w);
    Layer *root = window_get_root_layer(w);
    GRect b = layer_get_bounds(root);
    if (v->screen == SCR_PASSES || v->screen == SCR_ONTA || v->screen == SCR_LIVE) {
        v->menu = menu_layer_create(b);
        menu_layer_set_callbacks(v->menu, v, (MenuLayerCallbacks) {
            .get_num_rows = list_rows, .get_cell_height = list_row_height, .draw_row = list_row,
            .select_click = list_select,
        });
        menu_layer_set_normal_colors(v->menu, GColorBlack, GColorWhite);
        menu_layer_set_highlight_colors(v->menu, PBL_IF_COLOR_ELSE(GColorCobaltBlue, GColorWhite),
                                        PBL_IF_COLOR_ELSE(GColorWhite, GColorBlack));
        menu_layer_set_click_config_onto_window(v->menu, w);
        layer_add_child(root, menu_layer_get_layer(v->menu));
    } else {
        v->canvas = layer_create_with_data(b, sizeof(View *));
        *(View **)layer_get_data(v->canvas) = v;
        layer_set_update_proc(v->canvas, canvas_update);
        layer_add_child(root, v->canvas);
        window_set_click_config_provider_with_context(w, canvas_clicks, v);
    }
}

static void view_appear(Window *w) {
    View *v = window_get_user_data(w);
    hc_request(v->screen, v->index);
    if (v->screen == SCR_SCOPE) tick_timer_service_subscribe(SECOND_UNIT, tick);
}

static void view_disappear(Window *w) {
    View *v = window_get_user_data(w);
    if (v->screen == SCR_SCOPE) tick_timer_service_unsubscribe();
}

static void view_unload(Window *w) {
    View *v = window_get_user_data(w);
    if (v->menu) menu_layer_destroy(v->menu);
    if (v->canvas) layer_destroy(v->canvas);
    for (int i = 0; i < MAX_VIEWS; i++) if (s_views[i] == v) s_views[i] = NULL;
    window_destroy(w);
    free(v);
}

void screen_push(int screen, int index) {
    int slot = 0;
    while (slot < MAX_VIEWS && s_views[slot]) slot++;
    if (slot == MAX_VIEWS) return;
    View *v = calloc(1, sizeof(View));
    if (!v) return;
    v->screen = screen;
    v->index = index;
    v->window = window_create();
    s_views[slot] = v;
    window_set_background_color(v->window, GColorBlack);
    window_set_user_data(v->window, v);
    window_set_window_handlers(v->window, (WindowHandlers) {
        .load = view_load, .appear = view_appear, .disappear = view_disappear, .unload = view_unload,
    });
    window_stack_push(v->window, true);
}

void screen_changed(int screen) {
    for (int i = 0; i < MAX_VIEWS; i++) {
        View *v = s_views[i];
        if (!v || v->screen != screen) continue;
        if (v->menu) menu_layer_reload_data(v->menu);
        if (v->canvas) layer_mark_dirty(v->canvas);
    }
}
