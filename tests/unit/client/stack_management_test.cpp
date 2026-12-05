#include <gtest/gtest.h>
#include "stack_management.hpp"

namespace sm = stack_management;

TEST(StackManagementTest, ShouldTopUpBelowThreshold) {
    EXPECT_TRUE(sm::shouldTopUp(0));
    EXPECT_TRUE(sm::shouldTopUp(10));
    EXPECT_TRUE(sm::shouldTopUp(19));
}

TEST(StackManagementTest, ShouldTopUpAtOrAboveThreshold) {
    // Threshold is 5BB (20 chips); top up when stack < 20
    EXPECT_FALSE(sm::shouldTopUp(20));
    EXPECT_FALSE(sm::shouldTopUp(100));
    EXPECT_FALSE(sm::shouldTopUp(400));
    EXPECT_FALSE(sm::shouldTopUp(1000));
}

TEST(StackManagementTest, TopUpAmount) {
    EXPECT_EQ(sm::topUpAmount(0), 400);
    EXPECT_EQ(sm::topUpAmount(10), 390);
    EXPECT_EQ(sm::topUpAmount(19), 381);
    EXPECT_EQ(sm::topUpAmount(20), 0);
    EXPECT_EQ(sm::topUpAmount(100), 0);
    EXPECT_EQ(sm::topUpAmount(400), 0);
    EXPECT_EQ(sm::topUpAmount(401), 0);
}

TEST(StackManagementTest, TopUp) {
    EXPECT_EQ(sm::topUp(0), 400);
    EXPECT_EQ(sm::topUp(10), 400);
    EXPECT_EQ(sm::topUp(19), 400);
    EXPECT_EQ(sm::topUp(20), 20);
    EXPECT_EQ(sm::topUp(100), 100);
    EXPECT_EQ(sm::topUp(400), 400);
    EXPECT_EQ(sm::topUp(401), 401);
}