// SPDX-License-Identifier: Apache-2.0

#include <deque>

#include <gtest/gtest.h>

#include "btop_shared.hpp"
#include "btop_tools.hpp"

#if defined(GPU_SUPPORT) && defined(__linux__)

using Gpu::Agx::busy_ns_utilisation;
using Gpu::Agx::effective_vram_total;
using Gpu::Agx::vram_used_percent;
using Tools::safeBack;

//? The aurora kernel reports "limit 0" when no GPU memory limit is set; the AGX can
//? then use the whole unified memory pool, so the total is the system RAM size.
TEST(agx_vram, zero_limit_uses_system_ram) {
	EXPECT_EQ(effective_vram_total(0, 33'554'432), 33'554'432);
}

TEST(agx_vram, positive_limit_wins_over_system_ram) {
	EXPECT_EQ(effective_vram_total(8'000'000'000, 33'554'432), 8'000'000'000);
}

TEST(agx_vram, unreadable_meminfo_stays_zero) {
	EXPECT_EQ(effective_vram_total(0, 0), 0);
}

//? gpu-vram-totals gets a sample on every collect, even with a zero total; the value
//? is 0 instead of a division by zero.
TEST(agx_vram, used_percent_is_zero_when_total_unknown) {
	EXPECT_EQ(vram_used_percent(1'234'567, 0), 0);
}

TEST(agx_vram, used_percent_rounds_and_clamps) {
	EXPECT_EQ(vram_used_percent(500, 1'000), 50);
	EXPECT_EQ(vram_used_percent(3, 8), 38);
	EXPECT_EQ(vram_used_percent(2'000, 1'000), 100);
}

//? On the legacy agx_stats ABI there is no util_device_percent; utilisation comes
//? from the delta of the cumulative busy_ns counter over elapsed monotonic time.
TEST(agx_util, busy_ns_first_sample_has_no_rate) {
	EXPECT_EQ(busy_ns_utilisation(1'000'000, 0, 0, 2'000'000), std::nullopt);
}

TEST(agx_util, busy_ns_rate_over_elapsed) {
	// 980ms busy in 1s elapsed -> 98%
	EXPECT_EQ(busy_ns_utilisation(1'980'000'000, 1'000'000'000, 1'000'000'000, 2'000'000'000), 98);
	// idle device -> 0%
	EXPECT_EQ(busy_ns_utilisation(1'000'000'000, 1'000'000'000, 1'000'000'000, 2'000'000'000), 0);
}

TEST(agx_util, busy_ns_handles_reset_and_stall) {
	EXPECT_EQ(busy_ns_utilisation(500, 1'000'000, 1'000'000'000, 2'000'000'000), std::nullopt);
	EXPECT_EQ(busy_ns_utilisation(2'000'000'000, 1'000'000'000, 2'000'000'000, 2'000'000'000), std::nullopt);
}

//? Gpu::draw reads .back() on the vram deque through safeBack; an empty deque must
//? not crash (SIGABRT on the limit=0 ABI before the collect-side fix).
TEST(agx_draw, safeBack_returns_fallback_on_empty) {
	const std::deque<long long> empty;
	EXPECT_EQ(safeBack(empty, 0LL), 0LL);
}

TEST(agx_draw, safeBack_returns_last_sample) {
	const std::deque<long long> samples = {10, 20, 42};
	EXPECT_EQ(safeBack(samples, 0LL), 42LL);
}

#endif // GPU_SUPPORT && __linux__
