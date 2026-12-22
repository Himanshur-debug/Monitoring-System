#ifndef OVERVIEWPAGE_H
#define OVERVIEWPAGE_H

#include <QLabel>
#include <QStandardItemModel>
#include <QTableView>
#include <QWidget>

namespace theme { class MetricCard; }

// Fleet overview: summary cards + latest sample for every client.
class OverviewPage : public QWidget {
    Q_OBJECT

public:
    explicit OverviewPage(const QString& connectionName, QWidget* parent = nullptr);

public slots:
    void refresh();
    void clear();

signals:
    void clientActivated(const QString& macAddress);
    void statusMessage(const QString& message);

private:
    QString connectionName_;
    QStandardItemModel* model_;
    QTableView* table_;
    theme::MetricCard* clientsCard_;
    theme::MetricCard* onlineCard_;
    theme::MetricCard* cpuCard_;
    theme::MetricCard* alertsCard_;
    QLabel* updatedLabel_;
};

#endif // OVERVIEWPAGE_H
