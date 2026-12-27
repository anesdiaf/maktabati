#include "metadata/cover_gen.h"

#include "metadata/image_util.h"
#include "metadata/meta_util.h"
#include "platform/data_dir.h"

#ifdef _WIN32
#include <windows.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STB_TRUETYPE_IMPLEMENTATION
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable: 4100 4244 4505)
#endif
#include "stb_truetype.h"
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

#define GEN_W 600
#define GEN_H 900
#define GEN_MAX_LINES 8
#define GEN_MAX_LINE_CPS 64
#define GEN_MAX_TITLE_CPS 512

typedef struct gen_color {
    unsigned char r, g, b;
} gen_color;

typedef struct gen_palette {
    gen_color bg, accent, deep, text, muted;
} gen_palette;

static const gen_palette g_palettes[] = {
    { { 42, 61, 90 }, { 206, 160, 86 }, { 28, 42, 64 }, { 246, 240, 226 }, { 206, 200, 188 } },
    { { 92, 36, 44 }, { 224, 176, 112 }, { 66, 24, 31 }, { 250, 240, 226 }, { 222, 202, 184 } },
    { { 34, 78, 66 }, { 214, 186, 106 }, { 22, 54, 46 }, { 244, 246, 236 }, { 206, 216, 204 } },
    { { 62, 48, 92 }, { 208, 172, 220 }, { 42, 32, 66 }, { 246, 240, 250 }, { 212, 204, 224 } },
    { { 96, 62, 32 }, { 236, 196, 120 }, { 68, 42, 20 }, { 252, 244, 230 }, { 230, 214, 190 } },
    { { 28, 72, 94 }, { 232, 168, 96 }, { 18, 50, 68 }, { 244, 246, 248 }, { 204, 216, 224 } },
    { { 78, 32, 58 }, { 232, 182, 150 }, { 54, 20, 40 }, { 250, 240, 244 }, { 224, 204, 214 } },
    { { 54, 66, 40 }, { 208, 196, 118 }, { 36, 46, 26 }, { 246, 246, 232 }, { 212, 218, 198 } }
};

static const gen_palette *palette_for(const char *title) {
    unsigned int h = 2166136261u;
    for (const unsigned char *p = (const unsigned char *)(title ? title : ""); *p; p++) {
        h ^= (unsigned int)*p;
        h *= 16777619u;
    }
    return &g_palettes[h % (sizeof g_palettes / sizeof g_palettes[0])];
}

static void fill_rect(unsigned char *rgb, int x, int y, int w, int h, gen_color c) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > GEN_W) w = GEN_W - x;
    if (y + h > GEN_H) h = GEN_H - y;
    if (w <= 0 || h <= 0) return;
    for (int yy = y; yy < y + h; yy++) {
        unsigned char *row = rgb + ((size_t)yy * GEN_W + (size_t)x) * 3;
        for (int xx = 0; xx < w; xx++) {
            row[xx * 3] = c.r;
            row[xx * 3 + 1] = c.g;
            row[xx * 3 + 2] = c.b;
        }
    }
}

static gen_color shade(gen_color c, float f) {
    int r = (int)((float)c.r * f);
    int g = (int)((float)c.g * f);
    int b = (int)((float)c.b * f);
    if (r < 0) r = 0; if (r > 255) r = 255;
    if (g < 0) g = 0; if (g > 255) g = 255;
    if (b < 0) b = 0; if (b > 255) b = 255;
    gen_color out = { (unsigned char)r, (unsigned char)g, (unsigned char)b };
    return out;
}

static void draw_frame(unsigned char *rgb, const gen_palette *pal) {
    fill_rect(rgb, 0, 0, GEN_W, GEN_H, pal->bg);
    /* Soft diagonal bands made from solid blocks for depth. */
    for (int i = 0; i < 6; i++) {
        gen_color c = shade(pal->bg, 1.0f + 0.06f * (float)i);
        fill_rect(rgb, 0, 620 + i * 34, GEN_W, 18, c);
    }
    fill_rect(rgb, 0, 0, GEN_W, 18, pal->accent);
    fill_rect(rgb, 0, 18, 26, GEN_H - 18, pal->deep);
    fill_rect(rgb, 26, 18, 4, GEN_H - 18, pal->accent);
    fill_rect(rgb, 40, 40, GEN_W - 80, 2, shade(pal->accent, 0.75f));
    fill_rect(rgb, 40, GEN_H - 62, GEN_W - 80, 2, shade(pal->accent, 0.75f));
    fill_rect(rgb, 40, 62, 92, 6, pal->accent);
}

