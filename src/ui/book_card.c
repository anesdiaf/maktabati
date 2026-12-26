#include "ui/book_card.h"

#include "ui/strings.h"

#include <string.h>

/* Custom book card: one CUI canvas paints the surface, cover, text, and badges.
 * See build/_deps/cui-src/docs/custom-components.md for the canvas API,
 * frame-allocated paint data, springs, and keyboard focus rules. */

#define MKT_CARD_OUTER 4.0f        /* room for the focus ring and the press scale */
#define MKT_CARD_PAD 12.0f
#define MKT_CARD_COVER_W 112.0f    /* 2:3 cover thumbnail box */
#define MKT_CARD_COVER_H 168.0f
#define MKT_CARD_BADGE_GAP 6.0f

typedef struct mkt_book_card_paint {
    const char *title;
    const char *author;
    const char *format;
    const char *status;
    bool missing;
    bool selected;
    cui_texture cover;
    float hover;  /* 0..1 */
    float focus;  /* 0..1, keyboard focus ring */
    float press;  /* 0..1, scales the card to 0.98 */
} mkt_book_card_paint;

static int card_utf8_step(const char *s, int remaining) {
    unsigned char c = (unsigned char)s[0];
    int n = 1;
    if ((c & 0xE0u) == 0xC0u) n = 2;
    else if ((c & 0xF0u) == 0xE0u) n = 3;
    else if ((c & 0xF8u) == 0xF0u) n = 4;
    if (n > remaining) n = remaining;
    return n > 0 ? n : 1;
}

static cui_color card_dim(cui_color c, bool dim) {
    return dim ? cui_alpha(c, 0.45f) : c;
}

/* Draw one line of text, cutting at a UTF-8 boundary and ending with an
 * ellipsis when it does not fit in max_w. */
static void card_text_ellipsis(cui_ctx *ui, cui_font font, float size, float x, float y,
                               float max_w, cui_color color, const char *text) {
    if (!text || !text[0] || max_w <= 0.0f) return;
    int len = (int)strlen(text);
    if (cui_measure_text(ui, font, size, text, len).width <= max_w) {
        cui_draw_text(ui, font, size, (cui_vec2){ x, y }, color, text, len);
        return;
    }
    static const char ellipsis[] = "\xe2\x80\xa6";
    float ell_w = cui_measure_text(ui, font, size, ellipsis, 3).width;
    if (ell_w > max_w) return;
    int cut = len;
    while (cut > 0) {
        if (cui_measure_text(ui, font, size, text, cut).width + ell_w <= max_w) break;
        cut--;
        while (cut > 0 && ((unsigned char)text[cut] & 0xC0u) == 0x80u) cut--;
    }
    while (cut > 0 && (text[cut - 1] == ' ' || text[cut - 1] == '\t')) cut--;
    if (cut <= 0) return;
    cui_draw_text(ui, font, size, (cui_vec2){ x, y }, color, text, cut);
    float w = cui_measure_text(ui, font, size, text, cut).width;
    cui_draw_text(ui, font, size, (cui_vec2){ x + w, y }, color, ellipsis, 3);
}

/* Draw up to two lines of title. The second line is added only when the area is
 * tall enough; otherwise a single ellipsized line is used. */
