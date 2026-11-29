#pragma once

#include "ChartWidget.h"
#include "ConfigLogger.h"
#include "MetricsCalculator.h"
#include "Models.h"
#include "ProcessController.h"
#include "SystemCollector.h"

#include <QComboBox>
#include <QLineEdit>
#include <QMainWindow>
#include <QPushButton>
#include <QTimer>
#include <vector>

QT_BEGIN_NAMESPACE
namespace Ui { class MainWindow; }
QT_END_NAMESPACE

class MainWindow : public QMainWindow {
    Q_OBJECT

private:
    Ui::MainWindow* ui = nullptr;

    SystemCollector collector;
    MetricsCalculator calculator;
    ProcessController controller;
    ConfigLogger logger;
    SettingsProfile settings;

    ChartWidget* cpu_chart = nullptr;
    ChartWidget* ram_chart = nullptr;
    QPushButton* btn_toggle_monitor = nullptr;
    QComboBox* combo_sort = nullptr;
    QComboBox* combo_interval = nullptr;
    QComboBox* combo_theme = nullptr;
    QLineEdit* edit_filter = nullptr;
    QPushButton* btn_terminate = nullptr;
    QPushButton* btn_events = nullptr;

    QTimer* poll_timer = nullptr;
    bool monitoring_active = true;
    int32_t selected_pid = -1;
    std::string selected_name;
    std::vector<ProcessInfo> displayed_processes;
    int overload_log_cooldown = 0;

    void setupMenus();
    void setupToolbarAndWidgets();
    void applyColorScheme(const std::string& scheme);
    void sortProcessTable(std::vector<ProcessInfo>& items, const std::string& column);
    void renderLoadCharts(const SystemMetrics& snap);
    void populateProcessTable(const std::vector<ProcessInfo>& items);
    void highlightCriticalLoad(bool critical, const SystemMetrics& snap);
    int32_t resolveSelectedProcess();
    void showNotification(const QString& msg);

private slots:
    void onPollTick();
    void onToggleMonitoring();
    void onSortChanged(int index);
    void onIntervalChanged(int index);
    void onThemeChanged(int index);
    void onTerminateClicked();
    void onOpenEventsReport();
    void onTableSelectionChanged();

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;
};