/* Decode one UTF-8 code point. Returns 0 at the end of the string. */
static unsigned int utf8_next(const char *s, size_t *pos) {
    const unsigned char *p = (const unsigned char *)s + *pos;
    if (!*p) return 0;
    unsigned int cp;
    if (*p < 0x80) {
        cp = *p;
        *pos += 1;
    } else if ((*p & 0xE0) == 0xC0 && (p[1] & 0xC0) == 0x80) {
        cp = ((unsigned int)(p[0] & 0x1F) << 6) | (unsigned int)(p[1] & 0x3F);
        *pos += 2;
    } else if ((*p & 0xF0) == 0xE0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80) {
        cp = ((unsigned int)(p[0] & 0x0F) << 12) | ((unsigned int)(p[1] & 0x3F) << 6) |
             (unsigned int)(p[2] & 0x3F);
        *pos += 3;
    } else if ((*p & 0xF8) == 0xF0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80 &&
               (p[3] & 0xC0) == 0x80) {
        cp = ((unsigned int)(p[0] & 0x07) << 18) | ((unsigned int)(p[1] & 0x3F) << 12) |
             ((unsigned int)(p[2] & 0x3F) << 6) | (unsigned int)(p[3] & 0x3F);
        *pos += 4;
    } else {
        cp = '?';
        *pos += 1;
    }
    return cp;
}

static bool is_space_cp(unsigned int cp) {
    return cp == ' ' || cp == '\t' || cp == '\n' || cp == '\r' || cp == 0xA0;
}

static float cp_width(const stbtt_fontinfo *font, float scale, unsigned int cp) {
    int glyph = stbtt_FindGlyphIndex(font, (int)cp);
    if (glyph == 0) return 0.0f;
    int adv = 0, lsb = 0;
    stbtt_GetGlyphHMetrics(font, glyph, &adv, &lsb);
    return (float)adv * scale;
}

static float text_width(const stbtt_fontinfo *font, float scale, const unsigned int *cps, int count) {
    float w = 0.0f;
    for (int i = 0; i < count; i++) w += cp_width(font, scale, cps[i]);
    return w;
}

typedef struct gen_line {
    unsigned int cp[GEN_MAX_LINE_CPS];
    int len;
    float width;
} gen_line;

/* Greedy word wrap into at most max_lines lines. Returns the line count and
 * sets *truncated when text was left out. */
