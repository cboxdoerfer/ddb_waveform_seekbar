#pragma once

#include <stdbool.h>
#include <stddef.h>

#define RULER_TEXT_SPACING 40
#define RULER_TEXT_MARKER_SPACING 3
#define RULER_MAX_LABELS 30
#define RULER_LINE_WIDTH 1.0
#define RULER_FONT_SIZE 8.0
#define RULER_SUB_MARKER_SPACING_MIN 3.0

typedef enum
{
    TIME_ID_6H,
    TIME_ID_1H,
    TIME_ID_30M,
    TIME_ID_15M,
    TIME_ID_10M,
    TIME_ID_5M,
    TIME_ID_2M,
    TIME_ID_1M,
    TIME_ID_30S,
    TIME_ID_10S,
    TIME_ID_5S,
    TIME_ID_1S,
    TIME_ID_500MS,
    TIME_ID_100MS,
    TIME_ID_50MS,
    TIME_ID_10MS,
    N_TIME_IDS,
} TimeValueID;

typedef struct
{
    TimeValueID id;
    float value;
    int sub_div;
} ruler_time_value_t;

typedef struct
{
    ruler_time_value_t value;
    int n;
} ruler_time_resolution_t;

typedef double (*ruler_measure_text_fn) (const char *text, void *ctx);

void
ruler_format_time (char *dest, size_t dest_size, const ruler_time_value_t *time_val, int n);

void
ruler_time_resolution_build (ruler_time_resolution_t *res, float duration);

ruler_time_resolution_t *
ruler_time_find_resolution (ruler_time_resolution_t *resolutions,
                            float duration,
                            double width,
                            ruler_measure_text_fn measure_fn,
                            void *measure_ctx);
