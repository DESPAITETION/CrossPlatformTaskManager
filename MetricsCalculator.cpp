#include "MetricsCalculator.h"

#include <algorithm>

MetricsCalculator::MetricsCalculator(int cores)
    : BaseModule("MetricsCalculator"),
      logical_cores_count(std::max(1, cores)) {
    prev_cpu_map.reserve(1024);
    next_cpu_map.reserve(1024);
    initialized = true;
}

uint64_t MetricsCalculator::calculateDeltaTime(uint64_t currentSystemTime) {
    if (has_prev_sample && currentSystemTime > prev_system_time) {
        delta_time = currentSystemTime - prev_system_time;
    } else {
        // Защита от ПО-2.1 (нулевая или отрицательная дельта системного времени)
        delta_time = 1;
    }
    prev_system_time = currentSystemTime;
    return delta_time;
}

float MetricsCalculator::calculateCpuUsage(std::vector<ProcessInfo>& currentList,
                                           uint64_t dT,
                                           uint64_t currentIdleTicks) {
    const uint64_t safeDt = std::max<uint64_t>(1, dT);
    const float denom = static_cast<float>(safeDt);

    float totalCpuPercent = 0.0f;
    if (has_prev_sample && currentIdleTicks >= prev_idle_time) {
        const uint64_t idleDelta = currentIdleTicks - prev_idle_time;
        const uint64_t busyDelta = (safeDt > idleDelta) ? (safeDt - idleDelta) : 0;
        totalCpuPercent = std::min(100.0f, (static_cast<float>(busyDelta) * 100.0f) / denom);
    }
    prev_idle_time = currentIdleTicks;

    next_cpu_map.clear();
    for (auto& proc : currentList) {
        float pct = 0.0f;
        if (has_prev_sample && proc.state != "Protected") {
            auto it = prev_cpu_map.find(proc.pid);
            // АП-2.1: новый процесс без истории или переиспользованный PID -> 0.0%
            if (it != prev_cpu_map.end() && proc.cpu_time >= it->second) {
                const uint64_t procDelta = proc.cpu_time - it->second;
                pct = std::min(100.0f, (static_cast<float>(procDelta) * 100.0f) / denom);
            }
        }
        proc.updateMetrics(pct, proc.ram_mb);
        next_cpu_map.emplace(proc.pid, proc.cpu_time);
    }

    prev_cpu_map.swap(next_cpu_map);
    has_prev_sample = true;
    return totalCpuPercent;
}

uint32_t MetricsCalculator::normalizeMemory(uint32_t usedRamMb) const {
    return usedRamMb;
}

const SystemMetrics& MetricsCalculator::transferCalculatedMetrics(
    std::vector<ProcessInfo>&& list,
    const RawSystemSample& sysSample,
    int32_t activeProfileId,
    float ramThresholdPercent,
    const std::string& timestampIso) {
    logical_cores_count = std::max(1, sysSample.logical_cores);

    const uint64_t dT = calculateDeltaTime(sysSample.total_cpu_ticks);
    const float totalCpu = calculateCpuUsage(list, dT, sysSample.idle_cpu_ticks);
    const uint32_t usedRam = normalizeMemory(sysSample.used_ram_mb);

    last_snapshot.profile_id = activeProfileId;
    last_snapshot.captured_at = timestampIso;
    last_snapshot.buildMetricsSummary(totalCpu, usedRam, sysSample.total_ram_mb, sysSample.total_cpu_ticks);
    last_snapshot.checkLoadThreshold(ramThresholdPercent);
    last_snapshot.processes = std::move(list);

    return last_snapshot;
}
