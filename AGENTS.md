# AGENTS.md

## Project Overview

`ddb_waveform_seekbar` is a Waveform Seekbar plugin for the [DeaDBeeF](https://deadbeef.sourceforge.io/) audio player (GPLv2). It decodes audio tracks in the background into min/max/RMS peak data, caches waveforms in SQLite, renders them with configurable styles (spikes/bars, fill, SoundCloud gradient, RMS overlay, log scale, optional time ruler), and supports click/drag/scroll seeking.

The plugin currently supports Linux (GTK+2 / GTK+3 + Cairo) and is being ported to macOS (CocoaUI / AppKit / CoreGraphics).

## Documentation

Read the relevant doc before making changes:

- [Architecture & Portability](docs/ARCHITECTURE.md) — module map, GTKUI vs. CocoaUI (`cocoaui_api.h`) integration, and what is reusable vs. rewritten for macOS.
- [Data Flow](docs/DATA_FLOW.md) — decoding, SQLite caching, resampling, offscreen rendering, and user interaction pipeline.
- [Build Setup](docs/BUILD_SETUP.md) — Linux (`Makefile`) and planned macOS (`.dylib` / CocoaUI) build & install instructions.
- [Coding Guidelines](docs/CODING_GUIDELINES.md) — C99/Obj-C conventions, DeaDBeeF locking/refcounting rules, thread safety, and SQLite practices.

## Reference & Local Planning

- **DeaDBeeF source tree:** `../deadbeef` (headers in `../deadbeef/include/deadbeef/deadbeef.h`, macOS CocoaUI plugin API in `../deadbeef/plugins/cocoaui/cocoaui_api.h`).
- **Local planning (gitignored):** `docs/plans/` (including `docs/plans/bugs.md` with known bugs found during analysis).
