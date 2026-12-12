/*
    Waveform seekbar plugin for the DeaDBeeF audio player

    Copyright (C) 2014 Christian Boxdörfer <christian.boxdoerfer@posteo.de>

    Based on sndfile-tools waveform by Erik de Castro Lopo.
        waveform.c - v1.04
        Copyright (C) 2007-2012 Erik de Castro Lopo <erikd@mega-nerd.com>
        Copyright (C) 2012 Robin Gareus <robin@gareus.org>
        Copyright (C) 2013 driedfruit <driedfruit@mindloop.net>

    This program is free software; you can redistribute it and/or
    modify it under the terms of the GNU General Public License
    as published by the Free Software Foundation; either version 2
    of the License, or (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program; if not, write to the Free Software
    Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
*/

#include <sys/types.h>
#include <sys/stat.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <assert.h>
#include <math.h>
#include <fcntl.h>
#include <gtk/gtk.h>
#include <deadbeef/deadbeef.h>
#if defined(__has_include) && __has_include(<deadbeef/gtkui_api.h>)
#include <deadbeef/gtkui_api.h>
#else
#include <gtkui_api.h>
#endif

#include "support.h"
#include "cache.h"
#include "config.h"
#include "config_dialog.h"
#include "utils.h"
#include "waveform.h"
#include "waveform_core.h"
#include "render.h"
#include "ruler.h"

#define W_COLOR(X) (X)->r, (X)->g, (X)->b, (X)->a

#define DISTANCE_THRESHOLD (100)


/* Global variables */
DB_functions_t *deadbeef = NULL;
static DB_misc_t plugin;
static ddb_gtkui_t *gtkui_plugin = NULL;

static char cache_path[PATH_MAX];

enum PLAYBACK_STATUS { STOPPED = 0, PLAYING = 1, PAUSED = 2 };
static int playback_status = STOPPED;
static int waveform_instancecount;

typedef struct
{
    ddb_gtkui_widget_t base;
    GtkWidget *popup;
    GtkWidget *popup_item;
    GtkWidget *drawarea;
    GtkWidget *ruler;
    GtkWidget *frame;
    guint drawtimer;
    guint resizetimer;
    guint redraw_idle_id;
    guint ruler_redraw_idle_id;
    guint config_idle_id;
    guint refresh_idle_id;
    int destroying;
    int active_jobs;
    uintptr_t cond;
    wavedata_t *wave;

    waveform_colors_t colors;
    waveform_colors_t colors_shaded;

    size_t max_buffer_len;
    int seekbar_moving;
    float seekbar_move_x;
    float seekbar_move_x_clicked;
    float height;
    float width;
    float pos_last;
    intptr_t mutex;
    cairo_surface_t *surf;
    cairo_surface_t *surf_shaded;
} waveform_t;

typedef struct
{
    double x;
    double y;
} waveform_point_t;

typedef struct
{
    double x1, y1;
    double x2, y2;
} waveform_line_t;

static gboolean
waveform_draw_cb (void *user_data);

static gboolean
waveform_redraw_cb (void *user_data);

static gboolean
ruler_redraw_cb (void *user_data);

static void
waveform_draw (void *user_data, int shaded);

static gboolean
waveform_set_refresh_interval (void *user_data, int interval);

static void
waveform_schedule_redraw (waveform_t *w);

static void
waveform_schedule_ruler_redraw (waveform_t *w);

static void
waveform_colors_update (waveform_t *w)
{
    waveform_colors_from_config (&w->colors, &w->colors_shaded);
}

static int
on_config_changed (void *widget)
{
    waveform_t *w = (waveform_t *) widget;
    load_config ();
    waveform_colors_update (w);
    // enable/disable border
    switch (CONFIG_BORDER_WIDTH) {
        case 0:
            gtk_frame_set_shadow_type ((GtkFrame *)w->frame, GTK_SHADOW_NONE);
            break;
        case 1:
            gtk_frame_set_shadow_type ((GtkFrame *)w->frame, GTK_SHADOW_IN);
            break;
    }
    switch (CONFIG_DISPLAY_RULER) {
        case 0:
            gtk_widget_hide (w->ruler);
            break;
        case 1:
            gtk_widget_show (w->ruler);
            break;
    }

    waveform_set_refresh_interval (w, CONFIG_REFRESH_INTERVAL);
    waveform_schedule_redraw (w);
    waveform_schedule_ruler_redraw (w);
    return 0;
}

enum BORDERS
{
    CORNER_NONE        = 0,
    CORNER_TOPLEFT     = 1,
    CORNER_TOPRIGHT    = 2,
    CORNER_BOTTOMLEFT  = 4,
    CORNER_BOTTOMRIGHT = 8,
    CORNER_ALL         = 15
};

static void
clearlooks_rounded_rectangle (cairo_t * cr,
                              double x,
                              double y,
                              double w,
                              double h,
                              double radius,
                              uint8_t corners)
{
    if (radius < 0.01 || (corners == CORNER_NONE)) {
        cairo_rectangle (cr, x, y, w, h);
        return;
    }

    if (corners & CORNER_TOPLEFT)
        cairo_move_to (cr, x + radius, y);
    else
        cairo_move_to (cr, x, y);

    if (corners & CORNER_TOPRIGHT)
        cairo_arc (cr, x + w - radius, y + radius, radius, M_PI * 1.5, M_PI * 2);
    else
        cairo_line_to (cr, x + w, y);

    if (corners & CORNER_BOTTOMRIGHT)
        cairo_arc (cr, x + w - radius, y + h - radius, radius, 0, M_PI * 0.5);
    else
        cairo_line_to (cr, x + w, y + h);

    if (corners & CORNER_BOTTOMLEFT)
        cairo_arc (cr, x + radius, y + h - radius, radius, M_PI * 0.5, M_PI);
    else
        cairo_line_to (cr, x, y + h);

    if (corners & CORNER_TOPLEFT)
        cairo_arc (cr, x + radius, y + radius, radius, M_PI, M_PI * 1.5);
    else
        cairo_line_to (cr, x, y);

}

