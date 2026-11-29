#include "MainWindow.h"
#include "ui_MainWindow.h"
#include "EventsDialog.h"

#include <QAction>
#include <QDateTime>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <algorithm>

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent),
      ui(new Ui::MainWindow),
      calculator(collector.getLogicalCores()),
      logger("app_config.json") {
    ui->setupUi(this);
    settings = logger.loadSettings();

    setWindowTitle(QString("Кроссплатформенный диспетчер задач — %1")
                       .arg(QString::fromStdString(collector.getOsType())));

    setupMenus();
    setupToolbarAndWidgets();
    applyColorScheme(settings.color_scheme);

    poll_timer = new QTimer(this);
    connect(poll_timer, &QTimer::timeout, this, &MainWindow::onPollTick);
    poll_timer->start(std::max<int>(1, settings.refresh_rate_sec) * 1000);

    // Первый немедленный опрос для инициализации таблицы и таймингов
    onPollTick();
}

MainWindow::~MainWindow() {
    delete ui;
}

void MainWindow::setupMenus() {
    QMenu* fileMenu = ui->menubar->addMenu("Файл");
    QAction* actEvents = fileMenu->addAction("Журнал событий (SQLite)");
    connect(actEvents, &QAction::triggered, this, &MainWindow::onOpenEventsReport);
    fileMenu->addSeparator();
    QAction* actExit = fileMenu->addAction("Выход");
    connect(actExit, &QAction::triggered, this, &QWidget::close);

    QMenu* helpMenu = ui->menubar->addMenu("Справка");
    QAction* actAbout = helpMenu->addAction("О программе");
    connect(actAbout, &QAction::triggered, this, [this]() {
        QMessageBox::information(
            this, "О программе",
            QString("Кроссплатформенный диспетчер задач (C++17 / Qt / SQLite 3)\n"
                    "Платформа: %1\n"
                    "Логических ядер ЦП: %2\n"
                    "Права сессии: %3\n"
                    "База данных: %4")
                .arg(QString::fromStdString(collector.getOsType()))
                .arg(collector.getLogicalCores())
                .arg(ProcessController::isRunningElevated() ? "Администратор / root" : "Стандартный пользователь")
                .arg(QString::fromStdString(logger.getDbPath()))
        );
    });
}