static void card_title(cui_ctx *ui, const char *text, cui_rect area, float size,
                       float line_h, cui_color color) {
    if (!text || !text[0] || area.w <= 0.0f || area.h <= 0.0f) return;
    cui_push_clip(ui, area);
    int len = (int)strlen(text);
    float full_w = cui_measure_text(ui, CUI_FONT_MEDIUM, size, text, len).width;
    if (full_w <= area.w) {
        cui_draw_text(ui, CUI_FONT_MEDIUM, size, (cui_vec2){ area.x, area.y }, color, text, len);
        cui_pop_clip(ui);
        return;
    }
    if (area.h < line_h + size * 0.9f) {
        card_text_ellipsis(ui, CUI_FONT_MEDIUM, size, area.x, area.y, area.w, color, text);
        cui_pop_clip(ui);
        return;
    }
    /* Break the first line at the last space that fits; a long word breaks at
     * the last glyph that fits instead. */
    int fit = 0;
    int space_cut = 0;
    for (int i = 0; i < len; ) {
        int next = i + card_utf8_step(text + i, len - i);
        if (cui_measure_text(ui, CUI_FONT_MEDIUM, size, text, next).width > area.w) break;
        if (text[next - 1] == ' ' || text[next - 1] == '\t') space_cut = i;
        fit = next;
        i = next;
    }
    int cut = space_cut > 0 ? space_cut : fit;
    if (cut <= 0) {
        card_text_ellipsis(ui, CUI_FONT_MEDIUM, size, area.x, area.y, area.w, color, text);
        cui_pop_clip(ui);
        return;
    }
    cui_draw_text(ui, CUI_FONT_MEDIUM, size, (cui_vec2){ area.x, area.y }, color, text, cut);
    int rest = cut;
    while (rest < len && (text[rest] == ' ' || text[rest] == '\t')) rest++;
    if (rest < len) {
        card_text_ellipsis(ui, CUI_FONT_MEDIUM, size, area.x, area.y + line_h, area.w, color, text + rest);
    }
    cui_pop_clip(ui);
}

/* Draw one tinted, borderless badge (the same shape as a small CUI badge) and
 * return its width so the next badge can sit after it. */
static float card_badge(cui_ctx *ui, float x, float y, float h, float size, const char *text,
                        cui_color bg, cui_color fg) {
    const char *label = text && text[0] ? text : "";
    float w = cui_measure_text(ui, CUI_FONT_MEDIUM, size, label, -1).width + 14.0f;
    cui_draw_rect(ui, (cui_rect){ x, y, w, h }, CUI_CORNERS(5.0f), bg);
    if (label[0]) {
        cui_draw_text(ui, CUI_FONT_MEDIUM, size, (cui_vec2){ x + 7.0f, y + (h - size) * 0.5f },
                      fg, label, -1);
    }
    return w;
}