static inline void
waveform_draw_cairo_rectangle (cairo_t *cr, color_t *clr, waveform_rect_t *rect)
{
    cairo_set_source_rgba (cr, W_COLOR (clr));
    cairo_rectangle (cr, rect->x, rect->y, rect->width, rect->height);
    cairo_fill (cr);
}

static void
waveform_schedule_redraw (waveform_t *w)
{
    deadbeef->mutex_lock (w->mutex);
    if (!w->destroying && !w->redraw_idle_id) {
        w->redraw_idle_id = g_idle_add (waveform_redraw_cb, w);
    }
    deadbeef->mutex_unlock (w->mutex);
}

static void
waveform_schedule_ruler_redraw (waveform_t *w)
{
    deadbeef->mutex_lock (w->mutex);
    if (!w->destroying && !w->ruler_redraw_idle_id) {
        w->ruler_redraw_idle_id = g_idle_add (ruler_redraw_cb, w);
    }
    deadbeef->mutex_unlock (w->mutex);
}

static gboolean
config_changed_idle_cb (void *user_data)
{
    waveform_t *w = user_data;
    deadbeef->mutex_lock (w->mutex);
    w->config_idle_id = 0;
    int destroying = w->destroying;
    deadbeef->mutex_unlock (w->mutex);
    if (!destroying) {
        on_config_changed (w);
    }
    return FALSE;
}

static void
waveform_schedule_config_changed (waveform_t *w)
{
    deadbeef->mutex_lock (w->mutex);
    if (!w->destroying && !w->config_idle_id) {
        w->config_idle_id = g_idle_add (config_changed_idle_cb, w);
    }
    deadbeef->mutex_unlock (w->mutex);
}

static gboolean
refresh_interval_idle_cb (void *user_data)
{
    waveform_t *w = user_data;
    deadbeef->mutex_lock (w->mutex);
    w->refresh_idle_id = 0;
    int destroying = w->destroying;
    deadbeef->mutex_unlock (w->mutex);
    if (!destroying) {
        waveform_set_refresh_interval (w, CONFIG_REFRESH_INTERVAL);
    }
    return FALSE;
}

static void
waveform_schedule_refresh_interval (waveform_t *w)
{
    deadbeef->mutex_lock (w->mutex);
    if (!w->destroying && !w->refresh_idle_id) {
        w->refresh_idle_id = g_idle_add (refresh_interval_idle_cb, w);
    }
    deadbeef->mutex_unlock (w->mutex);
}

static gboolean
ruler_redraw_cb (void *user_data)
{
    waveform_t *w = user_data;
    deadbeef->mutex_lock (w->mutex);
    w->ruler_redraw_idle_id = 0;
    int destroying = w->destroying;
    deadbeef->mutex_unlock (w->mutex);
    if (!destroying) {
        gtk_widget_queue_draw (w->ruler);
    }
    return FALSE;
}

static gboolean
waveform_draw_cb (void *user_data)
{
    waveform_t *w = user_data;

    DB_playItem_t *trk = deadbeef->streamer_get_playing_track ();
    if (!trk) {
        return FALSE;
    }
    
    GtkAllocation a;
    gtk_widget_get_allocation (w->drawarea, &a);
    const int width = a.width;
    const int height = a.height;
    const float dur = deadbeef->pl_get_item_duration (trk);
    deadbeef->pl_item_unref (trk);
    if (dur <= 0.f || width <= 0 || height <= 0) {
        return TRUE;
    }

    const float pos = (deadbeef->streamer_get_playpos () * width)/ dur;
    if (pos < w->pos_last) {
        w->pos_last = 0;
    }

    const float x = floorf (w->pos_last - CONFIG_CURSOR_WIDTH);
    const float dx = ceilf (pos - w->pos_last + CONFIG_CURSOR_WIDTH);
    gtk_widget_queue_draw_area (w->drawarea, x, 0, dx, height);

    w->pos_last = pos;

    return TRUE;
}

static gboolean
waveform_redraw_cb (void *user_data)
{
    waveform_t *w = user_data;
    deadbeef->mutex_lock (w->mutex);
    w->redraw_idle_id = 0;
    int destroying = w->destroying;
    deadbeef->mutex_unlock (w->mutex);
    if (destroying) {
        return FALSE;
    }
    if (w->resizetimer) {
        g_source_remove (w->resizetimer);
        w->resizetimer = 0;
    }
    waveform_draw (w, 0);
    waveform_draw (w, 1);
    gtk_widget_queue_draw (w->drawarea);
    return FALSE;
}

static void
waveform_draw_text (cairo_t *cr, waveform_colors_t *color, const char *text, double x, double y)
{
    cairo_set_source_rgba (cr, W_COLOR (&color->font));
    cairo_set_font_size (cr, CONFIG_FONT_SIZE);

    cairo_text_extents_t ex;
    cairo_text_extents (cr, text, &ex);
    const double text_x = x - ex.width/2;
    const double text_y = y + ex.height/2;
    cairo_move_to (cr, text_x, text_y);
    cairo_show_text (cr, text);
}

