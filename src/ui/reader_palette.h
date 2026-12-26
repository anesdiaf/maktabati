#ifndef MKT_UI_READER_PALETTE_H
#define MKT_UI_READER_PALETTE_H

#include <stdbool.h>
#include <stddef.h>

typedef struct mkt_reader_palette {
    int id;
    const char *name;
    const char *description;
    bool is_dark;
    unsigned int reader_background; /* 0xRRGGBB */
    unsigned int paper_background;
    unsigned int primary_text;
    unsigned int secondary_text;
    unsigned int accent;
} mkt_reader_palette;

/* Number of available reader palettes. */
size_t mkt_reader_palette_count(void);

/* Get a palette by index. Returns NULL when out of range. */
const mkt_reader_palette *mkt_reader_palette_get(size_t index);

/* Find a palette by id. Returns NULL when not found. */
const mkt_reader_palette *mkt_reader_palette_by_id(int id);

/* Default palette id for light/dark app themes. */
int mkt_reader_palette_default_light(void);
int mkt_reader_palette_default_dark(void);

#endif /* MKT_UI_READER_PALETTE_H */