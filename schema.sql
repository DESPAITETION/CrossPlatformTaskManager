-- Физическая схема БД SQLite (taskmanager.db) в 3-й нормальной форме (3НФ)
PRAGMA foreign_keys = ON;
PRAGMA journal_mode = WAL;

CREATE TABLE IF NOT EXISTS settings_profiles (
    profile_id INTEGER PRIMARY KEY AUTOINCREMENT,
    profile_name TEXT NOT NULL UNIQUE,
    refresh_rate_sec INTEGER NOT NULL DEFAULT 1 CHECK(refresh_rate_sec BETWEEN 1 AND 60),
    color_scheme TEXT NOT NULL DEFAULT 'light' CHECK(color_scheme IN ('light','dark','contrast')),
    sort_column TEXT NOT NULL DEFAULT 'cpu' CHECK(sort_column IN ('pid','name','cpu','ram')),
    critical_ram_threshold REAL NOT NULL DEFAULT 90.0 CHECK(critical_ram_threshold BETWEEN 50.0 AND 99.0),
    is_active INTEGER NOT NULL DEFAULT 1 CHECK(is_active IN (0, 1))
);

CREATE TABLE IF NOT EXISTS event_types (
    event_type_id INTEGER PRIMARY KEY AUTOINCREMENT,
    type_code TEXT NOT NULL UNIQUE,
    type_name TEXT NOT NULL,
    severity_level INTEGER NOT NULL CHECK(severity_level BETWEEN 1 AND 5)
);

CREATE TABLE IF NOT EXISTS metric_snapshots (
    snapshot_id INTEGER PRIMARY KEY AUTOINCREMENT,
    profile_id INTEGER NOT NULL DEFAULT 1,
    captured_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP,
    total_cpu_percent REAL NOT NULL DEFAULT 0.0 CHECK(total_cpu_percent BETWEEN 0.0 AND 100.0),
    used_ram_mb INTEGER NOT NULL DEFAULT 0 CHECK(used_ram_mb >= 0),
    total_ram_mb INTEGER NOT NULL DEFAULT 4096 CHECK(total_ram_mb > 0),
    is_critical_load INTEGER NOT NULL DEFAULT 0 CHECK(is_critical_load IN (0, 1)),
    FOREIGN KEY (profile_id) REFERENCES settings_profiles(profile_id) ON DELETE RESTRICT
);

CREATE TABLE IF NOT EXISTS system_events (
    event_id INTEGER PRIMARY KEY AUTOINCREMENT,
    event_type_id INTEGER NOT NULL,
    snapshot_id INTEGER NULL,
    occurred_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP,
    target_pid INTEGER NOT NULL DEFAULT 0 CHECK(target_pid >= 0),
    process_name TEXT NOT NULL DEFAULT '',
    return_code INTEGER NOT NULL DEFAULT 0,
    message TEXT NOT NULL,
    FOREIGN KEY (event_type_id) REFERENCES event_types(event_type_id) ON DELETE RESTRICT,
    FOREIGN KEY (snapshot_id) REFERENCES metric_snapshots(snapshot_id) ON DELETE SET NULL
);

CREATE VIEW IF NOT EXISTS v_critical_events AS
SELECT e.event_id, e.occurred_at, t.type_code, t.type_name, t.severity_level,
       e.target_pid, e.process_name, e.return_code, e.message,
       s.total_cpu_percent, s.used_ram_mb, s.total_ram_mb
FROM system_events e
JOIN event_types t ON e.event_type_id = t.event_type_id
LEFT JOIN metric_snapshots s ON e.snapshot_id = s.snapshot_id
WHERE t.severity_level >= 3
ORDER BY e.occurred_at DESC;
