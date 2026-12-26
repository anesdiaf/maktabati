#include "metadata/image_util.h"

#include <limits.h>
#include "platform/win_path.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

/* Use the copies bundled with CUI (pinned v1.6.0). Static keeps our symbols
 * private so they never clash with CUI's own copies. */
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable: 4100 4244 4505)
#endif
#include "stb_image.h"

#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

static FILE *image_fopen_write(const char *utf8_path) {
#ifdef _WIN32
    wchar_t wide[1400];
    if (!mkt_win32_utf8_to_wide(utf8_path, wide,
                                 (int)(sizeof wide / sizeof wide[0]))) {
        return NULL;
    }
    return _wfopen(wide, L"wb");
#else
    return fopen(utf8_path, "wb");
#endif
}

bool mkt_image_identify(const unsigned char *data, size_t size,
                        char *ext, size_t ext_cap, int *width, int *height) {
    if (!data || size < 8 || size > (size_t)INT_MAX) return false;
    bool jpeg = data[0] == 0xFF && data[1] == 0xD8 && data[2] == 0xFF;
    bool png = data[0] == 0x89 && data[1] == 0x50 && data[2] == 0x4E && data[3] == 0x47 &&
               data[4] == 0x0D && data[5] == 0x0A && data[6] == 0x1A && data[7] == 0x0A;
    if (!jpeg && !png) return false;

    int w = 0, h = 0, comp = 0;
    if (!stbi_info_from_memory(data, (int)size, &w, &h, &comp)) return false;
    if (w <= 0 || h <= 0 || w > 20000 || h > 20000) return false;
    if (ext && ext_cap > 0) snprintf(ext, ext_cap, "%s", jpeg ? "jpg" : "png");
    if (width) *width = w;
    if (height) *height = h;
    return true;
}

static void jpeg_write_cb(void *ctx, void *data, int size) {
    FILE *f = ctx;
    if (f && data && size > 0) fwrite(data, 1, (size_t)size, f);
}

typedef struct mem_writer {
    unsigned char *data;
    size_t size;
    size_t cap;
    bool failed;
} mem_writer;

static void jpeg_mem_cb(void *ctx, void *data, int size) {
    mem_writer *mw = ctx;
    if (!mw || mw->failed || !data || size <= 0) return;
    size_t need = mw->size + (size_t)size;
    if (need < mw->size) {
        mw->failed = true;
        return;
    }
    if (need > mw->cap) {
        size_t next = mw->cap ? mw->cap : 4096;
        while (next < need) {
            if (next > (size_t)INT_MAX / 2) {
                next = need;
                break;
            }
            next *= 2;
        }
        unsigned char *grown = realloc(mw->data, next);
        if (!grown) {
            mw->failed = true;
            return;
        }
        mw->data = grown;
        mw->cap = next;
    }
    memcpy(mw->data + mw->size, data, (size_t)size);
    mw->size = need;
}

bool mkt_image_encode_jpeg(const unsigned char *rgb, int w, int h, int quality,
                           unsigned char **out, size_t *out_size) {
    if (!rgb || !out || !out_size || w <= 0 || h <= 0 || w > 20000 || h > 20000) return false;
    if (quality < 1) quality = 1;
    if (quality > 100) quality = 100;
    mem_writer mw;
    memset(&mw, 0, sizeof mw);
    int ok = stbi_write_jpg_to_func(jpeg_mem_cb, &mw, w, h, 3, rgb, quality);
    if (!ok || mw.failed || !mw.data || mw.size == 0) {
        free(mw.data);
        return false;
    }
    *out = mw.data;
    *out_size = mw.size;
    return true;
}

bool mkt_image_encode_png(const unsigned char *rgb, int w, int h,
                          unsigned char **out, size_t *out_size) {
    if (!rgb || !out || !out_size || w <= 0 || h <= 0 || w > 20000 || h > 20000) return false;
    mem_writer mw;
    memset(&mw, 0, sizeof mw);
    int ok = stbi_write_png_to_func(jpeg_mem_cb, &mw, w, h, 3, rgb, w * 3);
    if (!ok || mw.failed || !mw.data || mw.size == 0) {
        free(mw.data);
        return false;
    }
    *out = mw.data;
    *out_size = mw.size;
    return true;
}