static void
waveform_draw_seeking_cursor (waveform_t *w, cairo_t *cr, float duration, waveform_rect_t *rect)
{
    float seek_pos = floor(CLAMP (w->seekbar_move_x, rect->x, rect->x + rect->width));

    waveform_rect_t cursor_rect = {
        .x = seek_pos - CONFIG_CURSOR_WIDTH,
        .y = rect->y,
        .width = CONFIG_CURSOR_WIDTH,
        .height = rect->height,
    };
    waveform_draw_cairo_rectangle (cr, &w->colors.pb, &cursor_rect);

    if (rect->width <= 0 || duration <= 0.f) {
        return;
    }

    const float cur_time = CLAMP ((seek_pos - rect->x) * duration / rect->width, 0.f, duration);
    const int total_sec = (int)(cur_time + 0.5f);
    const int hr = total_sec / 3600;
    const int mn = (total_sec % 3600) / 60;
    const int sc = total_sec % 60;

    char s[100] = "";
    snprintf (s, sizeof (s), "%02d:%02d:%02d", hr, mn, sc);

    cairo_save (cr);
    cairo_set_font_size (cr, CONFIG_FONT_SIZE);
    cairo_select_font_face (cr,
                            "sans-serif",
                            CAIRO_FONT_SLANT_NORMAL,
                            CAIRO_FONT_WEIGHT_NORMAL);

    cairo_text_extents_t text_size;
    cairo_text_extents (cr, s, &text_size);

    const double pad_x = 10.0;
    const double pad_y = 4.0;
    double rec_width = ceil (text_size.width) + 2.0 * pad_x;
    double rec_height = ceil (text_size.height) + 2.0 * pad_y;
    if (rec_width > rect->width) {
        rec_width = rect->width;
    }
    if (rec_height > rect->height) {
        rec_height = rect->height;
    }

    double rec_pos = floor (seek_pos - rec_width / 2.0);
    if (rec_pos < rect->x) {
        rec_pos = rect->x;
    }
    if (rec_pos + rec_width > rect->x + rect->width) {
        rec_pos = rect->x + rect->width - rec_width;
    }
    double rec_y = floor (rect->y + (rect->height - rec_height) / 2.0);

    cairo_set_source_rgba (cr, w->colors.pb.r, w->colors.pb.g, w->colors.pb.b, 0.8);
    clearlooks_rounded_rectangle (cr, rec_pos, rec_y, rec_width, rec_height, 3, CORNER_ALL);
    cairo_fill (cr);

    double text_x = rec_pos + (rec_width - text_size.width) / 2.0 - text_size.x_bearing;
    double text_y = rec_y + (rec_height - text_size.height) / 2.0 - text_size.y_bearing;
    cairo_move_to (cr, text_x, text_y);
    cairo_set_source_rgba (cr, W_COLOR (&w->colors.font_pb));
    cairo_show_text (cr, s);
    cairo_restore (cr);
}

static void
waveform_seekbar_draw (gpointer user_data, cairo_t *cr, waveform_rect_t *rect)
{
    waveform_t *w = user_data;
    if (playback_status == STOPPED) {
        return;
    }
    DB_playItem_t *trk = deadbeef->streamer_get_playing_track ();
    if (!trk) {
        return;
    }

    const double left = rect->x;
    const double top = rect->y;
    const double width = rect->width;
    const double height = rect->height;

    const float dur = deadbeef->pl_get_item_duration (trk);
    int cursor_width = CONFIG_CURSOR_WIDTH;

    deadbeef->pl_lock ();
    const char *trk_uri = deadbeef->pl_find_meta_raw (trk, ":URI");
    int is_local = trk_uri ? deadbeef->is_local_file (trk_uri) : 0;
    deadbeef->pl_unlock ();

    if (!is_local) {
        if (w->drawtimer) {
            g_source_remove (w->drawtimer);
            w->drawtimer = 0;
        }
        waveform_draw_cairo_rectangle (cr, &w->colors.bg, rect);
        waveform_draw_text (cr, &w->colors, "Streaming...", width/2,height/2);
    }
    else if (dur > 0.f && width > 0 && height > 0) {
        const float pos = (deadbeef->streamer_get_playpos () * width)/ dur + left;
        if (w->width > 0 && w->height > 0 && (height != w->height || width != w->width)) {
            cairo_save (cr);
            cairo_translate (cr, 0, 0);
            cairo_scale (cr, width/w->width, height/w->height);
            cairo_set_source_surface (cr, w->surf_shaded, 0, 0);
            cairo_rectangle (cr, left, top, (pos - cursor_width) / (width/w->width), height / (height/w->height));
            cairo_fill (cr);
            cairo_restore (cr);
        }
        else {
            cairo_set_source_surface (cr, w->surf_shaded, 0, 0);
            cairo_rectangle (cr, left, top, pos - cursor_width, height);
            cairo_fill (cr);
        }

        waveform_rect_t cursor_rect = {
            .x = pos - cursor_width,
            .y = top,
            .width = cursor_width,
            .height = height,
        };
        waveform_draw_cairo_rectangle (cr, &w->colors.pb, &cursor_rect);

        if (w->seekbar_moving && dur >= 0) {
            waveform_draw_seeking_cursor (w, cr, dur, rect);
        }
    }

    deadbeef->pl_item_unref (trk);
}

static cairo_surface_t *
waveform_draw_surface_update (cairo_surface_t *surface, double width, double height)
{
    if (!surface || cairo_image_surface_get_width (surface) != width || cairo_image_surface_get_height (surface) != height) {
        if (surface) {
            cairo_surface_destroy (surface);
            surface = NULL;
        }
        surface = cairo_image_surface_create (CAIRO_FORMAT_RGB24, width, height);
    }
    return surface;
}

