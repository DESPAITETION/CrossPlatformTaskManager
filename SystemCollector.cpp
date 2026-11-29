#include "SystemCollector.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>

#ifdef _WIN32
    #ifndef _WIN32_WINNT
        #define _WIN32_WINNT 0x0601
    #endif
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #include <windows.h>
    #include <tlhelp32.h>
    #include <psapi.h>
#else
    #include <filesystem>
    #include <unistd.h>
#endif

namespace {

#ifdef _WIN32
uint64_t fileTimeToUint64(const FILETIME& ft) {
    ULARGE_INTEGER uli;
    uli.LowPart = ft.dwLowDateTime;
    uli.HighPart = ft.dwHighDateTime;
    return uli.QuadPart;
}

std::string wideToUtf8(const wchar_t* wstr) {
    if (!wstr || !wstr[0]) return "unknown";
    int sizeNeeded = WideCharToMultiByte(CP_UTF8, 0, wstr, -1, nullptr, 0, nullptr, nullptr);
    if (sizeNeeded <= 1) return "unknown";
    std::string result(static_cast<size_t>(sizeNeeded - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wstr, -1, &result[0], sizeNeeded, nullptr, nullptr);
    return result;
}
#else
std::string mapLinuxState(char st) {
    switch (st) {
        case 'R': return "Running";
        case 'S':
        case 'D':
        case 'I':
        case 'T':
        case 't': return "Sleeping";
        case 'Z':
        case 'X': return "Zombie";
        default:  return "Running";
    }
}
#endif

} // namespace

SystemCollector::SystemCollector() : BaseModule("SystemCollector") {
    adaptApiCall();
    raw_process_buffer.reserve(512);
    initialized = true;
}

void SystemCollector::sanitizeEntry(ProcessInfo& proc) {
    if (proc.process_name.empty()) {
        proc.process_name = "unknown";
    }
    if (proc.state == "Protected") {
        proc.cpu_time = 0;
        proc.cpu_percent = 0.0f;
        proc.ram_mb = 0;
    }
}

void SystemCollector::adaptApiCall() {
#ifdef _WIN32
    os_type = "Windows 11 (WinAPI)";
#else
    os_type = "Astra Linux / Linux (/proc)";
#endif
}

int SystemCollector::getLogicalCores() const {
#ifdef _WIN32
    SYSTEM_INFO sysInfo;
    GetSystemInfo(&sysInfo);
    return (sysInfo.dwNumberOfProcessors > 0) ? static_cast<int>(sysInfo.dwNumberOfProcessors) : 1;
#else
    long cores = sysconf(_SC_NPROCESSORS_ONLN);
    return (cores > 0) ? static_cast<int>(cores) : 1;
#endif
}

bool SystemCollector::checkStreamAvailability() {
#ifdef _WIN32
    MEMORYSTATUSEX memStatus;
    memStatus.dwLength = sizeof(memStatus);
    stream_available = (GlobalMemoryStatusEx(&memStatus) != 0);
#else
    std::ifstream statFile("/proc/stat");
    std::ifstream memFile("/proc/meminfo");
    stream_available = (statFile.is_open() && memFile.is_open());
#endif
    return stream_available;
}

RawSystemSample SystemCollector::readSystemTelemetry() {
    RawSystemSample sample;
    sample.logical_cores = getLogicalCores();

    if (!checkStreamAvailability()) {
        sample.ok = false;
        sample.error_message = "Системный поток телеметрии временно недоступен";
        return sample;
    }

#ifdef _WIN32
    FILETIME idleFt, kernelFt, userFt;
    if (GetSystemTimes(&idleFt, &kernelFt, &userFt)) {
        // В WinAPI kernelFt включает время простоя (idleFt)
        uint64_t idle = fileTimeToUint64(idleFt);
        uint64_t kernel = fileTimeToUint64(kernelFt);
        uint64_t user = fileTimeToUint64(userFt);
        sample.total_cpu_ticks = kernel + user;
        sample.idle_cpu_ticks = idle;
    } else {
        sample.ok = false;
        sample.error_message = "Сбой вызова GetSystemTimes()";
        return sample;
    }

    MEMORYSTATUSEX memStatus;
    memStatus.dwLength = sizeof(memStatus);
    if (GlobalMemoryStatusEx(&memStatus)) {
        uint64_t totalMb = memStatus.ullTotalPhys >> 20;
        uint64_t availMb = memStatus.ullAvailPhys >> 20;
        sample.total_ram_mb = (totalMb > 0) ? static_cast<uint32_t>(totalMb) : 4096;
        sample.used_ram_mb = (totalMb >= availMb) ? static_cast<uint32_t>(totalMb - availMb) : 0;
        sample.ok = true;
    } else {
        sample.ok = false;
        sample.error_message = "Сбой вызова GlobalMemoryStatusEx()";
    }
#else
    // 1. Чтение /proc/stat (суммарные такты всех логических ядер)
    std::ifstream statFile("/proc/stat");
    std::string line;
    if (std::getline(statFile, line)) {
        std::istringstream iss(line);
        std::string cpuLabel;
        uint64_t user = 0, nice = 0, system = 0, idle = 0, iowait = 0, irq = 0, softirq = 0, steal = 0;
        iss >> cpuLabel >> user >> nice >> system >> idle >> iowait >> irq >> softirq >> steal;
        sample.idle_cpu_ticks = idle + iowait;
        sample.total_cpu_ticks = user + nice + system + idle + iowait + irq + softirq + steal;
    } else {
        sample.ok = false;
        sample.error_message = "Ошибка чтения /proc/stat";
        return sample;
    }

    // 2. Чтение /proc/meminfo
    std::ifstream memFile("/proc/meminfo");
    uint64_t memTotalKb = 0;
    uint64_t memAvailKb = 0;
    uint64_t memFreeKb = 0;
    uint64_t buffersKb = 0;
    uint64_t cachedKb = 0;
    bool hasAvail = false;

    while (std::getline(memFile, line)) {
        std::istringstream iss(line);
        std::string key;
        uint64_t val = 0;
        iss >> key >> val;
        if (key == "MemTotal:")          memTotalKb = val;
        else if (key == "MemAvailable:") { memAvailKb = val; hasAvail = true; }
        else if (key == "MemFree:")      memFreeKb = val;
        else if (key == "Buffers:")      buffersKb = val;
        else if (key == "Cached:")       cachedKb = val;
    }

    if (!hasAvail) {
        memAvailKb = memFreeKb + buffersKb + cachedKb;
    }
    uint64_t totalMb = memTotalKb >> 10;
    uint64_t usedKb = (memTotalKb >= memAvailKb) ? (memTotalKb - memAvailKb) : 0;
    sample.total_ram_mb = (totalMb > 0) ? static_cast<uint32_t>(totalMb) : 4096;
    sample.used_ram_mb = static_cast<uint32_t>(usedKb >> 10);
    sample.ok = true;
#endif

    return sample;
}

const std::vector<ProcessInfo>& SystemCollector::pollKernelOS() {
    raw_process_buffer.clear();
    if (!checkStreamAvailability()) {
        return raw_process_buffer;
    }

#ifdef _WIN32
    HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (hSnapshot == INVALID_HANDLE_VALUE) {
        return raw_process_buffer;
    }

    PROCESSENTRY32W pe;
    pe.dwSize = sizeof(PROCESSENTRY32W);

    if (Process32FirstW(hSnapshot, &pe)) {
        do {
            ProcessInfo proc;
            proc.pid = static_cast<int32_t>(pe.th32ProcessID);
            proc.process_name = wideToUtf8(pe.szExeFile);

            if (proc.pid == 0 || proc.pid == 4) {
                proc.state = "Protected";
                sanitizeEntry(proc);
                raw_process_buffer.push_back(std::move(proc));
                continue;
            }

            HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ, FALSE, pe.th32ProcessID);
            if (!hProc) {
                hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pe.th32ProcessID);
            }

            if (!hProc) {
                // АП-1.1: дескриптор системного/защищенного процесса закрыт ОС
                proc.state = "Protected";
                sanitizeEntry(proc);
                raw_process_buffer.push_back(std::move(proc));
                continue;
            }

            proc.state = "Running";

            FILETIME createFt, exitFt, kernelFt, userFt;
            if (GetProcessTimes(hProc, &createFt, &exitFt, &kernelFt, &userFt)) {
                proc.cpu_time = fileTimeToUint64(kernelFt) + fileTimeToUint64(userFt);
            }

            PROCESS_MEMORY_COUNTERS pmc;
            if (GetProcessMemoryInfo(hProc, &pmc, sizeof(pmc))) {
                proc.ram_mb = static_cast<uint32_t>(pmc.WorkingSetSize >> 20);
            }

            CloseHandle(hProc);
            sanitizeEntry(proc);
            raw_process_buffer.push_back(std::move(proc));
        } while (Process32NextW(hSnapshot, &pe));
    }

    CloseHandle(hSnapshot);
