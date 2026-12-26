#include "ui/cover_cache.h"

#include "library/cover_store.h"

#include <stdio.h>
#include <string.h>

void mkt_cover_cache_mark_dirty(mkt_cover_cache *cache) {
    if (cache) cache->dirty = true;
}

void mkt_cover_cache_clear(cui_ctx *ui, mkt_cover_cache *cache) {
    if (!cache) return;
    for (size_t i = 0; i < MKT_COVER_CACHE_CAP; i++) {
        if (cache->entries[i].tex) cui_image_destroy(ui, cache->entries[i].tex);
        memset(&cache->entries[i], 0, sizeof cache->entries[i]);
    }
    cache->dirty = false;
}

void mkt_cover_cache_begin_frame(cui_ctx *ui, mkt_cover_cache *cache) {
    if (!cache) return;
    cache->frame++;
    if (cache->dirty) mkt_cover_cache_clear(ui, cache);
}

static bool load_cover_texture(cui_ctx *ui, long long book_id, const char *cover_path,
                               cui_texture *out) {
    *out = 0;
    if (book_id <= 0 || !cover_path || !cover_path[0]) return false;
    int w = 0, h = 0;
    char path[1400];
    if (mkt_cover_store_thumb_abs(book_id, path, sizeof path)) {
        *out = cui_image_load(ui, path, &w, &h);
    }
    if (!*out && mkt_cover_store_abs(cover_path, path, sizeof path)) {
        *out = cui_image_load(ui, path, &w, &h);
    }
    return *out != 0;
}

cui_texture mkt_cover_cache_get(cui_ctx *ui, mkt_cover_cache *cache,
                                long long book_id, const char *cover_path) {
    if (!cache || book_id <= 0 || !cover_path || !cover_path[0]) return 0;

    size_t free_slot = MKT_COVER_CACHE_CAP;
    for (size_t i = 0; i < MKT_COVER_CACHE_CAP; i++) {
        mkt_cover_cache_entry *entry = &cache->entries[i];
        if (entry->book_id == book_id) {
            entry->stamp = cache->frame;
            if (strcmp(entry->cover_path, cover_path) != 0) {
                if (entry->tex) cui_image_destroy(ui, entry->tex);
                entry->tex = 0;
                snprintf(entry->cover_path, sizeof entry->cover_path, "%s", cover_path);
                load_cover_texture(ui, book_id, cover_path, &entry->tex);
            }
            return entry->tex;
        }
        if (free_slot == MKT_COVER_CACHE_CAP && entry->book_id == 0) free_slot = i;
    }

    size_t slot = free_slot;
    if (slot == MKT_COVER_CACHE_CAP) {
        /* Evict the least recently used entry. Never evict a texture that was
         * already used in this frame, because it may still be queued to paint. */
        uint64_t oldest = UINT64_MAX;
        for (size_t i = 0; i < MKT_COVER_CACHE_CAP; i++) {
            mkt_cover_cache_entry *entry = &cache->entries[i];
            if (entry->stamp == cache->frame) continue;
            if (entry->stamp < oldest) {
                oldest = entry->stamp;
                slot = i;
            }
        }
        if (slot == MKT_COVER_CACHE_CAP) return 0;
        mkt_cover_cache_entry *old = &cache->entries[slot];
        if (old->tex) cui_image_destroy(ui, old->tex);
        memset(old, 0, sizeof *old);
    }

    mkt_cover_cache_entry *entry = &cache->entries[slot];
    memset(entry, 0, sizeof *entry);
    entry->book_id = book_id;
    entry->stamp = cache->frame;
    snprintf(entry->cover_path, sizeof entry->cover_path, "%s", cover_path);
    load_cover_texture(ui, book_id, cover_path, &entry->tex);
    return entry->tex;
}
