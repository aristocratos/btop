// SPDX-License-Identifier: Apache-2.0

#include "btop_shared.hpp"
#include <gtest/gtest.h>

// Check valid pressure readings
TEST(PSI, ValidReadings) {
    array<double, 3> values{};

    EXPECT_TRUE(Cpu::parse_psi(
        "some avg10=12.50 avg60=8.20 avg300=4.10 total=12345",
        values));

    EXPECT_DOUBLE_EQ(values[0], 12.50);
    EXPECT_DOUBLE_EQ(values[1], 8.20);
    EXPECT_DOUBLE_EQ(values[2], 4.10);
}

// Check minimum and maximum percentages
TEST(PSI, BoundaryValues) {
    array<double, 3> values{};

    EXPECT_TRUE(Cpu::parse_psi(
        "some avg10=0.00 avg60=100.00 avg300=50.00 total=100",
        values));
}

// Reject percentages outside the valid range
TEST(PSI, InvalidPercentages) {
    array<double, 3> values{};

    EXPECT_FALSE(Cpu::parse_psi(
        "some avg10=-5.00 avg60=10.00 avg300=20.00 total=100",
        values));

    EXPECT_FALSE(Cpu::parse_psi(
        "some avg10=150.00 avg60=10.00 avg300=20.00 total=100",
        values));
}

// Reject missing or malformed data
TEST(PSI, InvalidInput) {
    array<double, 3> values{};

    EXPECT_FALSE(Cpu::parse_psi("", values));
    EXPECT_FALSE(Cpu::parse_psi("invalid data", values));
    EXPECT_FALSE(Cpu::parse_psi("some avg10=12.50", values));
}