void MainWindow::setupToolbarAndWidgets() {
    ui->alertBanner->setStyleSheet(
        "background-color: #FEE2E2; color: #991B1B; border: 1px solid #DC2626; "
        "border-radius: 4px; padding: 6px; font-weight: bold;"
    );

    // Toolbar controls
    btn_toggle_monitor = new QPushButton("Мониторинг: ВКЛ", this);
    btn_toggle_monitor->setStyleSheet("background-color: #2563EB; color: white; font-weight: bold; padding: 5px 10px;");
    connect(btn_toggle_monitor, &QPushButton::clicked, this, &MainWindow::onToggleMonitoring);

    combo_sort = new QComboBox(this);
    combo_sort->addItem("Сортировка: ЦП (%)", "cpu");
    combo_sort->addItem("Сортировка: ОЗУ (МБ)", "ram");
    combo_sort->addItem("Сортировка: PID", "pid");
    combo_sort->addItem("Сортировка: Имя", "name");
    int sortIdx = combo_sort->findData(QString::fromStdString(settings.sort_column));
    if (sortIdx >= 0) combo_sort->setCurrentIndex(sortIdx);
    connect(combo_sort, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &MainWindow::onSortChanged);

    combo_interval = new QComboBox(this);
    combo_interval->addItem("Интервал: 1 сек", 1);
    combo_interval->addItem("Интервал: 2 сек", 2);
    combo_interval->addItem("Интервал: 5 сек", 5);
    int intIdx = combo_interval->findData(static_cast<int>(settings.refresh_rate_sec));
    if (intIdx >= 0) combo_interval->setCurrentIndex(intIdx);
    connect(combo_interval, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &MainWindow::onIntervalChanged);

    combo_theme = new QComboBox(this);
    combo_theme->addItem("Тема: Светлая", "light");
    combo_theme->addItem("Тема: Темная", "dark");
    combo_theme->addItem("Тема: Контрастная", "contrast");
    int thIdx = combo_theme->findData(QString::fromStdString(settings.color_scheme));
    if (thIdx >= 0) combo_theme->setCurrentIndex(thIdx);
    connect(combo_theme, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &MainWindow::onThemeChanged);

    edit_filter = new QLineEdit(this);
    edit_filter->setPlaceholderText("Поиск процесса (имя или PID)...");
    edit_filter->setClearButtonEnabled(true);
    edit_filter->setMaximumWidth(210);

    btn_terminate = new QPushButton("Завершить процесс", this);
    btn_terminate->setStyleSheet("background-color: #DC2626; color: white; font-weight: bold; padding: 5px 10px;");
    connect(btn_terminate, &QPushButton::clicked, this, &MainWindow::onTerminateClicked);

    btn_events = new QPushButton("Отчет событий БД", this);
    btn_events->setStyleSheet("background-color: #0F766E; color: white; font-weight: bold; padding: 5px 10px;");
    connect(btn_events, &QPushButton::clicked, this, &MainWindow::onOpenEventsReport);

    ui->toolbarLayout->addWidget(btn_toggle_monitor);
    ui->toolbarLayout->addWidget(combo_sort);
    ui->toolbarLayout->addWidget(combo_interval);
    ui->toolbarLayout->addWidget(combo_theme);
    ui->toolbarLayout->addWidget(edit_filter);
    ui->toolbarLayout->addStretch();
    ui->toolbarLayout->addWidget(btn_events);
    ui->toolbarLayout->addWidget(btn_terminate);

    // Live charts (CPU and RAM)
    cpu_chart = new ChartWidget("Загрузка ЦП (%)", QColor("#2563EB"), this);
    ram_chart = new ChartWidget("Оперативная память ОЗУ (%)", QColor("#059669"), this);
    ram_chart->setThreshold(settings.critical_ram_threshold);
    ui->chartsLayout->addWidget(cpu_chart, 1);
    ui->chartsLayout->addWidget(ram_chart, 1);

    // Process table
    ui->processTable->setColumnCount(5);
    ui->processTable->setHorizontalHeaderLabels({
        "PID", "Имя процесса", "Статус", "ЦП (%)", "ОЗУ (МБ)"
    });
    ui->processTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    ui->processTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    ui->processTable->setSelectionMode(QAbstractItemView::SingleSelection);
    ui->processTable->setAlternatingRowColors(true);
    ui->processTable->verticalHeader()->setVisible(false);
    ui->processTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    ui->processTable->horizontalHeader()->setStretchLastSection(true);
    ui->processTable->setColumnWidth(0, 90);
    ui->processTable->setColumnWidth(1, 360);
    ui->processTable->setColumnWidth(2, 140);
    ui->processTable->setColumnWidth(3, 120);

    connect(ui->processTable, &QTableWidget::itemSelectionChanged,
            this, &MainWindow::onTableSelectionChanged);
}

void MainWindow::applyColorScheme(const std::string& scheme) {
    bool isDark = (scheme == "dark");
    cpu_chart->setDarkTheme(isDark);
    ram_chart->setDarkTheme(isDark);

    if (scheme == "dark") {
        setStyleSheet(
            "QMainWindow, QDialog, QWidget#centralwidget { background-color: #0F172A; color: #E2E8F0; }"
            "QWidget { color: #E2E8F0; }"
            "QMenuBar, QMenu, QStatusBar { background-color: #1E293B; color: #E2E8F0; }"
            "QMenu::item:selected { background-color: #334155; }"
            "QTableWidget { background-color: #1E293B; alternate-background-color: #162032; "
            "color: #E2E8F0; gridline-color: #334155; selection-background-color: #2563EB; selection-color: #FFFFFF; }"
            "QHeaderView::section { background-color: #334155; color: #F8FAFC; padding: 4px; font-weight: bold; border: 1px solid #475569; }"
            "QLineEdit, QComboBox { background-color: #1E293B; color: #F8FAFC; border: 1px solid #475569; border-radius: 4px; padding: 4px 6px; }"
            "QComboBox QAbstractItemView { background-color: #1E293B; color: #F8FAFC; selection-background-color: #2563EB; }"
            "QPushButton { background-color: #334155; color: #F8FAFC; border: 1px solid #475569; border-radius: 4px; padding: 5px 10px; }"
            "QPushButton:hover { background-color: #475569; }"
        );
    } else if (scheme == "contrast") {
        setStyleSheet(
            "QMainWindow, QDialog, QWidget#centralwidget { background-color: #FFFFFF; color: #000000; }"
            "QWidget { color: #000000; }"
            "QMenuBar, QMenu, QStatusBar { background-color: #FFFFFF; color: #000000; }"
            "QMenu::item:selected { background-color: #000000; color: #FFFFFF; }"
            "QTableWidget { background-color: #FFFFFF; alternate-background-color: #E2E8F0; "
            "color: #000000; gridline-color: #000000; selection-background-color: #000000; selection-color: #FFFFFF; }"
            "QHeaderView::section { background-color: #000000; color: #FFFFFF; padding: 4px; font-weight: bold; border: 1px solid #000000; }"
            "QLineEdit, QComboBox { background-color: #FFFFFF; color: #000000; border: 2px solid #000000; padding: 4px 6px; }"
            "QComboBox QAbstractItemView { background-color: #FFFFFF; color: #000000; selection-background-color: #000000; selection-color: #FFFFFF; }"
            "QPushButton { background-color: #FFFFFF; color: #000000; border: 2px solid #000000; padding: 5px 10px; }"
            "QPushButton:hover { background-color: #E2E8F0; }"
        );
    } else {
        setStyleSheet(
            "QMainWindow, QDialog, QWidget#centralwidget { background-color: #F1F5F9; color: #0F172A; }"
            "QWidget { color: #0F172A; }"
            "QMenuBar, QMenu, QStatusBar { background-color: #E2E8F0; color: #0F172A; }"
            "QMenu::item:selected { background-color: #CBD5E1; color: #0F172A; }"
            "QTableWidget { background-color: #FFFFFF; alternate-background-color: #F8FAFC; "
            "color: #0F172A; gridline-color: #CBD5E1; selection-background-color: #DBEAFE; selection-color: #1D4ED8; }"
            "QHeaderView::section { background-color: #E2E8F0; color: #0F172A; padding: 4px; font-weight: bold; border: 1px solid #CBD5E1; }"
            "QLineEdit, QComboBox { background-color: #FFFFFF; color: #0F172A; border: 1px solid #94A3B8; border-radius: 4px; padding: 4px 6px; }"
            "QComboBox QAbstractItemView { background-color: #FFFFFF; color: #0F172A; selection-background-color: #DBEAFE; selection-color: #1D4ED8; }"
            "QPushButton { background-color: #E2E8F0; color: #0F172A; border: 1px solid #94A3B8; border-radius: 4px; padding: 5px 10px; }"
            "QPushButton:hover { background-color: #CBD5E1; }"
        );
    }
}