static void paint_book_card(cui_ctx *ui, cui_rect rect, void *user) {
    const mkt_book_card_paint *p = *(const mkt_book_card_paint *const *)user;
    if (!p) return;

    cui_theme *theme = cui_theme_get(ui);
    float fs = theme->font_scale > 0.01f ? theme->font_scale : 1.0f;
    bool disabled = cui_is_disabled(ui);
    cui_color clear = { 0, 0, 0, 0 };

    float card_radius = theme->radius_surface;
    float cover_radius = card_radius - MKT_CARD_PAD;
    if (cover_radius < 0.0f) cover_radius = 0.0f;

    /* Reserve the outer margin so the focus ring and press scale stay inside
     * the canvas clip. */
    cui_rect card = {
        rect.x + MKT_CARD_OUTER, rect.y + MKT_CARD_OUTER,
        rect.w - MKT_CARD_OUTER * 2.0f, rect.h - MKT_CARD_OUTER * 2.0f
    };
    if (card.w <= 0.0f || card.h <= 0.0f) return;

    float press = p->press < 0.0f ? 0.0f : (p->press > 1.0f ? 1.0f : p->press);
    float scale = 1.0f - 0.02f * press;
    if (scale < 0.999f) {
        float nw = card.w * scale, nh = card.h * scale;
        card.x += (card.w - nw) * 0.5f;
        card.y += (card.h - nh) * 0.5f;
        card.w = nw;
        card.h = nh;
    }

    cui_color surface = card_dim(cui_token_color(ui, CUI_TOKEN_SURFACE), disabled);
    cui_color foreground = card_dim(cui_token_color(ui, CUI_TOKEN_FOREGROUND), disabled);
    cui_color secondary = card_dim(cui_token_color(ui, CUI_TOKEN_TEXT_SECONDARY), disabled);
    cui_color muted = card_dim(cui_token_color(ui, CUI_TOKEN_TEXT_MUTED), disabled);
    cui_color warning = cui_token_color(ui, CUI_TOKEN_WARNING);
    cui_color border_hover = cui_mix(cui_token_color(ui, CUI_TOKEN_BORDER),
                                     cui_token_color(ui, CUI_TOKEN_BORDER_STRONG), p->hover);
    cui_color card_border = card_dim(p->selected ? cui_token_color(ui, CUI_TOKEN_ACCENT) : border_hover, disabled);

    cui_corners card_rad = CUI_CORNERS(card_radius);
    cui_draw_rect(ui, card, card_rad, surface);
    if (!disabled && p->hover > 0.001f) {
        cui_draw_rect(ui, card, card_rad,
                      cui_alpha(cui_token_color(ui, CUI_TOKEN_HOVER), p->hover));
    }

    float left = card.x + MKT_CARD_PAD;
    float content_w = card.w - MKT_CARD_PAD * 2.0f;
    float top = card.y + MKT_CARD_PAD;
    float bottom = card.y + card.h - MKT_CARD_PAD;
    if (content_w <= 0.0f) {
        cui_draw_rect_border(ui, card, card_rad, clear, card_border, p->selected ? 1.5f : 1.0f);
        return;
    }

    /* Cover: cached thumbnail with rounded corners, or the translated
     * "No cover" placeholder. */
    float cover_w = MKT_CARD_COVER_W, cover_h = MKT_CARD_COVER_H;
    if (cover_w > content_w) {
        cover_w = content_w;
        cover_h = cover_w * 1.5f;
    }
    cui_rect cover = { card.x + (card.w - cover_w) * 0.5f, top, cover_w, cover_h };
    if (p->cover) {
        cui_color tint = { 255, 255, 255, (uint8_t)(disabled ? 110 : 255) };
        cui_draw_image(ui, p->cover, cover, (cui_rect){ 0.0f, 0.0f, 1.0f, 1.0f },
                       CUI_CORNERS(cover_radius), tint);
        cui_draw_rect_border(ui, cover, CUI_CORNERS(cover_radius), clear,
                             cui_alpha(cui_token_color(ui, CUI_TOKEN_BORDER), disabled ? 0.35f : 0.75f), 1.0f);
    } else {
        cui_draw_rect(ui, cover, CUI_CORNERS(cover_radius),
                      card_dim(cui_token_color(ui, CUI_TOKEN_SURFACE_MUTED), disabled));
        cui_draw_rect_border(ui, cover, CUI_CORNERS(cover_radius), clear,
                             card_dim(cui_token_color(ui, CUI_TOKEN_BORDER), disabled), 1.0f);
        cui_push_clip(ui, cover);
        float icon_size = 26.0f;
        float label_size = 11.0f * fs;
        const char *label = mkt_tr(MKT_S_COVER_NONE);
        float label_w = cui_measure_text(ui, CUI_FONT_BODY, label_size, label, -1).width;
        float group_h = icon_size + 6.0f + label_size;
        float gy = cover.y + (cover.h - group_h) * 0.5f;
        cui_rect icon_rect = { cover.x + (cover.w - icon_size) * 0.5f, gy, icon_size, icon_size };
        if (icon_rect.x >= cover.x) {
            cui_draw_icon(ui, CUI_ICON_NOTEBOOK_PEN, icon_rect, icon_size, muted);
        }
        float ly = gy + icon_size + 6.0f;
        if (label_w <= cover.w - 8.0f) {
            cui_draw_text(ui, CUI_FONT_BODY, label_size,
                          (cui_vec2){ cover.x + (cover.w - label_w) * 0.5f, ly }, muted, label, -1);
        } else {
            card_text_ellipsis(ui, CUI_FONT_BODY, label_size, cover.x + 4.0f, ly,
                               cover.w - 8.0f, muted, label);
        }
        cui_pop_clip(ui);
    }

    /* Text and badges sit under the cover, with the badge row pinned to the
     * bottom padding. */
    float text_top = cover.y + cover.h + 8.0f;
    float badge_size = 12.0f * fs;
    float badge_h = badge_size + 8.0f;
    if (badge_h < 20.0f) badge_h = 20.0f;
    float badge_y = bottom - badge_h;
    float author_size = 12.0f * fs;
    float author_y = badge_y - 6.0f - author_size;
    float title_size = 13.5f * fs;
    float title_line = title_size * 1.32f;
    cui_rect title_area = { left, text_top, content_w, author_y - 2.0f - text_top };

    const char *title = p->title && p->title[0] ? p->title : NULL;
    card_title(ui, title, title_area, title_size, title_line, foreground);

    const char *author = p->author && p->author[0] ? p->author : NULL;
    card_text_ellipsis(ui, CUI_FONT_BODY, author_size, left, author_y, content_w,
                       author ? secondary : muted,
                       author ? author : mkt_tr(MKT_S_BOOK_CARD_NO_AUTHOR));

    bool has_format = p->format && p->format[0];
    bool has_status = p->status && p->status[0];
    if (has_format || has_status || p->missing) {
        cui_push_clip(ui, (cui_rect){ left, badge_y, content_w, badge_h });
        float bx = left;
        if (has_format) {
            cui_color format_bg = card_dim(cui_token_color(ui, CUI_TOKEN_ACTIVE), disabled);
            bx += card_badge(ui, bx, badge_y, badge_h, badge_size, p->format, format_bg, secondary)
                  + MKT_CARD_BADGE_GAP;
        }
        if (has_status) {
            cui_color status_bg = card_dim(cui_mix(cui_token_color(ui, CUI_TOKEN_SURFACE),
                                                  cui_token_color(ui, CUI_TOKEN_ACCENT), 0.16f), disabled);
            cui_color status_fg = card_dim(cui_mix(cui_token_color(ui, CUI_TOKEN_FOREGROUND),
                                                  cui_token_color(ui, CUI_TOKEN_ACCENT), 0.78f), disabled);
            bx += card_badge(ui, bx, badge_y, badge_h, badge_size, p->status, status_bg, status_fg)
                  + MKT_CARD_BADGE_GAP;
        }
        if (p->missing) {
            /* The warning tone is tinted into the surface and mixed with the
             * text color, as a CUI badge does, so it reads in both themes. */
            cui_color miss_bg = card_dim(cui_mix(cui_token_color(ui, CUI_TOKEN_SURFACE), warning, 0.16f), disabled);
            cui_color miss_fg = card_dim(cui_mix(cui_token_color(ui, CUI_TOKEN_FOREGROUND), warning, 0.78f), disabled);
            (void)card_badge(ui, bx, badge_y, badge_h, badge_size,
                             mkt_tr(MKT_S_DASHBOARD_MISSING_BADGE), miss_bg, miss_fg);
        }
        cui_pop_clip(ui);
    }

    cui_draw_rect_border(ui, card, card_rad, clear, card_border, p->selected ? 1.5f : 1.0f);

    float focus = p->focus < 0.0f ? 0.0f : (p->focus > 1.0f ? 1.0f : p->focus);
    if (focus > 0.01f && !disabled) {
        float off = 3.0f;
        cui_rect ring = { card.x - off, card.y - off, card.w + off * 2.0f, card.h + off * 2.0f };
        cui_draw_rect_border(ui, ring, CUI_CORNERS(card_radius + off), clear,
                             cui_alpha(cui_token_color(ui, CUI_TOKEN_FOCUS_RING), focus), 2.0f);
    }
}

