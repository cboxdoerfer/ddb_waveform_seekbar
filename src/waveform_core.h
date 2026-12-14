#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <deadbeef/deadbeef.h>
#include "waveform.h"

#define WAVEFORM_VALUES_PER_SAMPLE (3)
#define WAVEFORM_MAX_CHANNELS (6)
#define WAVEFORM_MAX_SAMPLES (4096)

typedef bool (*waveform_cancel_cb) (void *user_data);
typedef void (*waveform_progress_cb) (void *user_data,
                                      const short *data,
                                      size_t data_len,
                                      int channels,
                                      bool is_initial_clear);

color_t
waveform_color_contrast (const color_t *color);

void
waveform_colors_from_config (waveform_colors_t *colors, waveform_colors_t *colors_shaded);

int
waveform_make_cache_dir (char *path, size_t size);

char *
waveform_format_uri (DB_playItem_t *it, const char *uri);

int
waveform_valid_track (DB_playItem_t *it, const char *uri);

int
waveform_is_cached (DB_playItem_t *it, const char *uri);

int
waveform_delete (DB_playItem_t *it, const char *uri);

void
waveform_db_cache_write (DB_playItem_t *it, const wavedata_t *wavedata);

size_t
waveform_db_cache_read (DB_playItem_t *it, const char *uri, short *dest, size_t max_buffer_len, int *channels);

bool
waveform_generate_wavedata (DB_playItem_t *it,
                            wavedata_t *wavedata,
                            size_t max_buffer_len,
                            waveform_progress_cb progress_cb,
                            waveform_cancel_cb cancel_cb,
                            void *user_data);

extern const char waveform_settings_dlg[];
