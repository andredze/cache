#pragma once

//--------------------------------------------------------------------------------

#include "caches/2q.hpp"
#include <gtest/gtest.h>
#include <string>
#include <stdexcept>
#include <vector>

//————————————————————————————————————————————————————————————————————————————————

namespace
{

struct RecordingLoader
{
    std::vector<int>& calls_;

    std::string operator() (const int& key) const
    {
        calls_.push_back (key);

        return std::to_string (key);
    }
};

using TestTwoQ = caches::TwoQ<std::string, int, RecordingLoader>;

}; // namespace

//==================================================

TEST (TwoQ, loadsResidentPageOnlyOnce)
{
    std::vector<int> calls;

    TestTwoQ cache {4, RecordingLoader {calls}};

    EXPECT_FALSE (cache.Hit (7));
    EXPECT_TRUE  (cache.Hit (7));

    EXPECT_EQ (cache.GetPage (7), "7");

    EXPECT_EQ (calls, (std::vector<int> {7}));
    EXPECT_EQ (cache.GetSize (), 1);
}

//————————————————————————————————————————————————————————————————————————————————

TEST (TwoQ, doesNotStorePagesWithZeroCapacity)
{
    std::vector<int> calls;

    TestTwoQ cache {0, RecordingLoader {calls}};

    EXPECT_FALSE (cache.Hit (7));
    EXPECT_TRUE  (calls.empty ());

    EXPECT_EQ (cache.GetPage (7), "7");
    EXPECT_EQ (cache.GetPage (7), "7");

    EXPECT_EQ (calls, (std::vector<int> {7, 7}));
    EXPECT_EQ (cache.GetSize (), 0);
}

//————————————————————————————————————————————————————————————————————————————————

TEST (TwoQ, evictsPreviousPageWithCapacityOne)
{
    std::vector<int> calls;

    TestTwoQ cache {1, RecordingLoader {calls}};

    EXPECT_FALSE (cache.Hit (1));
    EXPECT_TRUE  (cache.Hit (1));
    EXPECT_FALSE (cache.Hit (2));
    EXPECT_TRUE  (cache.IsFull ());
    EXPECT_FALSE (cache.Hit (1));

    EXPECT_EQ (cache.GetSize (), 1);
    EXPECT_EQ (calls, (std::vector<int> {1, 2, 1}));
}

//————————————————————————————————————————————————————————————————————————————————

TEST (TwoQ, preservesInputQueueOrderOnHit)
{
    std::vector<int> calls;

    TestTwoQ cache {4, RecordingLoader {calls}};

    for (int key : {1, 2, 3, 4}) {
        ASSERT_FALSE (cache.Hit (key));
    }

    ASSERT_TRUE  (cache.Hit (1));
    ASSERT_FALSE (cache.Hit (5));

    // A hit in the input queue does not change its FIFO order.
    EXPECT_TRUE  (cache.Hit (2));
    EXPECT_FALSE (cache.Hit (1));

    EXPECT_EQ (calls, (std::vector<int> {1, 2, 3, 4, 5, 1}));
    EXPECT_EQ (cache.GetSize (), 4);
}

//————————————————————————————————————————————————————————————————————————————————

TEST (TwoQ, reloadsPageFromOutputQueue)
{
    std::vector<int> calls;

    TestTwoQ cache {4, RecordingLoader {calls}};

    for (int key : {1, 2, 3, 4, 5}) {
        ASSERT_FALSE (cache.Hit (key));
    }

    // Page 1 has been evicted, but its key remains in the output queue.
    EXPECT_FALSE (cache.Hit (1));
    EXPECT_TRUE  (cache.Hit (1));
    EXPECT_EQ (cache.GetPage (1), "1");

    EXPECT_EQ (calls, (std::vector<int> {1, 2, 3, 4, 5, 1}));
    EXPECT_EQ (cache.GetSize (), 4);
}

//————————————————————————————————————————————————————————————————————————————————

TEST (TwoQ, doesNotExceedCapacityDuringSequentialScan)
{
    constexpr int kCapacity = 4;
    constexpr int kRequestsCount = 100;

    std::vector<int> calls;

    TestTwoQ cache {kCapacity, RecordingLoader {calls}};

    for (int key = 0; key < kRequestsCount; ++key) {
        SCOPED_TRACE (key);

        EXPECT_FALSE (cache.Hit (key));
        EXPECT_LE (cache.GetSize (), cache.GetCapacity ());
    }

    EXPECT_EQ (cache.GetSize (), kCapacity);
    EXPECT_EQ (calls.size (), kRequestsCount);
    EXPECT_TRUE (cache.IsFull ());
}

//————————————————————————————————————————————————————————————————————————————————

TEST (TwoQ, preservesResidentPageIfLoaderThrows)
{
    bool fail = false;

    auto loader = [&fail] (const int& key) -> std::string {
        if (fail) {
            throw std::runtime_error ("load failed");
        }

        return std::to_string (key);
    };

    caches::TwoQ<std::string, int, decltype (loader)> cache {1, loader};

    ASSERT_EQ (cache.GetPage (1), "1");

    fail = true;

    EXPECT_THROW (cache.GetPage (2), std::runtime_error);

    EXPECT_EQ (cache.GetSize (), 1);
    EXPECT_TRUE (cache.Hit (1));
    EXPECT_EQ (cache.GetPage (1), "1");

    fail = false;

    EXPECT_EQ (cache.GetPage (2), "2");
    EXPECT_EQ (cache.GetSize (), 1);
}

//————————————————————————————————————————————————————————————————————————————————

TEST (TwoQ, removesOutputQueueEntryOnPromotion)
{
    constexpr int kCapacity = 2;

    constexpr std::size_t kPercentageIn  = 50;
    constexpr std::size_t kPercentageOut = 100;

    std::vector<int> calls;

    TestTwoQ cache {
        kCapacity,
        RecordingLoader {calls},
        kPercentageIn,
        kPercentageOut
    };

    // Promote page 1, then evict it by promoting page 2.
    for (int key : {1, 2, 3, 1, 2}) {
        ASSERT_FALSE (cache.Hit (key));
    }

    // Page 1 should return to the input queue without stale output history.
    ASSERT_FALSE (cache.Hit (1));
    ASSERT_FALSE (cache.Hit (4));

    // FIFO eviction should remove page 3 and leave page 1 resident.
    EXPECT_TRUE (cache.Hit (1));

    EXPECT_EQ (calls, (std::vector<int> {1, 2, 3, 1, 2, 1, 4}));
    EXPECT_EQ (cache.GetSize (), kCapacity);
}

//————————————————————————————————————————————————————————————————————————————————
