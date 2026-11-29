#include "EventsDialog.h"

#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

EventsDialog::EventsDialog(ConfigLogger* logger, QWidget* parent)
    : QDialog(parent), logger_ptr(logger) {
    setWindowTitle("Отчет выходных данных — Журнал событий БД (v_critical_events)");
    resize(980, 560);

    auto* mainLayout = new QVBoxLayout(this);

    // Filter toolbar
    auto* filterRow = new QHBoxLayout();
    filterRow->addWidget(new QLabel("Уровень событий:", this));
    severity_combo = new QComboBox(this);
    severity_combo->addItem("Критические (v_critical_events, уровень >= 3)", 3);
    severity_combo->addItem("Все события журнала (уровень >= 1)", 1);
    severity_combo->addItem("Только перегрузки и отказы (уровень >= 4)", 4);
    filterRow->addWidget(severity_combo);
    filterRow->addStretch();

    auto* btnRefresh = new QPushButton("Обновить БД", this);
    auto* btnExport = new QPushButton("Экспорт CSV", this);
    filterRow->addWidget(btnRefresh);
    filterRow->addWidget(btnExport);
    mainLayout->addLayout(filterRow);

    // KPI Cards row
    auto* kpiRow = new QHBoxLayout();
    auto makeCard = [this](const QString& title, const QString& colorHex, QLabel*& valLabel) {
        auto* box = new QWidget(this);
        box->setStyleSheet(QString("QWidget { border: 1px solid %1; border-radius: 6px; padding: 6px; }").arg(colorHex));
        auto* vl = new QVBoxLayout(box);
        auto* t = new QLabel(title, box);
        t->setAlignment(Qt::AlignCenter);
        t->setStyleSheet("border: none; font-weight: bold;");
        valLabel = new QLabel("0", box);
        valLabel->setAlignment(Qt::AlignCenter);
        valLabel->setStyleSheet(QString("border: none; font-size: 20px; font-weight: bold; color: %1;").arg(colorHex));
        vl->addWidget(t);
        vl->addWidget(valLabel);
        return box;
    };

    kpiRow->addWidget(makeCard("Всего событий в БД", "#1D4ED8", lbl_total));
    kpiRow->addWidget(makeCard("Перегрузки ОЗУ (>90%)", "#DC2626", lbl_ram));
    kpiRow->addWidget(makeCard("Отказы PARSEC / UAC", "#C2410C", lbl_access));
    kpiRow->addWidget(makeCard("Сбои API / /proc", "#A16207", lbl_api));
    mainLayout->addLayout(kpiRow);

    // Table
    events_table = new QTableWidget(this);
    events_table->setColumnCount(7);
    events_table->setHorizontalHeaderLabels({
        "ID", "Время (ISO-8601)", "Код события", "Ур.", "Процесс (PID)", "Код ОС", "Описание инцидента"
    });
    events_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    events_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    events_table->verticalHeader()->setVisible(false);
    events_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    events_table->horizontalHeader()->setStretchLastSection(true);
    events_table->setColumnWidth(0, 50);
    events_table->setColumnWidth(1, 155);
    events_table->setColumnWidth(2, 135);
    events_table->setColumnWidth(3, 45);
    events_table->setColumnWidth(4, 150);
    events_table->setColumnWidth(5, 65);
    mainLayout->addWidget(events_table);

    connect(btnRefresh, &QPushButton::clicked, this, &EventsDialog::refreshData);
    connect(btnExport, &QPushButton::clicked, this, &EventsDialog::exportCsv);
    connect(severity_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &EventsDialog::refreshData);

    refreshData();
}

void EventsDialog::refreshData() {
    if (!logger_ptr) return;

    const EventCounters c = logger_ptr->getEventCounters();
    lbl_total->setText(QString::number(c.total));
    lbl_ram->setText(QString::number(c.ramOverloads));
    lbl_access->setText(QString::number(c.accessDenied));
    lbl_api->setText(QString::number(c.apiErrors));

    const int minSev = severity_combo->currentData().toInt();
    const auto rows = logger_ptr->fetchCriticalEvents(minSev, 200);

    events_table->setRowCount(static_cast<int>(rows.size()));
    for (int i = 0; i < static_cast<int>(rows.size()); ++i) {
        const auto& r = rows[static_cast<size_t>(i)];
        events_table->setItem(i, 0, new QTableWidgetItem(QString::number(r.event_id)));
        events_table->setItem(i, 1, new QTableWidgetItem(QString::fromStdString(r.occurred_at)));
        events_table->setItem(i, 2, new QTableWidgetItem(QString::fromStdString(r.type_code)));
        events_table->setItem(i, 3, new QTableWidgetItem(QString::number(r.severity_level)));
        events_table->setItem(i, 4, new QTableWidgetItem(
            QString("%1 (%2)").arg(QString::fromStdString(r.process_name)).arg(r.target_pid)));
        events_table->setItem(i, 5, new QTableWidgetItem(QString::number(r.return_code)));
        events_table->setItem(i, 6, new QTableWidgetItem(QString::fromStdString(r.message)));
    }
}

void EventsDialog::exportCsv() {
    if (!logger_ptr) return;
    QString path = QFileDialog::getSaveFileName(this, "Сохранить отчет CSV", "critical_events.csv", "CSV (*.csv)");
    if (path.isEmpty()) return;

    const int minSev = severity_combo->currentData().toInt();
    if (logger_ptr->exportEventsToCsv(path.toStdString(), minSev)) {
        QMessageBox::information(this, "Экспорт завершен", "Отчет успешно сохранен в файл:\n" + path);
    } else {
        QMessageBox::warning(this, "Ошибка экспорта", "Не удалось записать файл:\n" + path);
    }
}
