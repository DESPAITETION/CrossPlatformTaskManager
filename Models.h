#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct ProcessInfo {
    int32_t pid = 0;
    std::string process_name = "unknown";
    std::string state = "Running";
    uint64_t cpu_time = 0;
    float cpu_percent = 0.0f;
    uint32_t ram_mb = 0;

    ProcessInfo getProcessData() const { return *this; }

    void updateMetrics(float cpu, uint32_t ram) {
        cpu_percent = cpu;
        ram_mb = ram;
    }

    int32_t getPID() const { return pid; }
};

struct SystemMetrics {
    int64_t snapshot_id = 0;
    int32_t profile_id = 1;
    std::string captured_at;
    float total_cpu_percent = 0.0f;
    uint32_t used_ram_mb = 0;
    uint32_t total_ram_mb = 4096;
    uint64_t system_timing = 0;
    bool is_critical_load = false;
    std::vector<ProcessInfo> processes;

    void buildMetricsSummary(float cpuSum, uint32_t ramUsed, uint32_t ramTotal, uint64_t timing) {
        if (cpuSum < 0.0f) cpuSum = 0.0f;
        total_cpu_percent = (cpuSum > 100.0f) ? 100.0f : cpuSum;
        used_ram_mb = ramUsed;
        total_ram_mb = (ramTotal > 0) ? ramTotal : 4096;
        system_timing = timing;
    }

    bool checkLoadThreshold(float thresholdPercent = 90.0f) {
        float ramPercent = getRamPercent();
        is_critical_load = (ramPercent > thresholdPercent);
        return is_critical_load;
    }

    float getRamPercent() const {
        if (total_ram_mb == 0) return 0.0f;
        float pct = (static_cast<float>(used_ram_mb) * 100.0f) / static_cast<float>(total_ram_mb);
        return (pct > 100.0f) ? 100.0f : pct;
    }

    const std::vector<ProcessInfo>& getDisplayData() const { return processes; }
};

struct SettingsProfile {
    int32_t profile_id = 1;
    std::string profile_name = "Default";
    uint16_t refresh_rate_sec = 1;
    std::string color_scheme = "light"; // light | dark | contrast
    std::string sort_column = "cpu";    // pid | name | cpu | ram
    float critical_ram_threshold = 90.0f;
    bool is_active = true;
};

struct SystemEventRecord {
    int64_t event_id = 0;
    std::string type_code = "PROC_TERMINATED";
    std::string type_name;
    int severity_level = 2;
    int64_t snapshot_id = 0;
    std::string occurred_at;
    int32_t target_pid = 0;
    std::string process_name;
    int32_t return_code = 0;
    std::string message;
    float total_cpu_percent = 0.0f;
    uint32_t used_ram_mb = 0;
    uint32_t total_ram_mb = 0;
};

class BaseModule {
protected:
    std::string module_name;
    bool initialized = false;

public:
    explicit BaseModule(std::string name) : module_name(std::move(name)) {}
    virtual ~BaseModule() = default;
    virtual bool isReady() const { return initialized; }
    const std::string& getModuleName() const { return module_name; }
};
