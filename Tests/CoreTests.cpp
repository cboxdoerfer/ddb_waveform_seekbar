#include <gtest/gtest.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <sys/stat.h>
#include <unistd.h>

extern "C" {
#include "config.h"
#include "waveform_core.h"
#include "ddb_stub.h"
}

TEST(CoreTest, ColorContrastSelectsBlackForBrightAndWhiteForDark) {
    color_t white = { 1.0, 1.0, 1.0, 1.0 };
    color_t black = { 0.0, 0.0, 0.0, 1.0 };

    color_t on_white = waveform_color_contrast(&white);
    EXPECT_DOUBLE_EQ(on_white.r, 0.0);
    EXPECT_DOUBLE_EQ(on_white.g, 0.0);
    EXPECT_DOUBLE_EQ(on_white.b, 0.0);

    color_t on_black = waveform_color_contrast(&black);
    EXPECT_DOUBLE_EQ(on_black.r, 1.0);
    EXPECT_DOUBLE_EQ(on_black.g, 1.0);
    EXPECT_DOUBLE_EQ(on_black.b, 1.0);
}

TEST(CoreTest, FormatUriHandlesNormalAndSubtrack) {
    ddb_stub_reset();
    DB_playItem_t *dummy = (DB_playItem_t *)0x1;

    char *normal = waveform_format_uri(dummy, "/music/album.flac");
    ASSERT_NE(normal, nullptr);
    EXPECT_STREQ(normal, "/music/album.flac");
    free(normal);

    ddb_stub_set_item_flags(DDB_IS_SUBTRACK);
    ddb_stub_set_tracknum(7);
    char *sub = waveform_format_uri(dummy, "/music/album.cue");
    ASSERT_NE(sub, nullptr);
    EXPECT_STREQ(sub, "7/music/album.cue");
    free(sub);
}

TEST(CoreTest, MakeCacheDirCreatesNestedDirectory) {
    ddb_stub_reset();
    char base[256];
    snprintf(base, sizeof(base), "/tmp/ddb_wf_cache_XXXXXX");
    ASSERT_NE(mkdtemp(base), nullptr);

    ddb_stub_set_cache_dir(base);
    char out[512] = "";
    EXPECT_EQ(waveform_make_cache_dir(out, sizeof(out)), 0);

    struct stat st;
    EXPECT_EQ(stat(out, &st), 0);
    EXPECT_TRUE(S_ISDIR(st.st_mode));

    rmdir(out);
    rmdir(base);
}

TEST(CoreTest, GenerateWavedataHandlesShortDecoderReads) {
    ddb_stub_reset();
    CONFIG_NUM_SAMPLES = 2048;

    // 2048 * 16 = 32768 mono float frames (131072 bytes total).
    // Each bucket needs 16 frames = 64 bytes, but mock decoder returns at most 16 bytes per read().
    const size_t total_frames = 2048 * 16;
    std::vector<float> pcm(total_frames, 0.5f);
    ddb_stub_set_mock_pcm(pcm.data(), total_frames, 1, 32768, 1.0f, 16, 0);

    const size_t max_buf = WAVEFORM_MAX_SAMPLES * WAVEFORM_VALUES_PER_SAMPLE * WAVEFORM_MAX_CHANNELS;
    std::vector<short> out_buf(max_buf, 0);
    wavedata_t wd = { nullptr, out_buf.data(), 0, 0 };
    DB_playItem_t *dummy = (DB_playItem_t *)0x1;

    EXPECT_TRUE(waveform_generate_wavedata(dummy, &wd, max_buf, nullptr, nullptr, nullptr));
    EXPECT_EQ(wd.channels, 1);
    EXPECT_EQ(wd.data_len, 2048u * WAVEFORM_VALUES_PER_SAMPLE);
    EXPECT_EQ(wd.data[0], 500);
    EXPECT_EQ(wd.data[wd.data_len - 3], 500);
    free(wd.fname);
}

