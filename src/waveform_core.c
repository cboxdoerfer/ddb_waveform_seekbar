#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#endif

#ifndef MAX
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#endif
#ifndef MIN
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#endif
#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

#include "cache.h"
#include "config.h"
#include "waveform_core.h"

const char waveform_settings_dlg[] =
    "property \"Refresh interval (ms): \"           spinbtn[10,1000,1] "        CONFSTR_WF_REFRESH_INTERVAL    " 33 ;\n"
    "property \"Border width: \"                    spinbtn[0,1,1] "            CONFSTR_WF_BORDER_WIDTH         " 1 ;\n"
    "property \"Cursor width: \"                    spinbtn[0,3,1] "            CONFSTR_WF_CURSOR_WIDTH         " 3 ;\n"
    "property \"Font size: \"                       spinbtn[8,20,1] "           CONFSTR_WF_FONT_SIZE           " 18 ;\n"
    "property \"Ignore files longer than x minutes "
                "(-1 scans every file): \"          spinbtn[-1,9999,1] "        CONFSTR_WF_MAX_FILE_LENGTH    " 180 ;\n"
    "property \"Use cache \"                        checkbox "                  CONFSTR_WF_CACHE_ENABLED        " 1 ;\n"
    "property \"Scroll wheel to seek \"             checkbox "                  CONFSTR_WF_SCROLL_ENABLED       " 1 ;\n"
    "property \"Number of samples (per channel): \" spinbtn[2048,4096,2048] "   CONFSTR_WF_NUM_SAMPLES       " 2048 ;\n"
;

color_t
waveform_color_contrast (const color_t *color)
{
    double a = 1.0 - (2.0 * color->r + 3.0 * color->g + color->b) / 6.0;
    if (a < 0.5) {
        a = 0.0;
    }
    else {
        a = 1.0;
    }

    color_t color_cont = {
        .r = a,
        .g = a,
        .b = a,
        .a = 1.0,
    };
    return color_cont;
}

void
waveform_colors_from_config (waveform_colors_t *colors, waveform_colors_t *colors_shaded)
{
    if (!colors || !colors_shaded) {
        return;
    }

    colors->fg = (color_t) {
        CONFIG_FG_COLOR.red / 65535.f,
        CONFIG_FG_COLOR.green / 65535.f,
        CONFIG_FG_COLOR.blue / 65535.f,
        CONFIG_FG_ALPHA / 65535.f
    };
    colors->bg = (color_t) {
        CONFIG_BG_COLOR.red / 65535.f,
        CONFIG_BG_COLOR.green / 65535.f,
        CONFIG_BG_COLOR.blue / 65535.f,
        CONFIG_BG_ALPHA / 65535.f
    };
    colors->rms = (color_t) {
        CONFIG_FG_RMS_COLOR.red / 65535.f,
        CONFIG_FG_RMS_COLOR.green / 65535.f,
        CONFIG_FG_RMS_COLOR.blue / 65535.f,
        CONFIG_FG_RMS_ALPHA / 65535.f
    };
    colors->pb = (color_t) {
        CONFIG_PB_COLOR.red / 65535.f,
        CONFIG_PB_COLOR.green / 65535.f,
        CONFIG_PB_COLOR.blue / 65535.f,
        CONFIG_PB_ALPHA / 65535.f
    };
    colors->rlr = (color_t) {
        CONFIG_RLR_COLOR.red / 65535.f,
        CONFIG_RLR_COLOR.green / 65535.f,
        CONFIG_RLR_COLOR.blue / 65535.f,
        CONFIG_RLR_ALPHA / 65535.f
    };

    colors->font = waveform_color_contrast (&colors->bg);
    colors->font_pb = waveform_color_contrast (&colors->pb);

    colors_shaded->fg = colors->pb;
    colors_shaded->bg = colors->bg;
    colors_shaded->pb = colors->pb;
    colors_shaded->pb.a = CONFIG_PB_ALPHA / 65535.f;
    colors_shaded->rms = (color_t) {
        0.8 * colors->pb.r,
        0.8 * colors->pb.g,
        0.8 * colors->pb.b,
        1.0
    };
}

