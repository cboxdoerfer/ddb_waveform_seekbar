# Data Flow

## End-to-End Pipeline

```
DB_EV_SONGSTARTED
       │
       ▼
Background Decode Thread (waveform_get_wavedata)
       │
       ├──► Cache Hit (cache.c / wavecache.db)
       │         │
       │         ▼
       │    waveform_db_read() ──► w->wave (under w->mutex)
       │
       └──► Cache Miss ──► queue_add(uri) (utils.c)
                                 │
                                 ▼
                      waveform_generate_wavedata()
                        - Lookup DB_decoder_t via :DECODER
                        - dec->open / dec->init / dec->read
                        - deadbeef->pcm_convert() -> 32-bit float PCM
                        - Per-chunk, per-channel: compute (max, min, rms)
                        - Quantize to int16: (short)(val * 1000)
                        - Periodically copy partial data -> w->wave + trigger redraw
                                 │
                                 ▼
                      waveform_db_write() (if CONFIG_CACHE_ENABLED)
                      queue_pop(uri)
                      Final copy -> w->wave (under w->mutex)
                                 │
                                 ▼
                      Dispatch Redraw to Main Thread
                                 │
                                 ▼
UI Thread: Resample & Offscreen Render
       │
       ├──► waveform_render_data_build(w->wave, width, downmix_mono) (render.c)
       │      - Buckets wavedata_t into `width` columns of {max, min, rms}
       │      - Optional downmix to mono
       │
       ├──► Draw unplayed surface (surf) with colors.fg / colors.rms
       │      - Spikes (filled or stroked polygon) or Bars (vertical lines)
       │      - Optional log scale (sample_log_scale) & SoundCloud gradient
       │
       └──► Draw played surface (surf_shaded)
              - Either re-rendered with colors_shaded (if CONFIG_SHADE_WAVEFORM)
              - Or unplayed waveform overlaid with semi-transparent colors.pb
                                 │
                                 ▼
UI Thread: Paint / Refresh Tick (every CONFIG_REFRESH_INTERVAL ms)
       │
       ├──► Composite `surf` (full width)
       ├──► Composite `surf_shaded` clipped to [0, playhead_x - cursor_width]
       ├──► Draw playhead cursor at playhead_x
       ├──► If dragging: draw seek cursor + HH:MM:SS tooltip
       └──► If CONFIG_DISPLAY_RULER: render time ruler (ruler.c)
```

## Key Data Structures

### `wavedata_t` (Decoded / Cached Representation)
- `short *data`: Interleaved array of `VALUES_PER_SAMPLE` (`3`) values per channel per bucket:
  `[ch0_max, ch0_min, ch0_rms, ch1_max, ch1_min, ch1_rms, ...]`
- Each value is a float in `[-1.0, 1.0]` (or `[0.0, 1.0]` for RMS) scaled by `1000` and stored as `short`.
- Default resolution: `CONFIG_NUM_SAMPLES` (`2048`, up to `MAX_SAMPLES = 4096`) buckets per channel.
- Stored verbatim as a SQLite `BLOB` in table `wave(path TEXT PRIMARY KEY, channels INTEGER, compression INTEGER, data BLOB)`.
- Cache key (`waveform_format_uri`): `<uri>` for normal tracks, `<tracknum><uri>` for subtracks (`DDB_IS_SUBTRACK`, e.g., CUE sheets).

### `waveform_data_render_t` (Per-Pixel Render Representation)
- `waveform_sample_t **samples`: `[num_channels][width]`, where each `waveform_sample_t` holds `{ float max, min, rms }` normalized back to `[-1.0, 1.0]`.
- Rebuilt on resize, config change, or new waveform data; freed immediately after drawing into the offscreen surfaces.

## Playback & User Interaction Flow

- **Click / Drag:** Records pointer X on press (`seekbar_moving = 1`), updates seek preview position & `HH:MM:SS` tooltip on drag (cancels if pointer moves more than `DISTANCE_THRESHOLD = 100` px outside widget bounds), and sends `DB_EV_SEEK` (in milliseconds) on release.
- **Scroll Wheel:** When `CONFIG_SCROLL_ENABLED`, steps playback forward/backward by `CLAMP(duration / 30, 1s, 1h)` via `DB_EV_SEEK`.
- **Middle Click:** Sends `DB_EV_TOGGLE_PAUSE`.
- **Right Click:** Opens context menu with "Configure" (visual properties dialog).
- **Track Context Action:** "Remove Waveform From Cache" (`waveform_lookup`) deletes cached rows for selected playlist tracks.
- **Streaming Tracks:** Non-local tracks (`!deadbeef->is_local_file(uri)`) skip decoding/caching, stop the refresh timer, and display `"Streaming..."`.
