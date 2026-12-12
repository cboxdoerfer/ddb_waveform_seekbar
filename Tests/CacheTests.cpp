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
