#include "graphwindow.h"

#include <QColor>
#include <QDateTime>
#include <QHBoxLayout>
#include <QPainter>
#include <QPen>
#include <QPushButton>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QVBoxLayout>
#include <QVector>

#include "Theme.h"

namespace {

struct SamplePoint {
    qint64 ms;
    double cpu;
    double ram;
    double hdd;
};

QPen makePen(const char* hex) {
    QPen pen{QColor(hex)};
    pen.setWidthF(2.2);
    return pen;
}

} // namespace

GraphWindow::GraphWindow(const QString& connectionName, QWidget* parent)
    : QWidget(parent), connectionName_(connectionName) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 12, 0, 0);
    root->setSpacing(12);

    // Controls ----------------------------------------------------------------
    auto* controls = new QHBoxLayout();
    controls->setSpacing(10);

    auto* clientLabel = new QLabel(tr("Machine"), this);
    clientLabel->setObjectName("cardTitle");
    clientCombo_ = new QComboBox(this);
    clientCombo_->setMinimumWidth(240);

    windowCombo_ = new QComboBox(this);
    windowCombo_->addItem(tr("Last 60 samples"), 60);
    windowCombo_->addItem(tr("Last 200 samples"), 200);
    windowCombo_->addItem(tr("Last 500 samples"), 500);

    cpuCheck_ = new QCheckBox(tr("CPU"), this);
    ramCheck_ = new QCheckBox(tr("RAM"), this);
    hddCheck_ = new QCheckBox(tr("Disk"), this);
    cpuCheck_->setChecked(true);
    ramCheck_->setChecked(true);
    hddCheck_->setChecked(true);

    auto* refreshBtn = new QPushButton(tr("Refresh"), this);

    controls->addWidget(clientLabel);
    controls->addWidget(clientCombo_, 1);
    controls->addWidget(windowCombo_);
    controls->addWidget(cpuCheck_);
    controls->addWidget(ramCheck_);
    controls->addWidget(hddCheck_);
    controls->addWidget(refreshBtn);
    root->addLayout(controls);

    // Chart -------------------------------------------------------------------
    chart_ = new QChart();
    chart_->setBackgroundBrush(QColor(theme::kSurface));
    chart_->setBackgroundRoundness(12);
    chart_->setPlotAreaBackgroundBrush(QColor(theme::kBackground));
    chart_->setPlotAreaBackgroundVisible(true);
    chart_->setTitleBrush(QColor(theme::kText));
    chart_->legend()->setLabelColor(QColor(theme::kText));
    chart_->legend()->setAlignment(Qt::AlignBottom);
    chart_->setMargins(QMargins(12, 12, 16, 12));

    cpuSeries_ = new QLineSeries(chart_);
    cpuSeries_->setName(tr("CPU %"));
    cpuSeries_->setPen(makePen("#38bdf8"));

    ramSeries_ = new QLineSeries(chart_);
    ramSeries_->setName(tr("RAM %"));
    ramSeries_->setPen(makePen("#a78bfa"));

    hddSeries_ = new QLineSeries(chart_);
    hddSeries_->setName(tr("Disk %"));
    hddSeries_->setPen(makePen("#fbbf24"));

    chart_->addSeries(cpuSeries_);
    chart_->addSeries(ramSeries_);
    chart_->addSeries(hddSeries_);

    axisX_ = new QDateTimeAxis(chart_);
    axisX_->setFormat(QStringLiteral("HH:mm:ss"));
    axisX_->setTickCount(6);
    axisX_->setLabelsColor(QColor(theme::kMuted));
    axisX_->setGridLineColor(QColor(theme::kBorder));
    axisX_->setLinePenColor(QColor(theme::kBorder));

    axisY_ = new QValueAxis(chart_);
    axisY_->setRange(0.0, 100.0);
    axisY_->setLabelFormat(QStringLiteral("%.0f%%"));
    axisY_->setLabelsColor(QColor(theme::kMuted));
    axisY_->setGridLineColor(QColor(theme::kBorder));
    axisY_->setLinePenColor(QColor(theme::kBorder));

    chart_->addAxis(axisX_, Qt::AlignBottom);
    chart_->addAxis(axisY_, Qt::AlignLeft);
    for (auto* s : {cpuSeries_, ramSeries_, hddSeries_}) {
        s->attachAxis(axisX_);
        s->attachAxis(axisY_);
    }

    chartView_ = new QChartView(chart_, this);
    chartView_->setRenderHint(QPainter::Antialiasing);
    chartView_->setStyleSheet(QStringLiteral("background: transparent; border: 1px solid #334155; border-radius: 12px;"));
    root->addWidget(chartView_, 1);

    summaryLabel_ = new QLabel(this);
    summaryLabel_->setObjectName("cardHint");
    root->addWidget(summaryLabel_);

    connect(clientCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &GraphWindow::refreshChart);
    connect(windowCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &GraphWindow::refreshChart);
    connect(cpuCheck_, &QCheckBox::toggled, cpuSeries_, &QLineSeries::setVisible);
    connect(ramCheck_, &QCheckBox::toggled, ramSeries_, &QLineSeries::setVisible);
    connect(hddCheck_, &QCheckBox::toggled, hddSeries_, &QLineSeries::setVisible);
    connect(refreshBtn, &QPushButton::clicked, this, [this]() {
        refreshClients();
        refreshChart();
    });
}

