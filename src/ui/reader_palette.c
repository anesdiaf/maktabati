#include "ui/reader_palette.h"

#include <stddef.h>

static const mkt_reader_palette g_palettes[] = {
    {0, "Warm Ivory", "Warm, traditional paper appearance.", false,
     0xEAE3D6, 0xF6F1E7, 0x302E29, 0x777064, 0x98734C},
    {1, "Soft Sage", "Muted natural green undertones.", false,
     0xE3E9DF, 0xF0F3EA, 0x2D382F, 0x718071, 0x66836A},
    {2, "Mist Blue", "Subdued blue-gray appearance.", false,
     0xE1E9EF, 0xF0F4F7, 0x293744, 0x728493, 0x577C9B},
    {3, "Warm Charcoal", "Warm dark gray with subtle brown undertones.", true,
     0x1E1D1A, 0x292722, 0xEAE2D5, 0xA69D90, 0xD0A66C},
    {4, "Forest Night", "Deep muted green with soft sage text.", true,
     0x171F1A, 0x222D25, 0xE0E9DF, 0x9BAE9E, 0x91B79A},
    {5, "Midnight Blue", "Deep blue-gray with cool, subdued text.", true,
     0x171F2A, 0x222D3B, 0xE1EAF4, 0x9BAABD, 0x89AFCF},
};

size_t mkt_reader_palette_count(void) {
    return sizeof g_palettes / sizeof g_palettes[0];
}

const mkt_reader_palette *mkt_reader_palette_get(size_t index) {
    if (index >= mkt_reader_palette_count()) return NULL;
    return &g_palettes[index];
}

const mkt_reader_palette *mkt_reader_palette_by_id(int id) {
    for (size_t i = 0; i < mkt_reader_palette_count(); i++) {
        if (g_palettes[i].id == id) return &g_palettes[i];
    }
    return NULL;
}

int mkt_reader_palette_default_light(void) { return 0; }
int mkt_reader_palette_default_dark(void) { return 3; }