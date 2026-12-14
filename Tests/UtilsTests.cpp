#include <gtest/gtest.h>

extern "C" {
#include "utils.h"
}

TEST(UtilsQueueTest, DuplicateAddRejectedAndPopAllowsReAdd) {
    EXPECT_EQ(queue_add("/track/a.flac"), 1);
    EXPECT_EQ(queue_add("/track/a.flac"), 0);
    queue_pop("/track/a.flac");
    EXPECT_EQ(queue_add("/track/a.flac"), 1);
    queue_pop("/track/a.flac");
}

TEST(UtilsQueueTest, PopMiddlePreservesHeadAndTail) {
    EXPECT_EQ(queue_add("/track/1.flac"), 1);
    EXPECT_EQ(queue_add("/track/2.flac"), 1);
    EXPECT_EQ(queue_add("/track/3.flac"), 1);

    // Pop middle element; head ("1") and tail ("3") must remain queued
    queue_pop("/track/2.flac");

    EXPECT_EQ(queue_add("/track/1.flac"), 0); // must still be queued!
    EXPECT_EQ(queue_add("/track/3.flac"), 0); // must still be queued!
    EXPECT_EQ(queue_add("/track/2.flac"), 1); // was popped, can be re-added

    queue_pop("/track/1.flac");
    queue_pop("/track/2.flac");
    queue_pop("/track/3.flac");
}

TEST(UtilsQueueTest, PopTailUpdatesTailPointer) {
    EXPECT_EQ(queue_add("/tail/1.flac"), 1);
    EXPECT_EQ(queue_add("/tail/2.flac"), 1);

    // Pop tail while head remains
    queue_pop("/tail/2.flac");

    // Adding a new element must not UAF old tail and must preserve head
    EXPECT_EQ(queue_add("/tail/3.flac"), 1);
    EXPECT_EQ(queue_add("/tail/1.flac"), 0);
    EXPECT_EQ(queue_add("/tail/3.flac"), 0);

    queue_pop("/tail/1.flac");
    queue_pop("/tail/3.flac");
}

TEST(UtilsQueueTest, PopMissingItemDoesNotClearQueue) {
    EXPECT_EQ(queue_add("/keep/1.flac"), 1);
    EXPECT_EQ(queue_add("/keep/2.flac"), 1);

    queue_pop("/nonexistent.flac");

    EXPECT_EQ(queue_add("/keep/1.flac"), 0);
    EXPECT_EQ(queue_add("/keep/2.flac"), 0);

    queue_pop("/keep/1.flac");
    queue_pop("/keep/2.flac");
}
