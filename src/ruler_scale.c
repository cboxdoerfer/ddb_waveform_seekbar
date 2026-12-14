#include <math.h>
#include <stdio.h>
#include "ruler_scale.h"

static const ruler_time_value_t time_scale[N_TIME_IDS] = {
    { TIME_ID_6H,    6 * 3600.f, 3 },
    { TIME_ID_1H,    3600.f,     2 },
    { TIME_ID_30M,   1800.f,     2 },
    { TIME_ID_15M,   900.f,      3 },
    { TIME_ID_10M,   600.f,      2 },
    { TIME_ID_5M,    300.f,      5 },
    { TIME_ID_2M,    120.f,      2 },
    { TIME_ID_1M,    60.f,       2 },
    { TIME_ID_30S,   30.f,       3 },
    { TIME_ID_10S,   10.f,       2 },
    { TIME_ID_5S,    5.f,        2 },
    { TIME_ID_1S,    1.f,        5 },
    { TIME_ID_500MS, 0.5f,       5 },
    { TIME_ID_100MS, 0.1f,       5 },
    { TIME_ID_50MS,  0.05f,      5 },
    { TIME_ID_10MS,  0.01f,      5 },
};

void
ruler_format_time (char *dest, size_t dest_size, const ruler_time_value_t *time_val, int n)
{
    if (!dest || dest_size == 0 || !time_val) {
        return;
    }
    const double time_in_seconds = n * time_val->value;

    const int hours = (int)time_in_seconds / 3600;
    const int minutes = (int)time_in_seconds / 60;
    const int seconds = (int)time_in_seconds;

    int time_remaining = 0;
    switch (time_val->id) {
        case TIME_ID_6H:
        case TIME_ID_1H:
            snprintf (dest, dest_size, "%d:00:00", hours);
            break;
        case TIME_ID_30M:
        case TIME_ID_15M:
        case TIME_ID_10M:
        case TIME_ID_5M:
        case TIME_ID_2M:
        case TIME_ID_1M:
            if (time_in_seconds >= 3600) {
                time_remaining = seconds % 3600 / 60;
                snprintf (dest, dest_size, "%d:%02d:00", hours, time_remaining);
            }
            else {
                snprintf (dest, dest_size, "%d:00", minutes);
            }
            break;
        case TIME_ID_30S:
        case TIME_ID_10S:
        case TIME_ID_5S:
        case TIME_ID_1S:
            if (time_in_seconds >= 60) {
                time_remaining = seconds % 60;
                snprintf (dest, dest_size, "%d:%02d", minutes, time_remaining);
            }
            else {
                snprintf (dest, dest_size, "0:%02d", seconds);
            }
            break;
        case TIME_ID_500MS:
        case TIME_ID_100MS:
        case TIME_ID_50MS:
        case TIME_ID_10MS:
            snprintf (dest, dest_size, "%.2f", time_in_seconds);
            break;
        default:
            dest[0] = '\0';
            return;
    }
}

void
ruler_time_resolution_build (ruler_time_resolution_t *res, float duration)
{
    if (!res) {
        return;
    }
    for (int i = 0; i < N_TIME_IDS; i++) {
        ruler_time_resolution_t *r = &res[i];
        r->value = time_scale[i];
        r->n = (duration > 0.f) ? (int)floorf (duration / time_scale[i].value) : 0;
    }
}

static bool
ruler_time_fits_width (char *dest,
                       size_t dest_size,
                       const ruler_time_resolution_t *res,
                       float duration,
                       double width,
                       ruler_measure_text_fn measure_fn,
                       void *measure_ctx)
{
    if (res->n <= 0 || res->n > RULER_MAX_LABELS || duration <= 0.f || width <= 0.0) {
        return false;
    }

    const ruler_time_value_t *time_val = &res->value;
    double text_width = 0.0;
    const double x_start = time_val->value / duration * width;

    for (int i = 1; i <= res->n; i++) {
        ruler_format_time (dest, dest_size, time_val, i);
        double measured = measure_fn ? measure_fn (dest, measure_ctx) : 0.0;
        text_width += measured + RULER_TEXT_SPACING;
    }
    if (text_width <= 0.0) {
        return false;
    }
    return floor ((width - x_start) / text_width) >= 1.0;
}

ruler_time_resolution_t *
ruler_time_find_resolution (ruler_time_resolution_t *resolutions,
                            float duration,
                            double width,
                            ruler_measure_text_fn measure_fn,
                            void *measure_ctx)
{
    if (!resolutions || duration <= 0.f || width <= 0.0) {
        return NULL;
    }
    ruler_time_resolution_t *res = NULL;
    int n_max = 0;

    for (int i = 0; i < N_TIME_IDS; i++) {
        ruler_time_resolution_t *res_tmp = &resolutions[i];
        if (res_tmp->n <= 0) {
            continue;
        }
        char time_text[100] = "";
        bool fits = ruler_time_fits_width (time_text,
                                           sizeof (time_text),
                                           res_tmp,
                                           duration,
                                           width,
                                           measure_fn,
                                           measure_ctx);
        if (fits && res_tmp->n > n_max) {
            res = res_tmp;
            n_max = res_tmp->n;
        }
    }
    return res;
}