void mkt_book_card_cover(cui_ctx *ui, cui_texture tex, float width, float height) {
    if (tex) {
        cui_image(ui, tex, .width = CUI_PX(width), .height = CUI_PX(height), .radius = 6);
        return;
    }
    cui_box(ui, .width = CUI_PX(width), .height = CUI_PX(height),
            .align = CUI_ALIGN_CENTER, .justify = CUI_JUSTIFY_CENTER,
            .border = 1, .radius = 6, .pad = 6) {
        cui_muted(ui, mkt_tr(MKT_S_COVER_NONE));
    }
}

static void card_badges(cui_ctx *ui, const mkt_book_card_data *card) {
    cui_row(ui, .gap = 6, .align = CUI_ALIGN_CENTER, .wrap = true) {
        if (card->format && card->format[0]) {
            cui_badge(ui, card->format, .size = CUI_SIZE_SM);
        }
        if (card->status && card->status[0]) {
            cui_badge(ui, card->status, .size = CUI_SIZE_SM, .tone = CUI_TONE_INFO);
        }
        if (card->missing) {
            cui_badge(ui, mkt_tr(MKT_S_DASHBOARD_MISSING_BADGE),
                      .tone = CUI_TONE_WARNING, .size = CUI_SIZE_SM);
        }
    }
}