static int
waveform_mkdir_one (const char *dir, mode_t mode)
{
#ifdef _WIN32
    (void)mode;
    return _mkdir (dir);
#else
    return mkdir (dir, mode);
#endif
}

static int
waveform_mkdir_p (const char *dir, mode_t mode)
{
    if (!dir || !dir[0]) {
        return -1;
    }
    char tmp[PATH_MAX];
    int n = snprintf (tmp, sizeof (tmp), "%s", dir);
    if (n < 0 || (size_t)n >= sizeof (tmp)) {
        return -1;
    }
    if (tmp[n - 1] == '/' || tmp[n - 1] == '\\') {
        tmp[n - 1] = '\0';
    }
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/' || *p == '\\') {
            char sep = *p;
            *p = '\0';
            if (waveform_mkdir_one (tmp, mode) != 0 && errno != EEXIST) {
                return -1;
            }
            *p = sep;
        }
    }
    if (waveform_mkdir_one (tmp, mode) != 0 && errno != EEXIST) {
        return -1;
    }
    return 0;
}

int
waveform_make_cache_dir (char *path, size_t size)
{
    if (!path || size == 0) {
        return -1;
    }
    const char *cache_dir = deadbeef->get_system_dir (DDB_SYS_DIR_CACHE);
    if (!cache_dir || !cache_dir[0]) {
        return -1;
    }
    int n = snprintf (path, size, "%s/waveform_seekbar", cache_dir);
    if (n < 0 || (size_t)n >= size) {
        return -1;
    }
    return waveform_mkdir_p (path, 0755);
}

char *
waveform_format_uri (DB_playItem_t *it, const char *uri)
{
    if (!it || !uri) {
        return NULL;
    }
    const size_t key_len = strlen (uri) + 16;
    char *key = malloc (key_len);
    if (!key) {
        return NULL;
    }
    if (deadbeef->pl_get_item_flags (it) & DDB_IS_SUBTRACK) {
        int subtrack = deadbeef->pl_find_meta_int (it, ":TRACKNUM", 0);
        snprintf (key, key_len, "%d%s", subtrack, uri);
    }
    else {
        snprintf (key, key_len, "%s", uri);
    }
    return key;
}

int
waveform_valid_track (DB_playItem_t *it, const char *uri)
{
    if (!it || !uri) {
        return 0;
    }
    if (!deadbeef->is_local_file (uri)) {
        return 0;
    }
    if (deadbeef->pl_get_item_duration (it) / 60 >= CONFIG_MAX_FILE_LENGTH && CONFIG_MAX_FILE_LENGTH != -1) {
        return 0;
    }

    deadbeef->pl_lock ();
    const char *file_meta = deadbeef->pl_find_meta_raw (it, ":FILETYPE");
    if (file_meta && strcmp (file_meta, "cdda") == 0) {
        deadbeef->pl_unlock ();
        return 0;
    }
    deadbeef->pl_unlock ();
    return 1;
}

int
waveform_is_cached (DB_playItem_t *it, const char *uri)
{
    char *key = waveform_format_uri (it, uri);
    if (!key) {
        return 0;
    }
    int result = waveform_db_cached (key);
    free (key);
    return result;
}

int
waveform_delete (DB_playItem_t *it, const char *uri)
{
    char *key = waveform_format_uri (it, uri);
    if (!key) {
        return 0;
    }
    int result = waveform_db_delete (key);
    free (key);
    return result;
}

void
waveform_db_cache_write (DB_playItem_t *it, const wavedata_t *wavedata)
{
    if (!it || !wavedata || !wavedata->fname || !wavedata->data) {
        return;
    }
    char *key = waveform_format_uri (it, wavedata->fname);
    if (!key) {
        return;
    }
    waveform_db_write (key, wavedata->data, (int)(wavedata->data_len * sizeof (short)), wavedata->channels, 0);
    free (key);
}

size_t
waveform_db_cache_read (DB_playItem_t *it, const char *uri, short *dest, size_t max_buffer_len, int *channels)
{
    if (!it || !uri || !dest || max_buffer_len == 0 || !channels) {
        return 0;
    }
    char *key = waveform_format_uri (it, uri);
    if (!key) {
        return 0;
    }
    int read_count = waveform_db_read (key, dest, (int)max_buffer_len, channels);
    free (key);
    return read_count > 0 ? (size_t)read_count : 0;
}

