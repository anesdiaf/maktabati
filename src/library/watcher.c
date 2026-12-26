#include "library/watcher.h"

#include "app/log.h"
#include "platform/win_path.h"

#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#define MKT_WATCH_DEBOUNCE_MS 300

struct mkt_fs_watcher {
#ifdef _WIN32
    HANDLE thread;
    HANDLE stop_event;
    HANDLE change_handle;
    CRITICAL_SECTION lock;
#else
    void *thread;
#endif
    bool changed;
    bool failed;
    bool paused;
};

#ifdef _WIN32

static DWORD WINAPI watcher_thread(LPVOID arg) {
    mkt_fs_watcher *w = arg;
    HANDLE waits[2] = { w->stop_event, w->change_handle };
    for (;;) {
        DWORD r = WaitForMultipleObjects(2, waits, FALSE, INFINITE);
        if (r == WAIT_OBJECT_0) break; /* stop asked */
        if (r != WAIT_OBJECT_0 + 1) {
            EnterCriticalSection(&w->lock);
            w->failed = true;
            LeaveCriticalSection(&w->lock);
            break;
        }
        /* One change arrived. Wait until the burst of changes stops. */
        bool stop = false;
        for (;;) {
            if (!FindNextChangeNotification(w->change_handle)) {
                EnterCriticalSection(&w->lock);
                w->failed = true;
                LeaveCriticalSection(&w->lock);
                stop = true;
                break;
            }
            DWORD r2 = WaitForMultipleObjects(2, waits, FALSE, MKT_WATCH_DEBOUNCE_MS);
            if (r2 == WAIT_OBJECT_0) {
                stop = true;
                break;
            }
            if (r2 != WAIT_OBJECT_0 + 1) break; /* quiet period reached */
        }
        if (stop) break;
        EnterCriticalSection(&w->lock);
        if (!w->paused) w->changed = true;
        else w->changed = false;
        LeaveCriticalSection(&w->lock);
    }
    return 0;
}

mkt_fs_watcher *mkt_fs_watcher_start(const char *root) {
    if (!root || root[0] == '\0') return NULL;
    wchar_t root_w[1024];
    if (!mkt_win32_utf8_to_wide(root, root_w, 1024)) return NULL;
    for (wchar_t *p = root_w; *p; p++) {
        if (*p == L'/') *p = L'\\';
    }

    HANDLE change = FindFirstChangeNotificationW(root_w, TRUE,
        FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME |
        FILE_NOTIFY_CHANGE_SIZE | FILE_NOTIFY_CHANGE_LAST_WRITE |
        FILE_NOTIFY_CHANGE_CREATION);
    if (change == INVALID_HANDLE_VALUE) {
        MKT_LOG_WARN("Cannot watch library folder %s", root);
        return NULL;
    }

    mkt_fs_watcher *w = calloc(1, sizeof *w);
    if (!w) {
        FindCloseChangeNotification(change);
        return NULL;
    }
    w->change_handle = change;
    w->stop_event = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!w->stop_event) {
        FindCloseChangeNotification(change);
        free(w);
        return NULL;
    }
    InitializeCriticalSection(&w->lock);
    w->thread = CreateThread(NULL, 0, watcher_thread, w, 0, NULL);
    if (!w->thread) {
        DeleteCriticalSection(&w->lock);
        CloseHandle(w->stop_event);
        FindCloseChangeNotification(change);
        free(w);
        return NULL;
    }
    MKT_LOG_INFO("Watching library folder: %s", root);
    return w;
}

bool mkt_fs_watcher_running(mkt_fs_watcher *watcher) {
    if (!watcher) return false;
    EnterCriticalSection(&watcher->lock);
    bool running = !watcher->failed;
    LeaveCriticalSection(&watcher->lock);
    return running;
}

bool mkt_fs_watcher_take_change(mkt_fs_watcher *watcher) {
    if (!watcher) return false;
    EnterCriticalSection(&watcher->lock);
    bool changed = watcher->changed;
    watcher->changed = false;
    LeaveCriticalSection(&watcher->lock);
    return changed;
}

void mkt_fs_watcher_pause(mkt_fs_watcher *watcher, bool paused) {
    if (!watcher) return;
    EnterCriticalSection(&watcher->lock);
    watcher->paused = paused;
    if (paused) watcher->changed = false;
    LeaveCriticalSection(&watcher->lock);
}

void mkt_fs_watcher_free(mkt_fs_watcher *watcher) {
    if (!watcher) return;
    if (watcher->thread) {
        SetEvent(watcher->stop_event);
        WaitForSingleObject(watcher->thread, INFINITE);
        CloseHandle(watcher->thread);
    }
    if (watcher->change_handle) FindCloseChangeNotification(watcher->change_handle);
    if (watcher->stop_event) CloseHandle(watcher->stop_event);
    DeleteCriticalSection(&watcher->lock);
    free(watcher);
}

#else /* !_WIN32 */

mkt_fs_watcher *mkt_fs_watcher_start(const char *root) {
    (void)root;
    return NULL;
}

bool mkt_fs_watcher_running(mkt_fs_watcher *watcher) {
    (void)watcher;
    return false;
}

bool mkt_fs_watcher_take_change(mkt_fs_watcher *watcher) {
    (void)watcher;
    return false;
}

void mkt_fs_watcher_pause(mkt_fs_watcher *watcher, bool paused) {
    (void)watcher;
    (void)paused;
}

void mkt_fs_watcher_free(mkt_fs_watcher *watcher) { free(watcher); }

#endif
