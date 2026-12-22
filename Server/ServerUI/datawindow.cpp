#include "datawindow.h"

#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QPushButton>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QTextStream>
#include <QVBoxLayout>

namespace {

// Escape CSV cells and neutralize spreadsheet formula prefixes (=, +, -, @).
QString csvCell(QString value) {
    if (!value.isEmpty()) {
        const QChar first = value.at(0);
        if (first == '=' || first == '+' || first == '-' || first == '@') {
            value.prepend('\'');
        }
    }
    value.replace('"', QStringLiteral("\"\""));
    return QStringLiteral("\"%1\"").arg(value);
}

} // namespace

DataWindow::DataWindow(const QString& connectionName, QWidget* parent)
    : QWidget(parent), connectionName_(connectionName), model_(new QSqlQueryModel(this)) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 12, 0, 0);
    root->setSpacing(12);

    auto* toolbar = new QHBoxLayout();
    toolbar->setSpacing(10);

    tableCombo_ = new QComboBox(this);
    tableCombo_->addItem(tr("System Telemetry (system_Info)"), QStringLiteral("system_Info"));
    tableCombo_->addItem(tr("Registered Clients (client_details)"), QStringLiteral("client_details"));

    filterEdit_ = new QLineEdit(this);
    filterEdit_->setPlaceholderText(tr("Filter by MAC, IP or hostname…"));
    filterEdit_->setClearButtonEnabled(true);

    limitCombo_ = new QComboBox(this);
    limitCombo_->addItem(tr("Latest 100"), 100);
    limitCombo_->addItem(tr("Latest 500"), 500);
    limitCombo_->addItem(tr("Latest 2000"), 2000);

    auto* refreshBtn = new QPushButton(tr("Refresh"), this);
    auto* exportBtn = new QPushButton(tr("Export CSV…"), this);

    toolbar->addWidget(tableCombo_);
    toolbar->addWidget(filterEdit_, 1);
    toolbar->addWidget(limitCombo_);
    toolbar->addWidget(refreshBtn);
    toolbar->addWidget(exportBtn);
    root->addLayout(toolbar);

    tableView_ = new QTableView(this);
    tableView_->setModel(model_);
    tableView_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    tableView_->setSelectionBehavior(QAbstractItemView::SelectRows);
    tableView_->setAlternatingRowColors(true);
    tableView_->verticalHeader()->setVisible(false);
    tableView_->horizontalHeader()->setStretchLastSection(true);
    tableView_->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    root->addWidget(tableView_, 1);

    countLabel_ = new QLabel(this);
    countLabel_->setObjectName("cardHint");
    root->addWidget(countLabel_);

    connect(tableCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &DataWindow::refresh);
    connect(limitCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &DataWindow::refresh);
    connect(filterEdit_, &QLineEdit::returnPressed, this, &DataWindow::refresh);
    connect(refreshBtn, &QPushButton::clicked, this, &DataWindow::refresh);
    connect(exportBtn, &QPushButton::clicked, this, &DataWindow::exportCsv);
}

void DataWindow::clear() {
    model_->clear();
    countLabel_->clear();
}

void DataWindow::refresh() {
    QSqlDatabase db = QSqlDatabase::database(connectionName_, /*open=*/false);
    if (!db.isValid() || !db.isOpen()) {
        clear();
        return;
    }

    const QString table = tableCombo_->currentData().toString();
    const QString needle = filterEdit_->text().trimmed();
    const int limit = limitCombo_->currentData().toInt();

    QSqlQuery query(db);
    if (table == QLatin1String("client_details")) {
        if (needle.isEmpty()) {
            query.prepare(QStringLiteral(
                "SELECT mac_address AS `MAC Address`, System_Name AS `Hostname` "
                "FROM client_details ORDER BY System_Name ASC LIMIT ?"));
            query.addBindValue(limit);
        } else {
            const QString pattern = QStringLiteral("%%1%").arg(needle);
            query.prepare(QStringLiteral(
                "SELECT mac_address AS `MAC Address`, System_Name AS `Hostname` "
                "FROM client_details "
                "WHERE mac_address LIKE ? OR System_Name LIKE ? "
                "ORDER BY System_Name ASC LIMIT ?"));
            query.addBindValue(pattern);
            query.addBindValue(pattern);
            query.addBindValue(limit);
        }
    } else {
        // Explicit allow-list: table name is never interpolated from user input.
        if (needle.isEmpty()) {
            query.prepare(QStringLiteral(
                "SELECT id AS `ID`, timestamp AS `Timestamp`, mac_address AS `MAC Address`, "
                "       ip_address AS `IP Address`, CPU_Utilization AS `CPU %`, "
                "       RAM_Usage AS `RAM %`, HDD_Utilization AS `Disk %`, "
                "       Network_Stats AS `Network`, Idle_Time AS `Idle (s)` "
                "FROM system_Info ORDER BY id DESC LIMIT ?"));
            query.addBindValue(limit);
        } else {
            const QString pattern = QStringLiteral("%%1%").arg(needle);
            query.prepare(QStringLiteral(
                "SELECT s.id AS `ID`, s.timestamp AS `Timestamp`, s.mac_address AS `MAC Address`, "
                "       s.ip_address AS `IP Address`, s.CPU_Utilization AS `CPU %`, "
                "       s.RAM_Usage AS `RAM %`, s.HDD_Utilization AS `Disk %`, "
                "       s.Network_Stats AS `Network`, s.Idle_Time AS `Idle (s)` "
                "FROM system_Info s "
                "LEFT JOIN client_details c ON c.mac_address = s.mac_address "
                "WHERE s.mac_address LIKE ? OR s.ip_address LIKE ? OR c.System_Name LIKE ? "
                "ORDER BY s.id DESC LIMIT ?"));
            query.addBindValue(pattern);
            query.addBindValue(pattern);
            query.addBindValue(pattern);
            query.addBindValue(limit);
        }
    }

    if (!query.exec()) {
        emit statusMessage(tr("Query failed: %1").arg(query.lastError().text()));
        return;
    }

    model_->setQuery(std::move(query));
    countLabel_->setText(tr("Showing %1 rows").arg(model_->rowCount()));
}

void DataWindow::exportCsv() {
    if (model_->rowCount() == 0) {
        emit statusMessage(tr("No rows to export."));
        return;
    }
    const QString path = QFileDialog::getSaveFileName(
        this, tr("Export table as CSV"), tableCombo_->currentData().toString() + QStringLiteral(".csv"),
        tr("CSV files (*.csv)"));
    if (path.isEmpty()) return;

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        emit statusMessage(tr("Cannot write to %1").arg(path));
        return;
    }

    QTextStream out(&file);
    const int cols = model_->columnCount();
    const int rows = model_->rowCount();

    QStringList header;
    for (int c = 0; c < cols; ++c) {
        header << csvCell(model_->headerData(c, Qt::Horizontal).toString());
    }
    out << header.join(',') << '\n';

    for (int r = 0; r < rows; ++r) {
        QStringList line;
        for (int c = 0; c < cols; ++c) {
            line << csvCell(model_->index(r, c).data().toString());
        }
        out << line.join(',') << '\n';
    }
    emit statusMessage(tr("Exported %1 rows to %2").arg(rows).arg(path));
}
