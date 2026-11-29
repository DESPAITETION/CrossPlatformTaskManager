#pragma once

#include "Models.h"
#include "SystemCollector.h"
#include <unordered_map>

class MetricsCalculator : public BaseModule {
private:
    uint64_t prev_system_time = 0;
    uint64_t prev_idle_time = 0;
    uint64_t delta_time = 1;
    int logical_cores_count = 1;
    bool has_prev_sample = false;

    std::unordered_map<int32_t, uint64_t> prev_cpu_map;
    std::unordered_map<int32_t, uint64_t> next_cpu_map;
    SystemMetrics last_snapshot;

public:
    explicit MetricsCalculator(int cores = 1);

    uint64_t calculateDeltaTime(uint64_t currentSystemTime);
    float calculateCpuUsage(std::vector<ProcessInfo>& currentList, uint64_t dT, uint64_t currentIdleTicks);
    uint32_t normalizeMemory(uint32_t usedRamMb) const;

    const SystemMetrics& transferCalculatedMetrics(
        std::vector<ProcessInfo>&& list,
        const RawSystemSample& sysSample,
        int32_t activeProfileId,
        float ramThresholdPercent,
        const std::string& timestampIso);
};
