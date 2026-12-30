// SPDX-License-Identifier: Apache-2.0

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <tuple>
#include <vector>

#include <unistd.h>

#include <gtest/gtest.h>

#include "btop_shared.hpp"

namespace fs = std::filesystem;

namespace Shared {
	extern fs::path procPath;
}

namespace Cpu {
	extern std::vector<std::string> core_sensors;
}

namespace {

	struct CpuEntry {
		int cpu;
		int package;
		int core;
	};

	//* Build /proc/cpuinfo text in the kernel's format (only online cpus are listed)
	auto make_cpuinfo(const std::vector<CpuEntry>& cpus) -> std::string {
		std::string out;
		for (const auto& [cpu, package, core] : cpus) {
			out += "processor\t: " + std::to_string(cpu) + "\n";
			out += "physical id\t: " + std::to_string(package) + "\n";
			out += "core id\t\t: " + std::to_string(core) + "\n";
			out += "\n";
		}
		return out;
	}

	//* Sensor names as get_sensors() produces them: "<hwmon name>/<label>", sorted by name, then by length
	auto sensor_names(const std::string& hwmon, const std::vector<std::string>& labels) -> std::vector<std::string> {
		std::vector<std::string> names;
		for (const auto& label : labels) names.push_back(hwmon + "/" + label);
		std::ranges::sort(names);
		std::ranges::stable_sort(names, [](const auto& a, const auto& b) { return a.size() < b.size(); });
		return names;
	}

	//* Intel Core Ultra 7 155H (Meteor Lake, 6P+8E+2LPE), cpu -> core id as reported by the kernel
	const std::map<int, int> meteor_lake_cores {
		{0, 16}, {1, 8}, {2, 8}, {3, 12}, {4, 12}, {5, 16}, {6, 20}, {7, 20}, {8, 24}, {9, 24}, {10, 28}, {11, 28},
		{12, 0}, {13, 1}, {14, 2}, {15, 3}, {16, 4}, {17, 5}, {18, 6}, {19, 7}, {20, 32}, {21, 33},
	};

	//* /proc/cpuinfo excerpt from the same machine with cpus 1-11 offline
	const std::string meteor_lake_offline_cpuinfo =
		"processor\t: 0\n"
		"vendor_id\t: GenuineIntel\n"
		"model name\t: Intel(R) Core(TM) Ultra 7 155H\n"
		"physical id\t: 0\n"
		"siblings\t: 11\n"
		"core id\t\t: 16\n"
		"cpu cores\t: 11\n"
		"apicid\t\t: 32\n"
		"\n"
		"processor\t: 12\n"
		"vendor_id\t: GenuineIntel\n"
		"model name\t: Intel(R) Core(TM) Ultra 7 155H\n"
		"physical id\t: 0\n"
		"siblings\t: 11\n"
		"core id\t\t: 0\n"
		"cpu cores\t: 11\n"
		"apicid\t\t: 0\n"
		"\n"
		"processor\t: 13\n"
		"vendor_id\t: GenuineIntel\n"
		"model name\t: Intel(R) Core(TM) Ultra 7 155H\n"
		"physical id\t: 0\n"
		"siblings\t: 11\n"
		"core id\t\t: 1\n"
		"cpu cores\t: 11\n"
		"apicid\t\t: 2\n"
		"\n"
		"processor\t: 14\n"
		"vendor_id\t: GenuineIntel\n"
		"model name\t: Intel(R) Core(TM) Ultra 7 155H\n"
		"physical id\t: 0\n"
		"siblings\t: 11\n"
		"core id\t\t: 2\n"
		"cpu cores\t: 11\n"
		"apicid\t\t: 4\n"
		"\n"
		"processor\t: 15\n"
		"vendor_id\t: GenuineIntel\n"
		"model name\t: Intel(R) Core(TM) Ultra 7 155H\n"
		"physical id\t: 0\n"
		"siblings\t: 11\n"
		"core id\t\t: 3\n"
		"cpu cores\t: 11\n"
		"apicid\t\t: 6\n"
		"\n"
		"processor\t: 16\n"
		"vendor_id\t: GenuineIntel\n"
		"model name\t: Intel(R) Core(TM) Ultra 7 155H\n"
		"physical id\t: 0\n"
		"siblings\t: 11\n"
		"core id\t\t: 4\n"
		"cpu cores\t: 11\n"
		"apicid\t\t: 8\n"
		"\n"
		"processor\t: 17\n"
		"vendor_id\t: GenuineIntel\n"
		"model name\t: Intel(R) Core(TM) Ultra 7 155H\n"
		"physical id\t: 0\n"
		"siblings\t: 11\n"
		"core id\t\t: 5\n"
		"cpu cores\t: 11\n"
		"apicid\t\t: 10\n"
		"\n"
		"processor\t: 18\n"
		"vendor_id\t: GenuineIntel\n"
		"model name\t: Intel(R) Core(TM) Ultra 7 155H\n"
		"physical id\t: 0\n"
		"siblings\t: 11\n"
		"core id\t\t: 6\n"
		"cpu cores\t: 11\n"
		"apicid\t\t: 12\n"
		"\n"
		"processor\t: 19\n"
		"vendor_id\t: GenuineIntel\n"
		"model name\t: Intel(R) Core(TM) Ultra 7 155H\n"
		"physical id\t: 0\n"
		"siblings\t: 11\n"
		"core id\t\t: 7\n"
		"cpu cores\t: 11\n"
		"apicid\t\t: 14\n"
		"\n"
		"processor\t: 20\n"
		"vendor_id\t: GenuineIntel\n"
		"model name\t: Intel(R) Core(TM) Ultra 7 155H\n"
		"physical id\t: 0\n"
		"siblings\t: 11\n"
		"core id\t\t: 32\n"
		"cpu cores\t: 11\n"
		"apicid\t\t: 64\n"
		"\n"
		"processor\t: 21\n"
		"vendor_id\t: GenuineIntel\n"
		"model name\t: Intel(R) Core(TM) Ultra 7 155H\n"
		"physical id\t: 0\n"
		"siblings\t: 11\n"
		"core id\t\t: 33\n"
		"cpu cores\t: 11\n"
		"apicid\t\t: 66\n"
		"\n";

