#pragma once

#include "ConfigLogger.h"
#include <QComboBox>
#include <QDialog>
#include <QLabel>
#include <QTableWidget>

class EventsDialog : public QDialog {
    Q_OBJECT

private:
    ConfigLogger* logger_ptr = nullptr;
    QComboBox* severity_combo = nullptr;
    QTableWidget* events_table = nullptr;
    QLabel* lbl_total = nullptr;
    QLabel* lbl_ram = nullptr;
    QLabel* lbl_access = nullptr;
    QLabel* lbl_api = nullptr;

    void refreshData();
    void exportCsv();

public:
    explicit EventsDialog(ConfigLogger* logger, QWidget* parent = nullptr);
};
