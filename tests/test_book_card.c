#include "ui/book_card.h"

#include <cui/cui.h>
#include <cui/cui_render.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_failures = 0;

static void check(int cond, const char *what) {
    if (!cond) {
        printf("FAIL: %s\n", what);
        g_failures++;
    }
}

static const mkt_book_card_data *g_cards; /* points at the scenario table */
static int g_card_count = 3;
static bool g_clicked[3];
static cui_id g_ids[3];
static unsigned g_clicks_this_frame;
static int g_frames;

/* T12 rows scene toggled by g_row_mode. */
static int g_row_mode;
static mkt_book_row_data g_rows[2];
static bool g_row_clicked_this_frame[2];
static cui_id g_row_ids[2];

static void scene(cui_ctx *ui) {
    cui_box(ui, .dir = CUI_GRID, .columns = 3, .gap = 4, .pad = 16, .width = CUI_FILL) {
        for (int i = 0; i < g_card_count; i++) {
            cui_push_id_int(ui, 100 + i);
            bool clicked = mkt_book_card(ui, &g_cards[i]);
            g_clicked[i] = clicked;
            if (clicked) g_clicks_this_frame |= 1u << (unsigned)i;
            g_ids[i] = cui_last_id(ui);
            cui_pop_id(ui);
        }
    }
}

static void row_scene(cui_ctx *ui) {
    cui_column(ui, .pad = 12, .gap = 0, .width = CUI_FILL) {
        for (int i = 0; i < 2; i++) {
            cui_push_id_int(ui, 700 + i);
            bool clicked = mkt_book_row(ui, &g_rows[i], i == 1);
            if (clicked) g_row_clicked_this_frame[i] = true;
            g_row_ids[i] = cui_last_id(ui);
            cui_pop_id(ui);
        }
    }
}

static void frame(cui_ctx *ui, float dt) {
    g_frames++;
    g_clicks_this_frame = 0;
    g_row_clicked_this_frame[0] = g_row_clicked_this_frame[1] = false;
    cui_begin_frame(ui, dt);
    if (g_row_mode) row_scene(ui);
    else scene(ui);
    cui_end_frame(ui);
}

static void frames(cui_ctx *ui, int count) {
    for (int i = 0; i < count; i++) frame(ui, 1.0f / 60.0f);
}

static void mouse_click(cui_ctx *ui, float x, float y, unsigned expect_mask) {
    cui_input_mouse_move(ui, x, y);
    frames(ui, 2);
    check(g_clicks_this_frame == 0, "hover does not click the card");
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, true);
    frame(ui, 1.0f / 60.0f);
    check(g_clicks_this_frame == 0, "mouse press does not click the card yet");
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, false);
    frame(ui, 1.0f / 60.0f);
    check(g_clicks_this_frame == expect_mask, "mouse release clicks the card under the pointer");
    frames(ui, 2);
}

static void tap_key(cui_ctx *ui, cui_key key, unsigned expect_mask) {
    cui_input_key(ui, key, true, 0);
    frame(ui, 1.0f / 60.0f);
    if (expect_mask)
        check(g_clicks_this_frame == expect_mask, "keyboard activation clicks the focused card");
    cui_input_key(ui, key, false, 0);
    frames(ui, 2);
}

static cui_texture make_test_cover(cui_ctx *ui) {
    const int W = 224, H = 336;
    unsigned char *px = malloc((size_t)W * (size_t)H * 4u);
    if (!px) return 0;
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            float t = (float)y / (float)(H - 1);
            unsigned char r = (unsigned char)(24 + (int)(t * 70.0f));
            unsigned char g = (unsigned char)(42 + (int)(t * 14.0f));
            unsigned char b = (unsigned char)(86 + (int)(t * 44.0f));
            bool frame_x = x == 20 || x == 21 || x == W - 21 || x == W - 22;
            bool frame_y = y == 20 || y == 21 || y == H - 21 || y == H - 22;
            if ((frame_x && y >= 20 && y <= H - 21) || (frame_y && x >= 20 && x <= W - 21)) {
                r = 232; g = 200; b = 130;
            }
            float dx = (float)x - (float)W * 0.5f;
            float dy = (float)y - (float)H * 0.38f;
            if (dx * dx + dy * dy < 34.0f * 34.0f) { r = 240; g = 190; b = 110; }
            if ((y == 226 || y == 236) && x >= 52 && x <= W - 53) { r = 232; g = 200; b = 130; }
            size_t at = ((size_t)y * (size_t)W + (size_t)x) * 4u;
            px[at + 0] = r; px[at + 1] = g; px[at + 2] = b; px[at + 3] = 255;
        }
    }
    cui_texture tex = cui_image_create(ui, W, H, px);
    free(px);
    return tex;
}