static int wrap_title(const stbtt_fontinfo *font, float scale, const unsigned int *cps, int n,
                      float max_w, gen_line *lines, int max_lines, bool *truncated) {
    int line_count = 0;
    *truncated = false;
    float space_w = cp_width(font, scale, ' ');
    int i = 0;
    while (i < n) {
        while (i < n && is_space_cp(cps[i])) i++;
        if (i >= n) break;
        int word_start = i;
        while (i < n && !is_space_cp(cps[i])) i++;
        int word_end = i;
        float word_w = text_width(font, scale, cps + word_start, word_end - word_start);

        if (line_count >= max_lines) {
            *truncated = true;
            break;
        }
        gen_line *line = &lines[line_count];
        if (line->len == 0) {
            if (word_w <= max_w) {
                int len = word_end - word_start;
                if (len > GEN_MAX_LINE_CPS) {
                    len = GEN_MAX_LINE_CPS;
                    *truncated = true;
                }
                memcpy(line->cp, cps + word_start, (size_t)len * sizeof(unsigned int));
                line->len = len;
                line->width = text_width(font, scale, line->cp, line->len);
            } else {
                /* Break a long word across lines. */
                for (int k = word_start; k < word_end; k++) {
                    float cw = cp_width(font, scale, cps[k]);
                    if (line->len > 0 && line->width + cw > max_w) {
                        line_count++;
                        if (line_count >= max_lines) {
                            *truncated = true;
                            break;
                        }
                        line = &lines[line_count];
                        line->len = 0;
                        line->width = 0.0f;
                    }
                    if (line->len < GEN_MAX_LINE_CPS) {
                        line->cp[line->len++] = cps[k];
                        line->width += cw;
                    }
                }
                if (*truncated && line_count >= max_lines) break;
            }
        } else if (line->width + space_w + word_w <= max_w) {
            if (line->len + 1 < GEN_MAX_LINE_CPS) {
                line->cp[line->len++] = ' ';
                line->width += space_w;
            }
            int room = GEN_MAX_LINE_CPS - line->len;
            int len = word_end - word_start;
            if (len > room) {
                len = room;
                *truncated = true;
            }
            if (len > 0) {
                memcpy(line->cp + line->len, cps + word_start, (size_t)len * sizeof(unsigned int));
                line->len += len;
                line->width = text_width(font, scale, line->cp, line->len);
            }
        } else {
            line_count++;
            if (line_count >= max_lines) {
                *truncated = true;
                break;
            }
            line = &lines[line_count];
            line->len = 0;
            line->width = 0.0f;
            int len = word_end - word_start;
            if (len > GEN_MAX_LINE_CPS) {
                len = GEN_MAX_LINE_CPS;
                *truncated = true;
            }
            memcpy(line->cp, cps + word_start, (size_t)len * sizeof(unsigned int));
            line->len = len;
            line->width = text_width(font, scale, line->cp, line->len);
        }

        /* Finish the current line when the next word will not fit. */
        while (i < n && is_space_cp(cps[i])) i++;
        if (i < n) {
            int next = i;
            while (next < n && !is_space_cp(cps[next])) next++;
            float next_w = text_width(font, scale, cps + i, next - i);
            if (line->len > 0 && line->width + space_w + next_w > max_w) {
                line_count++;
                if (line_count >= max_lines) {
                    *truncated = true;
                    break;
                }
                memset(&lines[line_count], 0, sizeof lines[line_count]);
            }
        }
    }
    int total = 0;
    for (int l = 0; l < max_lines; l++) {
        if (lines[l].len > 0) total = l + 1;
    }
    return total;
}

static void blend_glyph(unsigned char *rgb, int x0, int y0, int gw, int gh,
                        const unsigned char *alpha, gen_color color) {
    for (int y = 0; y < gh; y++) {
        int py = y0 + y;
        if (py < 0 || py >= GEN_H) continue;
        for (int x = 0; x < gw; x++) {
            int px = x0 + x;
            if (px < 0 || px >= GEN_W) continue;
            unsigned int a = alpha[y * gw + x];
            if (a == 0) continue;
            unsigned char *dst = rgb + ((size_t)py * GEN_W + (size_t)px) * 3;
            dst[0] = (unsigned char)((color.r * a + dst[0] * (255u - a)) / 255u);
            dst[1] = (unsigned char)((color.g * a + dst[1] * (255u - a)) / 255u);
            dst[2] = (unsigned char)((color.b * a + dst[2] * (255u - a)) / 255u);
        }
    }
}

static void draw_text_centered(unsigned char *rgb, const stbtt_fontinfo *font, float scale,
                               const unsigned int *cps, int count, float center_y,
                               gen_color color) {
    float width = text_width(font, scale, cps, count);
    float x = ((float)GEN_W - width) * 0.5f;
    int ascent = 0, descent = 0, line_gap = 0;
    stbtt_GetFontVMetrics(font, &ascent, &descent, &line_gap);
    int baseline = (int)(center_y + (float)ascent * scale * 0.5f);
    for (int i = 0; i < count; i++) {
        int glyph = stbtt_FindGlyphIndex(font, (int)cps[i]);
        int adv = 0, lsb = 0;
        stbtt_GetGlyphHMetrics(font, glyph, &adv, &lsb);
        if (glyph != 0) {
            int gw = 0, gh = 0, gx = 0, gy = 0;
            unsigned char *bitmap = stbtt_GetGlyphBitmap(font, scale, scale, glyph,
                                                         &gw, &gh, &gx, &gy);
            if (bitmap) {
                blend_glyph(rgb, (int)x + gx, baseline + gy, gw, gh, bitmap, color);
                stbtt_FreeBitmap(bitmap, NULL);
            }
        }
        x += (float)adv * scale;
    }
}

