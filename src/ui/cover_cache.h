#ifndef MKT_UI_COVER_CACHE_H
#define MKT_UI_COVER_CACHE_H

#include <cui/cui.h>
#include <stdbool.h>
#include <stdint.h>

#define MKT_COVER_CACHE_CAP 96

typedef struct mkt_cover_cache_entry {
    long long book_id;     /* 0 means the slot is empty */
    char cover_path[260];
    cui_texture tex;
    uint64_t stamp;        /* last frame that used or loaded this cover */
} mkt_cover_cache_entry;

typedef struct mkt_cover_cache {
    mkt_cover_cache_entry entries[MKT_COVER_CACHE_CAP];
    uint64_t frame;
    bool dirty;            /* covers changed on disk; clear at next frame */
} mkt_cover_cache;

/* Advance the cache frame. Clears every texture when the cache is dirty. */
void mkt_cover_cache_begin_frame(cui_ctx *ui, mkt_cover_cache *cache);

/* Mark all cached textures stale. They are destroyed on the next render. */
void mkt_cover_cache_mark_dirty(mkt_cover_cache *cache);

/* Return the cached cover texture for one book, or 0 when it has none. */
cui_texture mkt_cover_cache_get(cui_ctx *ui, mkt_cover_cache *cache,
                                long long book_id, const char *cover_path);

/* Destroy every cached texture. */
void mkt_cover_cache_clear(cui_ctx *ui, mkt_cover_cache *cache);

#endif /* MKT_UI_COVER_CACHE_H */
