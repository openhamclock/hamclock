/* generic modal dialog
 */

#include "HamClock.h"

/* MENU_TEXT editing is a bear. These sketches help:
 *
 *   window len = 8
 *                          l  c  w  action                                 l  c  w
 *     -----------------                               -----------------
 *   |a|b|c|d|e|f|g|h| |    8  8  1  CHAR_LEFT         |a|b|c|d|e|f|g|h|    8  7  0
 *     -----------------                               -----------------
 *                    _                                               _
 *
 *
 *     -----------------                               -----------------
 *   |a|b|c|d|e|f|g|h| |    8  8  1  CHAR_DEL          |a|b|c|d|e|f|g| |    7  7  0
 *     -----------------                               -----------------
 *                    _                                               _
 *  
 *     -----------------                               -----------------
 *   |a|b|c|d|e|f|g|h| |    8  8  1  type x        |a|b|c|d|e|f|g|h|x| |  9  9  2
 *     -----------------                               -----------------
 *                    _                                               _
 *  
 *     -----------------                               -----------------
 *   |a|b|c|d|e|f|g|h| |    8  7  1  type y          |a|b|c|d|e|f|g|y|h|  9  8  2
 *     -----------------                               -----------------
 *                  _                                                 _
 *
 */


// basic parameters
// allow setting some/all these in Menu?
#define MENU_TBM        (mm.tbm)        // top and bottom margin -- was 2px, which read as
                                        // cramped once longer item lists (eg pane choice, now
                                        // 25 items) made menus tall enough for the tight margin
                                        // to be visually obvious. Deliberately a small, uniform
                                        // bump applied to every menu rather than special-cased
                                        // to one -- adds ~6px total height (top+bottom) against
                                        // boxes already well over 100px tall, and doesn't touch
                                        // width at all, unlike the column-count approach that
                                        // caused this menu to overlap neighboring panes.
/* the remaining layout constants are metrics that are fixed at their normal 800x480 values except while
 * runMenu() is showing a "big dialog", ie, when bigDialogs() is true and the menu fits that layout.
 */
#define MENU_MAXBIGCOLS 8       // most columns in a big dialog

typedef struct {
    uint16_t rm;                // right margin
    uint16_t rh;                // row height, includes room for MENU_TEXT cursor
    uint16_t is;                // indicator size
    uint16_t bb;                // ok/cancel button horizontal border
    uint16_t bdx;               // ok/cancel button text horizontal offset
    uint16_t bg;                // ok/cancel button text vertical gap
    uint16_t bdrop;             // text drop below top of box: cursor y for FAST_FONT, baseline for SMALL_FONT
    uint16_t fw;                // MENU_TEXT font width
    uint16_t tbm;               // top and bottom margin
    uint16_t indent_k;          // multiplier for MenuItem.indent
    bool big;                   // true if big dialog font and layout
    uint16_t tblrows;           // big only: rows in the tallest table column
    uint16_t ncols;             // big only: number of table columns
    uint16_t col_first[MENU_MAXBIGCOLS];    // big only: index of first table cell in each column
} MenuMetrics;

#define MENU_BIG_RH_MIN 38      // smallest row height of a big dialog: SMALL_FONT is 33 pixels high, plus spacing
#define MENU_BIG_RH_MAX 56      // largest row height of a big dialog, so short menus don't get silly
#define MENU_BIG_ASC    24      // SMALL_FONT pixels above baseline
#define MENU_BIG_HGT    33      // SMALL_FONT pixels above plus below baseline

static const MenuMetrics mm_normal = {2, 11, 6, 5, 2, 2, 2, 6, 5, 1, false, 0, 0, {0}};
static const MenuMetrics mm_big    = {6, MENU_BIG_RH_MIN, 18, 10, 6, 6, 26, 6, 8, 3, true, 0, 0, {0}};
static MenuMetrics mm = mm_normal;

#define MENU_RM         (mm.rm)
#define MENU_RH         (mm.rh)
#define MENU_IS         (mm.is)
#define MENU_BB         (mm.bb)
#define MENU_BDX        (mm.bdx)
#define MENU_BG         (mm.bg)
#define MENU_BDROP      (mm.bdrop)
#define MENU_FW         (mm.fw)
#define MENU_IND(mi)    ((uint16_t)((mi).indent * mm.indent_k))
#define MENU_CD         2               // cursor rows below text baseline
#define MENU_TIMEOUT    MENU_TO         // timeout, millis
#define MENU_FGC        RA8875_WHITE    // normal foreground color
#define MENU_BGC        RA8875_BLACK    // normal background color
#define MENU_ERRC       RA8875_RED      // error color
#define MENU_BSYC       RA8875_YELLOW   // busy color
#define MENU_FOCC       RA8875_GREEN    // focus color

/* pick box for a Menutext is partitioned as follows:
 *             | label             | text field |
 * | mi.indent | (l_mem-1)*MENU_FW | text_width | MENU_RM |
 *             <- pb.x
 *             <- pb.w ------------------------->
 *
 * N.B. must agree with pb's created in runMenu()
 */
#define MENU_LX(pb)     (pb.x)                                          // MenuText label x, pixels
#define MENU_LW(mi)     menuLabelW(mi)                                  // MenuText label width, pixels
#define MENU_TX(pb,mi)  (MENU_LX(pb) + MENU_LW(mi))                     // MenuText text x, pixels
#define MENU_TW(pb,mi)  (pb.w - MENU_LW(mi))                            // MenuText text width, pixels


// menu whose items are currently being drawn by runMenu(), if any -- lets menuDrawItem() find the
// optional MenuInfo.label_bgs entry for an item without changing its public signature.
static const MenuInfo *label_menu;

/* pack n table cells into columns of at most R rows each, preferring to start a new column at a section
 * label rather than split a section across columns. set first[] to the index of the first cell in each
 * column and *max_len to the length of the longest. set *split true if any section had to be split because
 * it was longer than a column. return the number of columns, or 0 if it takes more than max_cols.
 */
static int menuPackCols (const bool *is_label, int n, int R, int max_cols, uint16_t *first, int *max_len, bool *split)
{
    int nc = 0;
    *split = false;
    int start = 0;
    *max_len = 0;
    while (start < n) {
        if (nc >= max_cols)
            return (0);
        int end = start + R;
        if (end >= n) {
            end = n;
        } else {
            // look back from the cell that would start the next column for a section label to start it
            int j;
            for (j = end; j > start; j--) {
                if (is_label[j]) {
                    end = j;
                    break;
                }
            }
            if (j == start)
                *split = true;          // no section label to break at
        }
        first[nc++] = start;
        if (end - start > *max_len)
            *max_len = end - start;
        start = end;
    }
    return (nc);
}

/* select the font used by menu items
 */
static void menuSelectFont (void)
{
    if (mm.big)
        selectFontStyle (LIGHT_FONT, SMALL_FONT);
    else
        selectFontStyle (LIGHT_FONT, FAST_FONT);
}

/* for the pane accordion picker in plotmgmnt.cpp, which draws its own rows via menuDrawItem():
 * menuBigEnter() switches menuDrawItem() to big metrics if the Big dialogs setting is on and returns the
 * row height to use, or 0 if not big. menuBigLeave() restores normal. menuUseFont() selects the item font.
 */
#define ACC_BIG_RH 44
int menuBigEnter (void)
{
    if (!bigDialogs())
        return (0);
    mm = mm_big;
    mm.rh = ACC_BIG_RH;
    mm.bdrop = (ACC_BIG_RH - MENU_BIG_HGT)/2 + MENU_BIG_ASC;
    return (ACC_BIG_RH);
}

void menuBigLeave (void)
{
    mm = mm_normal;
}

void menuUseFont (void)
{
    menuSelectFont();
}

/* print txt at x,y, first painting the item's label_bg behind it, if it has one.
 */
