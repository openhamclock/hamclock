// HamClock for Pebble: the menu of screens, messages from the phone, and what is kept between runs.
#include "hamclock.h"

Screen g_screens[N_SCREENS];
Scope g_scope;
const char *const g_screen_names[N_SCREENS] = {
    "Satellite Scope", "Next Passes", "Space Weather", "HF Bands", "On The Air", "Live Spots"
};

static uint8_t s_order[N_SCREENS] = { SCR_SCOPE, SCR_PASSES, SCR_SPACEWX, SCR_BANDS, SCR_ONTA, SCR_LIVE };
static uint8_t s_n_order = N_SCREENS;
static Window *s_window;
static MenuLayer *s_menu;

// ---- helpers shared with screens.c

void hc_expand(const char *in, char *out, size_t size) {
    size_t n = 0;
    while (*in && n + 1 < size) {
        if (*in == '@' && in[1] >= '0' && in[1] <= '9') {
            time_t t = 0;
            for (in++; *in >= '0' && *in <= '9'; in++) t = t * 10 + (*in - '0');
            char buf[12];
            strftime(buf, sizeof buf, clock_is_24h_style() ? "%H:%M" : "%I:%M%p", localtime(&t));
            const char *b = (buf[0] == '0' && !clock_is_24h_style()) ? buf + 1 : buf;
            while (*b && n + 1 < size) out[n++] = *b++;
        } else {
            out[n++] = *in++;
        }
    }
    out[n] = '\0';
}

void hc_countdown(int s, char *out, size_t size) {
    if (s < 0) s = 0;
    if (s >= 3600) snprintf(out, size, "%dh%02d", s / 3600, s / 60 % 60);
    else snprintf(out, size, "%d:%02d", s / 60, s % 60);
}

GColor hc_color(uint8_t c) {
#ifdef PBL_COLOR
    switch (c) {
    case C_GREEN: return GColorGreen;
    case C_YELLOW: return GColorYellow;
    case C_RED: return GColorRed;
    case C_CYAN: return GColorCyan;
    }
#endif
    return GColorWhite;
}

bool hc_big(Layer *layer) { return layer_get_bounds(layer).size.w >= 200; }

int hc_next_screen(int screen, int delta) {
    if (s_n_order <= 1) return -1;
    for (int i = 0; i < s_n_order; i++) {
        if (s_order[i] == screen)
            return s_order[(i + delta + s_n_order) % s_n_order];
    }
    return -1;
}

void hc_request(int screen, int index) {
    DictionaryIterator *out;
    if (app_message_outbox_begin(&out) != APP_MSG_OK) return;
    dict_write_int32(out, MESSAGE_KEY_TYPE, 10);
    dict_write_int32(out, MESSAGE_KEY_SCREEN, screen);
    dict_write_int32(out, MESSAGE_KEY_INDEX, index);
    app_message_outbox_send();
}

// ---- messages from the phone

static void split_row(const char *in, Row *row) {
    char *fields[3] = { row->title, row->right, row->sub };
    const size_t sizes[3] = { sizeof row->title, sizeof row->right, sizeof row->sub };
    memset(row, 0, sizeof *row);
    for (int f = 0; f < 4 && in; f++) {
        const char *bar = strchr(in, '|');
        size_t len = bar ? (size_t)(bar - in) : strlen(in);
        if (f < 3) {
            if (len >= sizes[f]) len = sizes[f] - 1;
            memcpy(fields[f], in, len);
        } else {
            row->color = (uint8_t)atoi(in);
        }
        in = bar ? bar + 1 : NULL;
    }
}

static void inbox(DictionaryIterator *it, void *context) {
    Tuple *type = dict_find(it, MESSAGE_KEY_TYPE);
    if (!type) return;
    Tuple *screen_t = dict_find(it, MESSAGE_KEY_SCREEN), *row_t = dict_find(it, MESSAGE_KEY_ROW);
    int screen = screen_t ? (int)screen_t->value->int32 : -1;
    bool valid = screen >= 0 && screen < N_SCREENS;
    bool order_changed = false;

    switch (type->value->int32) {
    case 1: {           // which screens, in order
        Tuple *order = dict_find(it, MESSAGE_KEY_ORDER);
        if (!order) break;
        const uint8_t *d = order->value->data;
        s_n_order = 0;
        for (int i = 0; i < order->length && i < N_SCREENS; i++)
            if (d[i] < N_SCREENS) s_order[s_n_order++] = d[i];
        order_changed = true;
        break;
    }
    case 2: {           // a row
        Tuple *index = dict_find(it, MESSAGE_KEY_INDEX), *count = dict_find(it, MESSAGE_KEY_COUNT);
        if (!valid || !index || !count || !row_t) break;
        Screen *s = &g_screens[screen];
        int i = index->value->int32, n = count->value->int32;
        s->count = n > MAX_ROWS ? MAX_ROWS : n;
        s->has_data = true;
        if (i >= 0 && i < MAX_ROWS) split_row(row_t->value->cstring, &s->rows[i]);
        screen_changed(screen);
        break;
    }
    case 3:             // a status line
        if (!valid || !row_t) break;
        strncpy(g_screens[screen].status, row_t->value->cstring, sizeof g_screens[screen].status - 1);
        screen_changed(screen);
        break;
    case 4: {           // the scope
        Tuple *rise = dict_find(it, MESSAGE_KEY_RISE), *set = dict_find(it, MESSAGE_KEY_SET);
        Tuple *track = dict_find(it, MESSAGE_KEY_TRACK);
        memset(&g_scope, 0, sizeof g_scope);
        if (row_t) strncpy(g_scope.name, row_t->value->cstring, sizeof g_scope.name - 1);
        if (rise) g_scope.rise = rise->value->int32;
        if (set) g_scope.set = set->value->int32;
        if (track && track->length == sizeof g_scope.track) memcpy(g_scope.track, track->value->data, sizeof g_scope.track);
        else g_scope.name[0] = '\0';
        g_screens[SCR_SCOPE].has_data = true;
        screen_changed(SCR_SCOPE);
        break;
    }
    }
    if (s_menu) {
        // Reload only when row count/order changes; redrawing avoids interrupting MenuLayer scrolling
        if (order_changed) menu_layer_reload_data(s_menu);
        else layer_mark_dirty(menu_layer_get_layer(s_menu));
    }
}