#else
    const long pageSize = sysconf(_SC_PAGESIZE);
    const uint64_t safePageSize = (pageSize > 0) ? static_cast<uint64_t>(pageSize) : 4096ULL;

    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator("/proc", ec)) {
        if (ec) break;
        if (!entry.is_directory(ec)) continue;

        const std::string fname = entry.path().filename().string();
        if (fname.empty() || !std::all_of(fname.begin(), fname.end(),
                                          [](unsigned char c) { return std::isdigit(c) != 0; })) {
            continue;
        }

        ProcessInfo proc;
        try {
            proc.pid = std::stoi(fname);
        } catch (...) {
            continue;
        }

        std::ifstream statFile(entry.path() / "stat");
        std::string statLine;
        if (!statFile.is_open() || !std::getline(statFile, statLine)) {
            // АП-1.1: закрытый дескриптор (политика PARSEC / hidepid)
            proc.process_name = "protected_proc";
            proc.state = "Protected";
            sanitizeEntry(proc);
            raw_process_buffer.push_back(std::move(proc));
            continue;
        }

        const size_t openParen = statLine.find('(');
        const size_t closeParen = statLine.rfind(')');
        if (openParen == std::string::npos || closeParen == std::string::npos || closeParen <= openParen) {
            continue;
        }

        proc.process_name = statLine.substr(openParen + 1, closeParen - openParen - 1);

        // Поля после ')': state(3), ppid(4), pgrp(5), session(6), tty(7), tpgid(8),
        // flags(9), minflt(10), cminflt(11), majflt(12), cmajflt(13), utime(14), stime(15), ... rss(24)
        std::istringstream iss(statLine.substr(closeParen + 2));
        char stateChar = 'R';
        iss >> stateChar;
        proc.state = mapLinuxState(stateChar);

        uint64_t utime = 0, stime = 0;
        long rssPages = 0;
        std::string token;
        // stateChar was field #3; loop starts from field #4 up to #24
        for (int field = 4; field <= 24; ++field) {
            if (!(iss >> token)) break;
            if (field == 14) {
                utime = std::strtoull(token.c_str(), nullptr, 10);
            } else if (field == 15) {
                stime = std::strtoull(token.c_str(), nullptr, 10);
            } else if (field == 24) {
                rssPages = std::strtol(token.c_str(), nullptr, 10);
            }
        }

        proc.cpu_time = utime + stime;
        if (rssPages > 0) {
            proc.ram_mb = static_cast<uint32_t>((static_cast<uint64_t>(rssPages) * safePageSize) >> 20);
        }

        sanitizeEntry(proc);
        raw_process_buffer.push_back(std::move(proc));
    }
#endif

    return raw_process_buffer;
}

void SystemCollector::filterRawData(std::vector<ProcessInfo>& buffer) const {
    auto it = std::remove_if(buffer.begin(), buffer.end(), [](ProcessInfo& item) {
        if (item.pid < 0 || item.process_name.empty()) {
            return true;
        }
        sanitizeEntry(item);
        return false;
    });
    buffer.erase(it, buffer.end());
}