static void menuPrintLabel (const MenuItem &mi, uint16_t x, uint16_t y, const char *txt)
{
    uint16_t bg = 0;
    if (label_menu && label_menu->label_bgs && &mi >= label_menu->items
                        && &mi < label_menu->items + label_menu->n_items)
        bg = label_menu->label_bgs[&mi - label_menu->items];

    if (bg) {
        // inside the 1px kb focus outline drawn around the pick box, 1px margin to the text
        tft.fillRect (x - 1, y - MENU_BDROP + 1, getTextWidth(txt) + 2, MENU_RH - 2, bg);
        tft.setTextColor (getGoodTextColor (bg));
    }
    tft.setCursor (x, y);
    tft.print (txt);
    tft.setTextColor (MENU_FGC);
}

/* MenuText label width, pixels. a big dialog uses the proportional menu font, so measure it then.
 */
static uint16_t menuLabelW (const MenuItem &mi)
{
    if (!mm.big)
        return ((uint16_t)((mi.textf->l_mem-1)*MENU_FW));
    menuSelectFont();
    return (getTextWidth (mi.textf->label) + MENU_IS/2);
}

/* width of the first n chars of s in the current font, pixels
 */
static uint16_t menuTextW (const char *s, int n)
{
    std::string sub (s, n);
    return (getTextWidth (sub.c_str()));
}

/* how many leading chars of s fit within w pixels in the current font
 */
static int menuTextFit (const char *s, int w)
{
    int n = strlen (s);
    while (n > 0 && menuTextW (s, n) > w)
        n--;
    return (n);
}

static const char ok_label[] = "Ok";
static const char cancel_label[] = "Cancel";

/* in a big dialog, show button b with its label as pressed, white with black text, for long enough that
 * the live web sends it too, so a tap visibly lands before the menu closes.
 */
#define MENU_PRESS_MS   250
void menuShowPressed (const SBox &b, const char *label)
{
    if (!mm.big)
        return;
    fillSBox (b, RA8875_WHITE);
    menuSelectFont();
    tft.setTextColor (RA8875_BLACK);
    uint16_t w = getTextWidth (label);
    tft.setCursor (b.x + (b.w > w ? (b.w - w)/2 : MENU_BDX), b.y + MENU_BDROP);
    tft.print (label);
    tft.setTextColor (MENU_FGC);
    if (boxesOverlap (b, map_b))
        tft.drawPR();
    wdDelay (MENU_PRESS_MS);
}

/* draw text and optionally the label and/or cursor for the given MenuItem in the given box.
 * N.B. mi is assumed to be of type MENU_TEXT.
 */
static void drawMenuText (const MenuItem &mi, const SBox &pb, bool draw_label, bool draw_cursor)
{
    // require
    if (mi.type != MENU_TEXT)
        fatalError ("drawMenuText not %d: %d", (int)MENU_TEXT, (int)mi.type);

    // handy
    MenuText *tfp = mi.textf;
    const size_t t_len = strlen(tfp->text);

    // draw fresh label if desired
    if (draw_label) {
        tft.fillRect (MENU_LX(pb), pb.y, MENU_LW(mi), pb.h, MENU_BGC);

        if (debugLevel (DEBUG_MENUS, 1))
            tft.drawRect (MENU_LX(pb), pb.y, MENU_LW(mi), pb.h, RA8875_GREEN);

        tft.setCursor (MENU_LX(pb), pb.y + MENU_BDROP);
        tft.print (tfp->label);
    }

    // erase all text, including cursor
    tft.fillRect (MENU_TX(pb,mi), pb.y, MENU_TW(pb,mi), pb.h, MENU_BGC);

    if (debugLevel (DEBUG_MENUS, 1)) {
        drawSBox (pb, RA8875_GREEN);
        tft.drawRect (MENU_TX(pb,mi), pb.y, MENU_TW(pb,mi), pb.h, RA8875_RED);
    }

    // check left end
    if (tfp->c_pos < tfp->w_pos)
        tfp->w_pos = tfp->c_pos;

    // check right end: insure cursor is both within the string and within the text window
    if (tfp->c_pos > t_len)
        tfp->c_pos = t_len;
    int t_n;
    uint16_t cur_w = mm.big ? getTextWidth ("n") : MENU_FW;     // cursor cell width
    if (mm.big) {
        // proportional font: slide the window right until text up to and including the cursor cell fits
        while (tfp->w_pos < tfp->c_pos
                    && menuTextW (tfp->text + tfp->w_pos, tfp->c_pos - tfp->w_pos) + cur_w > MENU_TW(pb,mi))
            tfp->w_pos++;
        t_n = menuTextFit (tfp->text + tfp->w_pos, MENU_TW(pb,mi));
    } else {
        t_n = MENU_TW(pb,mi)/MENU_FW;
        if (tfp->c_pos > tfp->w_pos + t_n - 1)
            tfp->w_pos = tfp->c_pos - t_n + 1;
    }

    // print starting at w_pos
    tft.setCursor (MENU_TX(pb,mi), pb.y + MENU_BDROP);
    tft.printf ("%.*s", t_n, tfp->text + tfp->w_pos);

    // draw cursor if desired (already erased above)
    if (draw_cursor) {
        uint16_t c_x, c_y;
        if (mm.big) {
            c_x = MENU_TX(pb,mi) + menuTextW (tfp->text + tfp->w_pos, tfp->c_pos - tfp->w_pos);
            c_y = pb.y + MENU_BDROP + MENU_CD + 1;              // MENU_BDROP is the baseline here
        } else {
            c_x = MENU_TX(pb,mi) + MENU_FW*(tfp->c_pos-tfp->w_pos);
            c_y = pb.y + pb.h - MENU_CD;
        }
        tft.drawLine (c_x, c_y, c_x + cur_w, c_y, MENU_FOCC);
    }
}

/* briefly show the given message over the given MENU_TEXT
 */
static void drawMenuTextMsg (const MenuItem &mi, const SBox &pb, const char *msg)
{
    // overlay the given msg
    tft.fillRect (MENU_TX(pb,mi), pb.y, MENU_TW(pb,mi), pb.h, MENU_BGC);
    tft.setCursor (MENU_TX(pb,mi), pb.y + MENU_BDROP);
    menuSelectFont();
    tft.setTextColor(MENU_ERRC);
    tft.print (msg);

    // delay then restore
    wdDelay (3000);
    tft.setTextColor (MENU_FGC);
    drawMenuText (mi, pb, false, true);

    // dont keep doing this
    drainTouch();
}

/* draw selector symbol and label for the given menu item in the given pick box.
 * kb_focus indicates this item has the keyboard focus.
 */