bool
waveform_generate_wavedata (DB_playItem_t *it,
                            wavedata_t *wavedata,
                            size_t max_buffer_len,
                            waveform_progress_cb progress_cb,
                            waveform_cancel_cb cancel_cb,
                            void *user_data)
{
    if (!it || !wavedata || !wavedata->data || max_buffer_len == 0) {
        return false;
    }

    const double width = CONFIG_NUM_SAMPLES;
    DB_fileinfo_t *fileinfo = NULL;
    float *data = NULL;
    float *buffer = NULL;
    bool ok = false;

    deadbeef->pl_lock ();
    const char *dec_meta = deadbeef->pl_find_meta_raw (it, ":DECODER");
    char decoder_id[100] = "";
    DB_decoder_t *dec = NULL;
    if (dec_meta) {
        snprintf (decoder_id, sizeof (decoder_id), "%s", dec_meta);
        DB_decoder_t **decoders = deadbeef->plug_get_decoder_list ();
        for (int i = 0; decoders[i]; i++) {
            if (!strcmp (decoders[i]->plugin.id, decoder_id)) {
                dec = decoders[i];
                break;
            }
        }
    }
    deadbeef->pl_unlock ();

    wavedata->data_len = 0;
    wavedata->channels = 0;

    if (dec && dec->open) {
        fileinfo = dec->open (0);
        if (fileinfo && dec->init (fileinfo, DB_PLAYITEM (it)) != 0) {
            deadbeef->pl_lock ();
            fprintf (stderr, "waveform: failed to decode file %s\n", deadbeef->pl_find_meta (it, ":URI"));
            deadbeef->pl_unlock ();
            goto out;
        }
        if (fileinfo) {
            const float duration = deadbeef->pl_get_item_duration (it);
            if (duration <= 0) {
                goto out;
            }
            const int num_updates = MAX (1, (int)(floorf (duration) / 30));
            const int update_after_nsamples = MAX (1, (int)(width / num_updates));
            const int bytes_per_sample = fileinfo->fmt.bps / 8;
            const int samplesize = fileinfo->fmt.channels * bytes_per_sample;
            if (samplesize <= 0 || fileinfo->fmt.channels <= 0 || fileinfo->fmt.samplerate <= 0) {
                goto out;
            }
            const int64_t nsamples_per_channel = (int64_t)llround ((double)duration * (double)fileinfo->fmt.samplerate);
            const double samples_per_bucket = (nsamples_per_channel > 0 && width > 0)
                ? ((double)nsamples_per_channel / width)
                : 1.0;
            const int chunk_frames = 4096;
            const int out_channels = MIN (fileinfo->fmt.channels, WAVEFORM_MAX_CHANNELS);

            if (progress_cb) {
                progress_cb (user_data, NULL, 0, out_channels, true);
            }

            const size_t data_floats = (size_t)chunk_frames * (size_t)fileinfo->fmt.channels;
            data = calloc (data_floats, sizeof (float));
            if (!data) {
                trace ("waveform: out of memory.\n");
                goto out;
            }

            const size_t buffer_bytes = (size_t)chunk_frames * (size_t)samplesize;
            buffer = calloc (1, buffer_bytes);
            if (!buffer) {
                trace ("waveform: out of memory.\n");
                goto out;
            }

            ddb_waveformat_t out_fmt = {
                .bps = 32,
                .channels = fileinfo->fmt.channels,
                .samplerate = fileinfo->fmt.samplerate,
                .channelmask = fileinfo->fmt.channelmask,
                .is_float = 1,
            };

            int update_counter = 0;
            int eof = 0;
            int counter = 0;
            int64_t bucket_idx = 0;
            bool was_cancelled = false;
            while (!eof) {
                if (cancel_cb && cancel_cb (user_data)) {
                    was_cancelled = true;
                    break;
                }
                if ((size_t)(counter + out_channels * WAVEFORM_VALUES_PER_SAMPLE) > max_buffer_len) {
                    break;
                }

                int64_t bucket_frames = 1;
                if (samples_per_bucket > 1.0) {
                    int64_t start_frame = (int64_t)llround ((double)bucket_idx * samples_per_bucket);
                    int64_t end_frame = (int64_t)llround ((double)(bucket_idx + 1) * samples_per_bucket);
                    bucket_frames = MAX (1, end_frame - start_frame);
                }

                float ch_min[WAVEFORM_MAX_CHANNELS];
                float ch_max[WAVEFORM_MAX_CHANNELS];
                double ch_rms[WAVEFORM_MAX_CHANNELS];
                for (int ch = 0; ch < out_channels; ch++) {
                    ch_min[ch] = 1.0f;
                    ch_max[ch] = -1.0f;
                    ch_rms[ch] = 0.0;
                }

                int64_t frames_read = 0;
                bool cancelled = false;
                while (frames_read < bucket_frames && !eof) {
                    int64_t want_frames = MIN (bucket_frames - frames_read, (int64_t)chunk_frames);
                    long want_bytes = (long)want_frames * samplesize;
                    long sz = 0;
                    while (sz < want_bytes) {
                        if (cancel_cb && cancel_cb (user_data)) {
                            cancelled = true;
                            break;
                        }
                        int r = dec->read (fileinfo, (char *)buffer + sz, (int)(want_bytes - sz));
                        if (r <= 0) {
                            eof = 1;
                            break;
                        }
                        sz += r;
                    }
                    if (cancelled || sz <= 0) {
                        break;
                    }

                    int n_samples = (int)(sz / samplesize);
                    if (n_samples <= 0) {
                        break;
                    }

                    deadbeef->pcm_convert (&fileinfo->fmt, (char *)buffer, &out_fmt, (char *)data, n_samples * samplesize);

                    for (int ch = 0; ch < out_channels; ch++) {
                        for (int sample = 0; sample < n_samples; sample++) {
                            size_t idx = (size_t)sample * (size_t)fileinfo->fmt.channels + (size_t)ch;
                            if (idx >= data_floats) {
                                fprintf (stderr, "index error!\n");
                                break;
                            }
                            const float sample_val = data[idx];
                            ch_max[ch] = MAX (ch_max[ch], sample_val);
                            ch_min[ch] = MIN (ch_min[ch], sample_val);
                            ch_rms[ch] += (double)sample_val * (double)sample_val;
                        }
                    }
                    frames_read += n_samples;
                }

                if (cancelled) {
                    was_cancelled = true;
                    break;
                }
                if (frames_read <= 0) {
                    break;
                }

                for (int ch = 0; ch < out_channels; ch++) {
                    float cmax = MAX (-1.0f, MIN (1.0f, ch_max[ch]));
                    float cmin = MAX (-1.0f, MIN (1.0f, ch_min[ch]));
                    float rms = (float)sqrt (ch_rms[ch] / (double)frames_read);
                    rms = MAX (0.0f, MIN (1.0f, rms));
                    wavedata->data[counter] = (short)lroundf (cmax * 1000.0f);
                    wavedata->data[counter + 1] = (short)lroundf (cmin * 1000.0f);
                    wavedata->data[counter + 2] = (short)lroundf (rms * 1000.0f);
                    counter += WAVEFORM_VALUES_PER_SAMPLE;
                }
                bucket_idx++;

                if (update_counter == update_after_nsamples) {
                    if (progress_cb) {
                        DB_playItem_t *playing = deadbeef->streamer_get_playing_track ();
                        if (playing) {
                            if (playing == it) {
                                progress_cb (user_data, wavedata->data, (size_t)counter, out_channels, false);
                            }
                            deadbeef->pl_item_unref (playing);
                        }
                    }
                    update_counter = 0;
                }
                update_counter++;
            }

            if (!was_cancelled && counter > 0) {
                deadbeef->pl_lock ();
                const char *meta_uri = deadbeef->pl_find_meta_raw (it, ":URI");
                wavedata->fname = meta_uri ? strdup (meta_uri) : NULL;
                deadbeef->pl_unlock ();
                wavedata->data_len = (size_t)counter;
                wavedata->channels = out_channels;
                ok = true;
            }
        }
    }

out:
    if (data) {
        free (data);
    }
    if (buffer) {
        free (buffer);
    }
    if (dec && fileinfo) {
        dec->free (fileinfo);
    }

    return ok;
}