static bool write_thumbnail_jpeg(const char *path, const unsigned char *rgb,
                                 int w, int h) {
    FILE *f = image_fopen_write(path);
    if (!f) return false;
    int ok = stbi_write_jpg_to_func(jpeg_write_cb, f, w, h, 3, rgb, 85);
    int close_rc = fclose(f);
    if (!ok || close_rc != 0) {
        remove(path);
        return false;
    }
    return true;
}

bool mkt_image_write_thumbnail(const unsigned char *data, size_t size,
                               const char *thumb_path, int max_w, int max_h) {
    if (!data || size == 0 || size > (size_t)INT_MAX || !thumb_path || !thumb_path[0]) {
        return false;
    }
    if (max_w < 1 || max_h < 1) return false;

    int w = 0, h = 0, comp = 0;
    unsigned char *rgba = stbi_load_from_memory(data, (int)size, &w, &h, &comp, 4);
    if (!rgba || w <= 0 || h <= 0) {
        stbi_image_free(rgba);
        return false;
    }

    float sx = (float)max_w / (float)w;
    float sy = (float)max_h / (float)h;
    float scale = sx < sy ? sx : sy;
    if (scale > 1.0f) scale = 1.0f;
    int tw = (int)((float)w * scale + 0.5f);
    int th = (int)((float)h * scale + 0.5f);
    if (tw < 1) tw = 1;
    if (th < 1) th = 1;

    unsigned char *rgb = malloc((size_t)tw * (size_t)th * 3);
    if (!rgb) {
        stbi_image_free(rgba);
        return false;
    }

    for (int y = 0; y < th; y++) {
        float fy = (((float)y + 0.5f) * (float)h / (float)th) - 0.5f;
        int y0 = (int)fy;
        float ty = fy - (float)y0;
        if (y0 < 0) { y0 = 0; ty = 0.0f; }
        int y1 = y0 + 1;
        if (y1 >= h) y1 = h - 1;
        for (int x = 0; x < tw; x++) {
            float fx = (((float)x + 0.5f) * (float)w / (float)tw) - 0.5f;
            int x0 = (int)fx;
            float tx = fx - (float)x0;
            if (x0 < 0) { x0 = 0; tx = 0.0f; }
            int x1 = x0 + 1;
            if (x1 >= w) x1 = w - 1;

            const unsigned char *p00 = rgba + ((size_t)y0 * (size_t)w + (size_t)x0) * 4;
            const unsigned char *p10 = rgba + ((size_t)y0 * (size_t)w + (size_t)x1) * 4;
            const unsigned char *p01 = rgba + ((size_t)y1 * (size_t)w + (size_t)x0) * 4;
            const unsigned char *p11 = rgba + ((size_t)y1 * (size_t)w + (size_t)x1) * 4;

            /* Composite on a light background so transparent covers stay readable. */
            float samples[4] = { 0, 0, 0, 0 };
            for (int c = 0; c < 4; c++) {
                float a = p00[c] * (1.0f - tx) * (1.0f - ty) + p10[c] * tx * (1.0f - ty) +
                          p01[c] * (1.0f - tx) * ty + p11[c] * tx * ty;
                samples[c] = a;
            }
            float alpha = samples[3] / 255.0f;
            unsigned char *dst = rgb + ((size_t)y * (size_t)tw + (size_t)x) * 3;
            for (int c = 0; c < 3; c++) {
                float v = samples[c] * alpha + 245.0f * (1.0f - alpha);
                if (v < 0.0f) v = 0.0f;
                if (v > 255.0f) v = 255.0f;
                dst[c] = (unsigned char)(v + 0.5f);
            }
        }
    }

    bool ok = write_thumbnail_jpeg(thumb_path, rgb, tw, th);
    free(rgb);
    stbi_image_free(rgba);
    return ok;
}