void menuDrawItem (const MenuItem &mi, const SBox &pb, bool draw_label, bool kb_focus)
{
    // N.B. updateClocks can change font!
    menuSelectFont();
    tft.setTextColor (MENU_FGC);

    // prepare a copy of the label without underscores if drawing
    char *no__copy = NULL;
    if (draw_label && mi.label) {       // label will be NULL for IGNORE and BLANK
        no__copy = strdup (mi.label);
        strncpySubChar (no__copy, mi.label, ' ', '_', strlen(mi.label)+1);      // len including EOS
    }

    // draw depending on type

    switch (mi.type) {

    case MENU_BLANK:    // fallthru
    case MENU_IGNORE:
        break;

    case MENU_LABEL:
        if (draw_label) {
            tft.setCursor (pb.x + MENU_IND(mi), pb.y + MENU_BDROP);
            tft.print (no__copy);
        }
        drawSBox (pb, kb_focus ? MENU_FOCC : MENU_BGC);
        break;

    case MENU_0OFN:     // fallthru
    case MENU_01OFN:    // fallthru
    case MENU_1OFN:
        if (mi.type == MENU_1OFN && mi.submenu) {
            // outline down-pointing triangle (U+25BD look-alike) instead of the round radio
            // dot: this row navigates into another menu rather than making a final choice,
            // so it needs a visibly different indicator than a plain single-pick list item.
            uint16_t tx0 = pb.x + MENU_IND(mi), ty0 = pb.y + (MENU_RH-MENU_IS)/2;
            uint16_t tx1 = tx0 + MENU_IS,    ty1 = ty0;
            uint16_t tx2 = tx0 + MENU_IS/2,  ty2 = ty0 + MENU_IS;
            if (mi.set)
                tft.fillTriangle (tx0, ty0, tx1, ty1, tx2, ty2, MENU_FGC);
            else {
                tft.fillTriangle (tx0, ty0, tx1, ty1, tx2, ty2, MENU_BGC);
                tft.drawTriangle (tx0, ty0, tx1, ty1, tx2, ty2, MENU_FGC);
            }
        } else if (mi.set)
            tft.fillCircle (pb.x + MENU_IND(mi) + MENU_IS/2, pb.y + MENU_RH/2, MENU_IS/2, MENU_FGC);
        else {
            tft.fillCircle (pb.x + MENU_IND(mi) + MENU_IS/2, pb.y + MENU_RH/2, MENU_IS/2, MENU_BGC);
            tft.drawCircle (pb.x + MENU_IND(mi) + MENU_IS/2, pb.y + MENU_RH/2, MENU_IS/2, MENU_FGC);
        }
        if (draw_label) {
            menuPrintLabel (mi, pb.x + MENU_IND(mi) + MENU_IS + MENU_IS/2, pb.y + MENU_BDROP, no__copy);
        }
        drawSBox (pb, kb_focus ? MENU_FOCC : MENU_BGC);
        break;

    case MENU_AL1OFN:   // fallthru
    case MENU_TOGGLE:
        if (mi.set)
            tft.fillRect (pb.x + MENU_IND(mi), pb.y + (MENU_RH-MENU_IS)/2, MENU_IS, MENU_IS, MENU_FGC);
        else {
            tft.fillRect (pb.x + MENU_IND(mi), pb.y + (MENU_RH-MENU_IS)/2, MENU_IS, MENU_IS, MENU_BGC);
            tft.drawRect (pb.x + MENU_IND(mi), pb.y + (MENU_RH-MENU_IS)/2, MENU_IS, MENU_IS, MENU_FGC);
        }
        if (draw_label) {
            menuPrintLabel (mi, pb.x + MENU_IND(mi) + MENU_IS + MENU_IS/2, pb.y + MENU_BDROP, no__copy);
        }
        drawSBox (pb, kb_focus ? MENU_FOCC : MENU_BGC);
        break;

    case MENU_TEXT:
        // this type is complex enough deserves its own drawing code
        drawMenuText (mi, pb, draw_label, kb_focus);
        break;
    }

    // clean up
    free ((void*)no__copy);

    if (debugLevel (DEBUG_MENUS, 1))
        drawSBox (pb, RA8875_RED);

    // draw now if menu is over map_b
    if (!draw_label && boxesOverlap (pb, map_b))
        tft.drawPR();
}

/* count how many items in the same group and type as ii are set
 */
static int menuCountItemsSet (MenuInfo &menu, int ii)
{
    MenuItem &menu_ii = menu.items[ii];
    int n_set = 0;

    for (int i = 0; i < menu.n_items; i++) {
        if (menu.items[i].type == MENU_IGNORE)
            continue;
        if (menu.items[i].type != menu_ii.type)
            continue;
        if (menu.items[i].group != menu_ii.group)
            continue;
        if (menu.items[i].set)
            n_set++;
    }

    return (n_set);
}

/* turn off MENU_TEXT and all items that are in the same group and type as item ii.
 */
static void menuItemsAllOff (MenuInfo &menu, SBox *pick_boxes, int ii)
{
    MenuItem &menu_ii = menu.items[ii];

    for (int i = 0; i < menu.n_items; i++) {
        MenuItem &mi = menu.items[i];
        if (mi.type != MENU_IGNORE && mi.set
                && (mi.type == MENU_TEXT || (mi.type == menu_ii.type && mi.group == menu_ii.group))) {
            mi.set = false;
            menuDrawItem (mi, pick_boxes[i], false, false);
        }
    }
}



/* draw (or redraw) the optional footer status line, if menu.footer_text is set. Recomputes
 * its own layout position fresh each call (cheap: just a loop over menu.items[]) rather than
 * needing n_tblrows/n_mt threaded in from runMenu()'s own computation of those, so this can
 * be called after every toggle, not just once at initial draw.
 *
 * Two modes, selected by menu.footer_live_count:
 *   false (default) -- print footer_text exactly as given. Original, unchanged behavior;
 *     right for a footer describing something other than this menu's own items (eg the
 *     pane-choice category picker in plotmgmnt.cpp, whose footer reports a running total
 *     over a master array that lives outside this particular runMenu() call entirely).
 *   true -- treat footer_text as a label prefix and append a live "(selected/total)" count
 *     computed over this menu's own MENU_TOGGLE/MENU_AL1OFN/MENU_0OFN/MENU_01OFN/MENU_1OFN
 *     items (MENU_LABEL/MENU_BLANK/MENU_IGNORE/MENU_TEXT don't have a meaningful .set concept
 *     and don't count toward either number). Right for a footer describing this menu's own
 *     checklist, eg the pane-choice per-category sub-menu.
 */
static void drawMenuFooter (MenuInfo &menu)
{
    if (!menu.footer_text)
        return;

    // recompute table-row layout fresh -- same logic runMenu() used to size the box,
    // needed here too so the footer lands on the right row regardless of who's calling
    int n_table = 0, n_mt = 0;
    for (int i = 0; i < menu.n_items; i++) {
        MenuFieldType t = menu.items[i].type;
        if (t == MENU_IGNORE)
            continue;
        if (t == MENU_TEXT)
            n_mt++;
        else
            n_table++;
    }
    int n_tblrows = mm.big ? mm.tblrows : (n_table + menu.n_cols - 1)/menu.n_cols;

    char buf[64];
    if (menu.footer_live_count) {
        int selected = 0, total = 0;
        for (int i = 0; i < menu.n_items; i++) {
            MenuFieldType t = menu.items[i].type;
            if (t == MENU_TOGGLE || t == MENU_AL1OFN || t == MENU_0OFN
                        || t == MENU_01OFN || t == MENU_1OFN) {
                total++;
                if (menu.items[i].set)
                    selected++;
            }
        }
        snprintf (buf, sizeof(buf), "%s (%d/%d)", menu.footer_text, selected, total);
    } else {
        snprintf (buf, sizeof(buf), "%s", menu.footer_text);
    }

    uint16_t fy = menu.menu_b.y + MENU_TBM + (n_tblrows + n_mt)*MENU_RH;
    // inset 1px each side -- drawSBox(menu.menu_b,...) draws a 1px outline right at these
    // same x/x+w edges; without the inset this fill overwrites that outline at the footer's
    // row specifically, erasing the box border there until something else happens to redraw it
    SBox fbox = {(uint16_t)(menu.menu_b.x+1), fy, (uint16_t)(menu.menu_b.w-2), (uint16_t)MENU_RH};
    fillSBox (fbox, MENU_BGC);         // erase whatever was there before -- the new count
                                        // may be shorter than the old one, would otherwise
                                        // leave stale trailing characters behind
    menuSelectFont();
    tft.setTextColor (menu.footer_color ? menu.footer_color : MENU_FGC);
    tft.setCursor (fbox.x + MENU_RM, fy + MENU_BDROP);
    tft.print (buf);
    tft.setTextColor (MENU_FGC);       // restore default for whatever draws next
}

/* return index of the item that is the "parent" of item child_i, or -1 if none.
 * A parent is the nearest preceding item with a smaller indent. Only an active item
 * (see MENU_ACTIVE) can really be a parent, but a MENU_LABEL with a smaller indent is a
 * section header that ENDS the search: items beneath it belong to that header, not to
 * some active item that happens to sit above the header. Without this, a menu such as the
 * satellite menu (radio "Show DX Info here", then a name label, then indented children)
 * would treat "Show DX Info here" as the parent of every child and force it selected
 * whenever any child was tapped.
 * MENU_IGNORE and MENU_BLANK entries are not displayed as rows with meaning so are skipped.
 * Menus whose indents are purely visual set MenuInfo.no_parent to opt out of this entirely.
 */
