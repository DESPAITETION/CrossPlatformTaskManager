#include "ConfigLogger.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlError>
#include <QSqlQuery>
#include <QTextStream>
#include <QVariant>
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
#include <QMetaType>
#endif

ConfigLogger::ConfigLogger(const std::string& configPath) : BaseModule("ConfigLogger") {
    loadAppConfigJson(configPath);

    // Разрешаем путь к БД рядом с исполняемым файлом, если указан относительный путь
    QString qDbPath = QString::fromStdString(db_path);
    if (!QDir::isAbsolutePath(qDbPath) && QCoreApplication::instance()) {
        qDbPath = QDir(QCoreApplication::applicationDirPath()).filePath(qDbPath);
        db_path = qDbPath.toStdString();
    }

    if (QSqlDatabase::contains(QString::fromStdString(connection_name))) {
        db = QSqlDatabase::database(QString::fromStdString(connection_name));
    } else {
        db = QSqlDatabase::addDatabase("QSQLITE", QString::fromStdString(connection_name));
        db.setDatabaseName(qDbPath);
    }

    if (db.open()) {
        if (initDatabaseSchema()) {
            loadEventTypeCache();
            cached_settings = loadSettings();
            initialized = true;
        }
    }
}

ConfigLogger::~ConfigLogger() {
    if (db.isOpen()) {
        db.close();
    }
}

void ConfigLogger::loadAppConfigJson(const std::string& configPath) {
    QString qCfgPath = QString::fromStdString(configPath);
    if (!QFile::exists(qCfgPath) && QCoreApplication::instance()) {
        QString besideExe = QDir(QCoreApplication::applicationDirPath()).filePath(qCfgPath);
        if (QFile::exists(besideExe)) {
            qCfgPath = besideExe;
        }
    }

    QFile f(qCfgPath);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return;
    }

    QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) return;

    QJsonObject obj = doc.object();
    if (obj.contains("dbPath") && obj["dbPath"].isString()) {
        db_path = obj["dbPath"].toString().toStdString();
    }
    if (obj.contains("fallbackRefreshRateSec") && obj["fallbackRefreshRateSec"].isDouble()) {
        cached_settings.refresh_rate_sec = static_cast<uint16_t>(obj["fallbackRefreshRateSec"].toInt(1));
    }
    if (obj.contains("criticalRamThresholdPercent") && obj["criticalRamThresholdPercent"].isDouble()) {
        cached_settings.critical_ram_threshold = static_cast<float>(obj["criticalRamThresholdPercent"].toDouble(90.0));
    }
}

bool ConfigLogger::initDatabaseSchema() {
    QSqlQuery q(db);
    const char* ddlStatements[] = {
        "PRAGMA foreign_keys = ON;",
        "PRAGMA journal_mode = WAL;",
        "CREATE TABLE IF NOT EXISTS settings_profiles ("
        " profile_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        " profile_name TEXT NOT NULL UNIQUE,"
        " refresh_rate_sec INTEGER NOT NULL DEFAULT 1 CHECK(refresh_rate_sec BETWEEN 1 AND 60),"
        " color_scheme TEXT NOT NULL DEFAULT 'light' CHECK(color_scheme IN ('light','dark','contrast')),"
        " sort_column TEXT NOT NULL DEFAULT 'cpu' CHECK(sort_column IN ('pid','name','cpu','ram')),"
        " critical_ram_threshold REAL NOT NULL DEFAULT 90.0 CHECK(critical_ram_threshold BETWEEN 50.0 AND 99.0),"
        " is_active INTEGER NOT NULL DEFAULT 1 CHECK(is_active IN (0, 1))"
        ");",
        "CREATE TABLE IF NOT EXISTS event_types ("
        " event_type_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        " type_code TEXT NOT NULL UNIQUE,"
        " type_name TEXT NOT NULL,"
        " severity_level INTEGER NOT NULL CHECK(severity_level BETWEEN 1 AND 5)"
        ");",
        "CREATE TABLE IF NOT EXISTS metric_snapshots ("
        " snapshot_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        " profile_id INTEGER NOT NULL DEFAULT 1,"
        " captured_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP,"
        " total_cpu_percent REAL NOT NULL DEFAULT 0.0 CHECK(total_cpu_percent BETWEEN 0.0 AND 100.0),"
        " used_ram_mb INTEGER NOT NULL DEFAULT 0 CHECK(used_ram_mb >= 0),"
        " total_ram_mb INTEGER NOT NULL DEFAULT 4096 CHECK(total_ram_mb > 0),"
        " is_critical_load INTEGER NOT NULL DEFAULT 0 CHECK(is_critical_load IN (0, 1)),"
        " FOREIGN KEY (profile_id) REFERENCES settings_profiles(profile_id) ON DELETE RESTRICT"
        ");",
        "CREATE TABLE IF NOT EXISTS system_events ("
        " event_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        " event_type_id INTEGER NOT NULL,"
        " snapshot_id INTEGER NULL,"
        " occurred_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP,"
        " target_pid INTEGER NOT NULL DEFAULT 0 CHECK(target_pid >= 0),"
        " process_name TEXT NOT NULL DEFAULT '',"
        " return_code INTEGER NOT NULL DEFAULT 0,"
        " message TEXT NOT NULL,"
        " FOREIGN KEY (event_type_id) REFERENCES event_types(event_type_id) ON DELETE RESTRICT,"
        " FOREIGN KEY (snapshot_id) REFERENCES metric_snapshots(snapshot_id) ON DELETE SET NULL"
        ");",
        "CREATE INDEX IF NOT EXISTS idx_events_occurred ON system_events(occurred_at DESC);",
        "CREATE INDEX IF NOT EXISTS idx_snapshots_captured ON metric_snapshots(captured_at DESC);",
        "CREATE VIEW IF NOT EXISTS v_critical_events AS "
        "SELECT e.event_id, e.occurred_at, t.type_code, t.type_name, t.severity_level, "
        "       e.target_pid, e.process_name, e.return_code, e.message, "
        "       s.total_cpu_percent, s.used_ram_mb, s.total_ram_mb "
        "FROM system_events e "
        "JOIN event_types t ON e.event_type_id = t.event_type_id "
        "LEFT JOIN metric_snapshots s ON e.snapshot_id = s.snapshot_id "
        "WHERE t.severity_level >= 3 "
        "ORDER BY e.occurred_at DESC;",
        "INSERT OR IGNORE INTO settings_profiles "
        "(profile_name, refresh_rate_sec, color_scheme, sort_column, critical_ram_threshold, is_active) "
        "VALUES ('Default', 1, 'light', 'cpu', 90.0, 1);",
        "INSERT OR IGNORE INTO event_types (type_code, type_name, severity_level) VALUES "
        "('PROC_TERMINATED', 'Успешное завершение процесса', 2),"
        "('RAM_OVERLOAD', 'Критическая перегрузка ОЗУ (>90%)', 4),"
        "('ACCESS_DENIED', 'Отказ мандатного доступа PARSEC/UAC', 5),"
        "('API_READ_ERROR', 'Сбой чтения системного API / /proc', 3);"
    };

    for (const char* sql : ddlStatements) {
        if (!q.exec(QString::fromUtf8(sql))) {
            return false;
        }
    }
    return true;
}

