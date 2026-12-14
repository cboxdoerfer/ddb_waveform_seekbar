# Build Setup

## Linux (GTK+2 / GTK+3)

### Prerequisites
- `gcc` (or `clang`), `make`, `pkg-config`
- DeaDBeeF development headers (`<deadbeef/deadbeef.h>`, `<deadbeef/gtkui_api.h>`)
- `sqlite3` development library (`-lsqlite3`)
- `gtk+-2.0` and/or `gtk+-3.0` development packages

### Build & Install
```bash
make          # builds gtk2/ddb_misc_waveform_GTK2.so and gtk3/ddb_misc_waveform_GTK3.so
make gtk2     # GTK+2 target only
make gtk3     # GTK+3 target only
make clean    # removes gtk2/ and gtk3/ directories
./userinstall.sh   # installs into ~/.local/lib/deadbeef/
./userremove.sh    # removes from ~/.local/lib/deadbeef/
```

Compiler flags in `Makefile`:
- `CFLAGS += -Wall -O2 -g -fPIC -std=c99 -D_GNU_SOURCE`
- `LDFLAGS += -shared`

---

## macOS (CocoaUI — Planned)

### Prerequisites
- Xcode Command Line Tools (`clang`)
- Local DeaDBeeF source tree at `../deadbeef` (for headers):
  - `../deadbeef/include` (`<deadbeef/deadbeef.h>`, API v1.21)
  - `../deadbeef/plugins/cocoaui` (`cocoaui_api.h`)
- System frameworks & libraries (included in macOS SDK):
  - `-framework Cocoa` (AppKit, Foundation, CoreGraphics)
  - `-lsqlite3`

### Output & Install Location
- **Binary format:** Dynamic library (`.dylib`), e.g. `ddb_misc_waveform_cocoa.dylib`, built with `clang -dynamiclib -fobjc-arc`.
- **Entry symbol:** Must export `DB_plugin_t *ddb_misc_waveform_cocoa_load(DB_functions_t *ddb)` (matching the `.dylib` basename).
- **Install directory:**
  ```
  ~/Library/Application Support/Deadbeef/Plugins/
  ```
  (Verified in `../deadbeef/src/plugins.c` under `OSX_APPBUNDLE`.)
- **Cache directory:** Returned by `deadbeef->get_system_dir(DDB_SYS_DIR_CACHE)` (typically `~/Library/Caches/Deadbeef/`), with `waveform_seekbar/wavecache.db` stored underneath.

### Notes
- Do **not** link against GTK, GLib, or Cairo on macOS.
- `cocoaui_api.h` only declares Objective-C protocols and a C struct (`ddb_cocoaui_api_t`), so the plugin does **not** need to link against the DeaDBeeF app binary or bundle.
- `support.c` and `draw_utils.c` should be excluded from the macOS target.