static void
waveform_draw (void *user_data, int shaded)
{
    waveform_t *w = user_data;
    GtkAllocation a;
    gtk_widget_get_allocation (w->drawarea, &a);

    const int width = a.width;
    const int height = a.height;

    w->width = width;
    w->height = height;

    cairo_surface_t *surface;
    if (!shaded) {
        w->surf = waveform_draw_surface_update (w->surf, width, height);
        surface = w->surf;
    }
    else {
        w->surf_shaded = waveform_draw_surface_update (w->surf_shaded, width, height);
        surface = w->surf_shaded;
    }

    cairo_surface_flush (surface);
    cairo_t *cr = cairo_create (surface);
    assert (cr != NULL);

    deadbeef->mutex_lock (w->mutex);
    waveform_data_render_t *w_render_ctx = waveform_render_data_build (w->wave, width, CONFIG_MIX_TO_MONO);
    deadbeef->mutex_unlock (w->mutex);

    // Draw background
    waveform_rect_t bg_rect = {
        .x = 0,
        .y = 0,
        .width = width,
        .height = height,
    };
    waveform_draw_cairo_rectangle (cr, &w->colors.bg, &bg_rect);

    if (w_render_ctx) {

        const int channels = w_render_ctx->num_channels;
        const double channel_height = height/channels;
        const double waveform_height = 0.9 * channel_height;
        const double x = 0.0;
        double y = (channel_height - waveform_height)/2;

        waveform_colors_t *colors = &w->colors;
        if (CONFIG_SHADE_WAVEFORM && shaded) {
            colors = &w->colors_shaded;
        }

        for (int ch = 0; ch < channels; ch++, y += channel_height) {
            waveform_sample_t *samples = w_render_ctx->samples[ch];
            waveform_rect_t rect = {
                .x = x,
                .y = y,
                .width = width,
                .height = waveform_height,
            };
            switch (CONFIG_RENDER_METHOD) {
                case SPIKES:
                    waveform_draw_wave_default (samples, colors, cr, &rect);
                    break;
                case BARS:
                    waveform_draw_wave_bars (samples, colors, cr, &rect);
                    break;
                default:
                    waveform_draw_wave_default (samples, colors, cr, &rect);
                    break;
            }
        }
        if (!CONFIG_SHADE_WAVEFORM && shaded == 1) {
            waveform_draw_cairo_rectangle (cr, &w->colors_shaded.pb, &bg_rect);
        }

        waveform_data_render_free (w_render_ctx);
    }

    cairo_destroy (cr);
    return;
}

static void
waveform_scale (void *user_data, cairo_t *cr, waveform_rect_t *rect)
{
    waveform_t *w = user_data;

    if (!w->surf || w->width <= 0 || w->height <= 0 || rect->width <= 0 || rect->height <= 0) {
        return;
    }
    if (rect->height != w->height || rect->width != w->width) {
        cairo_save (cr);
        cairo_translate (cr, rect->x, rect->y);
        cairo_scale (cr, rect->width/w->width, rect->height/w->height);
        cairo_set_source_surface (cr, w->surf, rect->x, rect->y);
        cairo_paint (cr);
        cairo_restore (cr);
    }
    else {
        cairo_set_source_surface (cr, w->surf, rect->x, rect->y);
        cairo_paint (cr);
    }
}

static bool
waveform_gtk_cancel_cb (void *user_data)
{
    waveform_t *w = user_data;
    deadbeef->mutex_lock (w->mutex);
    bool destroying = w->destroying != 0;
    deadbeef->mutex_unlock (w->mutex);
    return destroying;
}

static void
waveform_gtk_progress_cb (void *user_data,
                          const short *data,
                          size_t data_len,
                          int channels,
                          bool is_initial_clear)
{
    waveform_t *w = user_data;
    deadbeef->mutex_lock (w->mutex);
    if (!w->destroying) {
        w->wave->channels = channels;
        w->wave->data_len = (size_t)channels * WAVEFORM_VALUES_PER_SAMPLE * CONFIG_NUM_SAMPLES;
        if (w->wave->data_len > w->max_buffer_len) {
            w->wave->data_len = w->max_buffer_len;
        }
        memset (w->wave->data, 0, sizeof (short) * w->max_buffer_len);
        if (!is_initial_clear && data && data_len > 0) {
            size_t copy_len = MIN (data_len, w->max_buffer_len);
            memcpy (w->wave->data, data, copy_len * sizeof (short));
        }
    }
    deadbeef->mutex_unlock (w->mutex);
    if (!is_initial_clear) {
        waveform_schedule_redraw (w);
    }
}

static void
waveform_get_from_cache (gpointer user_data, DB_playItem_t *it, const char *uri)
{
    waveform_t *w = user_data;
    deadbeef->mutex_lock (w->mutex);
    w->wave->data_len = waveform_db_cache_read (it, uri, w->wave->data, w->max_buffer_len, &w->wave->channels);
    deadbeef->mutex_unlock (w->mutex);
}

static void
waveform_get_wavedata (gpointer user_data)
{
    waveform_t *w = user_data;
    DB_playItem_t *it = deadbeef->streamer_get_playing_track ();
    if (!it) {
        goto done;
    }

    deadbeef->pl_lock ();
    const char *meta_uri = deadbeef->pl_find_meta_raw (it, ":URI");
    char *uri = meta_uri ? strdup (meta_uri) : NULL;
    deadbeef->pl_unlock ();
    if (!uri) {
        deadbeef->pl_item_unref (it);
        goto done;
    }
    if (!waveform_valid_track (it, uri)) {
        free (uri);
        deadbeef->pl_item_unref (it);
        goto done;
    }

    deadbeef->background_job_increment ();
    if (CONFIG_CACHE_ENABLED && waveform_is_cached (it, uri)) {
        waveform_get_from_cache (w, it, uri);
        waveform_schedule_redraw (w);
    }
    else if (queue_add (uri)) {
        wavedata_t *wavedata = malloc (sizeof (wavedata_t));
        wavedata->data = malloc (sizeof (short) * w->max_buffer_len);
        memset (wavedata->data, 0, sizeof (short) * w->max_buffer_len);
        wavedata->fname = NULL;

        waveform_generate_wavedata (it, wavedata, w->max_buffer_len, waveform_gtk_progress_cb, waveform_gtk_cancel_cb, w);
        if (CONFIG_CACHE_ENABLED) {
            waveform_db_cache_write (it, wavedata);
        }
        queue_pop (uri);

        DB_playItem_t *playing = deadbeef->streamer_get_playing_track ();
        if (playing && it && it == playing) {
            deadbeef->mutex_lock (w->mutex);
            if (!w->destroying) {
                memcpy (w->wave->data, wavedata->data, wavedata->data_len * sizeof (short));
                w->wave->data_len = wavedata->data_len;
                w->wave->channels = wavedata->channels;
            }
            deadbeef->mutex_unlock (w->mutex);
            waveform_schedule_redraw (w);

        }
        if (playing) {
            deadbeef->pl_item_unref (playing);
        }

        if (wavedata->data) {
            free (wavedata->data);
            wavedata->data = NULL;
        }
        if (wavedata->fname) {
            free (wavedata->fname);
            wavedata->fname = NULL;
        }
        if (wavedata) {
            free (wavedata);
            wavedata = NULL;
        }
    }

    free (uri);
    uri = NULL;

    deadbeef->pl_item_unref (it);
    deadbeef->background_job_decrement ();

done:
    deadbeef->mutex_lock (w->mutex);
    w->active_jobs--;
    if (w->destroying && w->active_jobs == 0) {
        deadbeef->cond_signal (w->cond);
    }
    deadbeef->mutex_unlock (w->mutex);
}