void ConfigLogger::loadEventTypeCache() {
    event_type_cache.clear();
    QSqlQuery q(db);
    if (q.exec("SELECT event_type_id, type_code FROM event_types;")) {
        while (q.next()) {
            event_type_cache[q.value(1).toString().toStdString()] = q.value(0).toInt();
        }
    }
}

SettingsProfile ConfigLogger::loadSettings() {
    if (!db.isOpen()) return cached_settings;

    QSqlQuery q(db);
    q.prepare(
        "SELECT profile_id, profile_name, refresh_rate_sec, color_scheme, sort_column, critical_ram_threshold "
        "FROM settings_profiles WHERE is_active = 1 LIMIT 1;"
    );
    if (q.exec() && q.next()) {
        cached_settings.profile_id = q.value(0).toInt();
        cached_settings.profile_name = q.value(1).toString().toStdString();
        cached_settings.refresh_rate_sec = static_cast<uint16_t>(q.value(2).toInt());
        cached_settings.color_scheme = q.value(3).toString().toStdString();
        cached_settings.sort_column = q.value(4).toString().toStdString();
        cached_settings.critical_ram_threshold = q.value(5).toFloat();
        cached_settings.is_active = true;
    }
    return cached_settings;
}

bool ConfigLogger::saveSettings(const SettingsProfile& cfg) {
    cached_settings = cfg;
    if (!db.isOpen()) return false;

    QSqlQuery q(db);
    q.prepare(
        "UPDATE settings_profiles "
        "SET refresh_rate_sec = ?, color_scheme = ?, sort_column = ?, critical_ram_threshold = ? "
        "WHERE profile_id = ?;"
    );
    q.addBindValue(cfg.refresh_rate_sec);
    q.addBindValue(QString::fromStdString(cfg.color_scheme));
    q.addBindValue(QString::fromStdString(cfg.sort_column));
    q.addBindValue(cfg.critical_ram_threshold);
    q.addBindValue(cfg.profile_id);
    return q.exec();
}

int64_t ConfigLogger::saveSnapshot(const SystemMetrics& snap) {
    if (!db.isOpen()) return 0;

    QSqlQuery q(db);
    q.prepare(
        "INSERT INTO metric_snapshots "
        "(profile_id, captured_at, total_cpu_percent, used_ram_mb, total_ram_mb, is_critical_load) "
        "VALUES (?, ?, ?, ?, ?, ?);"
    );
    q.addBindValue(snap.profile_id);
    q.addBindValue(QString::fromStdString(snap.captured_at));
    q.addBindValue(snap.total_cpu_percent);
    q.addBindValue(static_cast<qint64>(snap.used_ram_mb));
    q.addBindValue(static_cast<qint64>(snap.total_ram_mb));
    q.addBindValue(snap.is_critical_load ? 1 : 0);

    if (q.exec()) {
        return q.lastInsertId().toLongLong();
    }
    return 0;
}

