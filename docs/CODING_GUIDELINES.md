# Coding Guidelines

## Language & Standards

- **Core / shared code:** C99 (`-std=c99`), no GTK, GLib, or AppKit dependencies so it compiles cleanly on both Linux and macOS.
- **macOS UI layer:** Objective-C (`.m`) with ARC enabled, targeting AppKit (`<Cocoa/Cocoa.h>`) and CoreGraphics.
- **Linux UI layer:** C99 with GTK+2 / GTK+3 guarded by `#if !GTK_CHECK_VERSION(3,0,0)` where APIs diverge.

## DeaDBeeF API Rules

- **Playlist metadata locking:** Always wrap `deadbeef->pl_find_meta_raw()` and playlist iteration (`pl_get_first`, `pl_get_next`, `plt_get_first`) in `deadbeef->pl_lock()` / `deadbeef->pl_unlock()`. If a metadata string is needed after unlocking, check for `NULL` and `strdup()` it before unlocking.
- **PlayItem reference counting:** Every `DB_playItem_t *` obtained from `streamer_get_playing_track()` or playlist traversal must be released with `deadbeef->pl_item_unref()` on **all** return paths (including early returns).
- **Thread safety of `DB_EV_*` messages:** `waveform_message` / `message:ctx:p1:p2:` may be called from non-UI threads (e.g. streamer thread). Never touch GTK widgets or AppKit views directly from a message callback; dispatch UI updates to the main thread (`g_idle_add` on GTK, `dispatch_async(dispatch_get_main_queue(), ...)` on macOS).
- **Cache directory:** Prefer `deadbeef->get_system_dir(DDB_SYS_DIR_CACHE)` (available since API 1.8) over `g_get_user_cache_dir()` for cross-platform cache path resolution.
- **Plugin entry point naming:** DeaDBeeF resolves `<library_basename>_load(DB_functions_t *ddb)` via `dlsym`. The exported load function name must match the output `.so` / `.dylib` filename without its extension.

## Concurrency & Lifetime

- Hold `w->mutex` for both reads and writes of `w->wave` (including during rendering/resampling).
- Protect all SQLite (`cache.c`) calls with a single module-level mutex (not a per-widget mutex), since `db` is shared across widget instances and plugin actions.
- Never detach a background thread that holds a raw pointer to a widget without a cancellation / lifetime-synchronization mechanism; ensure widget destruction cleanly cancels or drains in-flight work before freeing state.
- On macOS, hold `id<DdbCocoaWidgetHostProtocol>` in a `weak` reference (per `cocoaui_api.h`), and invalidate timers / observers in `-cleanup`.

## SQLite (`cache.c`)

- Prefer parameterized queries (`sqlite3_prepare_v2` + `sqlite3_bind_*`) over `sqlite3_mprintf` to avoid leaks and SQL escaping issues. If `sqlite3_mprintf` is used, always free with `sqlite3_free()`.
- Always check `db != NULL` and return early if `sqlite3_prepare_v2` fails.
- Always set `db = NULL` immediately after `sqlite3_close(db)`.
- Use `INSERT OR REPLACE INTO` when writing cache entries.

## Rendering & Math

- Guard all divisions against zero (`duration <= 0`, `width <= 0`, `height <= 0`, `samplesize <= 0`, `counter == 0`).
- Bounds-check all array writes/reads against `max_buffer_len` / `data_len` (tracking lengths consistently in elements vs. bytes — never mix the two).
- On macOS, render in points and let CoreGraphics / `CALayer` handle backing scale factor (`contentsScale`) so waveforms and text are crisp on Retina displays.

## Formatting & Style

- Follow existing C style in the repo (4-space indentation, space before `(` in function calls/declarations in legacy C files; standard Objective-C conventions for new `.m` files).
- Keep platform-specific `#include`s out of shared headers (`waveform.h`, `config.h`, `cache.h`, `utils.h`).