static void card_author(cui_ctx *ui, const mkt_book_card_data *card) {
    if (card->author && card->author[0]) cui_secondary(ui, card->author);
    else cui_muted(ui, mkt_tr(MKT_S_BOOK_CARD_NO_AUTHOR));
}

void mkt_book_card_body(cui_ctx *ui, const mkt_book_card_data *card, bool grid) {
    if (grid) {
        cui_column(ui, .gap = 8, .width = CUI_FILL) {
            cui_box(ui, .width = CUI_FILL, .align = CUI_ALIGN_CENTER) {
                mkt_book_card_cover(ui, card->cover, 120, 180);
            }
            cui_text(ui, card->title, .font = CUI_FONT_MEDIUM, .size = 13.5f,
                     .line_height = 1.3f);
            card_author(ui, card);
            card_badges(ui, card);
        }
        return;
    }
    cui_row(ui, .gap = 10, .width = CUI_FILL, .align = CUI_ALIGN_START) {
        mkt_book_card_cover(ui, card->cover, 56, 84);
        cui_column(ui, .gap = 4, .width = CUI_FILL, .min_width = 80) {
            card_badges(ui, card);
            cui_text(ui, card->title, .font = CUI_FONT_MEDIUM, .size = 13.5f,
                     .line_height = 1.35f);
            card_author(ui, card);
        }
    }
}

bool mkt_book_card(cui_ctx *ui, const mkt_book_card_data *card) {
    if (!ui || !card) return false;

    /* Paint data lives in frame memory. The canvas shallow-copies the pointer,
     * so the hover, focus, and press springs can be updated after the canvas
     * has reported this frame's interaction and before the paint runs. */
    mkt_book_card_paint *paint = cui_frame_alloc(ui, sizeof *paint);
    if (!paint) return false;
    paint->title = card->title ? cui_frame_strdup(ui, card->title) : NULL;
    paint->author = card->author ? cui_frame_strdup(ui, card->author) : NULL;
    paint->format = card->format ? cui_frame_strdup(ui, card->format) : NULL;
    paint->status = card->status ? cui_frame_strdup(ui, card->status) : NULL;
    paint->missing = card->missing;
    paint->selected = card->selected;
    paint->cover = card->cover;
    paint->hover = 0.0f;
    paint->focus = 0.0f;
    paint->press = 0.0f;

    cui_id id = cui_make_id(ui, "book-card");
    const cui_canvas_opts opts = { .focusable = true };
    cui_canvas_result res = cui_canvas_ex(ui, "book-card", CUI_FILL, CUI_PX(MKT_BOOK_CARD_HEIGHT),
                                          paint_book_card, &paint, sizeof paint, &opts);

    paint->hover = cui_animate_spring(ui, id ^ 0x51u, res.hovered ? 1.0f : 0.0f, 0.14f, 0.0f);
    paint->focus = cui_animate_spring(ui, id ^ 0x52u, cui_focus_visible(ui, id) ? 1.0f : 0.0f, 0.14f, 0.0f);
    paint->press = cui_animate_spring(ui, id ^ 0x53u, res.pressed ? 1.0f : 0.0f, 0.12f, 0.0f);
    if (res.hovered) cui_set_cursor(ui, CUI_CURSOR_HAND);
    return res.clicked;
}

/* ------------------------------------------------------------------------ */
/* Compact and detailed list rows                                            */
/* ------------------------------------------------------------------------ */

#define MKT_ROW_INSET 2.0f /* room for the focus ring inside the canvas */

typedef struct mkt_book_row_paint {
    const char *title;
    const char *author;
    const char *meta;
    const char *format;
    const char *status;
    bool detailed;
    bool missing;
    bool selected;
    cui_texture cover;
    float hover; /* 0..1 */
    float focus; /* 0..1, keyboard focus ring */
    float press; /* 0..1 */
} mkt_book_row_paint;

/* Thumbnail cover for a list row: the cached image, or a quiet notebook icon
 * on a muted tile. */