static unsigned char *load_font_file(const char *path, size_t *size_out) {
    FILE *f = mkt_meta_fopen(path);
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }
    long len = ftell(f);
    if (len <= 0 || len > 64L * 1024L * 1024L) {
        fclose(f);
        return NULL;
    }
    if (fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return NULL;
    }
    unsigned char *data = malloc((size_t)len);
    if (!data) {
        fclose(f);
        return NULL;
    }
    size_t got = fread(data, 1, (size_t)len, f);
    fclose(f);
    if (got != (size_t)len) {
        free(data);
        return NULL;
    }
    *size_out = got;
    return data;
}

static bool load_cover_font(stbtt_fontinfo *font, unsigned char **data, size_t *size) {
    static const char *const win_candidates[] = { "segoeui.ttf", "arial.ttf", "tahoma.ttf", "verdana.ttf" };
    char path[1200];
    for (size_t i = 0; i < sizeof win_candidates / sizeof win_candidates[0]; i++) {
        if (!mkt_system_font_path(win_candidates[i], path, sizeof path)) continue;
        unsigned char *bytes = load_font_file(path, size);
        if (!bytes) continue;
        int offset = stbtt_GetFontOffsetForIndex(bytes, 0);
        if (offset >= 0 && stbtt_InitFont(font, bytes, offset)) {
            *data = bytes;
            return true;
        }
        free(bytes);
    }
#ifndef _WIN32
    static const char *const unix_candidates[] = {
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
        "/usr/share/fonts/TTF/DejaVuSans.ttf",
        "/System/Library/Fonts/Supplemental/Arial.ttf"
    };
    for (size_t i = 0; i < sizeof unix_candidates / sizeof unix_candidates[0]; i++) {
        unsigned char *bytes = load_font_file(unix_candidates[i], size);
        if (!bytes) continue;
        int offset = stbtt_GetFontOffsetForIndex(bytes, 0);
        if (offset >= 0 && stbtt_InitFont(font, bytes, offset)) {
            *data = bytes;
            return true;
        }
        free(bytes);
    }
#endif
    return false;
}

static bool has_arabic(const unsigned int *cps, int n) {
    for (int i = 0; i < n; i++) {
        if ((cps[i] >= 0x0600u && cps[i] <= 0x06FFu) ||
            (cps[i] >= 0x0750u && cps[i] <= 0x077Fu) ||
            (cps[i] >= 0x08A0u && cps[i] <= 0x08FFu) ||
            (cps[i] >= 0xFB50u && cps[i] <= 0xFDFFu) ||
            (cps[i] >= 0xFE70u && cps[i] <= 0xFEFFu))
            return true;
    }
    return false;
}

static void reverse_codepoints(unsigned int *cps, int n) {
    for (int i = 0; i < n / 2; i++) {
        unsigned int t = cps[i];
        cps[i] = cps[n - 1 - i];
        cps[n - 1 - i] = t;
    }
}

static int decode_title(const char *title, unsigned int *cps, int max_cps) {
    size_t pos = 0;
    int n = 0;
    while (n < max_cps) {
        unsigned int cp = utf8_next(title, &pos);
        if (cp == 0) break;
        if (cp < 0x20) cp = ' ';
        cps[n++] = cp;
    }
    if (has_arabic(cps, n)) reverse_codepoints(cps, n);
    return n;
}

