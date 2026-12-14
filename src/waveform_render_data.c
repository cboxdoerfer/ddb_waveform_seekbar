#include <stdlib.h>
#include <stdbool.h>
#include <math.h>
#include <assert.h>

#include "waveform_render_data.h"

#ifndef MAX
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#endif
#ifndef MIN
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#endif

#define VALUES_PER_SAMPLE (3)

void
waveform_data_render_free (waveform_data_render_t *w_render_ctx)
{
    if (!w_render_ctx) {
        return;
    }

    if (w_render_ctx->samples) {
        for (int ch = 0; ch < w_render_ctx->num_channels; ch++) {
            waveform_sample_t *samples = w_render_ctx->samples[ch];
            if (samples) {
                free (samples);
                w_render_ctx->samples[ch] = NULL;
            }
        }
        free (w_render_ctx->samples);
        w_render_ctx->samples = NULL;
    }
    free (w_render_ctx);
    w_render_ctx = NULL;

    return;
}

waveform_data_render_t *
waveform_data_render_new (int channels, int width)
{
    if (channels <= 0 || width <= 0) {
        return NULL;
    }

    waveform_data_render_t *w_render_ctx = calloc (1, sizeof (waveform_data_render_t));
    assert (w_render_ctx != NULL);

    w_render_ctx->samples = calloc (channels, sizeof (waveform_sample_t *));
    assert (w_render_ctx->samples != NULL);

    for (int ch = 0; ch < channels; ch++) {
        w_render_ctx->samples[ch] = calloc (width, sizeof (waveform_sample_t));
        assert (w_render_ctx->samples[ch] != NULL);
    }

    w_render_ctx->num_channels = channels;
    w_render_ctx->num_samples = width;

    return w_render_ctx;
}

static int
waveform_data_render_build_sample (wavedata_t *wave_data,
                                   waveform_sample_t *sample,
                                   int sample_size,
                                   int channel,
                                   double start,
                                   double end)
{
    const int ch_offset = channel * VALUES_PER_SAMPLE;
    const int total_frames = (int)(wave_data->data_len / (size_t)sample_size);
    if (total_frames <= 0) {
        return 0;
    }

    int i_start = (int)floor (start);
    int i_end = (int)floor (end);
    if (i_start < 0) {
        i_start = 0;
    }
    if (i_start >= total_frames) {
        i_start = total_frames - 1;
    }
    if (i_end <= i_start) {
        i_end = i_start + 1;
    }
    if (i_end > total_frames) {
        i_end = total_frames;
    }

    int counter = 0;
    for (int i = i_start; i < i_end; i++) {
        int index = i * sample_size + ch_offset;
        if (index + 2 >= (int)wave_data->data_len) {
            break;
        }
        float s_max = MAX (-1.0f, MIN (1.0f, (float)wave_data->data[index] / 1000.f));
        float s_min = MAX (-1.0f, MIN (1.0f, (float)wave_data->data[index + 1] / 1000.f));
        float s_rms = MAX (0.0f, MIN (1.0f, (float)wave_data->data[index + 2] / 1000.f));
        sample->max = MAX (sample->max, s_max);
        sample->min = MIN (sample->min, s_min);
        sample->rms += s_rms * s_rms;
        counter++;
    }

    return counter;
}

waveform_data_render_t *
waveform_render_data_build (wavedata_t *wave_data, int width, bool downmix_mono)
{
    if (!wave_data || !wave_data->data || wave_data->channels <= 0 || width <= 0) {
        return NULL;
    }
    const int channels_data = wave_data->channels;

    const int channels_render = downmix_mono ? 1 : channels_data;
    const int sample_size = VALUES_PER_SAMPLE * channels_data;
    const int total_frames = (int)(wave_data->data_len / (size_t)sample_size);
    const double num_samples_per_x = (double)total_frames / (double)width;

    waveform_data_render_t *w_render_ctx = waveform_data_render_new (channels_render, width);
    if (!w_render_ctx) {
        return NULL;
    }

    for (int ch = 0; ch < w_render_ctx->num_channels; ch++) {
        waveform_sample_t *samples = w_render_ctx->samples[ch];

        double d_start = 0.;

        for (int x = 0; x < width; x++) {
            const double d_end = (x == width - 1) ? (double)total_frames : (x + 1) * num_samples_per_x;
            waveform_sample_t *sample = &samples[x];
            sample->max = -1.0f;
            sample->min = 1.0f;
            sample->rms = 0.0f;

            int counter = 0;
            if (downmix_mono) {
                for (int ch_data = 0; ch_data < channels_data; ch_data++) {
                    counter += waveform_data_render_build_sample (wave_data,
                                                                 sample,
                                                                 sample_size,
                                                                 ch_data,
                                                                 d_start,
                                                                 d_end);
                }
            }
            else {
                counter += waveform_data_render_build_sample (wave_data,
                                                             sample,
                                                             sample_size,
                                                             ch,
                                                             d_start,
                                                             d_end);
            }

            if (counter > 0) {
                sample->rms = sqrtf (sample->rms / counter);
            }
            else {
                sample->max = 0.f;
                sample->min = 0.f;
                sample->rms = 0.f;
            }

            d_start = d_end;
        }
    }

    return w_render_ctx;
}

/* copied from ardour3 */
static inline float
_log_meter (float power, double lower_db, double upper_db, double non_linearity)
{
    return (power < lower_db ? 0.0 : pow ((power - lower_db) / (upper_db - lower_db), non_linearity));
}

static inline float
alt_log_meter (float power)
{
    return _log_meter (power, -192.0, 0.0, 8.0);
}

static inline float
coefficient_to_dB (float coeff)
{
    return 20.0f * log10 (coeff);
}
/* end of ardour copy */

float
sample_log_scale (float sample)
{
    if (sample == 0.0f) {
        return 0.0f;
    }
    float mag = fabsf (sample);
    if (mag > 1.0f) {
        mag = 1.0f;
    }
    float scaled = alt_log_meter (coefficient_to_dB (mag));
    return sample > 0.0f ? scaled : -scaled;
}

float
sample_value_scale (float value, float scale, bool log_scale)
{
    if (log_scale) {
        value = sample_log_scale (value);
    }

    return value * scale;
}