static void paint_row_cover(cui_ctx *ui, cui_texture tex, cui_rect r, float radius,
                            bool disabled, cui_color muted) {
    cui_color clear = { 0, 0, 0, 0 };
    if (tex) {
        cui_color tint = { 255, 255, 255, (uint8_t)(disabled ? 110 : 255) };
        cui_draw_image(ui, tex, r, (cui_rect){ 0.0f, 0.0f, 1.0f, 1.0f },
                       CUI_CORNERS(radius), tint);
        cui_draw_rect_border(ui, r, CUI_CORNERS(radius), clear,
                             cui_alpha(cui_token_color(ui, CUI_TOKEN_BORDER), disabled ? 0.35f : 0.75f), 1.0f);
        return;
    }
    cui_draw_rect(ui, r, CUI_CORNERS(radius),
                  card_dim(cui_token_color(ui, CUI_TOKEN_SURFACE_MUTED), disabled));
    cui_draw_rect_border(ui, r, CUI_CORNERS(radius), clear,
                         card_dim(cui_token_color(ui, CUI_TOKEN_BORDER), disabled), 1.0f);
    float icon = r.w * 0.5f;
    if (icon > 18.0f) icon = 18.0f;
    if (icon < 10.0f) icon = 10.0f;
    cui_rect ir = { r.x + (r.w - icon) * 0.5f, r.y + (r.h - icon) * 0.5f, icon, icon };
    cui_draw_icon(ui, CUI_ICON_NOTEBOOK_PEN, ir, icon, muted);
}

