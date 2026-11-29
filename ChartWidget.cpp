#include "ChartWidget.h"

#include <QPainter>
#include <QPainterPath>
#include <algorithm>

ChartWidget::ChartWidget(const QString& title, const QColor& lineColor, QWidget* parent)
    : QWidget(parent),
      title_text(title),
      line_color(lineColor),
      fill_color(lineColor) {
    fill_color.setAlpha(45);
    setMinimumHeight(185);
}

void ChartWidget::setTitle(const QString& title) {
    title_text = title;
    update();
}

void ChartWidget::setThreshold(float percent) {
    threshold_percent = percent;
    update();
}

void ChartWidget::setCriticalAlert(bool alert) {
    if (critical_alert != alert) {
        critical_alert = alert;
        update();
    }
}

void ChartWidget::setDarkTheme(bool dark) {
    dark_theme = dark;
    update();
}

void ChartWidget::appendValue(float percentValue) {
    float clamped = std::max(0.0f, std::min(100.0f, percentValue));
    history.push_back(clamped);
    if (history.size() > MAX_POINTS) {
        history.pop_front();
    }
    update();
}

void ChartWidget::clearHistory() {
    history.clear();
    update();
}

void ChartWidget::paintEvent(QPaintEvent* /*event*/) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QColor cardBg = critical_alert
                              ? (dark_theme ? QColor("#3B1418") : QColor("#FEF2F2"))
                              : (dark_theme ? QColor("#1E293B") : QColor("#FFFFFF"));
    const QColor cardBorder = critical_alert
                                  ? QColor("#DC2626")
                                  : (dark_theme ? QColor("#334155") : QColor("#94A3B8"));
    const QColor plotBg = critical_alert
                              ? (dark_theme ? QColor("#2B0E11") : QColor("#FFF5F5"))
                              : (dark_theme ? QColor("#0F172A") : QColor("#F8FAFC"));
    const QColor gridCol = dark_theme ? QColor("#334155") : QColor("#E2E8F0");
    const QColor textCol = dark_theme ? QColor("#E2E8F0") : QColor("#1E293B");
    const QColor mutedCol = dark_theme ? QColor("#94A3B8") : QColor("#64748B");

    // Outer card
    p.setPen(QPen(cardBorder, critical_alert ? 2.0 : 1.0));
    p.setBrush(cardBg);
    p.drawRoundedRect(rect().adjusted(1, 1, -2, -2), 6, 6);

    // Title
    QFont titleFont = font();
    titleFont.setBold(true);
    titleFont.setPointSize(9);
    p.setFont(titleFont);
    p.setPen(critical_alert ? QColor("#DC2626") : (dark_theme ? QColor("#93C5FD") : line_color.darker(120)));
    p.drawText(QRect(12, 6, width() - 24, 22), Qt::AlignLeft | Qt::AlignVCenter, title_text);

    // Plot area
    const QRect plotRect(44, 32, width() - 56, height() - 56);
    if (plotRect.width() <= 20 || plotRect.height() <= 20) return;

    p.setPen(QPen(gridCol, 1.0));
    p.setBrush(plotBg);
    p.drawRect(plotRect);

    // Horizontal gridlines (0%, 25%, 50%, 75%, 100%)
    QFont axisFont = font();
    axisFont.setPointSize(8);
    p.setFont(axisFont);
    for (int pct = 0; pct <= 100; pct += 25) {
        int y = plotRect.bottom() - static_cast<int>((pct / 100.0) * plotRect.height());
        p.setPen(QPen(gridCol, 1.0, Qt::DashLine));
        p.drawLine(plotRect.left(), y, plotRect.right(), y);
        p.setPen(mutedCol);
        p.drawText(QRect(2, y - 8, 38, 16), Qt::AlignRight | Qt::AlignVCenter, QString::number(pct) + "%");
    }

    // Critical threshold dashed line (e.g., 90% RAM)
    if (threshold_percent > 0.0f && threshold_percent <= 100.0f) {
        int yThr = plotRect.bottom() - static_cast<int>((threshold_percent / 100.0) * plotRect.height());
        p.setPen(QPen(QColor("#DC2626"), 1.3, Qt::DashLine));
        p.drawLine(plotRect.left(), yThr, plotRect.right(), yThr);
        p.setPen(QColor("#DC2626"));
        p.drawText(QRect(plotRect.left(), yThr + 2, plotRect.width() - 4, 16),
                   Qt::AlignRight | Qt::AlignTop,
                   QString("Порог %1%").arg(static_cast<int>(threshold_percent)));
    }

    // Bottom axis label
    p.setPen(mutedCol);
    p.drawText(QRect(plotRect.left(), plotRect.bottom() + 4, plotRect.width(), 16),
               Qt::AlignCenter, "Время мониторинга (последние 60 тактов)");

    // Draw curve & shaded area
    if (history.size() >= 2) {
        const QColor activeLine = critical_alert ? QColor("#DC2626") : line_color;
        QColor activeFill = activeLine;
        activeFill.setAlpha(critical_alert ? 75 : 48);

        QPainterPath linePath;
        QPainterPath fillPath;
        const double stepX = static_cast<double>(plotRect.width()) / static_cast<double>(MAX_POINTS - 1);
        const size_t offset = MAX_POINTS - history.size();

        for (size_t i = 0; i < history.size(); ++i) {
            double x = plotRect.left() + static_cast<double>(offset + i) * stepX;
            double y = plotRect.bottom() - (history[i] / 100.0) * plotRect.height();
            if (i == 0) {
                linePath.moveTo(x, y);
                fillPath.moveTo(x, plotRect.bottom());
                fillPath.lineTo(x, y);
            } else {
                linePath.lineTo(x, y);
                fillPath.lineTo(x, y);
            }
            if (i + 1 == history.size()) {
                fillPath.lineTo(x, plotRect.bottom());
                fillPath.closeSubpath();
            }
        }

        p.setPen(Qt::NoPen);
        p.setBrush(activeFill);
        p.drawPath(fillPath);

        p.setPen(QPen(activeLine, 2.0));
        p.setBrush(Qt::NoBrush);
        p.drawPath(linePath);
    } else if (!history.empty()) {
        p.setPen(textCol);
        p.drawText(plotRect, Qt::AlignCenter, QString::number(history.back(), 'f', 1) + "%");
    }
}
