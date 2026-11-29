#include "ProcessController.h"

#include <algorithm>
#include <cerrno>

#ifdef _WIN32
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #include <windows.h>
    #include <shellapi.h>
#else
    #include <signal.h>
    #include <unistd.h>
#endif

ProcessController::ProcessController() : BaseModule("ProcessController") {
    access_level = isRunningElevated() ? "admin" : "user";
    initialized = true;
}

bool ProcessController::isRunningElevated() {
#ifdef _WIN32
    BOOL isAdmin = FALSE;
    PSID adminGroup = nullptr;
    SID_IDENTIFIER_AUTHORITY ntAuthority = SECURITY_NT_AUTHORITY;
    if (AllocateAndInitializeSid(&ntAuthority, 2,
                                 SECURITY_BUILTIN_DOMAIN_RID, DOMAIN_ALIAS_RID_ADMINS,
                                 0, 0, 0, 0, 0, 0, &adminGroup)) {
        CheckTokenMembership(nullptr, adminGroup, &isAdmin);
        FreeSid(adminGroup);
    }
    return isAdmin == TRUE;
#else
    return (geteuid() == 0);
#endif
}

bool ProcessController::requestElevationSelf() {
#ifdef _WIN32
    wchar_t exePath[MAX_PATH] = {0};
    if (GetModuleFileNameW(nullptr, exePath, MAX_PATH) == 0) {
        return false;
    }
    HINSTANCE res = ShellExecuteW(nullptr, L"runas", exePath, nullptr, nullptr, SW_SHOWNORMAL);
    return reinterpret_cast<intptr_t>(res) > 32;
#else
    // В Astra Linux повышение прав выполняется через sudo / fly-su при запуске
    return false;
#endif
}

void ProcessController::acceptControlCommand(int32_t pid,
                                             std::string processName,
                                             std::string cmd,
                                             int sig) {
    target_pid = pid;
    target_name = std::move(processName);
    current_command = std::move(cmd);
    signal_code = sig;
    access_level = isRunningElevated() ? "admin" : "user";
    return_code = 0;
}

bool ProcessController::checkAccessRights(const std::vector<ProcessInfo>& activeProcesses) {
    auto it = std::find_if(activeProcesses.begin(), activeProcesses.end(),
                           [this](const ProcessInfo& p) { return p.pid == target_pid; });
    if (it == activeProcesses.end()) {
        return_code = 3; // ESRCH (ПО-4.2: процесс уже завершен)
        return false;
    }

    if (target_pid <= 4) {
        // Критические системные процессы ядра (Idle/System в Windows, systemd PID 1 в Linux)
        return_code = 13; // EACCES (ПО-4.1)
        return false;
    }

    if (it->state == "Protected" && access_level != "admin") {
        return_code = 13; // EACCES (ПО-4.1: мандатный уровень / UAC)
        return false;
    }

    return_code = 0;
    return true;
}

int32_t ProcessController::issueSystemCall() {
    if (return_code != 0) {
        return return_code;
    }

#ifdef _WIN32
    HANDLE hProc = OpenProcess(PROCESS_TERMINATE, FALSE, static_cast<DWORD>(target_pid));
    if (!hProc) {
        DWORD err = GetLastError();
        if (err == ERROR_ACCESS_DENIED) {
            return_code = 13; // Унифицированный EACCES
        } else if (err == ERROR_INVALID_PARAMETER) {
            return_code = 3;  // Унифицированный ESRCH
        } else {
            return_code = static_cast<int32_t>(err);
        }
        return return_code;
    }

    if (!TerminateProcess(hProc, 1)) {
        DWORD err = GetLastError();
        return_code = (err == ERROR_ACCESS_DENIED) ? 13 : static_cast<int32_t>(err);
    } else {
        return_code = 0;
    }
    CloseHandle(hProc);
#else
    if (kill(static_cast<pid_t>(target_pid), signal_code) == 0) {
        return_code = 0;
    } else {
        if (errno == EPERM || errno == EACCES) {
            return_code = 13; // EACCES (PARSEC / root)
        } else if (errno == ESRCH) {
            return_code = 3;  // ESRCH (процесс уже завершен)
        } else {
            return_code = errno;
        }
    }
#endif

    return return_code;
}

std::string ProcessController::buildNotification() const {
    const std::string pidStr = std::to_string(target_pid);
    const std::string namePart = target_name.empty() ? "" : (" «" + target_name + "»");
    switch (return_code) {
        case 0:
            return "Процесс" + namePart + " (PID: " + pidStr + ") успешно завершен.";
        case 13:
            return "Отказ мандатного доступа (EACCES / код 13): недостаточно прав (PARSEC / UAC) для завершения процесса" +
                   namePart + " (PID: " + pidStr + ").";
        case 3:
            return "Процесс" + namePart + " (PID: " + pidStr + ") уже завершен в системе (ESRCH / код 3).";
        default:
            return "Ошибка системного вызова #" + std::to_string(return_code) +
                   " при завершении процесса" + namePart + " (PID: " + pidStr + ").";
    }
}
