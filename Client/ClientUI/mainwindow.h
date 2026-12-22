#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>

namespace theme { class MetricCard; }

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent* event) override;

private slots:
    void browseConfig();
    void toggleClient();
    void onReadyReadStdout();
    void onReadyReadStderr();
    void onProcessFinished(int exitCode, QProcess::ExitStatus status);
    void onProcessError(QProcess::ProcessError error);

private:
    void setupUi();
    void handleLine(const QString& line);
    void applyMetrics(const QByteArray& json);
    void setState(const QString& state);
    void appendLog(const QString& text, const QString& color = QString());
    void stopClient();
    QString clientExecutable() const;

    QProcess* process_ = nullptr;
    QByteArray stdoutBuffer_;

    QLineEdit* configEdit_ = nullptr;
    QPushButton* browseButton_ = nullptr;
    QPushButton* startButton_ = nullptr;
    QLabel* statusPill_ = nullptr;
    QLabel* hostLabel_ = nullptr;
    QLabel* ipLabel_ = nullptr;
    QLabel* macLabel_ = nullptr;
    QLabel* netLabel_ = nullptr;
    QLabel* lastUpdateLabel_ = nullptr;
    theme::MetricCard* cpuCard_ = nullptr;
    theme::MetricCard* ramCard_ = nullptr;
    theme::MetricCard* hddCard_ = nullptr;
    QPlainTextEdit* console_ = nullptr;
};

#endif // MAINWINDOW_H
