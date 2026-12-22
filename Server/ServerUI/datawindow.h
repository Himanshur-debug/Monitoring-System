#ifndef DATAWINDOW_H
#define DATAWINDOW_H

#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QSqlQueryModel>
#include <QTableView>
#include <QWidget>

// Read-only explorer for client_details and system_Info with safe filtering and CSV export.
class DataWindow : public QWidget {
    Q_OBJECT

public:
    explicit DataWindow(const QString& connectionName, QWidget* parent = nullptr);

public slots:
    void refresh();
    void clear();

signals:
    void statusMessage(const QString& message);

private slots:
    void exportCsv();

private:
    QString connectionName_;
    QComboBox* tableCombo_;
    QLineEdit* filterEdit_;
    QComboBox* limitCombo_;
    QLabel* countLabel_;
    QTableView* tableView_;
    QSqlQueryModel* model_;
};

#endif // DATAWINDOW_H
