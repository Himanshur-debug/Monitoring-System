#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QCheckBox>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QTabWidget>
#include <QTimer>

class OverviewPage;
class DataWindow;
class GraphWindow;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent* event) override;

private slots:
    void browseConfig();
    void toggleServer();
    void connectDatabase();
    void refreshAll();
    void onReadyReadStdout();
    void onReadyReadStderr();
    void onProcessFinished(int exitCode, QProcess::ExitStatus status);
    void onProcessError(QProcess::ProcessError error);

private:
    void setupUi();
    void stopServer();
    void disconnectDatabase();
    void updateServerState(bool running);
    void updateDbState(bool connected);
    void appendLog(const QString& text, const QString& color = QString());
    QString serverExecutable() const;

    QProcess* process_ = nullptr;
    QTimer* refreshTimer_ = nullptr;

    QLineEdit* configEdit_ = nullptr;
    QPushButton* browseButton_ = nullptr;
    QPushButton* connectDbButton_ = nullptr;
    QPushButton* startButton_ = nullptr;
    QCheckBox* autoRefreshCheck_ = nullptr;
    QLabel* serverPill_ = nullptr;
    QLabel* dbPill_ = nullptr;

    QTabWidget* tabs_ = nullptr;
    OverviewPage* overviewPage_ = nullptr;
    GraphWindow* graphPage_ = nullptr;
    DataWindow* dataPage_ = nullptr;
    QPlainTextEdit* console_ = nullptr;
};

#endif // MAINWINDOW_H