int main(void) {
    cui_sw_renderer *sw = cui_sw_create();
    if (!sw) {
        printf("FAIL: cannot create software renderer\n");
        return 1;
    }
    cui_ctx *ui = cui_create(&(cui_ctx_desc){ .renderer = cui_sw_iface(sw) });
    if (!ui) {
        printf("FAIL: cannot create CUI context\n");
        cui_sw_destroy(sw);
        return 1;
    }
    cui_set_viewport(ui, 760, 380, 2);
    /* Snap the transitions so the checks and snapshot are deterministic. */
    cui_set_reduced_motion(ui, true);

    cui_texture cover = make_test_cover(ui);
    check(cover != 0, "test cover texture is created");

    mkt_book_card_data cards[3];
    memset(cards, 0, sizeof cards);
    cards[0].title = "The Little Prince";
    cards[0].author = "Antoine de Saint-Exupery";
    cards[0].format = "PDF";
    cards[0].cover = cover;
    cards[1].title = "Structure and Interpretation of Computer Programs, Second Edition";
    cards[1].author = "";
    cards[1].format = "EPUB";
    cards[2].title = "The Missing Manual";
    cards[2].author = "An Author";
    cards[2].format = "DOCX";
    cards[2].missing = true;
    cards[2].selected = true;
    g_cards = cards;

    check(!mkt_book_card(ui, NULL), "a null card is rejected");
    frames(ui, 3);
    check(g_ids[0] != 0 && g_ids[1] != 0 && g_ids[2] != 0, "every card submits a canvas");

    cui_rect r0 = cui_get_rect(ui, g_ids[0]);
    cui_rect r1 = cui_get_rect(ui, g_ids[1]);
    cui_rect r2 = cui_get_rect(ui, g_ids[2]);
    check(r0.w > 100.0f && r0.h == MKT_BOOK_CARD_HEIGHT, "first card canvas has the grid width and card height");
    check(r1.x > r0.x && r2.x > r1.x, "cards are laid out in columns");

    /* Hover and keyboard focus for the snapshot: card 0 hovered and focused,
     * card 1 long title with no author, card 2 selected and missing. */
    cui_input_mouse_move(ui, r0.x + r0.w * 0.5f, r0.y + 100.0f);
    frames(ui, 3);
    tap_key(ui, CUI_KEY_TAB, 0);
    frames(ui, 2);
    check(cui_focus_visible(ui, g_ids[0]), "Tab gives card 0 the keyboard focus ring");

    const cui_draw_data *dd = cui_get_draw_data(ui);
    check(dd != NULL && dd->width_px == 1520 && dd->height_px == 760, "draw data uses the 2x viewport");
    if (dd && dd->width_px > 0 && dd->height_px > 0) {
        int w = dd->width_px, h = dd->height_px;
        unsigned char *px = malloc((size_t)w * (size_t)h * 4u);
        if (px) {
            cui_sw_render(sw, dd, px, w, h, w * 4, CUI_SW_RGBA);
            size_t bg = ((size_t)2 * (size_t)w + 2u) * 4u;
            int cover_x = (int)((r0.x + r0.w * 0.5f) * 2.0f);
            int cover_y = (int)((r0.y + 100.0f) * 2.0f);
            size_t cover_at = ((size_t)cover_y * (size_t)w + (size_t)cover_x) * 4u;
            check(px[cover_at] != px[bg] || px[cover_at + 1] != px[bg + 1] || px[cover_at + 2] != px[bg + 2],
                  "the texture cover is painted into the card");
            const char *shot = getenv("MKT_BOOK_CARD_SHOT");
            if (shot && shot[0]) {
                if (cui_write_png(shot, px, w, h, w * 4))
                    printf("test_book_card: wrote %s\n", shot);
                else
                    printf("test_book_card: could not write %s\n", shot);
            }
            free(px);
        }
    }

    /* Enter and Space activate the focused canvas like a button. */
    tap_key(ui, CUI_KEY_ENTER, 1u);
    tap_key(ui, CUI_KEY_SPACE, 1u);

    /* Mouse press and release clicks the card under the pointer. */
    mouse_click(ui, r1.x + r1.w * 0.5f, r1.y + 140.0f, 2u);
    check(cui_focused_id(ui) == g_ids[1] && !cui_focus_visible(ui, g_ids[1]),
          "click keeps focus without the focus ring");
    tap_key(ui, CUI_KEY_TAB, 0); /* move keyboard focus to card 2 */
    tap_key(ui, CUI_KEY_ENTER, 4u);

    /* Fallback data: no title, author, format, or cover must still paint. */
    mkt_book_card_data empty;
    memset(&empty, 0, sizeof empty);
    cards[0] = empty;
    g_card_count = 1;
    frames(ui, 3);
    check(g_clicks_this_frame == 0, "an empty card does not click itself");

    /* T12: compact and detailed list rows paint, stack, focus, and click. */
    mkt_book_row_data rows[2];
    memset(rows, 0, sizeof rows);
    rows[0].title = "Compact Row Title";
    rows[0].author = "Row Author";
    rows[0].format = "PDF";
    rows[0].cover = cover;
    rows[1].title = "Detailed Row Title That Is Long Enough To Be Cut By The Row Width";
    rows[1].author = "";
    rows[1].meta = "Row Press \xc2\xb7 2020 \xc2\xb7 Fiction \xc2\xb7 Added 2024-01-02";
    rows[1].format = "EPUB";
    rows[1].missing = true;
    g_rows[0] = rows[0];
    g_rows[1] = rows[1];
    g_row_mode = 1;
    frames(ui, 3);
    check(g_row_ids[0] != 0 && g_row_ids[1] != 0, "both rows submit canvases");
    cui_rect rc = cui_get_rect(ui, g_row_ids[0]);
    cui_rect rd = cui_get_rect(ui, g_row_ids[1]);
    check(rc.h == MKT_BOOK_ROW_COMPACT_HEIGHT && rd.h == MKT_BOOK_ROW_DETAILED_HEIGHT,
          "rows take the fixed compact and detailed heights");
    check(rc.w > 300.0f && rd.y >= rc.y + rc.h - 0.5f, "rows fill the width and stack vertically");

    /* Mouse press/release clicks the compact row under the pointer. */
    cui_input_mouse_move(ui, rc.x + rc.w * 0.5f, rc.y + rc.h * 0.5f);
    frames(ui, 2);
    check(!g_row_clicked_this_frame[0] && !g_row_clicked_this_frame[1],
          "hover does not click a row");
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, true);
    frame(ui, 1.0f / 60.0f);
    check(!g_row_clicked_this_frame[0], "mouse press does not click a row yet");
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, false);
    frame(ui, 1.0f / 60.0f);
    check(g_row_clicked_this_frame[0] && !g_row_clicked_this_frame[1],
          "mouse release clicks the compact row under the pointer");

    /* Clicking the detailed row focuses it; Enter activates the focused row. */
    cui_input_mouse_move(ui, rd.x + rd.w * 0.5f, rd.y + rd.h * 0.5f);
    frames(ui, 2);
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, true);
    frame(ui, 1.0f / 60.0f);
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, false);
    frame(ui, 1.0f / 60.0f);
    check(g_row_clicked_this_frame[1] && !g_row_clicked_this_frame[0],
          "mouse release clicks the detailed row");
    cui_input_key(ui, CUI_KEY_ENTER, true, 0);
    frame(ui, 1.0f / 60.0f);
    check(g_row_clicked_this_frame[1], "Enter activates the focused row");
    cui_input_key(ui, CUI_KEY_ENTER, false, 0);
    frames(ui, 2);

    const char *row_shot = getenv("MKT_BOOK_ROW_SHOT");
    const cui_draw_data *rdd = cui_get_draw_data(ui);
    if (row_shot && row_shot[0] && rdd && rdd->width_px > 0 && rdd->height_px > 0) {
        int w = rdd->width_px, h = rdd->height_px;
        unsigned char *px = malloc((size_t)w * (size_t)h * 4u);
        if (px) {
            cui_sw_render(sw, rdd, px, w, h, w * 4, CUI_SW_RGBA);
            if (cui_write_png(row_shot, px, w, h, w * 4))
                printf("test_book_card: wrote %s\n", row_shot);
            free(px);
        }
    }

    cui_image_destroy(ui, cover);
    cui_destroy(ui);
    cui_sw_destroy(sw);

    if (g_failures == 0) printf("test_book_card: all checks passed (%d frames)\n", g_frames);
    return g_failures == 0 ? 0 : 1;
}