static int menuParentIndex (const MenuInfo &menu, int child_i)
{
    // caller says indent is only cosmetic in this menu
    if (menu.no_parent)
        return (-1);

    for (int j = child_i - 1; j >= 0; j--) {
        const MenuItem &mj = menu.items[j];
        if (mj.type == MENU_IGNORE || mj.type == MENU_BLANK)
            continue;
        if (mj.indent < menu.items[child_i].indent)
            return (MENU_ACTIVE(mj.type) ? j : -1);
    }
    return (-1);
}

/* engage an action at the specified pick index.
 * kb_focus indicates whether to highlight the new focus item for keyboard navigation.
 */
static void updateMenu (MenuInfo &menu, SBox *pick_boxes, int pick_i, bool kb_focus)
{
    SBox &pb = pick_boxes[pick_i];
    MenuItem &mi = menu.items[pick_i];

    switch (mi.type) {
    case MENU_LABEL:        // fallthru
    case MENU_BLANK:        // fallthru
    case MENU_IGNORE:
        break;

    case MENU_1OFN:
        if (!mi.set) {
            menuItemsAllOff (menu, pick_boxes, pick_i);
            mi.set = true;
            menuDrawItem (mi, pb, false, kb_focus);
        }
        break;

    case MENU_01OFN:
        // turn off if set, else turn this one on and all others in this group off
        if (mi.set) {
            mi.set = false;
            menuDrawItem (mi, pb, false, kb_focus);
        } else {
            menuItemsAllOff (menu, pick_boxes, pick_i);
            mi.set = true;
            menuDrawItem (mi, pb, false, kb_focus);
        }
        break;

    case MENU_AL1OFN:
        // allow toggle, but Ok is disabled if none are set
        mi.set = !mi.set;
        menuDrawItem (mi, pb, false, kb_focus);
        break;

    case MENU_0OFN:     // fallthru
    case MENU_TOGGLE:
        // unconditional toggle
        mi.set = !mi.set;
        menuDrawItem (mi, pb, false, kb_focus);
        break;

    case MENU_TEXT:
        menuDrawItem (mi, pb, true, kb_focus);
        break;
    }

    // if this item has an active parent, ensure parent is set
    if (MENU_ACTIVE(mi.type)) {
        int child_i = pick_i;
        while (child_i >= 0) {
            int parent_i = menuParentIndex (menu, child_i);
            if (parent_i >= 0 && !menu.items[parent_i].set) {
                if (menu.items[parent_i].type == MENU_1OFN || menu.items[parent_i].type == MENU_01OFN) {
                    menuItemsAllOff (menu, pick_boxes, parent_i);
                    menu.items[parent_i].set = true;
                    menuDrawItem (menu.items[parent_i], pick_boxes[parent_i], false, false);
                } else if (menu.items[parent_i].type == MENU_TOGGLE || menu.items[parent_i].type == MENU_AL1OFN) {
                    menu.items[parent_i].set = true;
                    menuDrawItem (menu.items[parent_i], pick_boxes[parent_i], false, false);
                }
            }
            child_i = parent_i;
        }
    }

    // live footer redraw, if this menu wants one -- cheap no-op otherwise (footer_text NULL)
    drawMenuFooter (menu);
}


/* move to a different field depending on arrow keyin kb_char.
 * m_index is index of current menu item, return new item.
 */
static int kbNavigation (MenuInfo &menu, SBox *pick_boxes, int m_index, const char kb_char)
{

    // prep search state
    SBox &pm = pick_boxes[m_index];
    int mind = 100000;
    int candidate = -1;

    // search in desired direction
    switch (kb_char) {

    case CHAR_LEFT:
        // next field left closest in y, if any
        for (int i = 1; i <= menu.n_items; i++) {
            int ii = (m_index + i) % menu.n_items;
            MenuItem &mii = menu.items[ii];
            SBox &pii = pick_boxes[ii];
            int d = abs ((int)pii.x - (int)pm.x) + abs ((int)pii.y - (int)pm.y);
            if (MENU_ACTIVE(mii.type) && pii.x < pm.x && d < mind) {
                candidate = ii;
                mind = d;
            }
        }
        if (candidate >= 0) {
            // erase current, draw new
            menuDrawItem (menu.items[m_index], pick_boxes[m_index], false, false);
            menuDrawItem (menu.items[candidate], pick_boxes[candidate], false, true);
            m_index = candidate;
        }
        break;

    case CHAR_DOWN:
        // next field down closest to x, if any
        for (int i = 1; i <= menu.n_items; i++) {
            int ii = (m_index + i) % menu.n_items;
            MenuItem &mii = menu.items[ii];
            SBox &pii = pick_boxes[ii];
            int d = abs ((int)pii.x - (int)pm.x) + abs ((int)pii.y - (int)pm.y);
            if (MENU_ACTIVE(mii.type) && pii.y > pm.y && d < mind) {
                candidate = ii;
                mind = d;
            }
        }
        if (candidate >= 0) {
            // erase current, draw new
            menuDrawItem (menu.items[m_index], pick_boxes[m_index], false, false);
            menuDrawItem (menu.items[candidate], pick_boxes[candidate], false, true);
            m_index = candidate;
        }
        break;

    case CHAR_UP:
        // next field up closest to x, if any
        for (int i = 1; i <= menu.n_items; i++) {
            int ii = (m_index + i) % menu.n_items;
            MenuItem &mii = menu.items[ii];
            SBox &pii = pick_boxes[ii];
            uint16_t d = abs ((int)pii.x - (int)pm.x) + abs ((int)pii.y - (int)pm.y);
            if (MENU_ACTIVE(mii.type) && pii.y < pm.y && d < mind) {
                candidate = ii;
                mind = d;
            }
        }
        if (candidate >= 0) {
            // erase current, draw new
            menuDrawItem (menu.items[m_index], pick_boxes[m_index], false, false);
            menuDrawItem (menu.items[candidate], pick_boxes[candidate], false, true);
            m_index = candidate;
        }
        break;

    case CHAR_RIGHT:
        // next field right closest in y, if any
        for (int i = 1; i <= menu.n_items; i++) {
            int ii = (m_index + i) % menu.n_items;
            MenuItem &mii = menu.items[ii];
            SBox &pii = pick_boxes[ii];
            int d = abs ((int)pii.x - (int)pm.x) + abs ((int)pii.y - (int)pm.y);
            if (MENU_ACTIVE(mii.type) && pii.x > pm.x && d < mind) {
                candidate = ii;
                mind = d;
            }
        }
        if (candidate >= 0) {
            // erase current, draw new
            menuDrawItem (menu.items[m_index], pick_boxes[m_index], false, false);
            menuDrawItem (menu.items[candidate], pick_boxes[candidate], false, true);
            m_index = candidate;
        }
        break;

    case CHAR_SPACE:
        // activate this location
        updateMenu (menu, pick_boxes, m_index, true);
        break;

    default:
        break;
    }

    return (m_index);
}

/* given a MENU_TEXT text field index textf_i perform the editing actions of the given character.
 * if char is up or down arrow, defer to kbNavigation and return its index, else return the same index.
 */