static void paint_book_row(cui_ctx *ui, cui_rect rect, void *user) {
    const mkt_book_row_paint *p = *(const mkt_book_row_paint *const *)user;
    if (!p) return;

    cui_theme *theme = cui_theme_get(ui);
    float fs = theme->font_scale > 0.01f ? theme->font_scale : 1.0f;
    bool disabled = cui_is_disabled(ui);
    cui_color clear = { 0, 0, 0, 0 };
    float radius = theme->radius_surface;

    cui_rect card = {
        rect.x + MKT_ROW_INSET, rect.y + MKT_ROW_INSET,
        rect.w - MKT_ROW_INSET * 2.0f, rect.h - MKT_ROW_INSET * 2.0f
    };
    if (card.w <= 0.0f || card.h <= 0.0f) return;

    cui_corners card_rad = CUI_CORNERS(radius);
    cui_color surface = card_dim(cui_token_color(ui, CUI_TOKEN_SURFACE), disabled);
    cui_color foreground = card_dim(cui_token_color(ui, CUI_TOKEN_FOREGROUND), disabled);
    cui_color secondary = card_dim(cui_token_color(ui, CUI_TOKEN_TEXT_SECONDARY), disabled);
    cui_color muted = card_dim(cui_token_color(ui, CUI_TOKEN_TEXT_MUTED), disabled);
    cui_color warning = cui_token_color(ui, CUI_TOKEN_WARNING);
    cui_color border_hover = cui_mix(cui_token_color(ui, CUI_TOKEN_BORDER),
                                     cui_token_color(ui, CUI_TOKEN_BORDER_STRONG), p->hover);
    cui_color card_border = card_dim(p->selected ? cui_token_color(ui, CUI_TOKEN_ACCENT) : border_hover, disabled);

    cui_draw_rect(ui, card, card_rad, surface);
    if (p->selected) {
        cui_draw_rect_border(ui, card, card_rad, clear, card_border, 2.0f);
    }
    if (!disabled && p->hover > 0.001f) {
        cui_draw_rect(ui, card, card_rad,
                      cui_alpha(cui_token_color(ui, CUI_TOKEN_HOVER), p->hover));
    }
    if (!disabled && p->press > 0.001f) {
        cui_draw_rect(ui, card, card_rad,
                      cui_alpha(cui_token_color(ui, CUI_TOKEN_ACTIVE), 0.08f * p->press));
    }

    float badge_size = (p->detailed ? 11.5f : 11.0f) * fs;
    float badge_h = badge_size + 8.0f;
    if (badge_h < 20.0f) badge_h = 20.0f;
    bool has_format = p->format && p->format[0];
    bool has_status = p->status && p->status[0];
    float fmt_w = has_format
        ? cui_measure_text(ui, CUI_FONT_MEDIUM, badge_size, p->format, -1).width + 14.0f : 0.0f;
    float status_w = has_status
        ? cui_measure_text(ui, CUI_FONT_MEDIUM, badge_size, p->status, -1).width + 14.0f : 0.0f;
    float miss_w = p->missing
        ? cui_measure_text(ui, CUI_FONT_MEDIUM, badge_size,
                           mkt_tr(MKT_S_DASHBOARD_MISSING_BADGE), -1).width + 14.0f : 0.0f;
    int badge_count = 0;
    if (has_format) badge_count++;
    if (has_status) badge_count++;
    if (p->missing) badge_count++;
    float badges_w = fmt_w + status_w + miss_w;
    if (badge_count > 1) badges_w += 5.0f * (float)(badge_count - 1);

    float pad = p->detailed ? 6.0f : 7.0f;
    float cover_w = p->detailed ? 52.0f : 28.0f;
    float cover_h = p->detailed ? 78.0f : 42.0f;
    if (cover_h > card.h - pad * 2.0f) {
        cover_h = card.h - pad * 2.0f;
        cover_w = cover_h * (2.0f / 3.0f);
    }
    if (cover_w < 0.0f) cover_w = 0.0f;
    cui_rect cover = {
        card.x + pad + 1.0f,
        card.y + (card.h - cover_h) * 0.5f,
        cover_w, cover_h
    };
    paint_row_cover(ui, p->cover, cover, p->detailed ? 5.0f : 4.0f, disabled, muted);

    float left = cover.x + cover.w + (p->detailed ? 12.0f : 10.0f);
    float right = card.x + card.w - 9.0f;
    float text_right = right;
    if (badges_w > 0.0f) text_right -= badges_w + 10.0f;
    float text_w = text_right - left;

    if (badges_w > 0.0f) {
        float bx = right - badges_w;
        float by = p->detailed ? card.y + 9.0f : card.y + (card.h - badge_h) * 0.5f;
        if (by + badge_h > card.y + card.h - 4.0f) by = card.y + card.h - 4.0f - badge_h;
        if (by < card.y + 4.0f) by = card.y + 4.0f;
        if (has_format) {
            cui_color format_bg = card_dim(cui_token_color(ui, CUI_TOKEN_ACTIVE), disabled);
            card_badge(ui, bx, by, badge_h, badge_size, p->format, format_bg, secondary);
            bx += fmt_w + 5.0f;
        }
        if (has_status) {
            cui_color status_bg = card_dim(cui_mix(cui_token_color(ui, CUI_TOKEN_SURFACE),
                                                  cui_token_color(ui, CUI_TOKEN_ACCENT), 0.16f), disabled);
            cui_color status_fg = card_dim(cui_mix(cui_token_color(ui, CUI_TOKEN_FOREGROUND),
                                                  cui_token_color(ui, CUI_TOKEN_ACCENT), 0.78f), disabled);
            card_badge(ui, bx, by, badge_h, badge_size, p->status, status_bg, status_fg);
            bx += status_w + 5.0f;
        }
        if (p->missing) {
            cui_color miss_bg = card_dim(cui_mix(cui_token_color(ui, CUI_TOKEN_SURFACE), warning, 0.16f), disabled);
            cui_color miss_fg = card_dim(cui_mix(cui_token_color(ui, CUI_TOKEN_FOREGROUND), warning, 0.78f), disabled);
            (void)card_badge(ui, bx, by, badge_h, badge_size,
                             mkt_tr(MKT_S_DASHBOARD_MISSING_BADGE), miss_bg, miss_fg);
        }
    }

    if (text_w > 0.0f) {
        cui_push_clip(ui, (cui_rect){ left, card.y + 2.0f, text_w, card.h - 4.0f });
        const char *title = p->title && p->title[0] ? p->title : NULL;
        const char *author = p->author && p->author[0] ? p->author : NULL;
        if (p->detailed) {
            float title_size = 14.0f * fs, author_size = 12.0f * fs, meta_size = 11.0f * fs;
            float title_lh = title_size * 1.3f, author_lh = author_size * 1.3f, meta_lh = meta_size * 1.35f;
            float block_h = title_lh + 1.0f + author_lh + 2.0f + meta_lh;
            float ty = card.y + (card.h - block_h) * 0.5f;
            float ay = ty + title_lh + 1.0f;
            float my = ay + author_lh + 2.0f;
            if (title) card_text_ellipsis(ui, CUI_FONT_MEDIUM, title_size, left, ty, text_w, foreground, title);
            card_text_ellipsis(ui, CUI_FONT_BODY, author_size, left, ay, text_w,
                               author ? secondary : muted,
                               author ? author : mkt_tr(MKT_S_BOOK_CARD_NO_AUTHOR));
            if (p->meta && p->meta[0]) {
                card_text_ellipsis(ui, CUI_FONT_BODY, meta_size, left, my, text_w, muted, p->meta);
            }
        } else {
            float title_size = 13.0f * fs, author_size = 11.5f * fs;
            float title_lh = title_size * 1.3f, author_lh = author_size * 1.3f;
            float block_h = title_lh + 2.0f + author_lh;
            float ty = card.y + (card.h - block_h) * 0.5f;
            float ay = ty + title_lh + 2.0f;
            if (title) card_text_ellipsis(ui, CUI_FONT_MEDIUM, title_size, left, ty, text_w, foreground, title);
            card_text_ellipsis(ui, CUI_FONT_BODY, author_size, left, ay, text_w,
                               author ? secondary : muted,
                               author ? author : mkt_tr(MKT_S_BOOK_CARD_NO_AUTHOR));
        }
        cui_pop_clip(ui);
    }

    cui_draw_rect_border(ui, card, card_rad, clear, card_border, p->selected ? 1.5f : 1.0f);

    float focus = p->focus < 0.0f ? 0.0f : (p->focus > 1.0f ? 1.0f : p->focus);
    if (focus > 0.01f && !disabled) {
        float off = MKT_ROW_INSET;
        cui_rect ring = { card.x - off, card.y - off, card.w + off * 2.0f, card.h + off * 2.0f };
        cui_draw_rect_border(ui, ring, CUI_CORNERS(radius + off), clear,
                             cui_alpha(cui_token_color(ui, CUI_TOKEN_FOCUS_RING), focus), 2.0f);
    }
}