static void
waveform_start_wavedata_thread (waveform_t *w)
{
    deadbeef->mutex_lock (w->mutex);
    if (w->destroying) {
        deadbeef->mutex_unlock (w->mutex);
        return;
    }
    w->active_jobs++;
    deadbeef->mutex_unlock (w->mutex);

    intptr_t tid = deadbeef->thread_start_low_priority (waveform_get_wavedata, w);
    if (tid) {
        deadbeef->thread_detach (tid);
    }
    else {
        deadbeef->mutex_lock (w->mutex);
        w->active_jobs--;
        if (w->destroying && w->active_jobs == 0) {
            deadbeef->cond_signal (w->cond);
        }
        deadbeef->mutex_unlock (w->mutex);
    }
}

static gboolean
waveform_set_refresh_interval (gpointer user_data, int interval)
{
    waveform_t *w = user_data;
    if (!w || interval <= 0) {
        return FALSE;
    }
    if (w->drawtimer) {
        g_source_remove (w->drawtimer);
        w->drawtimer = 0;
    }
    w->drawtimer = g_timeout_add (interval, waveform_draw_cb, w);
    return TRUE;
}

static void
ruler_draw_generic_event (waveform_t *w, cairo_t *cr)
{
    GtkAllocation a;
    gtk_widget_get_allocation (w->ruler, &a);

    waveform_rect_t rect = {
        .x = 0.0,
        .y = 0.0,
        .width = a.width,
        .height = a.height,
    };

    float duration = 0.f;

    DB_playItem_t *trk = deadbeef->streamer_get_playing_track ();
    if (trk) {
        duration = deadbeef->pl_get_item_duration (trk);
        deadbeef->pl_item_unref (trk);
    }

    waveform_render_ruler (cr, &w->colors, duration, &rect);
}

#if !GTK_CHECK_VERSION(3,0,0)
static gboolean
ruler_expose_event (GtkWidget *widget, GdkEventExpose *event, gpointer user_data)
{
    waveform_t *w = user_data;
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
    cairo_t *cr = gdk_cairo_create (gtk_widget_get_window (w->ruler));
#pragma GCC diagnostic pop
    if (!cr) {
        return FALSE;
    }

    ruler_draw_generic_event (w, cr);

    cairo_destroy (cr);
    return TRUE;
}
#else
static gboolean
ruler_draw_event (GtkWidget *widget, cairo_t *cr, gpointer user_data)
{
    waveform_t *w = user_data;
    ruler_draw_generic_event (w, cr);
    return TRUE;
}
#endif

static void
waveform_draw_generic_event (waveform_t *w, cairo_t *cr)
{
    if (playback_status != PLAYING) {
        if (w->drawtimer) {
            g_source_remove (w->drawtimer);
            w->drawtimer = 0;
        }
    }
    GtkAllocation a;
    gtk_widget_get_allocation (w->drawarea, &a);

    waveform_rect_t rect = {
        .x = 0,
        .y = 0,
        .width = a.width,
        .height = a.height,
    };

    waveform_scale (w, cr, &rect);
    waveform_seekbar_draw (w, cr, &rect);
}

#if !GTK_CHECK_VERSION(3,0,0)
static gboolean
waveform_expose_event (GtkWidget *widget, GdkEventExpose *event, gpointer user_data)
{
    waveform_t *w = user_data;
    cairo_t *cr = gdk_cairo_create (gtk_widget_get_window (w->drawarea));
    waveform_draw_generic_event (w, cr);
    cairo_destroy (cr);

    return TRUE;
}
#else
static gboolean
waveform_draw_event (GtkWidget *widget, cairo_t *cr, gpointer user_data)
{
    waveform_t *w = user_data;
    waveform_draw_generic_event (w, cr);

    return TRUE;
}
#endif

static gboolean
waveform_configure_event (GtkWidget *widget, GdkEvent *event, gpointer user_data)
{
    waveform_t *w = user_data;
    if (!w) {
        return FALSE;
    }
    if (w->resizetimer) {
        g_source_remove (w->resizetimer);
        w->resizetimer = 0;
    }
    w->resizetimer = g_timeout_add (100, waveform_redraw_cb, w);
    return FALSE;
}

static gboolean
waveform_motion_notify_event (GtkWidget *widget, GdkEventMotion *event, gpointer user_data)
{
    waveform_t *w = user_data;
    GtkAllocation a;
    gtk_widget_get_allocation (w->drawarea, &a);

    if (w->seekbar_moving || w->seekbar_move_x_clicked) {
        if (event->x < -DISTANCE_THRESHOLD
            || event->x > a.width + DISTANCE_THRESHOLD
            || event->y < -DISTANCE_THRESHOLD
            || event->y > a.height + DISTANCE_THRESHOLD) {
            w->seekbar_moving = 0;
        }
        else {
            w->seekbar_moving = 1;
            w->seekbar_move_x = event->x - a.x;
        }
        gtk_widget_queue_draw (w->drawarea);
    }
    return TRUE;
}