// ---- kept between runs, so the watch shows the last data without the phone

enum { P_ORDER = 1, P_NORDER, P_SCOPE, P_STATUS = 10, P_COUNT = 20, P_ROW = 100 };
// shortcut: keeps only the first rows of each screen, to stay well inside Pebble's 4 KB of storage; keep more if
// people miss them offline
#define KEPT_ROWS 6

static void load(void) {
    if (persist_exists(P_ORDER)) {
        s_n_order = persist_read_int(P_NORDER);
        persist_read_data(P_ORDER, s_order, sizeof s_order);
    }
    persist_read_data(P_SCOPE, &g_scope, sizeof g_scope);
    for (int s = 0; s < N_SCREENS; s++) {
        Screen *sc = &g_screens[s];
        strcpy(sc->status, "Waiting for the phone");
        persist_read_string(P_STATUS + s, sc->status, sizeof sc->status);
        sc->count = persist_read_int(P_COUNT + s);
        if (sc->count > KEPT_ROWS) sc->count = KEPT_ROWS;
        sc->has_data = persist_exists(P_COUNT + s);
        for (int i = 0; i < sc->count && i < MAX_ROWS; i++) persist_read_data(P_ROW + s * 16 + i, &sc->rows[i], sizeof(Row));
    }
}

static void save(void) {
    persist_write_data(P_ORDER, s_order, sizeof s_order);
    persist_write_int(P_NORDER, s_n_order);
    persist_write_data(P_SCOPE, &g_scope, sizeof g_scope);
    for (int s = 0; s < N_SCREENS; s++) {
        Screen *sc = &g_screens[s];
        if (!sc->has_data) continue;
        persist_write_string(P_STATUS + s, sc->status);
        int n = sc->count > KEPT_ROWS ? KEPT_ROWS : sc->count;
        persist_write_int(P_COUNT + s, n);
        for (int i = 0; i < n; i++) persist_write_data(P_ROW + s * 16 + i, &sc->rows[i], sizeof(Row));
    }
}

// ---- the menu of screens

static uint16_t menu_rows(MenuLayer *m, uint16_t section, void *ctx) { return s_n_order; }

static int16_t menu_header_height(MenuLayer *m, uint16_t section, void *ctx) {
    return PBL_IF_ROUND_ELSE(0, MENU_CELL_BASIC_HEADER_HEIGHT);
}

static void menu_header(GContext *ctx, const Layer *cell, uint16_t section, void *data) {
    menu_cell_basic_header_draw(ctx, cell, "HamClock");
}

static void menu_row(GContext *ctx, const Layer *cell, MenuIndex *idx, void *data) {
    int s = s_order[idx->row];
    char sub[40];
    hc_expand(g_screens[s].status, sub, sizeof sub);
    menu_cell_basic_draw(ctx, cell, g_screen_names[s], sub, NULL);
}

static void menu_select(MenuLayer *m, MenuIndex *idx, void *data) { screen_push(s_order[idx->row], 0); }

static void window_load(Window *w) {
    Layer *root = window_get_root_layer(w);
    s_menu = menu_layer_create(layer_get_bounds(root));
    menu_layer_set_callbacks(s_menu, NULL, (MenuLayerCallbacks) {
        .get_num_rows = menu_rows, .get_header_height = menu_header_height, .draw_header = menu_header,
        .draw_row = menu_row, .select_click = menu_select,
    });
    menu_layer_set_normal_colors(s_menu, GColorBlack, GColorWhite);
    menu_layer_set_highlight_colors(s_menu, PBL_IF_COLOR_ELSE(GColorCobaltBlue, GColorWhite),
                                    PBL_IF_COLOR_ELSE(GColorWhite, GColorBlack));
    menu_layer_set_click_config_onto_window(s_menu, w);
    layer_add_child(root, menu_layer_get_layer(s_menu));
}

static void window_unload(Window *w) {
    menu_layer_destroy(s_menu);
    s_menu = NULL;
}

int main(void) {
    load();
    app_message_register_inbox_received(inbox);
    app_message_open(512, 64);
    s_window = window_create();
    window_set_background_color(s_window, GColorBlack);
    window_set_window_handlers(s_window, (WindowHandlers) { .load = window_load, .unload = window_unload });
    window_stack_push(s_window, true);
    app_event_loop();
    save();
    window_destroy(s_window);
}
