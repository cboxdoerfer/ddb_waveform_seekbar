#include <stdlib.h>
#include <stdbool.h>
#include <sys/param.h>
#include <math.h>
#include <assert.h>

#include "waveform_render_data.h"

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

    float min = 1.0;
    float max = -1.0;
    float rms = 0.0;

    const int s_end = floorf (sample_size * end);

    int counter = 0;
    for (int i = floor(start); i < ceil(end); i++) {
        for (int pos = i * sample_size; pos < s_end; pos += sample_size, counter++) {
            int index = pos + ch_offset;
            float s_max = (float)wave_data->data[index]/1000;
            float s_min = (float)wave_data->data[index+1]/1000;
            float s_rms = (float)wave_data->data[index+2]/1000;
            max = MAX (max, s_max);
            min = MIN (min, s_min);
            rms += s_rms * s_rms;
        }
    }

    sample->max = max;
    sample->min = min;
    sample->rms = rms;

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
    const double num_samples_per_x = wave_data->data_len / (double)(width * sample_size);

    waveform_data_render_t *w_render_ctx = waveform_data_render_new (channels_render, width);
    if (!w_render_ctx) {
        return NULL;
    }

    for (int ch = 0; ch < w_render_ctx->num_channels; ch++) {
        waveform_sample_t *samples = w_render_ctx->samples[ch];

        double d_start = 0.;

        for (int x = 0; x < width; x++) {
            const double d_end = MAX ((x + 1) * num_samples_per_x, 1.);
            waveform_sample_t *sample = &samples[x];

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

            sample->rms /= counter;
            sample->rms = sqrt (sample->rms);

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
    float sample_log = 0.0;
    if (sample > 0.0) {
        sample_log = alt_log_meter (coefficient_to_dB (sample));
    }
    else {
        sample_log = -alt_log_meter (coefficient_to_dB (-sample));
    }

    return sample_log;
}

float
sample_value_scale (float value, float scale, bool log_scale)
{
    if (log_scale) {
        value = sample_log_scale (value);
    }

    return value * scale;
}