void MainWindow::sortProcessTable(std::vector<ProcessInfo>& items, const std::string& column) {
    std::sort(items.begin(), items.end(), [&column](const ProcessInfo& a, const ProcessInfo& b) {
        if (column == "cpu")  return a.cpu_percent > b.cpu_percent;
        if (column == "ram")  return a.ram_mb > b.ram_mb;
        if (column == "pid")  return a.pid < b.pid;
        return a.process_name < b.process_name;
    });
}

void MainWindow::renderLoadCharts(const SystemMetrics& snap) {
    cpu_chart->setTitle(QString("Загрузка ЦП (%1 ядер) — %2%")
                            .arg(collector.getLogicalCores())
                            .arg(snap.total_cpu_percent, 0, 'f', 1));
    cpu_chart->appendValue(snap.total_cpu_percent);

    const float ramPct = snap.getRamPercent();
    ram_chart->setTitle(QString("ОЗУ — %1 / %2 МБ (%3% | Порог: %4%)")
                            .arg(snap.used_ram_mb)
                            .arg(snap.total_ram_mb)
                            .arg(ramPct, 0, 'f', 1)
                            .arg(static_cast<int>(settings.critical_ram_threshold)));
    ram_chart->setThreshold(settings.critical_ram_threshold);
    ram_chart->appendValue(ramPct);

    highlightCriticalLoad(snap.is_critical_load, snap);
}

void MainWindow::highlightCriticalLoad(bool critical, const SystemMetrics& snap) {
    ram_chart->setCriticalAlert(critical);
    ui->alertBanner->setVisible(critical);
    if (critical) {
        ui->alertBanner->setText(
            QString("КРИТИЧЕСКАЯ ПЕРЕГРУЗКА ОЗУ: %1% (%2 / %3 МБ) > %4% — Событие зафиксировано в SQLite")
                .arg(snap.getRamPercent(), 0, 'f', 1)
                .arg(snap.used_ram_mb)
                .arg(snap.total_ram_mb)
                .arg(static_cast<int>(settings.critical_ram_threshold))
        );
    }
}

