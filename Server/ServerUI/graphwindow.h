#ifndef GRAPHWINDOW_H
#define GRAPHWINDOW_H

#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QWidget>
#include <QtCharts>

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
using namespace QtCharts;
#endif

// Interactive resource-usage chart for a selected client.
class GraphWindow : public QWidget {
    Q_OBJECT

public:
    explicit GraphWindow(const QString& connectionName, QWidget* parent = nullptr);

public slots:
    void refreshClients();
    void selectClient(const QString& macAddress);
    void refreshChart();
    void clear();

signals:
    void statusMessage(const QString& message);

private:
    QString connectionName_;
    QComboBox* clientCombo_;
    QComboBox* windowCombo_;
    QCheckBox* cpuCheck_;
    QCheckBox* ramCheck_;
    QCheckBox* hddCheck_;
    QLabel* summaryLabel_;

    QChart* chart_;
    QChartView* chartView_;
    QLineSeries* cpuSeries_;
    QLineSeries* ramSeries_;
    QLineSeries* hddSeries_;
    QDateTimeAxis* axisX_;
    QValueAxis* axisY_;
};

#endif // GRAPHWINDOW_H