TEST(CoreTest, GenerateWavedataProducesExactBucketCountWithoutDrift) {
    ddb_stub_reset();
    CONFIG_NUM_SAMPLES = 2048;

    // 4410 frames (0.1s @ 44100 Hz): 4410 / 2048 = 2.1533 frames/bucket.
    // With ceilf(2.1533) = 3, the old algorithm produced only 1470 buckets.
    const size_t total_frames = 4410;
    std::vector<float> pcm(total_frames, 0.25f);
    pcm[total_frames - 1] = 0.9f;
    ddb_stub_set_mock_pcm(pcm.data(), total_frames, 1, 44100, 0.1f, 0, 0);

    const size_t max_buf = WAVEFORM_MAX_SAMPLES * WAVEFORM_VALUES_PER_SAMPLE * WAVEFORM_MAX_CHANNELS;
    std::vector<short> out_buf(max_buf, 0);
    wavedata_t wd = { nullptr, out_buf.data(), 0, 0 };
    DB_playItem_t *dummy = (DB_playItem_t *)0x1;

    EXPECT_TRUE(waveform_generate_wavedata(dummy, &wd, max_buf, nullptr, nullptr, nullptr));
    EXPECT_EQ(wd.channels, 1);
    EXPECT_EQ(wd.data_len, 2048u * WAVEFORM_VALUES_PER_SAMPLE);
    // Final bucket must contain the last sample (0.9)
    EXPECT_EQ(wd.data[wd.data_len - 3], 900);
    free(wd.fname);
}

static bool always_cancel_cb(void *user_data) {
    (void)user_data;
    return true;
}

TEST(CoreTest, GenerateWavedataReturnsFalseOnInitFailureAndCancellation) {
    ddb_stub_reset();
    CONFIG_NUM_SAMPLES = 2048;

    const size_t max_buf = WAVEFORM_MAX_SAMPLES * WAVEFORM_VALUES_PER_SAMPLE * WAVEFORM_MAX_CHANNELS;
    std::vector<short> out_buf(max_buf, 0);
    std::vector<float> pcm(4096, 0.5f);
    DB_playItem_t *dummy = (DB_playItem_t *)0x1;

    // Decoder init failure
    ddb_stub_set_mock_pcm(pcm.data(), pcm.size(), 1, 44100, 1.0f, 0, 1);
    wavedata_t wd_fail = { nullptr, out_buf.data(), 0, 0 };
    EXPECT_FALSE(waveform_generate_wavedata(dummy, &wd_fail, max_buf, nullptr, nullptr, nullptr));
    EXPECT_EQ(wd_fail.data_len, 0u);
    EXPECT_EQ(wd_fail.fname, nullptr);

    // Cancelled decode
    ddb_stub_set_mock_pcm(pcm.data(), pcm.size(), 1, 44100, 1.0f, 0, 0);
    wavedata_t wd_cancel = { nullptr, out_buf.data(), 0, 0 };
    EXPECT_FALSE(waveform_generate_wavedata(dummy, &wd_cancel, max_buf, nullptr, always_cancel_cb, nullptr));
    EXPECT_EQ(wd_cancel.data_len, 0u);
    EXPECT_EQ(wd_cancel.fname, nullptr);
}

TEST(CoreTest, GenerateWavedataClampsOvershootFloatSamples) {
    ddb_stub_reset();
    CONFIG_NUM_SAMPLES = 2048;

    // Overshooting floating-point samples (> 1.0 / < -1.0) must be clamped to [-1000, 1000]
    std::vector<float> pcm(2048, 2.5f);
    pcm[1] = -3.5f;
    ddb_stub_set_mock_pcm(pcm.data(), pcm.size(), 1, 2048, 1.0f, 0, 0);

    const size_t max_buf = WAVEFORM_MAX_SAMPLES * WAVEFORM_VALUES_PER_SAMPLE * WAVEFORM_MAX_CHANNELS;
    std::vector<short> out_buf(max_buf, 0);
    wavedata_t wd = { nullptr, out_buf.data(), 0, 0 };
    DB_playItem_t *dummy = (DB_playItem_t *)0x1;

    ASSERT_TRUE(waveform_generate_wavedata(dummy, &wd, max_buf, nullptr, nullptr, nullptr));
    EXPECT_EQ(wd.data[0], 1000);
    EXPECT_EQ(wd.data[1], 1000);
    EXPECT_EQ(wd.data[2], 1000);
    EXPECT_EQ(wd.data[3], -1000);
    EXPECT_EQ(wd.data[4], -1000);
    EXPECT_EQ(wd.data[5], 1000);
    free(wd.fname);
}
