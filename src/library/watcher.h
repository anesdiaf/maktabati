#ifndef MKT_LIBRARY_WATCHER_H
#define MKT_LIBRARY_WATCHER_H

#include <stdbool.h>

/* Watches the library folder tree for changes (new, removed, or edited files
 * and folders). Changes are collected in a background thread and coalesced
 * for a short time so one copy of many files causes one rescan. */
typedef struct mkt_fs_watcher mkt_fs_watcher;

/* Start watching root and its subfolders. Returns NULL when watching cannot
 * start or is not supported on this platform. */
mkt_fs_watcher *mkt_fs_watcher_start(const char *root);

/* True while the watcher thread is still active. */
bool mkt_fs_watcher_running(mkt_fs_watcher *watcher);

/* Returns true when files changed since the last call, and clears the flag.
 * The caller starts a scan. Returns false when nothing changed. */
bool mkt_fs_watcher_take_change(mkt_fs_watcher *watcher);

/* Pause or resume change reporting. While paused, changes are discarded because
 * a scan reconciles the filesystem. */
void mkt_fs_watcher_pause(mkt_fs_watcher *watcher, bool paused);

/* Stop the watcher thread and free it. */
void mkt_fs_watcher_free(mkt_fs_watcher *watcher);

#endif /* MKT_LIBRARY_WATCHER_H */