bool mkt_cover_generate(const char *title, const char *author, mkt_cover_image *out) {
    if (!out) return false;
    memset(out, 0, sizeof *out);
    if (!title || !title[0]) return false;

    stbtt_fontinfo font;
    unsigned char *font_data = NULL;
    size_t font_size = 0;
    if (!load_cover_font(&font, &font_data, &font_size)) {
        return false;
    }

    unsigned char *rgb = malloc((size_t)GEN_W * GEN_H * 3);
    if (!rgb) {
        free(font_data);
        return false;
    }
    const gen_palette *pal = palette_for(title);
    draw_frame(rgb, pal);

    /* Decode early to detect Arabic. */
    unsigned int title_cps_early[GEN_MAX_TITLE_CPS];
    int title_n_early = decode_title(title, title_cps_early, GEN_MAX_TITLE_CPS);
    unsigned int author_cps_early[128];
    int author_n_early = 0;
    if (author && author[0]) author_n_early = decode_title(author, author_cps_early, 128);
    bool has_ar = has_arabic(title_cps_early, title_n_early) ||
                  (author_n_early > 0 && has_arabic(author_cps_early, author_n_early));

#ifdef _WIN32
    if (has_ar) {
        /* Use GDI to render Arabic with proper shaping and bidi. */
        free(font_data);
        /* Build a 24-bit DIB and copy rgb into it. */
        BITMAPINFO bmi;
        memset(&bmi, 0, sizeof bmi);
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = GEN_W;
        bmi.bmiHeader.biHeight = -GEN_H; /* top-down */
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 24;
        bmi.bmiHeader.biCompression = BI_RGB;
        void *bits = NULL;
        HDC screen = GetDC(NULL);
        HBITMAP dib = CreateDIBSection(screen, &bmi, DIB_RGB_COLORS, &bits, NULL, 0);
        if (dib && bits) {
            /* Copy rgb (RGB) into DIB (BGR). */
            for (int y = 0; y < GEN_H; y++) {
                unsigned char *src = rgb + (size_t)y * GEN_W * 3;
                unsigned char *dst = (unsigned char *)bits + (size_t)y * GEN_W * 3;
                for (int x = 0; x < GEN_W; x++) {
                    dst[x*3+0] = src[x*3+2];
                    dst[x*3+1] = src[x*3+1];
                    dst[x*3+2] = src[x*3+0];
                }
            }
            HDC dc = CreateCompatibleDC(screen);
            HBITMAP oldbmp = (HBITMAP)SelectObject(dc, dib);
            SetBkMode(dc, TRANSPARENT);
            /* Title font. */
            HFONT hfont = CreateFontW(48, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                                      DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                      CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
            HFONT oldfont = (HFONT)SelectObject(dc, hfont);
            COLORREF text_color = RGB(pal->text.r, pal->text.g, pal->text.b);
            SetTextColor(dc, text_color);
            /* Convert title to wide string. */
            /* Simple UTF-8 to UTF-16 conversion. */
            int wlen = MultiByteToWideChar(CP_UTF8, 0, title, -1, NULL, 0);
            wchar_t *wtitle = (wchar_t *)malloc((size_t)wlen * sizeof(wchar_t));
            if (wtitle) MultiByteToWideChar(CP_UTF8, 0, title, -1, wtitle, wlen);
            RECT tr = { 40, 132, GEN_W - 40, 652 };
            DrawTextW(dc, wtitle ? wtitle : L"", -1, &tr,
                      DT_CENTER | DT_VCENTER | DT_WORDBREAK | DT_RTLREADING);
            free(wtitle);
            /* Author. */
            HFONT hfont2 = CreateFontW(26, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                       DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                       CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
            SelectObject(dc, hfont2);
            SetTextColor(dc, RGB(pal->muted.r, pal->muted.g, pal->muted.b));
            int wlen2 = MultiByteToWideChar(CP_UTF8, 0, author ? author : "", -1, NULL, 0);
            wchar_t *wauthor = (wchar_t *)malloc((size_t)wlen2 * sizeof(wchar_t));
            if (wauthor) MultiByteToWideChar(CP_UTF8, 0, author ? author : "", -1, wauthor, wlen2);
            RECT ar = { 40, 760, GEN_W - 40, 840 };
            DrawTextW(dc, wauthor ? wauthor : L"", -1, &ar,
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_RTLREADING);
            free(wauthor);
            SelectObject(dc, oldfont);
            DeleteObject(hfont);
            DeleteObject(hfont2);
            SelectObject(dc, oldbmp);
            DeleteDC(dc);
            /* Copy DIB back to rgb. */
            for (int y = 0; y < GEN_H; y++) {
                unsigned char *src = (unsigned char *)bits + (size_t)y * GEN_W * 3;
                unsigned char *dst = rgb + (size_t)y * GEN_W * 3;
                for (int x = 0; x < GEN_W; x++) {
                    dst[x*3+0] = src[x*3+2];
                    dst[x*3+1] = src[x*3+1];
                    dst[x*3+2] = src[x*3+0];
                }
            }
        }
        if (dib) DeleteObject(dib);
        ReleaseDC(NULL, screen);

        unsigned char *jpeg = NULL;
        size_t jpeg_size = 0;
        bool ok = mkt_image_encode_jpeg(rgb, GEN_W, GEN_H, 86, &jpeg, &jpeg_size);
        free(rgb);
        if (!ok) return false;
        return mkt_cover_adopt(out, jpeg, jpeg_size);
    }
#endif
    /* Non-Arabic or non-Windows: fall through to stbtt path. */

    unsigned int title_cps[GEN_MAX_TITLE_CPS];
    int title_n = decode_title(title, title_cps, GEN_MAX_TITLE_CPS);
    gen_line lines[GEN_MAX_LINES];
    float chosen_scale = 0.0f;
    int chosen_lines = 0;
    static const float sizes[] = { 62.0f, 54.0f, 46.0f, 40.0f, 34.0f, 28.0f, 24.0f };
    int ascent = 0, descent = 0, line_gap = 0;
    stbtt_GetFontVMetrics(&font, &ascent, &descent, &line_gap);
    for (size_t s = 0; s < sizeof sizes / sizeof sizes[0]; s++) {
        float scale = stbtt_ScaleForPixelHeight(&font, sizes[s]);
        memset(lines, 0, sizeof lines);
        bool truncated = false;
        int count = wrap_title(&font, scale, title_cps, title_n, (float)GEN_W - 130.0f,
                               lines, GEN_MAX_LINES, &truncated);
        float line_h = (float)(ascent - descent + line_gap) * scale;
        float total_h = line_h * (float)count;
        if (count > 0 && total_h <= 520.0f && (!truncated || s + 1 == sizeof sizes / sizeof sizes[0])) {
            chosen_scale = scale;
            chosen_lines = count;
            break;
        }
    }
    if (chosen_scale > 0.0f && chosen_lines > 0) {
        float line_h = (float)(ascent - descent + line_gap) * chosen_scale;
        float area_top = 132.0f;
        float area_h = 520.0f;
        float total_h = line_h * (float)chosen_lines;
        float y = area_top + (area_h - total_h) * 0.5f + line_h * 0.5f;
        for (int i = 0; i < chosen_lines; i++) {
            draw_text_centered(rgb, &font, chosen_scale, lines[i].cp, lines[i].len,
                               y + (float)i * line_h, pal->text);
        }
    }

    if (author && author[0]) {
        unsigned int author_cps[128];
        int author_n = decode_title(author, author_cps, 128);
        float scale = stbtt_ScaleForPixelHeight(&font, 26.0f);
        /* Shorten a long author line with an ellipsis. */
        while (author_n > 3 && text_width(&font, scale, author_cps, author_n) > (float)GEN_W - 150.0f) {
            author_n--;
            author_cps[author_n - 1] = '.';
            author_cps[author_n - 2] = '.';
            author_cps[author_n - 3] = '.';
        }
        if (author_n > 0) {
            draw_text_centered(rgb, &font, scale, author_cps, author_n, 792.0f, pal->muted);
        }
    }

    free(font_data);

    unsigned char *jpeg = NULL;
    size_t jpeg_size = 0;
    bool ok = mkt_image_encode_jpeg(rgb, GEN_W, GEN_H, 86, &jpeg, &jpeg_size);
    free(rgb);
    if (!ok) return false;
    return mkt_cover_adopt(out, jpeg, jpeg_size);
}
