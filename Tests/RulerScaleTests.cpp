#include <gtest/gtest.h>
#include <cstring>

extern "C" {
#include "ruler_scale.h"
}

static double fixed_char_width(const char *text, void *ctx) {
    (void)ctx;
    return strlen(text) * 6.0;
}

TEST(RulerScaleTest, FormatTimeAcrossUnits) {
    char buf[64];

    ruler_time_value_t h1 = { TIME_ID_1H, 3600.f, 2 };
    ruler_format_time(buf, sizeof(buf), &h1, 2);
    EXPECT_STREQ(buf, "2:00:00");

    ruler_time_value_t m1 = { TIME_ID_1M, 60.f, 2 };
    ruler_format_time(buf, sizeof(buf), &m1, 3);
    EXPECT_STREQ(buf, "3:00");
    ruler_format_time(buf, sizeof(buf), &m1, 65);
    EXPECT_STREQ(buf, "1:05:00");

    ruler_time_value_t s30 = { TIME_ID_30S, 30.f, 3 };
    ruler_format_time(buf, sizeof(buf), &s30, 1);
    EXPECT_STREQ(buf, "0:30");
    ruler_format_time(buf, sizeof(buf), &s30, 3);
    EXPECT_STREQ(buf, "1:30");

    ruler_time_value_t ms500 = { TIME_ID_500MS, 0.5f, 5 };
    ruler_format_time(buf, sizeof(buf), &ms500, 3);
    EXPECT_STREQ(buf, "1.50");
}

TEST(RulerScaleTest, FindResolutionSelectsFittingStep) {
    ruler_time_resolution_t resolutions[N_TIME_IDS];
    ruler_time_resolution_build(resolutions, 180.f); // 3 minutes

    // Wide bar: 30s steps (6 labels) or 10s steps (18 labels) fit
    ruler_time_resolution_t *wide = ruler_time_find_resolution(resolutions, 180.f, 600.0, fixed_char_width, nullptr);
    ASSERT_NE(wide, nullptr);
    EXPECT_GT(wide->n, 0);

    // Narrower bar: coarser resolution (fewer labels) must be chosen
    ruler_time_resolution_t *narrow = ruler_time_find_resolution(resolutions, 180.f, 250.0, fixed_char_width, nullptr);
    ASSERT_NE(narrow, nullptr);
    EXPECT_LT(narrow->n, wide->n);

    // Zero duration or zero width returns nullptr
    EXPECT_EQ(ruler_time_find_resolution(resolutions, 0.f, 600.0, fixed_char_width, nullptr), nullptr);
    EXPECT_EQ(ruler_time_find_resolution(resolutions, 180.f, 0.0, fixed_char_width, nullptr), nullptr);
}
