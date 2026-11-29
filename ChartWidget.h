#pragma once

#include <QColor>
#include <QString>
#include <QWidget>
#include <deque>

class ChartWidget : public QWidget {
    Q_OBJECT

private:
    QString title_text;
    QColor line_color;
    QColor fill_color;
    float threshold_percent = -1.0f;
    bool critical_alert = false;
    bool dark_theme = false;
    std::deque<float> history;
    static constexpr size_t MAX_POINTS = 60;

protected:
    void paintEvent(QPaintEvent* event) override;

public:
    explicit ChartWidget(const QString& title,
                         const QColor& lineColor,
                         QWidget* parent = nullptr);

    void setTitle(const QString& title);
    void setThreshold(float percent);
    void setCriticalAlert(bool alert);
    void setDarkTheme(bool dark);
    void appendValue(float percentValue);
    void clearHistory();
};
