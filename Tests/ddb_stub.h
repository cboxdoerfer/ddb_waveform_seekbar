#pragma once

#include <stdint.h>
#include <stddef.h>

void ddb_stub_reset (void);
void ddb_stub_set_cache_dir (const char *dir);
void ddb_stub_set_item_flags (uint32_t flags);
void ddb_stub_set_tracknum (int tracknum);
void ddb_stub_set_mock_pcm (const float *samples,
                            size_t num_frames,
                            int channels,
                            int samplerate,
                            float duration,
                            int max_read_bytes,
                            int fail_init);