bool ConfigLogger::logSystemEvent(const SystemEventRecord& ev) {
    if (!db.isOpen()) return false;

    int32_t typeId = 1;
    auto it = event_type_cache.find(ev.type_code);
    if (it != event_type_cache.end()) {
        typeId = it->second;
    }

    QSqlQuery q(db);
    q.prepare(
        "INSERT INTO system_events "
        "(event_type_id, snapshot_id, occurred_at, target_pid, process_name, return_code, message) "
        "VALUES (?, ?, COALESCE(NULLIF(?, ''), CURRENT_TIMESTAMP), ?, ?, ?, ?);"
    );
    q.addBindValue(typeId);
    if (ev.snapshot_id > 0) {
        q.addBindValue(static_cast<qint64>(ev.snapshot_id));
    } else {
        #if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        q.addBindValue(QVariant(QMetaType(QMetaType::LongLong)));
#else
        q.addBindValue(QVariant(QVariant::LongLong));
#endif
    }
    q.addBindValue(QString::fromStdString(ev.occurred_at));
    q.addBindValue(ev.target_pid);
    q.addBindValue(QString::fromStdString(ev.process_name));
    q.addBindValue(ev.return_code);
    q.addBindValue(QString::fromStdString(ev.message));
    return q.exec();
}

std::vector<SystemEventRecord> ConfigLogger::fetchCriticalEvents(int minSeverity, int limit) {
    std::vector<SystemEventRecord> rows;
    if (!db.isOpen()) return rows;

    QSqlQuery q(db);
    if (minSeverity >= 3) {
        q.prepare(
            "SELECT event_id, occurred_at, type_code, type_name, severity_level, "
            "       target_pid, process_name, return_code, message, "
            "       total_cpu_percent, used_ram_mb, total_ram_mb "
            "FROM v_critical_events WHERE severity_level >= ? LIMIT ?;"
        );
        q.addBindValue(minSeverity);
        q.addBindValue(limit);
    } else {
        q.prepare(
            "SELECT e.event_id, e.occurred_at, t.type_code, t.type_name, t.severity_level, "
            "       e.target_pid, e.process_name, e.return_code, e.message, "
            "       s.total_cpu_percent, s.used_ram_mb, s.total_ram_mb "
            "FROM system_events e "
            "JOIN event_types t ON e.event_type_id = t.event_type_id "
            "LEFT JOIN metric_snapshots s ON e.snapshot_id = s.snapshot_id "
            "WHERE t.severity_level >= ? "
            "ORDER BY e.occurred_at DESC LIMIT ?;"
        );
        q.addBindValue(minSeverity);
        q.addBindValue(limit);
    }

    if (q.exec()) {
        while (q.next()) {
            SystemEventRecord r;
            r.event_id = q.value(0).toLongLong();
            r.occurred_at = q.value(1).toString().toStdString();
            r.type_code = q.value(2).toString().toStdString();
            r.type_name = q.value(3).toString().toStdString();
            r.severity_level = q.value(4).toInt();
            r.target_pid = q.value(5).toInt();
            r.process_name = q.value(6).toString().toStdString();
            r.return_code = q.value(7).toInt();
            r.message = q.value(8).toString().toStdString();
            r.total_cpu_percent = q.value(9).toFloat();
            r.used_ram_mb = q.value(10).toUInt();
            r.total_ram_mb = q.value(11).toUInt();
            rows.push_back(std::move(r));
        }
    }
    return rows;
}

EventCounters ConfigLogger::getEventCounters() {
    EventCounters cnt;
    if (!db.isOpen()) return cnt;

    QSqlQuery q(db);
    if (q.exec("SELECT t.type_code, COUNT(*) FROM system_events e "
               "JOIN event_types t ON e.event_type_id = t.event_type_id "
               "GROUP BY t.type_code;")) {
        while (q.next()) {
            const std::string code = q.value(0).toString().toStdString();
            const int c = q.value(1).toInt();
            cnt.total += c;
            if (code == "RAM_OVERLOAD") cnt.ramOverloads = c;
            else if (code == "ACCESS_DENIED") cnt.accessDenied = c;
            else if (code == "API_READ_ERROR") cnt.apiErrors = c;
        }
    }
    return cnt;
}

bool ConfigLogger::exportEventsToCsv(const std::string& filePath, int minSeverity) {
    QFile outFile(QString::fromStdString(filePath));
    if (!outFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return false;
    }

    QTextStream out(&outFile);
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    out.setCodec("UTF-8");
#endif
    out.setGenerateByteOrderMark(true);
    out << "event_id;occurred_at;type_code;severity;target_pid;process_name;return_code;message\n";

    auto rows = fetchCriticalEvents(minSeverity, 1000);
    for (const auto& r : rows) {
        QString msg = QString::fromStdString(r.message).replace(';', ',').replace('\n', ' ');
        out << r.event_id << ";"
            << QString::fromStdString(r.occurred_at) << ";"
            << QString::fromStdString(r.type_code) << ";"
            << r.severity_level << ";"
            << r.target_pid << ";"
            << QString::fromStdString(r.process_name) << ";"
            << r.return_code << ";"
            << msg << "\n";
    }
    return true;
}