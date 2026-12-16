// Unit tests for the AMD NPU gpu_metrics parser (src/linux/btop_npu.hpp).
//
// The real-blob fixture is a verbatim 264-byte read of
// /sys/class/drm/card1/device/gpu_metrics on an AMD Strix Halo APU
// (kernel 7.3.x, gpu_metrics_v3_0), captured from an idle machine.
//
// Offset contract under test (struct gpu_metrics_v3_0, kernel 7.3.x):
//   header:   u16 structure_size, u8 format_revision, u8 content_revision
//   @46:      u16 average_ipu_activity[8]   (busy %, 0xFFFF = unsupported)
//   @116:     u16 average_ipu_power         (mW, 0xFFFF = unsupported)
//   @180:     u16 average_ipuclk_frequency  (MHz, 0xFFFF = unsupported)

#include "linux/btop_npu.hpp"

#include <gtest/gtest.h>

namespace {

constexpr size_t kBlobSize = 264;

// Verbatim idle Strix Halo APU gpu_metrics blob (base64 of the real capture).
constexpr const char* kRealBlobB64 =
	"CAEDAFoK5AoAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAQAAgACAAEAAQABAAEAAAAAAAAAAAAAAAAA"
	"AAAAAHYCJQAAAAAA///K16pn9w4AACIlAAAAAP//IiUAAAAAAAAAAAAALAEAAOIA9wqtAR4D9gZTBS8K6wD+AAcAfQAGAAMAAwADAAMAMPj/////WAJYAiAD"
	"AADVBCADMQMAAPYG7Q3tDe0N7Q3tDe0N7Q27Dd0Guw3dBt0G3QbdBt0G8Q1UC///AAAAAAAAAADoxQAAqFcJAO+ZAAAAAAAAAAAAAEBCDwD/////";

// Build a syntactically valid v3_0 blob, then poke fields at test offsets.
std::vector<char> make_blob() {
	std::vector<char> b(kBlobSize, 0);
	auto put16 = [&](size_t off, uint16_t v) {
		std::memcpy(b.data() + off, &v, sizeof(v));
	};
	auto put8 = [&](size_t off, uint8_t v) { b[off] = v; };
	put16(0, kBlobSize); // structure_size
	put8(2, 3);          // format_revision
	put8(3, 0);          // content_revision
	return b;
}

void set_ipu_activity(std::vector<char>& b, const uint16_t cols[8]) {
	std::memcpy(b.data() + 46, cols, sizeof(uint16_t) * 8);
}

std::vector<char> decode_base64(const char* s) {
	static constexpr const char* alphabet =
		"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	std::vector<char> b;
	b.reserve(kBlobSize);
	uint32_t acc = 0;
	int bits = 0;
	for (; *s && *s != '='; ++s) {
		const char* p = std:: strchr(alphabet, *s);
		EXPECT_NE(p, nullptr);
		if (p == nullptr) break;
		acc = (acc << 6) | static_cast<uint32_t>(p - alphabet);
		bits += 6;
		if (bits >= 8) {
			bits -= 8;
			b.push_back(static_cast<char>((acc >> bits) & 0xFF));
		}
	}
	return b;
}

// --- rejection cases -------------------------------------------------------

TEST(BtopNpu, RejectsShortBuffer) {
	std::vector<char> b(263, 0);
	auto m = btop_npu::parse(b.data(), b.size());
	EXPECT_FALSE(m.valid);
	EXPECT_FALSE(m.has_busy);
}

TEST(BtopNpu, RejectsWrongStructureSize) {
	auto b = make_blob();
	uint16_t wrong = 208; // v2_0 size
	std::memcpy(b.data(), &wrong, sizeof(wrong));
	EXPECT_FALSE(btop_npu::parse(b.data(), b.size()).valid);
}

TEST(BtopNpu, RejectsWrongFormatRevision) {
	auto b = make_blob();
	b[2] = 2; // v2_0 layout: IPU fields live elsewhere
	EXPECT_FALSE(btop_npu::parse(b.data(), b.size()).valid);
}

TEST(BtopNpu, RejectsWrongContentRevision) {
	auto b = make_blob();
	b[3] = 1;
	EXPECT_FALSE(btop_npu::parse(b.data(), b.size()).valid);
}

// --- busy semantics (port of lhl/amdtop#10 npu_busy firmware branch) -------

TEST(BtopNpu, BusyIsMaxValidColumn) {
	auto b = make_blob();
	const uint16_t cols[8] = {81, 0, 0, 0, 0, 0, 0, 0};
	set_ipu_activity(b, cols);
	auto m = btop_npu::parse(b.data(), b.size());
	EXPECT_TRUE(m.valid);
	EXPECT_TRUE(m.has_busy);
	EXPECT_EQ(m.busy, 81);
}

TEST(BtopNpu, BusyIgnoresUnsupportedColumns) {
	auto b = make_blob();
	const uint16_t cols[8] = {0xFFFF, 0xFFFF, 42, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF};
	set_ipu_activity(b, cols);
	auto m = btop_npu::parse(b.data(), b.size());
	EXPECT_TRUE(m.has_busy);
	EXPECT_EQ(m.busy, 42);
}

TEST(BtopNpu, BusyIsZeroWhenIdle) {
	auto b = make_blob();
	const uint16_t cols[8] = {0, 0, 0, 0, 0, 0, 0, 0};
	set_ipu_activity(b, cols);
	auto m = btop_npu::parse(b.data(), b.size());
	EXPECT_TRUE(m.valid);
	EXPECT_TRUE(m.has_busy); // idle NPU is a valid reading, not "unavailable"
	EXPECT_EQ(m.busy, 0);
}

TEST(BtopNpu, BusyUnavailableWhenAllColumnsUnsupported) {
	auto b = make_blob();
	const uint16_t cols[8] = {0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF};
	set_ipu_activity(b, cols);
	auto m = btop_npu::parse(b.data(), b.size());
	EXPECT_TRUE(m.valid);        // header is still fine (discrete GPU has v3_0 too)
	EXPECT_FALSE(m.has_busy);    // ...but it has no IPU -> not an NPU source
}

TEST(BtopNpu, BusyUnavailableWhenColumnsOutOfRange) {
	auto b = make_blob();
	const uint16_t cols[8] = {150, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF};
	set_ipu_activity(b, cols);
	auto m = btop_npu::parse(b.data(), b.size());
	EXPECT_FALSE(m.has_busy); // >100 is never a valid busy %
}

// --- power and clock -------------------------------------------------------

TEST(BtopNpu, PowerAndClockAtKernelOffsets) {
	auto b = make_blob();
	const uint16_t cols[8] = {55, 0, 0, 0, 0, 0, 0, 0};
	set_ipu_activity(b, cols);
	// 0x1234 = 4660 mW @116, 0x070C = 1804 MHz @180
	const uint16_t pwr = 0x1234;
	const uint16_t clk = 0x070C;
	std::memcpy(b.data() + 116, &pwr, sizeof(pwr));
	std::memcpy(b.data() + 180, &clk, sizeof(clk));
	auto m = btop_npu::parse(b.data(), b.size());
	EXPECT_TRUE(m.has_power);
	EXPECT_EQ(m.power_mw, 0x1234);
	EXPECT_TRUE(m.has_clock);
	EXPECT_EQ(m.clock_mhz, 0x070C);
}

TEST(BtopNpu, UnsupportedMarkersAreNotReported) {
	auto b = make_blob();
	const uint16_t cols[8] = {10, 0, 0, 0, 0, 0, 0, 0};
	set_ipu_activity(b, cols);
	const uint16_t marker = 0xFFFF;
	std::memcpy(b.data() + 116, &marker, sizeof(marker));
	std::memcpy(b.data() + 180, &marker, sizeof(marker));
	auto m = btop_npu::parse(b.data(), b.size());
	EXPECT_TRUE(m.has_busy);
	EXPECT_FALSE(m.has_power);
	EXPECT_FALSE(m.has_clock);
}

// --- real capture ----------------------------------------------------------

TEST(BtopNpu, ParsesRealIdleApuBlob) {
	auto b = decode_base64(kRealBlobB64);
	ASSERT_EQ(b.size(), kBlobSize);

	auto m = btop_npu::parse(b.data(), b.size());
	EXPECT_TRUE(m.valid);
	// Idle APU: IPU columns are real zeros -> busy 0, and power/clock valid.
	EXPECT_TRUE(m.has_busy);
	EXPECT_EQ(m.busy, 0);
	EXPECT_TRUE(m.has_power);
	EXPECT_EQ(m.power_mw, 0);
	EXPECT_TRUE(m.has_clock);
	EXPECT_EQ(m.clock_mhz, 0);
}

} // namespace
