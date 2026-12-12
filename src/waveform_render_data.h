#pragma once

#include <stdbool.h>
#include "waveform.h"

typedef struct {
    float max;
    float min;
    float rms;
} waveform_sample_t;

typedef struct {
    waveform_sample_t **samples;
    int num_channels;
    // samples per channel
    int num_samples;
} waveform_data_render_t;

waveform_data_render_t *
waveform_data_render_new (int channels, int width);

void
waveform_data_render_free (waveform_data_render_t *w_render_ctx);

waveform_data_render_t *
waveform_render_data_build (wavedata_t *wave_data, int width, bool downmix_mono);

float
sample_log_scale (float sample);

float
sample_value_scale (float value, float scale, bool log_scale);
