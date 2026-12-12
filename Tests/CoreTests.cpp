#include <gtest/gtest.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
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