static int textFieldEdit (MenuInfo &menu, SBox *pick_boxes, int textf_i, const char kb_char)
{
    // handy
    MenuItem &mi = menu.items[textf_i];
    if (mi.type != MENU_TEXT)
        fatalError ("textFieldEdit called with type %d", (int)mi.type);
    SBox &pb = pick_boxes[textf_i];
    MenuText *tfp = mi.textf;
    size_t t_len = strlen (tfp->text);

    if (debugLevel (DEBUG_MENUS, 2))
        printf ("TFE l= %2d c= %2d w= %2d %2d='%-*s' ... ",  MENU_TW(pb,mi)/MENU_FW, tfp->c_pos, tfp->w_pos,
                                (int)t_len, (int)tfp->t_mem, tfp->text);

    switch (kb_char) {
    case CHAR_UP:
    case CHAR_DOWN:
        return (kbNavigation (menu, pick_boxes, textf_i, kb_char));

    case CHAR_LEFT:
        if (debugLevel (DEBUG_MENUS, 2))
            printf (" LEFT ");
        if (tfp->c_pos > 0) {
            tfp->c_pos -= 1;
            menuDrawItem (mi, pb, false, true);
        }
        break;

    case CHAR_RIGHT:
        if (debugLevel (DEBUG_MENUS, 2))
            printf (" RIGT ");
        tfp->c_pos += 1;
        menuDrawItem (mi, pb, false, true);
        break;

    case CHAR_BS:
    case CHAR_DEL:
        if (debugLevel (DEBUG_MENUS, 2))
            printf (" DEL  ");
        // delete char left of cursor, if any
        if (tfp->c_pos > 0) {
            memmove (&tfp->text[tfp->c_pos-1], &tfp->text[tfp->c_pos], t_len - tfp->c_pos + 1);  // w/EOS
            tfp->c_pos -= 1;
            menuDrawItem (mi, pb, false, true);
        }
        break;

    default:
        // insert kb_char at cursor pos if printable and more room left
        if (isprint(kb_char)) {
            if (t_len < tfp->t_mem-1) {
                if (debugLevel (DEBUG_MENUS, 2))
                    printf (" IN %c ", kb_char);
                memmove (&tfp->text[tfp->c_pos+1], &tfp->text[tfp->c_pos], t_len - tfp->c_pos + 1); // w/EOS
                tfp->text[tfp->c_pos] = tfp->to_upper ? toupper(kb_char) : kb_char;
                tfp->c_pos += 1;
                menuDrawItem (mi, pb, false, true);
            } else {
                if (debugLevel (DEBUG_MENUS, 2))
                    printf (" FULL ");
                drawMenuTextMsg (mi, pb, "full");
            }
        }
        break;
    }

    // final check
    t_len = strlen (tfp->text);
    if (t_len > tfp->t_mem - 1)
        fatalError ("textFieldEdit t_len %d > t_mem-1 %d", (int)t_len, (int)tfp->t_mem-1);

    if (debugLevel (DEBUG_MENUS, 2))
        printf ("  %2d %2d %2d='%-*s'\n", tfp->c_pos, tfp->w_pos, (int)strlen(tfp->text),
                                (int)tfp->t_mem, tfp->text);

    return (textf_i);
}

/* update menu from the given tap.
 * m_index is index of current menu item, return new item or same if tap not in any item.
 */
static int tapNavigation (MenuInfo &menu, SBox *pick_boxes, int m_index, const SCoord &tap)
{
    for (int i = 0; i < menu.n_items; i++) {

        MenuItem &mi = menu.items[i];
        SBox &pb = pick_boxes[i];

        if (mi.type != MENU_IGNORE && inBox (tap, pb)) {

            if (mi.type == MENU_TEXT) {

                // tap could be in either the label or text areas
                MenuText *tfp = mi.textf;

                // get start of text area -- N.B. must match menuDrawItem() position
                uint16_t text_x = MENU_TX(pb,mi);

                if (tap.x < text_x && tfp->label_fp) {
                    // call label updater, if any
                    (*tfp->label_fp) (tfp);
                } else if (tfp->t_mem > 1) {
                    // tap in text area -> prompt with modal virtual keyboard
                    char title[100];
                    char prompt[100];
                    if (mi.label && strlen(mi.label) > 0) {
                        char clean_lbl[80];
                        quietStrncpy (clean_lbl, mi.label, sizeof(clean_lbl));
                        int cl = strlen(clean_lbl);
                        while (cl > 0 && (clean_lbl[cl-1] == ':' || clean_lbl[cl-1] == ' '))
                            clean_lbl[--cl] = '\0';
                        snprintf (title, sizeof(title), "Edit %s", clean_lbl);
                        snprintf (prompt, sizeof(prompt), "Enter %s:", clean_lbl);
                    } else {
                        strcpy (title, "Edit Text");
                        strcpy (prompt, "Enter text:");
                    }

                    if (askModalText (title, prompt, tfp->text, tfp->t_mem, tfp->to_upper)) {
                        tfp->c_pos = strlen(tfp->text);
                    }
                }
            }

            // erase current location
            menuDrawItem (menu.items[m_index], pick_boxes[m_index], false, false);

            // implement each type of behavior
            updateMenu (menu, pick_boxes, i, mi.type == MENU_TEXT);

            // tap found
            return (i);
        }
    }

    return (m_index);
}

/* return whether the menu is in a valid state to be closed with Ok.
 * Currently this means all groups that include at least one MENU_AL1OFN have at least one item set.
 */
static bool menuStateOk (MenuInfo &menu)
{
    if (menu.ok_check && !menu.ok_check (&menu))
        return (false);

    // check each group that contains at least one MENU_AL1OFN
    for (int i = 0; i < menu.n_items; i++) {
        if (menu.items[i].type == MENU_AL1OFN) {

            // only mandatory if parent item is set, if any
            int parent_i = menuParentIndex (menu, i);
            if (parent_i >= 0 && !menu.items[parent_i].set)
                continue;

            if (menuCountItemsSet (menu, i) == 0)
                return (false);
        }
    }
    return (true);
}

static const SBox *active_menu_box;

/* return whether the currently active menu overlaps the given box
 */
bool menuOverlaps (const SBox &box)
{
    return active_menu_box != nullptr && boxesOverlap (*active_menu_box, box);
}

/* note that a popup drawn without runMenu() now covers box, so menuOverlaps() sees it, eg the live web
 * connection counter is not drawn over it. call again with the returned box when the popup closes.
 */
const SBox *menuCoverBox (const SBox *box)
{
    const SBox *prev = active_menu_box;
    active_menu_box = box;
    return (prev);
}

/* operate the given menu until ok, cancel or timeout.
 * caller passes a box we use for ok so they can use it later with menuRedrawOk if needed.
 * return true if op clicked ok or CR/NL else false for all other cases.
 * N.B. menu.menu_b.x/y are required but we may adjust to prevent edge spill.
 * N.B. incoming menu.menu_b.w is only grown to fit; thus calling with 0 will shrink wrap.
 * N.B. incoming menu.menu_b.h is ignored, we always shrink wrap h.
 * N.B. menu box is restored before returning.
 * N.B. all MENU_TEXT, if any, must be last
 */
