#include <gtest/gtest.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unistd.h>

extern "C" {
#include "cache.h"
}

class CacheTest : public ::testing::Test {
protected:
    char tmpdir_[256];
    char dbfile_[512];

    void SetUp() override {
        snprintf(tmpdir_, sizeof(tmpdir_), "/tmp/ddb_wf_test_XXXXXX");
        ASSERT_NE(mkdtemp(tmpdir_), nullptr);
        snprintf(dbfile_, sizeof(dbfile_), "%s/wavecache.db", tmpdir_);
        waveform_db_open(tmpdir_);
        waveform_db_init(nullptr);
    }

    void TearDown() override {
        waveform_db_close();
        unlink(dbfile_);
        rmdir(tmpdir_);
    }
};

TEST_F(CacheTest, WriteReadAndDeleteRoundTrip) {
    const char *key = "/music/test_track.flac";
    short input[6] = { 500, -400, 250, 700, -600, 350 };

    EXPECT_EQ(waveform_db_cached(key), 0);

    waveform_db_write(key, input, sizeof(input), 2, 0);
    EXPECT_EQ(waveform_db_cached(key), 1);

    short output[6] = {0};
    int channels = 0;
    int count = waveform_db_read(key, output, 6, &channels);
    EXPECT_EQ(channels, 2);
    EXPECT_EQ(count, 6);
    EXPECT_EQ(memcmp(input, output, sizeof(input)), 0);

    waveform_db_delete(key);
    EXPECT_EQ(waveform_db_cached(key), 0);
}

TEST_F(CacheTest, WriteDuplicateKeyReplacesExistingEntry) {
    const char *key = "/music/dup.flac";
    short first[3] = { 100, -100, 50 };
    short second[3] = { 900, -800, 450 };

    waveform_db_write(key, first, sizeof(first), 1, 0);
    waveform_db_write(key, second, sizeof(second), 1, 0);

    short output[3] = {0};
    int channels = 0;
    int count = waveform_db_read(key, output, 3, &channels);
    EXPECT_EQ(count, 3);
    EXPECT_EQ(output[0], 900);
    EXPECT_EQ(output[1], -800);
    EXPECT_EQ(output[2], 450);
}

TEST_F(CacheTest, ReadClampsToBufferLenInShortsNotBytes) {
    const char *key = "/music/big.flac";
    short input[12] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12 };
    waveform_db_write(key, input, sizeof(input), 1, 0);

    short output[6] = {0};
    int channels = 0;
    int count = waveform_db_read(key, output, 6, &channels);
    // Must read all 6 shorts (12 bytes), NOT 3 shorts (6 bytes)!
    EXPECT_EQ(count, 6);
    EXPECT_EQ(memcmp(input, output, sizeof(output)), 0);
}

TEST_F(CacheTest, OperationsOnClosedDbAreSafe) {
    waveform_db_close();
    // Second close must not crash (no double-free)
    waveform_db_close();

    EXPECT_EQ(waveform_db_cached("/music/x.flac"), 0);
    short out[3] = {0};
    int ch = 0;
    EXPECT_EQ(waveform_db_read("/music/x.flac", out, 3, &ch), 0);
    EXPECT_EQ(waveform_db_delete("/music/x.flac"), 0);
}
