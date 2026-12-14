/*
    Waveform seekbar plugin for the DeaDBeeF audio player

    Copyright (C) 2017 Christian Boxdörfer <christian.boxdoerfer@posteo.de>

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

#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include "ruler.h"
#include "ruler_scale.h"
#include "config.h"
#include "waveform.h"

static double
ruler_text_height_get (cairo_t *cr)
{
    cairo_text_extents_t text_dim;
    cairo_text_extents (cr, "Test", &text_dim);
    return text_dim.height;
}

static double
ruler_cairo_measure_text (const char *text, void *ctx)
{
    cairo_t *cr = (cairo_t *)ctx;
    cairo_text_extents_t text_dim;
    cairo_text_extents (cr, text, &text_dim);
    return text_dim.width;
}

static void
ruler_sub_marker_draw (cairo_t *cr_ctx,
                       ruler_time_resolution_t *res,
                       double x,
                       double y,
                       double width,
                       double height)
{
    const int sub_div = res->value.sub_div;
    const double marker_dist = width / sub_div;

    if (marker_dist >= RULER_SUB_MARKER_SPACING_MIN) {
        const double m_height = floor (height/3);
        double x_start = x + marker_dist;
        for (int i = 1; i < sub_div; i++) {
            cairo_move_to (cr_ctx, x_start, y);
            cairo_line_to (cr_ctx, x_start, y - m_height);
            cairo_stroke (cr_ctx);
            x_start += marker_dist;
        }
    }
}

void
waveform_render_ruler (cairo_t *cr_ctx,
                       waveform_colors_t *color,
                       float duration,
                       waveform_rect_t *rect)
{
    // Draw background
    cairo_set_source_rgba (cr_ctx, color->bg.r, color->bg.g, color->bg.b, 1.0);
    cairo_rectangle (cr_ctx, rect->x, rect->y, rect->width, rect->height);
    cairo_fill (cr_ctx);

    cairo_set_antialias (cr_ctx, CAIRO_ANTIALIAS_NONE);
    cairo_set_line_width (cr_ctx, RULER_LINE_WIDTH);
    cairo_set_font_size (cr_ctx, RULER_FONT_SIZE);
    cairo_set_source_rgba (cr_ctx, color->rlr.r, color->rlr.g, color->rlr.b, color->rlr.a);

    // Draw separator
    const double bottom = rect->y + rect->height;
    cairo_move_to (cr_ctx, rect->x, bottom);
    cairo_line_to (cr_ctx, rect->x + rect->width, bottom);
    cairo_stroke (cr_ctx);

    if (duration <= 0.f) {
        // no duration, no ruler.
        return;
    }

    ruler_time_resolution_t resolutions[N_TIME_IDS];
    ruler_time_resolution_build (resolutions, duration);

    ruler_time_resolution_t *res = ruler_time_find_resolution (resolutions,
                                                               duration,
                                                               rect->width,
                                                               ruler_cairo_measure_text,
                                                               cr_ctx);
    if (!res) {
        return;
    }

    const double x_start = res->value.value/duration * rect->width;
    const double center = rect->y + (rect->height - RULER_LINE_WIDTH)/2.0;
    const double center_abs = rect->y + rect->height/2.0;
    const double marker_height = rect->height/2.0;
    const double y = center + ruler_text_height_get (cr_ctx)/2.0;

    double x = rect->x;
    for (int i = 1; i <= res->n; i++) {
        ruler_sub_marker_draw (cr_ctx, res, x, bottom, x_start, marker_height);

        x += x_start;

        cairo_move_to (cr_ctx, x, center_abs);
        cairo_line_to (cr_ctx, x, bottom);
        cairo_stroke (cr_ctx);

        cairo_move_to (cr_ctx, x + RULER_TEXT_MARKER_SPACING, y);
        char time_text[100] = "";
        ruler_format_time (time_text, sizeof (time_text), &res->value, i);
        cairo_show_text (cr_ctx, time_text);
    }

    // Draw sub markers after the last label
    ruler_sub_marker_draw (cr_ctx, res, x, bottom, x_start, marker_height);
}