bool runMenu (MenuInfo &menu)
{
    // font
    selectFontStyle (LIGHT_FONT, FAST_FONT);
    tft.setTextColor (MENU_FGC);

    // find number of non-ignore items and find widest item
    int n_table = 0;                                    // n menu.items not including MENU_TEXT
    int n_mt = 0;                                       // n MENU_TEXT
    int widest = 0;                                     // widest item, not including MENU_TEXT
    for (int i = 0; i < menu.n_items; i++) {
        MenuItem &mi = menu.items[i];
        if (mi.type == MENU_IGNORE)
            continue;
        if (mi.type == MENU_TEXT) {
            // enforce being at the bottom -- width is always full width
            if (i < menu.n_items-1) {
                MenuFieldType next_mft = menu.items[i+1].type;
                if (next_mft != MENU_TEXT && next_mft != MENU_IGNORE)
                fatalError ("all MENU_TEXT must be last");
            }
            n_mt++;
        } else {
            // set width in accord with how menuDrawItem() draws the item
            int w = mi.label ? getTextWidth(mi.label) + MENU_IND(mi) + 3*MENU_IS/2 : 0;
            if (w > widest)
                widest = w;
            n_table++;                                  // MENU_TEXT is not part of table
        }
    }

    // restore the caller's MenuInfo and the normal metrics on every way out of here if we go big
    struct BigGuard {
        MenuInfo &m;
        SBox saved_b;
        int saved_ncols;
        bool saved_fit;
        bool big;
        BigGuard (MenuInfo &mi) : m(mi), saved_b(mi.menu_b), saved_ncols(mi.n_cols), saved_fit(mi.fit_cols), big(false) {}
        ~BigGuard() {
            if (big) {
                m.menu_b = saved_b;
                m.n_cols = saved_ncols;
                m.fit_cols = saved_fit;
            }
            mm = mm_normal;
        }
    } big_guard (menu);

    // Big dialog: if enabled, use the SMALL_FONT with tall rows across the full width, as many columns
    // as needed to fit the height, then a full width row for each MENU_TEXT. Any menu that would not fit,
    // even at the minimum row height, stays normal.
    if (bigDialogs() && n_table > 0) {

        const int W = tft.width();
        const int H = tft.height();
        const int n_foot = menu.footer_text ? 1 : 0;

        // measure with the big font
        mm = mm_big;
        menuSelectFont();
        int bw = 0;
        for (int i = 0; i < menu.n_items; i++) {
            MenuItem &mi = menu.items[i];
            if (mi.type == MENU_IGNORE)
                continue;
            int w = mi.label ? getTextWidth(mi.label) + MENU_IND(mi) + 3*MENU_IS/2 : 0;
            if (mi.label && menu.label_bgs)
                w += 3;
            if (w > bw)
                bw = w;
        }

        // rows available for the table, leaving room for margins, footer and the ok/cancel row, and
        // 2 pixels of slack so runMenu() never thinks the box spills off the screen.
        int max_rows = (H - 2 - 2*mm.tbm - mm.bg)/mm.rh - 1 - n_foot - n_mt;

        // most columns that fit across the screen
        int max_cols = (W - 3 - mm.rm)/(bw > 0 ? bw : 1);
        if (max_cols > MENU_MAXBIGCOLS)
            max_cols = MENU_MAXBIGCOLS;

        // which table cells are section labels
        StackMalloc lbl_mem (n_table + 1);
        bool *is_label = (bool *) lbl_mem.getMem();
        int cell = 0;
        for (int i = 0; i < menu.n_items; i++) {
            if (menu.items[i].type != MENU_IGNORE && menu.items[i].type != MENU_TEXT)
                is_label[cell++] = (menu.items[i].type == MENU_LABEL);
        }
        is_label[cell] = false;

        // lay out the columns:
        //   1. if the caller wants a grid then keep its column count if the rows fit, else
        //   2. try packing into the fewest rows that fit, breaking at section labels, else
        //   3. fill evenly.
        int rows = 0, nc = 0;
        // a caller's own grid keeps labels beside their items, so its rows may shrink to just clear the font
        int grid_max_rows = (H - 2 - 2*mm.tbm - mm.bg)/(MENU_BIG_HGT + 2) - 1 - n_foot - n_mt;

        if (max_rows > 0 && max_cols > 0) {
            if (menu.n_cols > 1 && menu.n_cols <= max_cols && (n_table + menu.n_cols - 1)/menu.n_cols <= grid_max_rows) {
                nc = menu.n_cols;
                rows = (n_table + nc - 1)/nc;
                for (int c = 0; c < nc; c++)
                    mm.col_first[c] = c*rows;
            } else {
                // fewest rows that does not split a section, else fewest rows that fits at all
                for (int pass = 0; pass < 2 && nc == 0; pass++) {
                    for (int R = (n_table + max_cols - 1)/max_cols; R <= max_rows && nc == 0; R++) {
                        bool split;
                        nc = menuPackCols (is_label, n_table, R, max_cols, mm.col_first, &rows, &split);
                        if (nc > 0 && pass == 0 && split)
                            nc = 0;
                    }
                }
                if (nc == 0 && (n_table + max_cols - 1)/max_cols <= max_rows) {
                    nc = max_cols;
                    rows = (n_table + nc - 1)/nc;
                    for (int c = 0; c < nc; c++)
                        mm.col_first[c] = c*rows;
                }
            }
        }

        if (nc > 0 && rows <= (nc == menu.n_cols ? grid_max_rows : max_rows)) {

            // stretch rows to use the height, within limits, and center the text in each
            int rh = (H - 2 - 2*mm.tbm - mm.bg)/(rows + n_foot + n_mt + 1);
            if (rh > MENU_BIG_RH_MAX)
                rh = MENU_BIG_RH_MAX;
            mm.rh = rh;
            mm.bdrop = (rh - MENU_BIG_HGT)/2 + MENU_BIG_ASC;
            mm.tblrows = rows;
            mm.ncols = nc;

            // full width, columns of equal width; y is centered once the height is known
            menu.menu_b.x = 1;
            menu.menu_b.w = W - 3;
            menu.n_cols = nc;
            menu.fit_cols = false;
            widest = bw;
            big_guard.big = true;

        } else {

            // does not fit, go back to normal
            mm = mm_normal;
            menuSelectFont();
        }
    }

    // number of rows in each table column
    int n_tblrows = mm.big ? mm.tblrows : (n_table + menu.n_cols - 1)/menu.n_cols;

    // if fitting columns individually, find each column's own widest item, and where each starts.
    // N.B. must agree with how items are assigned to table cells further below.
    #define MENU_MAXFITCOLS 8
    bool fit = menu.fit_cols && menu.n_cols <= MENU_MAXFITCOLS;
    uint16_t col_ws[MENU_MAXFITCOLS] = {0};             // width of each column, if fit
    uint16_t col_xs[MENU_MAXFITCOLS] = {0};             // offset of each column from menu_b.x+1, if fit
    uint16_t fit_total = 0;
    if (fit) {
        int tc = 0;
        for (int i = 0; i < menu.n_items; i++) {
            MenuItem &mi = menu.items[i];
            if (mi.type == MENU_IGNORE || mi.type == MENU_TEXT)
                continue;
            int w = mi.label ? getTextWidth(mi.label) + MENU_IND(mi) + 3*MENU_IS/2 : 0;
            if (mi.label && menu.label_bgs)
                w += 3;                                 // room for the colored background around the text
            int c = tc/n_tblrows;
            if (c < menu.n_cols && w > col_ws[c])
                col_ws[c] = w;
            tc++;
        }
        for (int c = 0; c < menu.n_cols; c++) {
            col_xs[c] = fit_total;
            fit_total += col_ws[c];
        }
    }

    // one more row if there's a footer status line -- 0 for every caller that doesn't set one
    int n_footer = menu.footer_text ? 1 : 0;

    // set menu height, +1 for each MENU_TEXT, +1 for an optional footer, +1 for ok/cancel
    menu.menu_b.h = MENU_TBM + (n_tblrows + n_mt + n_footer + 1)*MENU_RH + MENU_TBM + MENU_BG;
    if (big_guard.big)
        menu.menu_b.y = (tft.height() - menu.menu_b.h)/2;

    // set ok button size, don't know position yet
    uint16_t min_ok_w = getTextWidth (ok_label) + MENU_BDX*2;
    menu.ok_b.h = MENU_RH;

    // create cancel button, set size but don't know position yet
    SBox cancel_b;
    uint16_t min_cancel_w = getTextWidth (cancel_label) + MENU_BDX*2;
    cancel_b.h = MENU_RH;

    // width is duplicated for each column plus add a bit of right margin
    uint16_t min_menu_w = (fit ? fit_total : widest * menu.n_cols) + MENU_RM;
    if (menu.menu_b.w < min_menu_w) {
        // growing a fitted menu: keep the right edge where the caller put it and grow leftward
        // instead, so a popup sized to fit a pane doesn't spill into the neighbor on its right
        if (fit) {
            uint16_t grow = min_menu_w - menu.menu_b.w;
            menu.menu_b.x = menu.menu_b.x > grow ? menu.menu_b.x - grow : 0;
        }
        menu.menu_b.w = min_menu_w;
    }

    // insure menu width accommodates ok and/or cancel buttons
    if (menu.cancel == M_NOCANCEL) {
        if (menu.menu_b.w < MENU_BB + min_ok_w + MENU_BB)
            menu.menu_b.w = MENU_BB + min_ok_w + MENU_BB;
    } else {
        uint16_t min_btn_w = min_cancel_w > min_ok_w ? min_cancel_w : min_ok_w;
        if (menu.menu_b.w < 2 * min_btn_w + 3 * MENU_BB)
            menu.menu_b.w = 2 * min_btn_w + 3 * MENU_BB;
    }


    // now we know the size of menu_b

    // reposition box if needed to avoid spillage
    if (menu.menu_b.x + menu.menu_b.w >= tft.width())
        menu.menu_b.x = tft.width() - menu.menu_b.w - 1;
    if (menu.menu_b.y + menu.menu_b.h >= tft.height())
        menu.menu_b.y = tft.height() - menu.menu_b.h - 1;

    // now we can set ok and cancel button positions within the menu box
    if (menu.cancel == M_NOCANCEL) {
        menu.ok_b.w = menu.menu_b.w - 2*MENU_BB;
        menu.ok_b.x = menu.menu_b.x + MENU_BB;
        menu.ok_b.y = menu.menu_b.y + menu.menu_b.h - MENU_TBM - menu.ok_b.h;
        cancel_b.x = 0;
        cancel_b.y = 0;
        cancel_b.w = 0;
        cancel_b.h = 0;
    } else {
        uint16_t btn_w = (menu.menu_b.w - 3*MENU_BB)/2;
        menu.ok_b.w = btn_w;
        menu.ok_b.x = menu.menu_b.x + MENU_BB;
        menu.ok_b.y = menu.menu_b.y + menu.menu_b.h - MENU_TBM - menu.ok_b.h;
        cancel_b.w = btn_w;
        cancel_b.x = menu.ok_b.x + btn_w + MENU_BB;
        cancel_b.y = menu.ok_b.y;
    }

    // menu_b is now properly positioned
    const SBox *prev_menu_box = active_menu_box;
    active_menu_box = &menu.menu_b;
    const MenuInfo *prev_label_menu = label_menu;
    label_menu = &menu;

    // capture what we are about to clobber
    uint8_t *backing_store;
    if (!tft.getBackingStore (backing_store, menu.menu_b.x, menu.menu_b.y, menu.menu_b.w, menu.menu_b.h))
        fatalError ("failed to capture pixels beneath %d x %d menu", menu.menu_b.w, menu.menu_b.h);

    // can now prepare new menu box
    fillSBox (menu.menu_b, MENU_BGC);
    drawSBox (menu.menu_b, MENU_FGC);

    // display ok/cancel buttons
    fillSBox (menu.ok_b, MENU_BGC);
    drawSBox (menu.ok_b, MENU_FGC);
    uint16_t ok_txt_w = getTextWidth (ok_label);
    uint16_t ok_tx = menu.ok_b.x + (menu.ok_b.w > ok_txt_w ? (menu.ok_b.w - ok_txt_w)/2 : MENU_BDX);
    tft.setCursor (ok_tx, menu.ok_b.y + MENU_BDROP);
    tft.print (ok_label);
    if (menu.cancel == M_CANCELOK) {
        fillSBox (cancel_b, MENU_BGC);
        drawSBox (cancel_b, MENU_FGC);
        uint16_t cancel_txt_w = getTextWidth (cancel_label);
        uint16_t cancel_tx = cancel_b.x + (cancel_b.w > cancel_txt_w ? (cancel_b.w - cancel_txt_w)/2 : MENU_BDX);
        tft.setCursor (cancel_tx, cancel_b.y + MENU_BDROP);
        tft.print (cancel_label);
    }

    // display each table item in its own "pick box", all MENU_TEXT will be last and not within table proper
    StackMalloc pbox_mem(menu.n_items*sizeof(SBox));
    SBox *pick_boxes = (SBox *) pbox_mem.getMem();
    uint16_t col_w = (menu.menu_b.w - MENU_RM)/menu.n_cols;
    int tblcell_i = 0;                  // table cell, only incremented for non-IGNORE/MENU_TEXT items
    int mt_i = 0;                       // separate index for MENU_TEXTs
    for (int i = 0; i < menu.n_items; i++) {

        MenuItem &mi = menu.items[i];
        SBox &pb = pick_boxes[i];

        // assign item next location and draw unless to be ignored
        if (mi.type == MENU_TEXT) {
            // N.B. this assumes all MENU_TEXT are full width below the table
            // N.B. see MENU_T* and MENU_L* macros
            pb.x = menu.menu_b.x + mi.indent;
            pb.y = menu.menu_b.y + MENU_TBM + (n_tblrows + mt_i)*MENU_RH;
            pb.w = menu.menu_b.w - (mi.indent + MENU_RM);
            pb.h = MENU_RH;
            menuDrawItem (mi, pb, true, false);
            mt_i++;
        } else if (mi.type != MENU_IGNORE) {
            int c, r;
            if (mm.big) {
                // columns can be uneven
                c = 0;
                while (c + 1 < (int)mm.ncols && tblcell_i >= (int)mm.col_first[c+1])
                    c++;
                r = tblcell_i - mm.col_first[c];
            } else {
                c = tblcell_i/n_tblrows;
                r = tblcell_i%n_tblrows;
            }
            pb.x = menu.menu_b.x + 1 + (fit && c < menu.n_cols ? col_xs[c] : c*col_w);
            pb.y = menu.menu_b.y + MENU_TBM + r*MENU_RH;
            pb.w = fit && c < menu.n_cols ? col_ws[c] : col_w;
            pb.h = MENU_RH;
            menuDrawItem (mi, pb, true, false);
            tblcell_i++;
        }
    }

    // optional footer status line -- see drawMenuFooter() for the two modes. Drawn here for
    // the initial paint; updateMenu() calls the same function again after every toggle so a
    // live-count footer stays current without needing to be part of the per-item redraw path.
    drawMenuFooter (menu);

    // immediate draw if menu is over map
    if (boxesOverlap (menu.menu_b, map_b))
        tft.drawPR();

    // initial Ok button state
    menuRedrawOk (menu.ok_b, menuStateOk(menu) ? MENU_OK_OK : MENU_OK_DISABLE);

    // set kb focus to first member of first active group, if any
    int focus_idx = -1;
    for (int i = 0; i < menu.n_items; i++) {
        if (MENU_ACTIVE(menu.items[i].type)) {
            focus_idx = i;
            break;
        }
    }

    // operations are severely restricted if there are no active menu items
    // N.B. code below will CRASH if focus < 0.
    bool is_active_menu = (focus_idx >= 0);

    // a big dialog covers the clocks so don't let them draw over it, but catch them up when we are done
    bool catch_up_clocks = big_guard.big && menu.update_clocks == UF_CLOCKSOK;

    UserInput ui = {
        menu.menu_b,
        UI_UFuncNone,
        UF_UNUSED,
        MENU_TIMEOUT,
        catch_up_clocks ? UF_NOCLOCKS : menu.update_clocks,
        {0, 0}, TT_NONE, '\0', false, false
    };

    // run
    bool ok = false;
    while (waitForUser (ui)) {

        // OK if check for Enter or tap in ok
        if (ui.kb_char == CHAR_CR || ui.kb_char == CHAR_NL || inBox (ui.tap, menu.ok_b)) {

            if (!menuStateOk (menu))
                continue;

            // done unless a text field reports an error
            ok = true;

            // must also check MenuText field test function if used
            for (int i = 0; ok && i < menu.n_items; i++) {
                if (menu.items[i].type == MENU_TEXT) {
                    MenuItem &mi = menu.items[i];
                    MenuText *tfp = mi.textf;
                    Message ynot;
                    if (tfp->text_fp && !(tfp->text_fp)(tfp, ynot)) {
                        SBox &pb = pick_boxes[i];
                        drawMenuTextMsg (mi, pb, ynot.get());
                        ok = false;
                    }
                }
            }

            // finished if still ok
            if (ok) {
                menuShowPressed (menu.ok_b, ok_label);
                break;
            }
        }

        if (menu.cancel == M_CANCELOK && inBox (ui.tap, cancel_b)) {
            menuShowPressed (cancel_b, cancel_label);
            break;
        }

        // finished w/o ok if type ESC or tap cancel box or tap anywhere outside the menu box
        if (ui.kb_char == CHAR_ESC                                                      // type ESC
                        || (menu.cancel == M_CANCELOK && inBox (ui.tap, cancel_b))      // tap cancel
                        || (ui.kb_char == CHAR_NONE && !inBox (ui.tap, menu.menu_b))    // tap outside
                    ) {
            break;
        }

        // check for kb or tap control
        if (is_active_menu) {
            if (ui.kb_char) {
                if (menu.items[focus_idx].type == MENU_TEXT)
                    focus_idx = textFieldEdit (menu, pick_boxes, focus_idx, ui.kb_char);
                else
                    focus_idx = kbNavigation (menu, pick_boxes, focus_idx, ui.kb_char);
            } else {
                focus_idx = tapNavigation (menu, pick_boxes, focus_idx, ui.tap);

                // opt-in: let a tap that selects a MENU_1OFN item act immediately, skipping
                // the separate Ok confirmation most menus require. inBox() check rules out a
                // tap that missed every item (tapNavigation() leaves focus_idx unchanged in
                // that case) coincidentally leaving focus_idx pointed at an item that was
                // already selected from an earlier tap -- without it, a stray tap on blank
                // space inside the menu could wrongly trigger an exit.
                if (menu.instant_1ofn && menu.items[focus_idx].type == MENU_1OFN
                            && menu.items[focus_idx].set
                            && inBox (ui.tap, pick_boxes[focus_idx])
                            && menuStateOk (menu)) {
                    ok = true;
                    break;
                }
            }

            // refresh Ok button state
            menuRedrawOk (menu.ok_b, menuStateOk(menu) ? MENU_OK_OK : MENU_OK_DISABLE);
        }
    }

    // done
    drainTouch();

    // restore contents
    if (!tft.setBackingStore (backing_store, menu.menu_b.x, menu.menu_b.y, menu.menu_b.w, menu.menu_b.h))
        fatalError ("mem pixel restore failed %d x %d", menu.menu_b.w, menu.menu_b.h);

    // If the menu was over the map, publish the restored pixels immediately.
    // On lazy redraw paths, otherwise the browser can still be looking at a dead menu.
    if (boxesOverlap (menu.menu_b, map_b))
        tft.drawPR();

    // restored pixels are as old as the menu was so redraw the clocks now
    if (catch_up_clocks)
        updateClocks (true);

    // record settings
    Serial.printf ("Menu result after %s:\n", ok ? "Ok" : "Cancel");
    for (int i = 0; i < menu.n_items; i++) {
        MenuItem &mi = menu.items[i];
        if (MENU_ACTIVE(mi.type))
            Serial.printf ("  %-15s g%d s%d\n", mi.label ? mi.label : "", mi.group, mi.set);
    }

    active_menu_box = prev_menu_box;
    label_menu = prev_label_menu;

    return (ok);
}

