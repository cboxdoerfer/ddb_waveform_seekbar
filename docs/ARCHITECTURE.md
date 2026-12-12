# Architecture

`ddb_waveform_seekbar` is a DeaDBeeF `DB_PLUGIN_MISC` UI widget plugin. Today it targets Linux (GTK+2 / GTK+3 + Cairo); the planned macOS port targets DeaDBeeF's CocoaUI (`cocoaui_api.h`, AppKit, CoreGraphics).

## Module Map

| File | Layer | Responsibility |
|---|---|---|
| `waveform.h` | Core | Shared structs (`wavedata_t`, `color_t`, `waveform_rect_t`, `waveform_colors_t`), `enum STYLE`, and `extern DB_functions_t *deadbeef`. |
| `cache.c`, `cache.h` | Core | SQLite (`wavecache.db`) persistence (`open`, `close`, `init`, `cached`, `delete`, `read`, `write`). |
| `utils.c`, `utils.h` | Core | Deduplication queue (`queue_add`, `queue_pop`) preventing concurrent decodes of the same URI. |
| `config.c`, `config.h` | Core (needs minor decoupling) | Global `CONFIG_*` settings and `load_config()` / `save_config()` via `deadbeef->conf_*` (`waveform.*` keys). Currently includes `<gtk/gtk.h>` only for `gboolean`, `gint`, `guint16`, and `GdkColor`. |
| `render.c`, `render.h` | Mixed (Core DSP + Cairo) | Resampling/downsampling (`waveform_render_data_build`) + logarithmic scaling (portable C) alongside Cairo rendering for Spikes (`waveform_draw_wave_default`) and Bars (`waveform_draw_wave_bars`). |
| `ruler.c`, `ruler.h` | Mixed (Core time-scale + Cairo) | Time-scale resolution selection and label formatting (portable C) alongside Cairo text/line rendering (`waveform_render_ruler`). |
| `waveform.c` | Mixed (Core decode + GTKUI) | Plugin registration (`DB_misc_t`, `ddb_misc_waveform_GTK{2,3}_load`), background track decoding (`waveform_generate_wavedata`), cache orchestration, GTKUI widget lifecycle (`ddb_gtkui_t`), mouse/scroll/resize handlers, offscreen Cairo surfaces, and context-menu plugin action (`Remove Waveform From Cache`). |
| `config_dialog.c`, `config_dialog.h` | GTK UI | Right-click "Waveform Properties" modal dialog for colors, styles, and display toggles. |
| `support.c`, `support.h` | GTK2 Compat | Shims for GTK < 2.18. |
| `draw_utils.c`, `draw_utils.h` | Unused | Empty placeholder files. |

## UI Host Integration

### Linux (Current — GTKUI)
- Looks up `DDB_GTKUI_PLUGIN_ID` via `deadbeef->plug_get_for_id()`.
- Registers a `ddb_gtkui_widget_t` (`waveform_seekbar`, `DDB_WF_SINGLE_INSTANCE`) with `gtkui_plugin->w_reg_widget()`.
- Widget hierarchy: `GtkEventBox` -> `GtkFrame` -> `GtkVBox` -> (`GtkDrawingArea` ruler + `GtkDrawingArea` waveform), plus a `GtkMenu` popup with a "Configure" item.
- Uses two offscreen `cairo_image_surface_t` buffers (`surf` unplayed, `surf_shaded` played) and a GLib timeout (`drawtimer`) to repaint the playhead region.

### macOS (Target — CocoaUI)
DeaDBeeF on macOS exposes an experimental Objective-C protocol API in `../deadbeef/plugins/cocoaui/cocoaui_api.h`:
- Look up the `"cocoaui"` plugin via `deadbeef->plug_get_for_id("cocoaui")` cast to `ddb_cocoaui_api_t *`, then call `api->get_api()` to obtain `id<DdbCocoaUIProtocol>`.
- Register the widget type on the main thread via:
  ```objc
  [cocoaUI registerWidgetType:@"waveform_seekbar"
                  displayName:@"Waveform Seekbar"
                      factory:^id<DdbCocoaWidgetProtocol>(id<DdbCocoaWidgetHostProtocol> host) { ... }];
  ```
  and unregister via `[cocoaUI unregisterWidgetType:@"waveform_seekbar"]` on stop/disconnect.
- Implement `@protocol DdbCocoaWidgetProtocol`:
  - `view` (required): `NSView` pinned automatically by `PluginWidget` via Auto Layout constraints.
  - `message:ctx:p1:p2:` (optional): receives `DB_EV_*` events.
  - `menuItems` (optional): design-mode context menu items (e.g., "Configure").
  - `cleanup` (optional): tear down timers, cancel/stop background work, release resources.
  - `serializedSettingsDictionary` / `deserializeFromSettingsDictionary:` (optional): per-instance layout settings, with `[host layoutDidChange]` (keeping `host` as a `weak` reference).
- `settings_dlg[]` in `DB_misc_t.plugin.configdialog` is already supported natively by CocoaUI's Preferences UI (`PropertySheetViewController`).

## Portability Boundaries

- **Easy to port (reusable C99 core):** `cache.c`, `utils.c`, `waveform.h`, `config.c` (replace GLib/GDK types with `bool`/`int`/`uint16_t` + plain RGB struct), decoding & cache orchestration from `waveform.c` (use `deadbeef->get_system_dir(DDB_SYS_DIR_CACHE)` instead of `g_get_user_cache_dir()`), resampling & log-scale math from `render.c`, and time-scale formatting from `ruler.c`.
- **Requires complete rewrite (macOS native):**
  - Widget hosting, input events, timers, and `ddb_gtkui_t` plumbing -> Objective-C `NSView` + `DdbCocoaWidgetProtocol`.
  - Cairo drawing (`render.c`, `ruler.c`, `waveform.c`) -> CoreGraphics (`CGContext`) / AppKit with Retina/HiDPI support.
  - `config_dialog.c` -> AppKit `NSPanel`/`NSWindow` with `NSColorWell` (alpha enabled) and native controls.
  - Build/install tooling -> macOS `.dylib` build linking `-framework Cocoa -lsqlite3`.
