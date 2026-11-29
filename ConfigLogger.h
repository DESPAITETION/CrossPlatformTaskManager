#pragma once

#include "Models.h"
#include <QSqlDatabase>
#include <string>
#include <unordered_map>
#include <vector>

struct EventCounters {
    int total = 0;
    int ramOverloads = 0;
    int accessDenied = 0;
    int apiErrors = 0;
};

class ConfigLogger : public BaseModule {
private:
    std::string db_path = "taskmanager.db";
    std::string connection_name = "taskmanager_sqlite_conn";
    SettingsProfile cached_settings;
    std::unordered_map<std::string, int32_t> event_type_cache;
    QSqlDatabase db;

    void loadAppConfigJson(const std::string& configPath);
    bool initDatabaseSchema();
    void loadEventTypeCache();

public:
    explicit ConfigLogger(const std::string& configPath = "app_config.json");
    ~ConfigLogger() override;

    const std::string& getDbPath() const { return db_path; }

    SettingsProfile loadSettings();
    bool saveSettings(const SettingsProfile& cfg);
    int64_t saveSnapshot(const SystemMetrics& snap);
    bool logSystemEvent(const SystemEventRecord& ev);

    std::vector<SystemEventRecord> fetchCriticalEvents(int minSeverity = 3, int limit = 100);
    EventCounters getEventCounters();
    bool exportEventsToCsv(const std::string& filePath, int minSeverity = 1);
};