static gboolean
waveform_scroll_event (GtkWidget *widget, GdkEvent *event, gpointer user_data)
{
    GdkEventScroll *ev = (GdkEventScroll *)event;
    if (!CONFIG_SCROLL_ENABLED) {
        return TRUE;
    }

    DB_playItem_t *trk = deadbeef->streamer_get_playing_track ();
    if (trk) {
        const int duration = (int)(deadbeef->pl_get_item_duration (trk) * 1000);
        const int time = (int)(deadbeef->streamer_get_playpos () * 1000);
        const int step = CLAMP (duration / 30, 1000, 3600000);

        switch (ev->direction) {
            case GDK_SCROLL_UP:
                deadbeef->sendmessage (DB_EV_SEEK, 0, MIN (duration, time + step), 0);
                break;
            case GDK_SCROLL_DOWN:
                deadbeef->sendmessage (DB_EV_SEEK, 0, MAX (0, time - step), 0);
                break;
            default:
                break;
        }
        deadbeef->pl_item_unref (trk);
    }
    return TRUE;
}

static gboolean
waveform_button_press_event (GtkWidget *widget, GdkEventButton *event, gpointer user_data)
{
    waveform_t *w = user_data;
    if (event->button == 3 || event->button == 2) {
        return TRUE;
    }
    GtkAllocation a;
    gtk_widget_get_allocation (w->drawarea, &a);

    w->seekbar_moving = 1;
    w->seekbar_move_x = event->x - a.x;
    w->seekbar_move_x_clicked = event->x - a.x;
    return TRUE;
}

static gboolean
waveform_button_release_event (GtkWidget *widget, GdkEventButton *event, gpointer user_data)
{
    waveform_t *w = user_data;
    if (event->button == 3) {
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
        gtk_menu_popup (GTK_MENU (w->popup), NULL, NULL, NULL, w->drawarea, 0, gtk_get_current_event_time ());
#pragma GCC diagnostic pop
        return TRUE;
    }
    if (event->button == 2) {
        deadbeef->sendmessage (DB_EV_TOGGLE_PAUSE, 0, 0, 0);
        return TRUE;
    }
    w->seekbar_move_x_clicked = 0;
    if (w->seekbar_moving) {
        DB_playItem_t *trk = deadbeef->streamer_get_playing_track ();
        if (trk) {
            GtkAllocation a;
            gtk_widget_get_allocation (w->drawarea, &a);
            if (a.width > 0) {
                const float time = MAX (0, (event->x - a.x) * deadbeef->pl_get_item_duration (trk) / (a.width) * 1000.f);
                deadbeef->sendmessage (DB_EV_SEEK, 0, time, 0);
            }
            deadbeef->pl_item_unref (trk);
        }
        gtk_widget_queue_draw (widget);
    }
    w->seekbar_moving = 0;
    return TRUE;
}

static int
waveform_message (ddb_gtkui_widget_t *widget, uint32_t id, uintptr_t ctx, uint32_t p1, uint32_t p2)
{
    waveform_t *w = (waveform_t *)widget;

    switch (id) {
    case DB_EV_SONGSTARTED:
        playback_status = PLAYING;
        waveform_schedule_refresh_interval (w);
        waveform_schedule_redraw (w);
        waveform_schedule_ruler_redraw (w);
        waveform_start_wavedata_thread (w);
        break;
    case DB_EV_STOP:
        playback_status = STOPPED;
        deadbeef->mutex_lock (w->mutex);
        memset (w->wave->data, 0, sizeof (short) * w->max_buffer_len);
        w->wave->data_len = 0;
        w->wave->channels = 0;
        deadbeef->mutex_unlock (w->mutex);
        waveform_schedule_redraw (w);
        waveform_schedule_ruler_redraw (w);
        break;
    case DB_EV_CONFIGCHANGED:
        waveform_schedule_config_changed (w);
        break;
    case DB_EV_PAUSED:
        if (p1) {
            playback_status = PAUSED;
        }
        else {
            playback_status = PLAYING;
            waveform_schedule_refresh_interval (w);
        }
        break;
    }
    return 0;
}

static void
waveform_destroy (ddb_gtkui_widget_t *widget)
{
    waveform_t *w = (waveform_t *)widget;
    deadbeef->mutex_lock (w->mutex);
    w->destroying = 1;
    while (w->active_jobs > 0) {
        deadbeef->cond_wait (w->cond, w->mutex);
    }
    if (w->redraw_idle_id) {
        g_source_remove (w->redraw_idle_id);
        w->redraw_idle_id = 0;
    }
    if (w->ruler_redraw_idle_id) {
        g_source_remove (w->ruler_redraw_idle_id);
        w->ruler_redraw_idle_id = 0;
    }
    if (w->config_idle_id) {
        g_source_remove (w->config_idle_id);
        w->config_idle_id = 0;
    }
    if (w->refresh_idle_id) {
        g_source_remove (w->refresh_idle_id);
        w->refresh_idle_id = 0;
    }
    waveform_db_close ();
    if (w->drawtimer) {
        g_source_remove (w->drawtimer);
        w->drawtimer = 0;
    }
    if (w->resizetimer) {
        g_source_remove (w->resizetimer);
        w->resizetimer = 0;
    }
    if (w->surf) {
        cairo_surface_destroy (w->surf);
        w->surf = NULL;
    }
    if (w->surf_shaded) {
        cairo_surface_destroy (w->surf_shaded);
        w->surf_shaded = NULL;
    }
    if (w->wave) {
        if (w->wave->data) {
            free (w->wave->data);
            w->wave->data = NULL;
        }
        if (w->wave->fname) {
            free (w->wave->fname);
            w->wave->fname = NULL;
        }
        free (w->wave);
        w->wave = NULL;
    }
    deadbeef->mutex_unlock (w->mutex);
    if (w->cond) {
        deadbeef->cond_free (w->cond);
        w->cond = 0;
    }
    if (w->mutex) {
        deadbeef->mutex_free (w->mutex);
        w->mutex = 0;
    }

    if (waveform_instancecount > 0) {
        waveform_instancecount--;
    }
}

