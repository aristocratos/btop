#pragma once
// Pure parser for the amdgpu gpu_metrics_v3_0 sysfs blob, used to read AMD
// NPU (IPU) telemetry: busy %, power and clock live in the APU's gpu_metrics
// table because the in-tree amdxdna driver exposes no system-wide NPU
// counters (btop PR #1839's QUERY_SENSORS ioctl is aie2-only).
//
// Deliberately free of btop dependencies so it can be unit-tested standalone
// (btop_npu.test.cpp).  The kernel casts the blob straight to
// struct gpu_metrics_v3_0 (drivers/gpu/drm/amd/include/kgd_pp_interface.h),
// so the C layout is authoritative; the reference struct below is checked
// against the offsets we parse with static_assert, and the constants were
// cross-verified against a live Strix Halo capture (structure_size=264).

#include <cstdint>
#include <cstring>
#include <cstddef>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace btop_npu {

inline constexpr uint16_t kStructureSize = 264;
inline constexpr uint8_t kFormatRevision = 3;
inline constexpr uint8_t kContentRevision = 0;

// Firmware writes 0xFFFF into columns it does not implement.
inline constexpr uint16_t kUnsupported = 0xFFFF;

// Reference copy of struct gpu_metrics_v3_0 (kernel 7.3.x).  Only used for
// compile-time offset verification; parsing below reads raw bytes.
struct metrics_table_header {
	uint16_t structure_size;
	uint8_t format_revision;
	uint8_t content_revision;
};

struct gpu_metrics_v3_0_ref {
	metrics_table_header common_header;
	uint16_t temperature_gfx;
	uint16_t temperature_soc;
	uint16_t temperature_core[16];
	uint16_t temperature_skin;
	uint16_t average_gfx_activity;
	uint16_t average_vcn_activity;
	uint16_t average_ipu_activity[8];
	uint16_t average_core_c0_activity[16];
	uint16_t average_dram_reads;
	uint16_t average_dram_writes;
	uint16_t average_ipu_reads;
	uint16_t average_ipu_writes;
	// The blob is a fixed wire format whose layout follows the kernel
	// struct compiled for x86-64/ARM64, where 32/64-bit members align
	// to 4/8 bytes.  Some ABIs (m68k) align them more loosely, so pin
	// the alignment of every member wider than uint16_t to keep this
	// reference identical on every target.
	alignas(8) uint64_t system_clock_counter;
	alignas(4) uint32_t average_socket_power;
	uint16_t average_ipu_power;
	alignas(4) uint32_t average_apu_power;
	alignas(4) uint32_t average_gfx_power;
	alignas(4) uint32_t average_dgpu_power;
	alignas(4) uint32_t average_all_core_power;
	uint16_t average_core_power[16];
	uint16_t average_sys_power;
	uint16_t stapm_power_limit;
	uint16_t current_stapm_power_limit;
	uint16_t average_gfxclk_frequency;
	uint16_t average_socclk_frequency;
	uint16_t average_vpeclk_frequency;
	uint16_t average_ipuclk_frequency;
	uint16_t average_fclk_frequency;
	uint16_t average_vclk_frequency;
	uint16_t average_uclk_frequency;
	uint16_t average_mpipu_frequency;
	uint16_t current_coreclk[16];
	uint16_t current_core_maxfreq;
	uint16_t current_gfx_maxfreq;
	alignas(4) uint32_t throttle_residency_prochot;
	alignas(4) uint32_t throttle_residency_spl;
	alignas(4) uint32_t throttle_residency_fppt;
	alignas(4) uint32_t throttle_residency_sppt;
	alignas(4) uint32_t throttle_residency_thm_core;
	alignas(4) uint32_t throttle_residency_thm_gfx;
	alignas(4) uint32_t throttle_residency_thm_soc;
	alignas(4) uint32_t time_filter_alphavalue;
};

static_assert(sizeof(gpu_metrics_v3_0_ref) == kStructureSize, "gpu_metrics_v3_0 layout drifted");
static_assert(offsetof(gpu_metrics_v3_0_ref, average_ipu_activity) == 46, "IPU activity offset drifted");
static_assert(offsetof(gpu_metrics_v3_0_ref, average_ipu_power) == 116, "IPU power offset drifted");
static_assert(offsetof(gpu_metrics_v3_0_ref, average_ipuclk_frequency) == 180, "IPU clock offset drifted");

inline constexpr size_t kOffsetIpuActivity = offsetof(gpu_metrics_v3_0_ref, average_ipu_activity);
inline constexpr size_t kOffsetIpuPower = offsetof(gpu_metrics_v3_0_ref, average_ipu_power);
inline constexpr size_t kOffsetIpuClk = offsetof(gpu_metrics_v3_0_ref, average_ipuclk_frequency);

struct metrics {
	bool valid = false;     // header gate passed
	bool has_busy = false;  // at least one IPU activity column is a real reading
	uint16_t busy = 0;      // busiest valid column, 0..100
	bool has_power = false;
	uint16_t power_mw = 0;
	bool has_clock = false;
	uint16_t clock_mhz = 0;
};

inline uint16_t read_u16(const char* data, size_t off) {
	uint16_t v;
	std::memcpy(&v, data + off, sizeof(v));
	return v;
}

// Parse a gpu_metrics blob.  Rejects anything that is not exactly the v3_0
// layout: struct layouts drift between format revisions, so the size and
// revision gate is the safety net, not optional.
inline metrics parse(const char* data, size_t len) {
	metrics m;
	if (len < kStructureSize)
		return m;
	if (read_u16(data, 0) != kStructureSize)
		return m;
	if (static_cast<uint8_t>(data[2]) != kFormatRevision)
		return m;
	if (static_cast<uint8_t>(data[3]) != kContentRevision)
		return m;
	m.valid = true;

	// Busy: max column in [0,100] (amdtop PR #10 semantics).  Values above 100,
	// including the 0xFFFF marker, are never valid busy %.  All columns
	// unsupported means no NPU telemetry: a discrete GPU also ships a v3_0
	// table, but with no IPU columns.
	bool any = false;
	uint16_t busy = 0;
	for (size_t i = 0; i < 8; ++i) {
		const uint16_t v = read_u16(data, kOffsetIpuActivity + i * 2);
		if (v <= 100) {
			any = true;
			if (v > busy)
				busy = v;
		}
	}
	m.has_busy = any;
	m.busy = busy;

	const uint16_t pwr = read_u16(data, kOffsetIpuPower);
	if (pwr != kUnsupported) {
		m.has_power = true;
		m.power_mw = pwr;
	}
	const uint16_t clk = read_u16(data, kOffsetIpuClk);
	if (clk != kUnsupported) {
		m.has_clock = true;
		m.clock_mhz = clk;
	}
	return m;
}

// Binary-safe whole-file read (btop's readfile() is line-based and would
// mangle the NUL bytes in the blob).
inline bool read_bytes(const std::string& path, std::vector<char>& out) {
	std::ifstream f(path, std::ios::binary);
	if (not f)
		return false;
	out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
	return not out.empty();
}

inline metrics parse_file(const std::string& path) {
	std::vector<char> b;
	if (not read_bytes(path, b))
		return {};
	return parse(b.data(), b.size());
}

} // namespace btop_npu