	class CoreMapping : public ::testing::Test {
	protected:
		fs::path dir;
		fs::path saved_proc_path;
		long saved_core_count{};
		std::vector<std::string> saved_core_sensors;
		bool saved_temp_only{};

		void SetUp() override {
			dir = fs::temp_directory_path() / ("btop_core_mapping_" + std::to_string(getpid()));
			fs::create_directories(dir);
			saved_proc_path = Shared::procPath;
			saved_core_count = Shared::coreCount;
			saved_core_sensors = Cpu::core_sensors;
			saved_temp_only = Cpu::cpu_temp_only;
		}

		void TearDown() override {
			fs::remove_all(dir);
			Shared::procPath = saved_proc_path;
			Shared::coreCount = saved_core_count;
			Cpu::core_sensors = saved_core_sensors;
			Cpu::cpu_temp_only = saved_temp_only;
		}

		//* Run get_core_mapping() and return cpu -> sensor name
		auto map(const std::string& cpuinfo, const std::vector<std::string>& sensors, long core_count) -> std::map<int, std::string> {
			std::ofstream(dir / "cpuinfo") << cpuinfo;
			Shared::procPath = dir;
			Shared::coreCount = core_count;
			Cpu::core_sensors = sensors;
			Cpu::cpu_temp_only = false;

			std::map<int, std::string> result;
			for (const auto& [cpu, sensor] : Cpu::get_core_mapping()) {
				EXPECT_GE(sensor, 0) << "cpu " << cpu;
				EXPECT_LT(sensor, static_cast<int>(sensors.size())) << "cpu " << cpu;
				if (sensor >= 0 and sensor < static_cast<int>(sensors.size())) result[cpu] = sensors.at(sensor);
			}
			return result;
		}
	};

} // namespace

//* Intel coretemp labels sensors "Core <core id>": every cpu must read the sensor of its own core,
//* also on hybrid cpus where core ids are not contiguous
TEST_F(CoreMapping, intel_hybrid_all_online) {
	std::vector<CpuEntry> cpus;
	std::map<int, std::string> expected;
	for (const auto& [cpu, core] : meteor_lake_cores) {
		cpus.push_back({cpu, 0, core});
		expected[cpu] = "coretemp/Core " + std::to_string(core);
	}
	const auto sensors = sensor_names("coretemp", {
		"Core 0", "Core 1", "Core 2", "Core 3", "Core 4", "Core 5", "Core 6", "Core 7",
		"Core 8", "Core 12", "Core 16", "Core 20", "Core 24", "Core 28", "Core 32", "Core 33",
	});
	EXPECT_EQ(map(make_cpuinfo(cpus), sensors, 22), expected);
}