/* show a brief message in the given color in the given box, generally a box that had been used for a menu
 */
void menuMsg (const SBox &box, uint16_t color, const char *msg)
{
    uint8_t *backing_store;
    if (!tft.getBackingStore (backing_store, box.x, box.y, box.w, box.h))
        fatalError ("menuMsg '%s' bad pixels capture beneath %d+%d-%dx%d menu", msg, box.x,box.y,box.w,box.h);
    const SBox *prev_cover = menuCoverBox (&box);

    selectFontStyle (LIGHT_FONT, FAST_FONT);
    tft.setCursor (box.x + (box.w - getTextWidth(msg))/2, box.y + box.h/3);
    tft.setTextColor (color);
    fillSBox (box, RA8875_BLACK);
    drawSBox (box, RA8875_WHITE);
    tft.print (msg);
    wdDelay(2000);

    menuCoverBox (prev_cover);
    if (!tft.setBackingStore (backing_store, box.x, box.y, box.w, box.h))
        fatalError ("menuMsg '%s' bad pixels restore beneath %d+%d-%dx%d menu", msg, box.x,box.y,box.w,box.h);
}


/* redraw the given ok box in the given visual state.
 * used to allow caller to provide busy or error feedback.
 * N.B. we assume ok_b is same as passed to runMenu and remains unchanged since its return.
 */