void GraphWindow::clear() {
    clientCombo_->clear();
    cpuSeries_->clear();
    ramSeries_->clear();
    hddSeries_->clear();
    chart_->setTitle(tr("No client selected"));
    summaryLabel_->clear();
}

void GraphWindow::refreshClients() {
    QSqlDatabase db = QSqlDatabase::database(connectionName_, /*open=*/false);
    if (!db.isValid() || !db.isOpen()) {
        clear();
        return;
    }

    const QString previousMac = clientCombo_->currentData().toString();
    QSqlQuery query(db);
    if (!query.exec(QStringLiteral("SELECT mac_address, System_Name FROM client_details ORDER BY System_Name ASC"))) {
        emit statusMessage(tr("Failed to list clients: %1").arg(query.lastError().text()));
        return;
    }

    const QSignalBlocker blocker(clientCombo_);
    clientCombo_->clear();
    while (query.next()) {
        const QString mac = query.value(0).toString();
        const QString name = query.value(1).toString();
        clientCombo_->addItem(QStringLiteral("%1  (%2)").arg(name, mac), mac);
    }

    const int restoreIdx = clientCombo_->findData(previousMac);
    if (restoreIdx >= 0) {
        clientCombo_->setCurrentIndex(restoreIdx);
    } else if (clientCombo_->count() > 0) {
        clientCombo_->setCurrentIndex(0);
    }
    refreshChart();
}

void GraphWindow::selectClient(const QString& macAddress) {
    refreshClients();
    const int idx = clientCombo_->findData(macAddress);
    if (idx >= 0) {
        clientCombo_->setCurrentIndex(idx);
        refreshChart();
    }
}

void GraphWindow::refreshChart() {
    cpuSeries_->clear();
    ramSeries_->clear();
    hddSeries_->clear();

    const QString mac = clientCombo_->currentData().toString();
    if (mac.isEmpty()) {
        chart_->setTitle(tr("No client selected"));
        summaryLabel_->setText(tr("Connect to a database with telemetry to view charts."));
        return;
    }

    QSqlDatabase db = QSqlDatabase::database(connectionName_, /*open=*/false);
    if (!db.isValid() || !db.isOpen()) return;

    const int limit = windowCombo_->currentData().toInt();
    QSqlQuery query(db);
    query.prepare(QStringLiteral(
        "SELECT timestamp, CPU_Utilization, RAM_Usage, HDD_Utilization "
        "FROM system_Info WHERE mac_address = ? "
        "ORDER BY id DESC LIMIT ?"));
    query.addBindValue(mac);
    query.addBindValue(limit);

    if (!query.exec()) {
        emit statusMessage(tr("Chart query failed: %1").arg(query.lastError().text()));
        return;
    }

    QVector<SamplePoint> points;
    while (query.next()) {
        const QDateTime ts = query.value(0).toDateTime();
        if (!ts.isValid()) continue;
        points.push_back({
            ts.toMSecsSinceEpoch(),
            query.value(1).toDouble(),
            query.value(2).toDouble(),
            query.value(3).toDouble()
        });
    }

    if (points.isEmpty()) {
        chart_->setTitle(tr("No telemetry yet for %1").arg(clientCombo_->currentText()));
        summaryLabel_->setText(tr("0 samples"));
        return;
    }

    // Query returned newest-first so LIMIT gets the latest window; plot oldest-first.
    QVector<QPointF> cpuPts, ramPts, hddPts;
    cpuPts.reserve(points.size());
    ramPts.reserve(points.size());
    hddPts.reserve(points.size());

    double maxCpu = 0.0, maxRam = 0.0, maxHdd = 0.0;
    for (int i = points.size() - 1; i >= 0; --i) {
        const auto& p = points[i];
        cpuPts.append(QPointF(static_cast<qreal>(p.ms), p.cpu));
        ramPts.append(QPointF(static_cast<qreal>(p.ms), p.ram));
        hddPts.append(QPointF(static_cast<qreal>(p.ms), p.hdd));
        maxCpu = qMax(maxCpu, p.cpu);
        maxRam = qMax(maxRam, p.ram);
        maxHdd = qMax(maxHdd, p.hdd);
    }

    cpuSeries_->replace(cpuPts);
    ramSeries_->replace(ramPts);
    hddSeries_->replace(hddPts);

    qint64 minMs = points.last().ms;
    qint64 maxMs = points.first().ms;
    if (minMs == maxMs) {
        minMs -= 5000;
        maxMs += 5000;
    }
    axisX_->setRange(QDateTime::fromMSecsSinceEpoch(minMs), QDateTime::fromMSecsSinceEpoch(maxMs));

    chart_->setTitle(tr("Resource Usage — %1").arg(clientCombo_->currentText()));
    summaryLabel_->setText(
        tr("%1 samples  |  Latest: CPU %2%, RAM %3%, Disk %4%  |  Peak: CPU %5%, RAM %6%, Disk %7%")
            .arg(points.size())
            .arg(points.first().cpu, 0, 'f', 1)
            .arg(points.first().ram, 0, 'f', 1)
            .arg(points.first().hdd, 0, 'f', 1)
            .arg(maxCpu, 0, 'f', 1)
            .arg(maxRam, 0, 'f', 1)
            .arg(maxHdd, 0, 'f', 1));
}