//* With cpus 1-11 offline, /proc/cpuinfo lists 11 of 22 cpus and coretemp drops the offline cores' sensors.
//* Online cpus must still read their own core, offline cpus have no sensor.
TEST_F(CoreMapping, intel_hybrid_cpus_offline) {
	const auto sensors = sensor_names("coretemp", {
		"Core 0", "Core 1", "Core 2", "Core 3", "Core 4", "Core 5", "Core 6", "Core 7", "Core 16", "Core 32", "Core 33",
	});
	std::map<int, std::string> expected;
	for (const int cpu : {0, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21})
		expected[cpu] = "coretemp/Core " + std::to_string(meteor_lake_cores.at(cpu));
	EXPECT_EQ(map(meteor_lake_offline_cpuinfo, sensors, 22), expected);
}

//* If an online cpu's core has no labelled sensor, the others still read their own core
TEST_F(CoreMapping, intel_missing_core_sensor) {
	std::vector<CpuEntry> cpus;
	for (int cpu = 0; cpu < 4; cpu++) cpus.push_back({cpu, 0, cpu});
	const auto sensors = sensor_names("coretemp", {"Core 0", "Core 1", "Core 2"});
	const auto result = map(make_cpuinfo(cpus), sensors, 4);
	EXPECT_EQ(result.at(0), "coretemp/Core 0");
	EXPECT_EQ(result.at(1), "coretemp/Core 1");
	EXPECT_EQ(result.at(2), "coretemp/Core 2");
	EXPECT_TRUE(result.contains(3));
}

//* AMD Tccd sensors cover a whole CCD: core ids are spread evenly over them (5950X: 0-7 -> Tccd1, 8-15 -> Tccd2)
TEST_F(CoreMapping, amd_ccd_all_online) {
	std::vector<CpuEntry> cpus;
	std::map<int, std::string> expected;
	for (int cpu = 0; cpu < 32; cpu++) {
		cpus.push_back({cpu, 0, cpu % 16});
		expected[cpu] = (cpu % 16 < 8) ? "k10temp/Tccd1" : "k10temp/Tccd2";
	}
	const auto sensors = sensor_names("k10temp", {"Tccd1", "Tccd2"});
	EXPECT_EQ(map(make_cpuinfo(cpus), sensors, 32), expected);
}

//* Offline cpus must not change the mapping of online cpus
TEST_F(CoreMapping, amd_ccd_cpus_offline) {
	std::vector<CpuEntry> cpus;
	for (int cpu = 0; cpu < 32; cpu++) {
		if (cpu >= 8 and cpu < 12) continue;
		cpus.push_back({cpu, 0, cpu % 16});
	}
	const auto sensors = sensor_names("k10temp", {"Tccd1", "Tccd2"});
	const auto result = map(make_cpuinfo(cpus), sensors, 32);
	for (const auto& [cpu, package, core] : cpus)
		EXPECT_EQ(result.at(cpu), (core < 8) ? "k10temp/Tccd1" : "k10temp/Tccd2") << "cpu " << cpu;
	//? Offline cpus still get a guess, as before
	for (int cpu = 8; cpu < 12; cpu++) EXPECT_TRUE(result.contains(cpu)) << "cpu " << cpu;
}

//* Without core ids (e.g. ARM) cpus are spread evenly over the sensors
TEST_F(CoreMapping, no_core_ids) {
	const std::string cpuinfo = "processor\t: 0\n\nprocessor\t: 1\n\nprocessor\t: 2\n\nprocessor\t: 3\n\n";
	const auto sensors = sensor_names("cpu_thermal", {"Core 0", "Core 1"});
	const std::map<int, std::string> expected {
		{0, "cpu_thermal/Core 0"}, {1, "cpu_thermal/Core 0"}, {2, "cpu_thermal/Core 1"}, {3, "cpu_thermal/Core 1"},
	};
	EXPECT_EQ(map(cpuinfo, sensors, 4), expected);
}
