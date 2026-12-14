#include <gtest/gtest.h>
#include <cmath>
#include <vector>

extern "C" {
#include "waveform_render_data.h"
}

TEST(RenderDataTest, ZeroOrNegativeWidthReturnsNull) {
    EXPECT_EQ(waveform_data_render_new(2, 0), nullptr);
    EXPECT_EQ(waveform_data_render_new(2, -5), nullptr);
    EXPECT_EQ(waveform_data_render_new(0, 100), nullptr);
}

TEST(RenderDataTest, WidthGreaterThanSamplesHasNoNaN) {
    // 2 samples, 1 channel (6 shorts total), rendered into width = 10 pixels
    short raw[6] = { 500, -500, 300, 800, -800, 600 };
    wavedata_t wd = { nullptr, raw, 6, 1 };

    waveform_data_render_t *ctx = waveform_render_data_build(&wd, 10, false);
    ASSERT_NE(ctx, nullptr);
    ASSERT_EQ(ctx->num_channels, 1);
    ASSERT_EQ(ctx->num_samples, 10);

    for (int x = 0; x < 10; x++) {
        EXPECT_FALSE(std::isnan(ctx->samples[0][x].rms)) << "NaN rms at x=" << x;
        EXPECT_FALSE(std::isnan(ctx->samples[0][x].max)) << "NaN max at x=" << x;
        EXPECT_FALSE(std::isnan(ctx->samples[0][x].min)) << "NaN min at x=" << x;
        EXPECT_GE(ctx->samples[0][x].max, ctx->samples[0][x].min) << "inverted min/max at x=" << x;
    }

    waveform_data_render_free(ctx);
}

TEST(RenderDataTest, DownmixToMonoCombinesAllChannels) {
    // 1 sample bucket, 2 channels:
    // ch0: max=0.9, min=-0.8, rms=0.6
    // ch1: max=0.1, min=-0.1, rms=0.0
    short raw[6] = { 900, -800, 600, 100, -100, 0 };
    wavedata_t wd = { nullptr, raw, 6, 2 };

    waveform_data_render_t *ctx = waveform_render_data_build(&wd, 1, true);
    ASSERT_NE(ctx, nullptr);
    ASSERT_EQ(ctx->num_channels, 1);

    // Must combine ch0 and ch1, not overwrite ch0 with ch1!
    EXPECT_NEAR(ctx->samples[0][0].max, 0.9f, 1e-3f);
    EXPECT_NEAR(ctx->samples[0][0].min, -0.8f, 1e-3f);
    // RMS across both channels: sqrt((0.6^2 + 0.0^2) / 2) = sqrt(0.18) ~= 0.4243
    EXPECT_NEAR(ctx->samples[0][0].rms, std::sqrt(0.18f), 1e-3f);

    waveform_data_render_free(ctx);
}

TEST(RenderDataTest, DownsamplingComputesExactUniformRms) {
    // 4 samples, 1 channel, downsampled into width = 1 pixel.
    // Sample 0: rms=0.2, Sample 1: rms=0.4, Sample 2: rms=0.6, Sample 3: rms=0.8
    // True RMS = sqrt((0.04 + 0.16 + 0.36 + 0.64) / 4) = sqrt(0.30) ~= 0.54772
    // (The quadratic nested-loop bug weights later samples 1x,2x,3x,4x -> wrong RMS ~0.632!)
    short raw[12] = {
        200, -200, 200,
        400, -400, 400,
        600, -600, 600,
        800, -800, 800,
    };
    wavedata_t wd = { nullptr, raw, 12, 1 };

    waveform_data_render_t *ctx = waveform_render_data_build(&wd, 1, false);
    ASSERT_NE(ctx, nullptr);
    EXPECT_NEAR(ctx->samples[0][0].max, 0.8f, 1e-3f);
    EXPECT_NEAR(ctx->samples[0][0].min, -0.8f, 1e-3f);
    EXPECT_NEAR(ctx->samples[0][0].rms, std::sqrt(0.30f), 1e-3f);

    waveform_data_render_free(ctx);
}

TEST(RenderDataTest, LogScaleZeroIsZero) {
    float v = sample_log_scale(0.0f);
    EXPECT_FALSE(std::isnan(v));
    EXPECT_FALSE(std::isinf(v));
    EXPECT_FLOAT_EQ(v, 0.0f);
    EXPECT_FALSE(std::signbit(v));
}

TEST(RenderDataTest, LogScaleClampsOvershootToUnitRange) {
    EXPECT_FLOAT_EQ(sample_log_scale(2.5f), 1.0f);
    EXPECT_FLOAT_EQ(sample_log_scale(-2.5f), -1.0f);
}

TEST(RenderDataTest, DownsamplingDoesNotDoubleCountBoundaryBuckets) {
    // 10 buckets, 1 channel, downsampled into width = 4 (2.5 buckets per pixel).
    // Put a single impulse at bucket 2 (boundary of x=0 [0,2.5) and x=1 [2.5,5.0))
    // and another impulse at the last bucket 9.
    std::vector<short> raw(10 * 3, 0);
    raw[2 * 3 + 0] = 1000;
    raw[2 * 3 + 1] = -1000;
    raw[2 * 3 + 2] = 1000;
    raw[9 * 3 + 0] = 800;
    raw[9 * 3 + 1] = -800;
    raw[9 * 3 + 2] = 800;

    wavedata_t wd = { nullptr, raw.data(), raw.size(), 1 };
    waveform_data_render_t *ctx = waveform_render_data_build(&wd, 4, false);
    ASSERT_NE(ctx, nullptr);

    // Bucket 2 must belong only to x=1, not leak into x=0
    EXPECT_FLOAT_EQ(ctx->samples[0][0].max, 0.0f);
    EXPECT_FLOAT_EQ(ctx->samples[0][1].max, 1.0f);
    EXPECT_FLOAT_EQ(ctx->samples[0][2].max, 0.0f);
    // Final bucket 9 must be included in x=3
    EXPECT_NEAR(ctx->samples[0][3].max, 0.8f, 1e-3f);

    waveform_data_render_free(ctx);
}
