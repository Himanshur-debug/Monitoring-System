#include "overviewpage.h"

#include <QColor>
#include <QDateTime>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QPushButton>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QVBoxLayout>

#include "Theme.h"

namespace {
constexpr int kOnlineWindowSecs = 30;
constexpr double kAlertThreshold = 70.0;
} // namespace

OverviewPage::OverviewPage(const QString& connectionName, QWidget* parent)
    : QWidget(parent), connectionName_(connectionName), model_(new QStandardItemModel(this)) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 12, 0, 0);
    root->setSpacing(14);

    // Summary cards -----------------------------------------------------------
    auto* cards = new QHBoxLayout();
    cards->setSpacing(14);
    clientsCard_ = new theme::MetricCard(tr("Registered clients"), this);
    clientsCard_->hideBar();
    onlineCard_ = new theme::MetricCard(tr("Online (last 30s)"), this);
    onlineCard_->hideBar();
    cpuCard_ = new theme::MetricCard(tr("Average CPU"), this);
    alertsCard_ = new theme::MetricCard(tr("High-usage alerts"), this);
    alertsCard_->hideBar();
    cards->addWidget(clientsCard_, 1);
    cards->addWidget(onlineCard_, 1);
    cards->addWidget(cpuCard_, 1);
    cards->addWidget(alertsCard_, 1);
    root->addLayout(cards);

    // Table header ------------------------------------------------------------
    auto* bar = new QHBoxLayout();
    auto* title = new QLabel(tr("Connected machines (double-click a row to inspect charts)"), this);
    title->setObjectName("sectionTitle");
    updatedLabel_ = new QLabel(this);
    updatedLabel_->setObjectName("cardHint");
    auto* refreshButton = new QPushButton(tr("Refresh"), this);
    bar->addWidget(title);
    bar->addStretch();
    bar->addWidget(updatedLabel_);
    bar->addWidget(refreshButton);
    root->addLayout(bar);

    // Fleet table -------------------------------------------------------------
    model_->setHorizontalHeaderLabels(
        {tr("Status"), tr("Host"), tr("MAC Address"), tr("IP Address"),
         tr("CPU"), tr("RAM"), tr("Disk"), tr("Network"), tr("Last Seen")});

    table_ = new QTableView(this);
    table_->setModel(model_);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->setAlternatingRowColors(true);
    table_->setSortingEnabled(true);
    table_->verticalHeader()->setVisible(false);
    table_->horizontalHeader()->setStretchLastSection(true);
    table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    table_->horizontalHeader()->setMinimumSectionSize(80);
    root->addWidget(table_, 1);

    connect(refreshButton, &QPushButton::clicked, this, &OverviewPage::refresh);
    connect(table_, &QTableView::doubleClicked, this, [this](const QModelIndex& idx) {
        const QString mac = model_->index(idx.row(), 2).data().toString();
        if (!mac.isEmpty()) emit clientActivated(mac);
    });
}

void OverviewPage::clear() {
    model_->removeRows(0, model_->rowCount());
    clientsCard_->clear();
    onlineCard_->clear();
    cpuCard_->clear();
    alertsCard_->clear();
    updatedLabel_->clear();
}

void OverviewPage::refresh() {
    QSqlDatabase db = QSqlDatabase::database(connectionName_, /*open=*/false);
    if (!db.isValid() || !db.isOpen()) {
        clear();
        return;
    }

    // Fetch each registered client along with its latest telemetry sample.
    QSqlQuery query(db);
    const bool ok = query.exec(QStringLiteral(
        "SELECT c.System_Name, c.mac_address, s.ip_address, s.CPU_Utilization, "
        "       s.RAM_Usage, s.HDD_Utilization, s.Network_Stats, s.timestamp "
        "FROM client_details c "
        "LEFT JOIN system_Info s ON s.id = ("
        "    SELECT s2.id FROM system_Info s2 "
        "    WHERE s2.mac_address = c.mac_address "
        "    ORDER BY s2.id DESC LIMIT 1"
        ") "
        "ORDER BY c.System_Name ASC"));

    if (!ok) {
        emit statusMessage(tr("Overview query failed: %1").arg(query.lastError().text()));
        return;
    }

    model_->removeRows(0, model_->rowCount());

    int total = 0;
    int online = 0;
    int alerts = 0;
    int cpuCount = 0;
    double cpuSum = 0.0;
    const QDateTime now = QDateTime::currentDateTime();

    while (query.next()) {
        ++total;
        const QString host = query.value(0).toString();
        const QString mac = query.value(1).toString();
        const QString ip = query.value(2).isNull() ? QStringLiteral("—") : query.value(2).toString();
        const bool hasSample = !query.value(3).isNull();
        const double cpu = hasSample ? query.value(3).toDouble() : 0.0;
        const double ram = hasSample ? query.value(4).toDouble() : 0.0;
        const double hdd = hasSample ? query.value(5).toDouble() : 0.0;
        const QString net = query.value(6).isNull() ? QStringLiteral("—") : query.value(6).toString();
        const QDateTime ts = query.value(7).toDateTime();

        const bool isOnline = hasSample && ts.isValid() && ts.secsTo(now) <= kOnlineWindowSecs;
        if (isOnline) ++online;
        if (hasSample) {
            cpuSum += cpu;
            ++cpuCount;
            if (cpu >= kAlertThreshold || ram >= kAlertThreshold || hdd >= kAlertThreshold) {
                ++alerts;
            }
        }

        auto makeItem = [](const QString& text, const QString& color = QString()) {
            auto* item = new QStandardItem(text);
            if (!color.isEmpty()) item->setForeground(QColor(color));
            return item;
        };

        auto makePct = [hasSample](double v) {
            if (!hasSample) return new QStandardItem(QStringLiteral("—"));
            auto* item = new QStandardItem(QString::number(v, 'f', 1) + QStringLiteral("%"));
            item->setForeground(QColor(theme::colorForPercent(v, kAlertThreshold)));
            item->setData(v, Qt::UserRole);
            return item;
        };

        QList<QStandardItem*> row;
        row << makeItem(isOnline ? tr("Online") : tr("Offline"), isOnline ? theme::kSuccess : theme::kMuted)
            << makeItem(host)
            << makeItem(mac)
            << makeItem(ip)
            << makePct(cpu)
            << makePct(ram)
            << makePct(hdd)
            << makeItem(net, net == QLatin1String("connected") ? theme::kSuccess : theme::kMuted)
            << makeItem(ts.isValid() ? ts.toString("yyyy-MM-dd HH:mm:ss") : QStringLiteral("—"));
        model_->appendRow(row);
    }

    clientsCard_->setText(QString::number(total), total == 1 ? tr("1 machine tracked") : tr("%1 machines tracked").arg(total));
    onlineCard_->setText(QString::number(online), total > 0 ? tr("%1 offline").arg(total - online) : tr("No data yet"));
    if (cpuCount > 0) {
        cpuCard_->setPercent(cpuSum / cpuCount, kAlertThreshold);
    } else {
        cpuCard_->clear();
    }
    alertsCard_->setText(QString::number(alerts), alerts == 0 ? tr("All systems healthy") : tr("Machines >= 70%"));
    table_->resizeColumnsToContents();
    for (int col = 0; col < model_->columnCount() - 1; ++col) {
        table_->setColumnWidth(col, table_->columnWidth(col) + 10);
    }
    updatedLabel_->setText(tr("Updated %1").arg(now.toString("HH:mm:ss")));
}
