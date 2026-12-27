#ifndef MKT_UI_FONT_CATALOG_H
#define MKT_UI_FONT_CATALOG_H

#include <stddef.h>

typedef struct mkt_font_entry {
    const char *family;   /* display name, e.g. "Inter" */
    int language;         /* 0 = English, 1 = Arabic */
    const char *url;      /* direct download URL (raw github) */
    const char *filename; /* cached file name, e.g. "Inter[opsz,wght].ttf" */
} mkt_font_entry;

/* Number of catalog entries. */
size_t mkt_font_catalog_count(void);

/* Pointer to the entry at index, or NULL. */
const mkt_font_entry *mkt_font_catalog_at(size_t index);

/* Find an entry by family name. Returns NULL if not found. */
const mkt_font_entry *mkt_font_catalog_find(const char *family);

/* Count entries for a given language (0 en, 1 ar). */
size_t mkt_font_catalog_count_lang(int language);

#endif /* MKT_UI_FONT_CATALOG_H */