void menuRedrawOk (SBox &ok_b, MenuOkState oks)
{
    switch (oks) {
    case MENU_OK_OK:
        tft.setTextColor (MENU_FGC);
        fillSBox (ok_b, MENU_BGC);
        drawSBox (ok_b, MENU_FGC);
        break;
    case MENU_OK_BUSY:
        tft.setTextColor (MENU_BGC);
        fillSBox (ok_b, MENU_BSYC);
        drawSBox (ok_b, MENU_FGC);
        break;
    case MENU_OK_ERR:
        tft.setTextColor (MENU_BGC);
        fillSBox (ok_b, MENU_ERRC);
        drawSBox (ok_b, MENU_FGC);
        break;
    case MENU_OK_DISABLE:
        tft.setTextColor (GRAY);
        fillSBox (ok_b, MENU_BGC);
        drawSBox (ok_b, GRAY);
        break;
    }

    menuSelectFont();
    uint16_t ok_txt_w = getTextWidth (ok_label);
    uint16_t ok_tx = ok_b.x + (ok_b.w > ok_txt_w ? (ok_b.w - ok_txt_w)/2 : MENU_BDX);
    tft.setCursor (ok_tx, ok_b.y + MENU_BDROP);
    tft.print (ok_label);

    // immediate draw if over map
    if (boxesOverlap (ok_b, map_b))
        tft.drawPR();
}

/* wait until:
 *   a tap occurs:                                   set tap location and type and return true.
 *   a char is typed:                                set kb_char/ctrl/shift and return true.
 *   (*fp)() (IFF fp != NULL) returns true:          set fp_true to true and return false.
 *   to_ms is > 0 and nothing happens for that long: return false.
 * while waiting we optionally update clocks and allow some web server commands.
 * return true if user typed or tapped, else false if timed out or ui.fp return true.
 */
bool waitForUser (UserInput &ui)
{
    // initial timeout
    uint32_t t0 = millis();

    // reset all actions until they happen here
    ui.kb_ctrl = ui.kb_shift = false;
    ui.kb_char = CHAR_NONE;
    ui.tap = {0, 0};
    ui.tt = TT_NONE;

    for(;;) {

        if ((ui.tt = readCalTouchWS(ui.tap)) != TT_NONE)
            return(true);

        ui.kb_char = tft.getChar (&ui.kb_ctrl, &ui.kb_shift);
        if (ui.kb_char != CHAR_NONE) {
            if (wifi_kb_live) {
                cur_touch_live = true;
                wifi_kb_live = false;
            } else {
                cur_touch_live = false;
            }
            return (true);
        }

        if (ui.to_ms != UI_NOTIMEOUT && timesUp (&t0, ui.to_ms))
            return (false);

        if (ui.fp != UI_UFuncNone && (*ui.fp)()) {
            ui.fp_true = UF_TRUE;
            return (false);
        }

        if (ui.update_clocks == UF_CLOCKSOK)
            updateClocks(false);

        wdDelay (10);

        // refresh protected region in case X11 window is moved
        if (boxesOverlap (ui.inbox, map_b))
            tft.drawPR();
    }
}