void MainWindow::populateProcessTable(const std::vector<ProcessInfo>& items) {
    const QString filterText = edit_filter->text().trimmed().toLower();
    displayed_processes.clear();
    displayed_processes.reserve(items.size());

    for (const auto& p : items) {
        if (!filterText.isEmpty()) {
            const QString qName = QString::fromStdString(p.process_name).toLower();
            const QString qPid = QString::number(p.pid);
            if (!qName.contains(filterText) && !qPid.contains(filterText)) {
                continue;
            }
        }
        displayed_processes.push_back(p);
    }

    sortProcessTable(displayed_processes, settings.sort_column);

    ui->processTable->blockSignals(true);
    ui->processTable->setRowCount(static_cast<int>(displayed_processes.size()));

    int rowToSelect = -1;
    for (int i = 0; i < static_cast<int>(displayed_processes.size()); ++i) {
        const auto& p = displayed_processes[static_cast<size_t>(i)];
        if (p.pid == selected_pid) {
            rowToSelect = i;
        }

        auto* itPid = new QTableWidgetItem(QString::number(p.pid));
        itPid->setTextAlignment(Qt::AlignCenter);

        auto* itName = new QTableWidgetItem(QString::fromStdString(p.process_name));

        auto* itState = new QTableWidgetItem(QString::fromStdString(p.state));
        itState->setTextAlignment(Qt::AlignCenter);
        if (p.state == "Protected") {
            itState->setForeground(QColor("#B45309"));
            QFont f = itState->font();
            f.setBold(true);
            itState->setFont(f);
        }

        auto* itCpu = new QTableWidgetItem(QString::number(p.cpu_percent, 'f', 1) + "%");
        itCpu->setTextAlignment(Qt::AlignCenter);

        auto* itRam = new QTableWidgetItem(QString::number(p.ram_mb));
        itRam->setTextAlignment(Qt::AlignCenter);

        ui->processTable->setItem(i, 0, itPid);
        ui->processTable->setItem(i, 1, itName);
        ui->processTable->setItem(i, 2, itState);
        ui->processTable->setItem(i, 3, itCpu);
        ui->processTable->setItem(i, 4, itRam);
    }

    if (rowToSelect >= 0) {
        ui->processTable->selectRow(rowToSelect);
    }
    ui->processTable->blockSignals(false);
}

int32_t MainWindow::resolveSelectedProcess() {
    int row = ui->processTable->currentRow();
    if (row >= 0 && static_cast<size_t>(row) < displayed_processes.size()) {
        selected_pid = displayed_processes[static_cast<size_t>(row)].getPID();
        selected_name = displayed_processes[static_cast<size_t>(row)].process_name;
    } else {
        selected_pid = -1;
        selected_name.clear();
    }
    return selected_pid;
}

void MainWindow::showNotification(const QString& msg) {
    ui->statusbar->showMessage(msg, 6000);
}

void MainWindow::onPollTick() {
    if (!monitoring_active) return;

    const QString nowIso = QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss");
    const RawSystemSample sysSample = collector.readSystemTelemetry();

    if (!sysSample.ok) {
        // ПО-1.1: логируем сбой API без зависания интерфейса
        SystemEventRecord ev;
        ev.type_code = "API_READ_ERROR";
        ev.occurred_at = nowIso.toStdString();
        ev.return_code = 5;
        ev.message = sysSample.error_message;
        logger.logSystemEvent(ev);
        showNotification(QString::fromStdString(sysSample.error_message));
        return;
    }

    const auto& polled = collector.pollKernelOS();
    std::vector<ProcessInfo> work = polled;
    collector.filterRawData(work);

    const SystemMetrics& snap = calculator.transferCalculatedMetrics(
        std::move(work),
        sysSample,
        settings.profile_id,
        settings.critical_ram_threshold,
        nowIso.toStdString()
    );

    renderLoadCharts(snap);
    populateProcessTable(snap.getDisplayData());

    // АП-3.1: фиксация критической перегрузки ОЗУ в БД SQLite (не чаще 1 раза в 15 тактов)
    if (snap.is_critical_load) {
        if (overload_log_cooldown <= 0) {
            int64_t snapId = logger.saveSnapshot(snap);
            SystemEventRecord ev;
            ev.type_code = "RAM_OVERLOAD";
            ev.snapshot_id = snapId;
            ev.occurred_at = nowIso.toStdString();
            if (!displayed_processes.empty()) {
                ev.target_pid = displayed_processes.front().pid;
                ev.process_name = displayed_processes.front().process_name;
            }
            ev.message = QString("Превышен критический порог ОЗУ: %1% (%2 / %3 МБ), ЦП: %4%")
                             .arg(snap.getRamPercent(), 0, 'f', 1)
                             .arg(snap.used_ram_mb)
                             .arg(snap.total_ram_mb)
                             .arg(snap.total_cpu_percent, 0, 'f', 1)
                             .toStdString();
            logger.logSystemEvent(ev);
            overload_log_cooldown = 15;
        } else {
            --overload_log_cooldown;
        }
    } else {
        overload_log_cooldown = 0;
    }

    ui->statusbar->showMessage(
        QString("Процессов: %1 | ЦП: %2% | ОЗУ: %3 / %4 МБ (%5%) | БД: taskmanager.db (WAL)")
            .arg(snap.getDisplayData().size())
            .arg(snap.total_cpu_percent, 0, 'f', 1)
            .arg(snap.used_ram_mb)
            .arg(snap.total_ram_mb)
            .arg(snap.getRamPercent(), 0, 'f', 1)
    );
}

