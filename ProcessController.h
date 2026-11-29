#pragma once

#include "Models.h"
#include <string>
#include <vector>

class ProcessController : public BaseModule {
private:
    int32_t target_pid = 0;
    std::string target_name;
    std::string current_command;
    int signal_code = 9;
    std::string access_level = "user";
    int32_t return_code = 0;

public:
    ProcessController();

    void acceptControlCommand(int32_t pid,
                              std::string processName,
                              std::string cmd = "TERMINATE",
                              int sig = 15);

    bool checkAccessRights(const std::vector<ProcessInfo>& activeProcesses);
    int32_t issueSystemCall();
    std::string buildNotification() const;

    int32_t getReturnCode() const { return return_code; }
    int32_t getTargetPid() const { return target_pid; }
    const std::string& getTargetName() const { return target_name; }

    static bool isRunningElevated();
    static bool requestElevationSelf();
};