static void
waveform_init (ddb_gtkui_widget_t *w)
{
    waveform_t *wf = (waveform_t *)w;
    GtkAllocation a;
    gtk_widget_get_allocation (wf->drawarea, &a);
    load_config ();
    waveform_colors_update (wf);

    wf->max_buffer_len = WAVEFORM_MAX_SAMPLES * WAVEFORM_VALUES_PER_SAMPLE * WAVEFORM_MAX_CHANNELS;
    deadbeef->mutex_lock (wf->mutex);
    wf->wave = malloc (sizeof (wavedata_t));
    wf->wave->data = malloc (sizeof (short) * wf->max_buffer_len);
    memset (wf->wave->data, 0, sizeof (short) * wf->max_buffer_len);
    wf->wave->fname = NULL;
    wf->wave->data_len = 0;
    wf->wave->channels = 0;
    wf->surf = cairo_image_surface_create (CAIRO_FORMAT_RGB24,
                                           a.width,
                                           a.height);
    wf->surf_shaded = cairo_image_surface_create (CAIRO_FORMAT_RGB24,
                                                  a.width,
                                                  a.height);
    deadbeef->mutex_unlock (wf->mutex);
    wf->seekbar_moving = 0;
    wf->height = a.height;
    wf->width = a.width;
    wf->pos_last = 0;

    waveform_make_cache_dir (cache_path, sizeof (cache_path));

    deadbeef->mutex_lock (wf->mutex);
    waveform_db_open (cache_path);
    waveform_db_init (NULL);
    deadbeef->mutex_unlock (wf->mutex);

    DB_playItem_t *it = deadbeef->streamer_get_playing_track ();
    if (it) {
        playback_status = PLAYING;
        waveform_start_wavedata_thread (wf);
        deadbeef->pl_item_unref (it);
    }
    wf->resizetimer = 0;

    on_config_changed (w);
}

static ddb_gtkui_widget_t *
waveform_create (void)
{
    waveform_t *w = malloc (sizeof (waveform_t));
    memset (w, 0, sizeof (waveform_t));

    w->base.widget = gtk_event_box_new ();
    w->base.init = waveform_init;
    w->base.destroy = waveform_destroy;
    w->base.message = waveform_message;
    w->drawarea = gtk_drawing_area_new ();
    w->ruler = gtk_drawing_area_new ();
#if !GTK_CHECK_VERSION(3,0,0)
    GtkWidget *vbox = gtk_vbox_new (FALSE, 0);
#else
    GtkWidget *vbox = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);
#endif
    w->frame = gtk_frame_new (NULL);
    w->popup = gtk_menu_new ();
    gtk_menu_attach_to_widget (GTK_MENU (w->popup), w->base.widget, NULL);
    w->popup_item = gtk_menu_item_new_with_mnemonic ("Configure");
    w->mutex = deadbeef->mutex_create ();
    w->cond = deadbeef->cond_create ();
    gtk_widget_set_size_request (w->base.widget, 300, 96);
    gtk_widget_set_size_request (w->ruler, -1, 20);
    gtk_widget_set_size_request (w->drawarea, -1, -1);
    gtk_widget_add_events (w->base.widget, GDK_SCROLL_MASK);
    gtk_container_add (GTK_CONTAINER (w->base.widget), w->frame);
    gtk_container_add (GTK_CONTAINER (w->frame), vbox);
    gtk_container_add (GTK_CONTAINER (vbox), w->ruler);
    gtk_container_add (GTK_CONTAINER (vbox), w->drawarea);
    gtk_container_add (GTK_CONTAINER (w->popup), w->popup_item);
    gtk_box_set_child_packing (GTK_BOX (vbox), w->drawarea, TRUE, TRUE, 0, 0);
    gtk_box_set_child_packing (GTK_BOX (vbox), w->ruler, FALSE, TRUE, 0, 0);
    gtk_widget_show (w->drawarea);
    gtk_widget_show (vbox);
    gtk_widget_show (w->frame);
    gtk_widget_show (w->popup);
    gtk_widget_show (w->ruler);
    gtk_widget_show (w->popup_item);

#if !GTK_CHECK_VERSION(3,0,0)
    g_signal_connect_after ((gpointer) w->drawarea, "expose_event", G_CALLBACK (waveform_expose_event), w);
#else
    g_signal_connect_after ((gpointer) w->drawarea, "draw", G_CALLBACK (waveform_draw_event), w);
#endif
#if !GTK_CHECK_VERSION(3,0,0)
    g_signal_connect_after ((gpointer) w->ruler, "expose_event", G_CALLBACK (ruler_expose_event), w);
#else
    g_signal_connect_after ((gpointer) w->ruler, "draw", G_CALLBACK (ruler_draw_event), w);
#endif
    g_signal_connect_after ((gpointer) w->drawarea, "configure_event", G_CALLBACK (waveform_configure_event), w);
    g_signal_connect_after ((gpointer) w->base.widget, "button_press_event", G_CALLBACK (waveform_button_press_event), w);
    g_signal_connect_after ((gpointer) w->base.widget, "button_release_event", G_CALLBACK (waveform_button_release_event), w);
    g_signal_connect_after ((gpointer) w->base.widget, "scroll-event", G_CALLBACK (waveform_scroll_event), w);
    g_signal_connect_after ((gpointer) w->base.widget, "motion_notify_event", G_CALLBACK (waveform_motion_notify_event), w);
    g_signal_connect_after ((gpointer) w->popup_item, "activate", G_CALLBACK (on_button_config), w);
    gtkui_plugin->w_override_signals (w->base.widget, w);

    waveform_instancecount++;

    return (ddb_gtkui_widget_t *)w;
}