bool mkt_book_row(cui_ctx *ui, const mkt_book_row_data *row, bool detailed) {
    if (!ui || !row) return false;

    mkt_book_row_paint *paint = cui_frame_alloc(ui, sizeof *paint);
    if (!paint) return false;
    paint->title = row->title ? cui_frame_strdup(ui, row->title) : NULL;
    paint->author = row->author ? cui_frame_strdup(ui, row->author) : NULL;
    paint->meta = row->meta ? cui_frame_strdup(ui, row->meta) : NULL;
    paint->format = row->format ? cui_frame_strdup(ui, row->format) : NULL;
    paint->status = row->status ? cui_frame_strdup(ui, row->status) : NULL;
    paint->detailed = detailed;
    paint->missing = row->missing;
    paint->selected = row->selected;
    paint->cover = row->cover;
    paint->hover = 0.0f;
    paint->focus = 0.0f;
    paint->press = 0.0f;

    cui_id id = cui_make_id(ui, detailed ? "book-row-detailed" : "book-row-compact");
    const cui_canvas_opts opts = { .focusable = true };
    float height = detailed ? MKT_BOOK_ROW_DETAILED_HEIGHT : MKT_BOOK_ROW_COMPACT_HEIGHT;
    cui_canvas_result res = cui_canvas_ex(ui, detailed ? "book-row-detailed" : "book-row-compact",
                                          CUI_FILL, CUI_PX(height), paint_book_row, &paint,
                                          sizeof paint, &opts);

    paint->hover = cui_animate_spring(ui, id ^ 0x61u, res.hovered ? 1.0f : 0.0f, 0.14f, 0.0f);
    paint->focus = cui_animate_spring(ui, id ^ 0x62u, cui_focus_visible(ui, id) ? 1.0f : 0.0f, 0.14f, 0.0f);
    paint->press = cui_animate_spring(ui, id ^ 0x63u, res.pressed ? 1.0f : 0.0f, 0.12f, 0.0f);
    if (res.hovered) cui_set_cursor(ui, CUI_CURSOR_HAND);
    return res.clicked;
}