void MainWindow::onToggleMonitoring() {
    monitoring_active = !monitoring_active;
    if (monitoring_active) {
        btn_toggle_monitor->setText("Мониторинг: ВКЛ");
        btn_toggle_monitor->setStyleSheet("background-color: #2563EB; color: white; font-weight: bold; padding: 5px 10px;");
        onPollTick();
    } else {
        btn_toggle_monitor->setText("Мониторинг: ПАУЗА");
        btn_toggle_monitor->setStyleSheet("background-color: #64748B; color: white; font-weight: bold; padding: 5px 10px;");
    }
}

void MainWindow::onSortChanged(int index) {
    settings.sort_column = combo_sort->itemData(index).toString().toStdString();
    logger.saveSettings(settings);
    populateProcessTable(displayed_processes);
}

void MainWindow::onIntervalChanged(int index) {
    int sec = combo_interval->itemData(index).toInt();
    settings.refresh_rate_sec = static_cast<uint16_t>(std::max(1, sec));
    poll_timer->setInterval(settings.refresh_rate_sec * 1000);
    logger.saveSettings(settings);
}

void MainWindow::onThemeChanged(int index) {
    settings.color_scheme = combo_theme->itemData(index).toString().toStdString();
    applyColorScheme(settings.color_scheme);
    logger.saveSettings(settings);
}

void MainWindow::onTableSelectionChanged() {
    resolveSelectedProcess();
}

void MainWindow::onTerminateClicked() {
    const int32_t pid = resolveSelectedProcess();
    if (pid < 0) {
        QMessageBox::information(this, "Выбор процесса", "Сначала выберите процесс в таблице.");
        return;
    }

    auto reply = QMessageBox::question(
        this,
        "Подтверждение завершения",
        QString("Завершить процесс «%1» (PID: %2)?").arg(QString::fromStdString(selected_name)).arg(pid),
        QMessageBox::Yes | QMessageBox::No
    );
    if (reply != QMessageBox::Yes) return;

    controller.acceptControlCommand(pid, selected_name, "TERMINATE", 15);

    const bool rightsOk = controller.checkAccessRights(displayed_processes);
    if (rightsOk) {
        controller.issueSystemCall();
    }

    const int32_t code = controller.getReturnCode();
    const std::string notify = controller.buildNotification();

    SystemEventRecord ev;
    ev.occurred_at = QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss").toStdString();
    ev.target_pid = pid;
    ev.process_name = selected_name;
    ev.return_code = code;
    ev.message = notify;
    ev.type_code = (code == 0) ? "PROC_TERMINATED" : (code == 13 ? "ACCESS_DENIED" : "API_READ_ERROR");
    logger.logSystemEvent(ev);

    if (code == 0) {
        showNotification(QString::fromStdString(notify));
        onPollTick();
    } else if (code == 13) {
        QMessageBox msgBox(this);
        msgBox.setIcon(QMessageBox::Critical);
        msgBox.setWindowTitle("Отказ мандатного доступа (ПО-4.1)");
        msgBox.setText(QString::fromStdString(notify));
        msgBox.setInformativeText("Инцидент записан в журнал БД SQLite (ACCESS_DENIED).");
#ifdef _WIN32
        QPushButton* btnElevate = msgBox.addButton("Перезапустить от администратора (UAC)", QMessageBox::ActionRole);
        msgBox.addButton("Закрыть", QMessageBox::RejectRole);
        msgBox.exec();
        if (msgBox.clickedButton() == btnElevate) {
            if (ProcessController::requestElevationSelf()) {
                close();
            }
        }
#else
        msgBox.setInformativeText(
            "Инцидент записан в журнал БД SQLite (ACCESS_DENIED).\n"
            "В Astra Linux перезапустите приложение с повышенными привилегиями: sudo ./taskmanager"
        );
        msgBox.exec();
#endif
    } else {
        QMessageBox::warning(this, "Результат операции", QString::fromStdString(notify));
    }
}

void MainWindow::onOpenEventsReport() {
    EventsDialog dlg(&logger, this);
    dlg.exec();
}
