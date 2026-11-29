#pragma once

#include "Models.h"
#include <cstdint>
#include <string>
#include <vector>

struct RawSystemSample {
    uint64_t total_cpu_ticks = 0;
    uint64_t idle_cpu_ticks = 0;
    uint32_t used_ram_mb = 0;
    uint32_t total_ram_mb = 4096;
    int logical_cores = 1;
    bool ok = false;
    std::string error_message;
};

class SystemCollector : public BaseModule {
private:
    std::string os_type;
    int poll_interval = 1;
    std::vector<ProcessInfo> raw_process_buffer;
    bool stream_available = false;

    static void sanitizeEntry(ProcessInfo& proc);

public:
    SystemCollector();

    void adaptApiCall();
    bool checkStreamAvailability();
    const std::string& getOsType() const { return os_type; }
    int getLogicalCores() const;

    RawSystemSample readSystemTelemetry();
    const std::vector<ProcessInfo>& pollKernelOS();
    void filterRawData(std::vector<ProcessInfo>& buffer) const;
};