static int
waveform_connect (void)
{
    gtkui_plugin = (ddb_gtkui_t *) deadbeef->plug_get_for_id (DDB_GTKUI_PLUGIN_ID);
    if (gtkui_plugin) {
        trace ("using '%s' plugin %d.%d\n", DDB_GTKUI_PLUGIN_ID, gtkui_plugin->gui.plugin.version_major, gtkui_plugin->gui.plugin.version_minor );
        if (gtkui_plugin->gui.plugin.version_major == 2) {
            gtkui_plugin->w_reg_widget ("Waveform Seekbar", DDB_WF_SINGLE_INSTANCE, waveform_create, "waveform_seekbar", NULL);
            return 0;
        }
    }
    return -1;
}

static int
waveform_start (void)
{
    load_config ();
    return 0;
}

static int
waveform_stop (void)
{
    save_config ();
    return 0;
}

static int
waveform_disconnect (void)
{
    if (gtkui_plugin) {
        gtkui_plugin->w_unreg_widget ("waveform_seekbar");
    }
    gtkui_plugin = NULL;
    return 0;
}

static int
waveform_action_lookup (DB_plugin_action_t *action, ddb_action_context_t ctx)
{
    DB_playItem_t *it = NULL;
    deadbeef->pl_lock ();
    if (ctx == DDB_ACTION_CTX_SELECTION) {
        ddb_playlist_t *plt = deadbeef->plt_get_curr ();
        if (plt) {
            it = deadbeef->plt_get_first (plt, PL_MAIN);
            while (it) {
                if (deadbeef->pl_is_selected (it)) {
                    const char *uri = deadbeef->pl_find_meta_raw (it, ":URI");
                    if (waveform_is_cached (it, uri)) {
                        waveform_delete (it, uri);
                    }
                }
                DB_playItem_t *next = deadbeef->pl_get_next (it, PL_MAIN);
                deadbeef->pl_item_unref (it);
                it = next;
            }
            deadbeef->plt_unref (plt);
        }
    }
    if (it) {
        deadbeef->pl_item_unref (it);
    }
    deadbeef->pl_unlock ();
    return 0;
}

static DB_plugin_action_t lookup_action = {
    .title = "Remove Waveform From Cache",
    .name = "waveform_lookup",
    .flags = DB_ACTION_MULTIPLE_TRACKS | DB_ACTION_ADD_MENU,
    .callback2 = waveform_action_lookup,
    .next = NULL
};

static DB_plugin_action_t *
waveform_get_actions (DB_playItem_t *it)
{
    if (!waveform_instancecount) {
        return NULL;
    }
    deadbeef->pl_lock ();
    lookup_action.flags |= DB_ACTION_DISABLED;
    DB_playItem_t *current = deadbeef->pl_get_first (PL_MAIN);
    while (current) {
        if (deadbeef->pl_is_selected (current) && waveform_is_cached (current, deadbeef->pl_find_meta_raw (current, ":URI"))) {
            lookup_action.flags &= ~DB_ACTION_DISABLED;
            deadbeef->pl_item_unref (current);
            break;
        }
        DB_playItem_t *next = deadbeef->pl_get_next (current, PL_MAIN);
        deadbeef->pl_item_unref (current);
        current = next;
    }
    deadbeef->pl_unlock ();
    return &lookup_action;
}


static DB_misc_t plugin = {
    //DB_PLUGIN_SET_API_VERSION
    .plugin.type            = DB_PLUGIN_MISC,
    .plugin.api_vmajor      = 1,
    .plugin.api_vminor      = 5,
    .plugin.version_major   = 0,
    .plugin.version_minor   = 5,
#if GTK_CHECK_VERSION(3,0,0)
    .plugin.id              = "waveform_seekbar-gtk3",
#else
    .plugin.id              = "waveform_seekbar",
#endif
    .plugin.name            = "Waveform Seekbar",
    .plugin.descr           = "Waveform Seekbar",
    .plugin.copyright       =
        "Copyright (C) 2014 Christian Boxdörfer <christian.boxdoerfer@posteo.de>\n"
        "\n"
        "Based on sndfile-tools waveform by Erik de Castro Lopo.\n"
        "\n"
        "This program is free software; you can redistribute it and/or\n"
        "modify it under the terms of the GNU General Public License\n"
        "as published by the Free Software Foundation; either version 2\n"
        "of the License, or (at your option) any later version.\n"
        "\n"
        "This program is distributed in the hope that it will be useful,\n"
        "but WITHOUT ANY WARRANTY; without even the implied warranty of\n"
        "MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the\n"
        "GNU General Public License for more details.\n"
        "\n"
        "You should have received a copy of the GNU General Public License\n"
        "along with this program; if not, write to the Free Software\n"
        "Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.\n"
    ,
    .plugin.website         = "https://github.com/cboxdoerfer/ddb_waveform_seekbar",
    .plugin.start           = waveform_start,
    .plugin.stop            = waveform_stop,
    .plugin.connect         = waveform_connect,
    .plugin.disconnect      = waveform_disconnect,
    .plugin.configdialog    = waveform_settings_dlg,
    .plugin.get_actions     = waveform_get_actions,
};

#if !GTK_CHECK_VERSION(3,0,0)
DB_plugin_t *
ddb_misc_waveform_GTK2_load (DB_functions_t *ddb)
{
    deadbeef = ddb;
    return &plugin.plugin;
}

DB_plugin_t *
ddb_waveform_seekbar_gtk2_load (DB_functions_t *ddb)
{
    return ddb_misc_waveform_GTK2_load (ddb);
}
#else
DB_plugin_t *
ddb_misc_waveform_GTK3_load (DB_functions_t *ddb)
{
    deadbeef = ddb;
    return &plugin.plugin;
}

DB_plugin_t *
ddb_waveform_seekbar_gtk3_load (DB_functions_t *ddb)
{
    return ddb_misc_waveform_GTK3_load (ddb);
}
#endif
