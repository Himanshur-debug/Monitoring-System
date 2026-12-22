#include "mainwindow.h"

#include <QCloseEvent>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QScrollBar>
#include <QSettings>
#include <QStatusBar>
#include <QStyle>
#include <QTimer>

#include "Theme.h"

namespace {
constexpr int kMaxConsoleLines = 2000;
constexpr int kStopGraceMs = 4000;
}

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent), process_(new QProcess(this)) {
    setupUi();

    connect(process_, &QProcess::readyReadStandardOutput, this, &MainWindow::onReadyReadStdout);
    connect(process_, &QProcess::readyReadStandardError, this, &MainWindow::onReadyReadStderr);
    connect(process_, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            &MainWindow::onProcessFinished);
    connect(process_, &QProcess::errorOccurred, this, &MainWindow::onProcessError);

    QSettings settings;
    configEdit_->setText(settings.value("client/configPath").toString());
    setState("stopped");
}

MainWindow::~MainWindow() {
    // QProcess is a child QObject and is deleted by Qt; just make sure the
    // agent does not outlive the window.
    if (process_->state() != QProcess::NotRunning) {
        process_->terminate();
        if (!process_->waitForFinished(kStopGraceMs)) process_->kill();
    }
}

void MainWindow::setupUi() {
    setWindowTitle(tr("System Monitor — Client"));
    resize(920, 680);
    setMinimumSize(760, 560);

    auto* central = new QWidget(this);
    auto* root = new QVBoxLayout(central);
    root->setContentsMargins(24, 20, 24, 16);
    root->setSpacing(16);

    // Header -----------------------------------------------------------------
    auto* header = new QHBoxLayout();
    auto* titles = new QVBoxLayout();
    titles->setSpacing(2);
    auto* title = new QLabel(tr("System Monitor"), central);
    title->setObjectName("appTitle");
    auto* subtitle = new QLabel(tr("Client agent — streams this machine's health to the server"), central);
    subtitle->setObjectName("appSubtitle");
    titles->addWidget(title);
    titles->addWidget(subtitle);
    statusPill_ = new QLabel(central);
    header->addLayout(titles);
    header->addStretch();
    header->addWidget(statusPill_, 0, Qt::AlignVCenter);
    root->addLayout(header);

    // Config + controls --------------------------------------------------------
    auto* controlCard = theme::makeCard(central);
    auto* controls = new QHBoxLayout(controlCard);
    controls->setContentsMargins(16, 12, 16, 12);
    controls->setSpacing(10);
    auto* cfgLabel = new QLabel(tr("Configuration"), controlCard);
    cfgLabel->setObjectName("cardTitle");
    configEdit_ = new QLineEdit(controlCard);
    configEdit_->setPlaceholderText(tr("Select the client config.json…"));
    configEdit_->setClearButtonEnabled(true);
    browseButton_ = new QPushButton(tr("Browse…"), controlCard);
    startButton_ = new QPushButton(tr("Start client"), controlCard);
    startButton_->setObjectName("primary");
    startButton_->setMinimumWidth(130);
    controls->addWidget(cfgLabel);
    controls->addWidget(configEdit_, 1);
    controls->addWidget(browseButton_);
    controls->addWidget(startButton_);
    root->addWidget(controlCard);

    // Metric cards ------------------------------------------------------------
    auto* cards = new QHBoxLayout();
    cards->setSpacing(14);
    cpuCard_ = new theme::MetricCard(tr("CPU usage"), central);
    ramCard_ = new theme::MetricCard(tr("Memory usage"), central);
    hddCard_ = new theme::MetricCard(tr("Disk usage"), central);

    auto* infoCard = theme::makeCard(central);
    auto* info = new QGridLayout(infoCard);
    info->setContentsMargins(18, 16, 18, 16);
    info->setHorizontalSpacing(12);
    info->setVerticalSpacing(6);
    auto* infoTitle = new QLabel(tr("THIS MACHINE"), infoCard);
    infoTitle->setObjectName("cardTitle");
    info->addWidget(infoTitle, 0, 0, 1, 2);
    auto addRow = [&](int row, const QString& name) {
        auto* key = new QLabel(name, infoCard);
        key->setObjectName("cardHint");
        auto* value = new QLabel(QStringLiteral("—"), infoCard);
        value->setTextInteractionFlags(Qt::TextSelectableByMouse);
        info->addWidget(key, row, 0);
        info->addWidget(value, row, 1);
        return value;
    };
    hostLabel_ = addRow(1, tr("Host"));
    ipLabel_ = addRow(2, tr("IP"));
    macLabel_ = addRow(3, tr("MAC"));
    netLabel_ = addRow(4, tr("Network"));
    lastUpdateLabel_ = addRow(5, tr("Updated"));
    info->setColumnStretch(1, 1);

    cards->addWidget(cpuCard_, 1);
    cards->addWidget(ramCard_, 1);
    cards->addWidget(hddCard_, 1);
    cards->addWidget(infoCard, 1);
    root->addLayout(cards);

    // Console -----------------------------------------------------------------
    auto* consoleHeader = new QHBoxLayout();
    auto* consoleTitle = new QLabel(tr("Activity"), central);
    consoleTitle->setObjectName("sectionTitle");
    auto* clearButton = new QPushButton(tr("Clear"), central);
    consoleHeader->addWidget(consoleTitle);
    consoleHeader->addStretch();
    consoleHeader->addWidget(clearButton);
    root->addLayout(consoleHeader);

    console_ = new QPlainTextEdit(central);
    console_->setObjectName("console");
    console_->setReadOnly(true);
    console_->setMaximumBlockCount(kMaxConsoleLines); // bounded memory
    root->addWidget(console_, 1);

    setCentralWidget(central);
    statusBar()->showMessage(tr("Ready"));

    connect(browseButton_, &QPushButton::clicked, this, &MainWindow::browseConfig);
    connect(startButton_, &QPushButton::clicked, this, &MainWindow::toggleClient);
    connect(clearButton, &QPushButton::clicked, console_, &QPlainTextEdit::clear);
}

void MainWindow::browseConfig() {
    const QString start = configEdit_->text().isEmpty() ? QDir::homePath() : QFileInfo(configEdit_->text()).path();
    const QString file = QFileDialog::getOpenFileName(this, tr("Select client configuration"), start,
                                                      tr("JSON files (*.json);;All files (*)"));
    if (!file.isEmpty()) configEdit_->setText(file);
}

QString MainWindow::clientExecutable() const {
    const QDir appDir(QCoreApplication::applicationDirPath());
    for (const QString& candidate : {appDir.filePath("Client"), appDir.filePath("../Client/Client")}) {
        QFileInfo fi(candidate);
        if (fi.exists() && fi.isExecutable()) return fi.canonicalFilePath();
    }
    return QString();
}

void MainWindow::toggleClient() {
    if (process_->state() != QProcess::NotRunning) {
        stopClient();
        return;
    }

    const QString config = configEdit_->text().trimmed();
    QFileInfo cfg(config);
    if (config.isEmpty() || !cfg.isFile() || !cfg.isReadable()) {
        statusBar()->showMessage(tr("Please choose a readable configuration file."), 5000);
        appendLog(tr("Configuration file not found: %1").arg(config), theme::kDanger);
        return;
    }
    const QString exe = clientExecutable();
    if (exe.isEmpty()) {
        appendLog(tr("Client executable not found next to the UI (%1).").arg(QCoreApplication::applicationDirPath()),
                  theme::kDanger);
        return;
    }

    QSettings().setValue("client/configPath", cfg.absoluteFilePath());
    stdoutBuffer_.clear();
    cpuCard_->clear();
    ramCard_->clear();
    hddCard_->clear();

    // Arguments are passed as a list (no shell), so paths with spaces or
    // metacharacters cannot inject commands.
    process_->setWorkingDirectory(cfg.absolutePath());
    process_->start(exe, {cfg.absoluteFilePath()});
    appendLog(tr("Starting client with %1").arg(cfg.absoluteFilePath()), theme::kMuted);
    setState("connecting");
}

void MainWindow::stopClient() {
    if (process_->state() == QProcess::NotRunning) return;
    appendLog(tr("Stopping client…"), theme::kMuted);
    startButton_->setEnabled(false);
    // SIGTERM lets the agent say goodbye to the server; force-kill only as fallback.
    process_->terminate();
    QTimer::singleShot(kStopGraceMs, process_, [p = process_]() {
        if (p->state() != QProcess::NotRunning) p->kill();
    });
}

void MainWindow::onReadyReadStdout() {
    stdoutBuffer_ += process_->readAllStandardOutput();
    int idx;
    while ((idx = stdoutBuffer_.indexOf('\n')) >= 0) {
        const QString line = QString::fromUtf8(stdoutBuffer_.left(idx)).trimmed();
        stdoutBuffer_.remove(0, idx + 1);
        if (!line.isEmpty()) handleLine(line);
    }
    if (stdoutBuffer_.size() > 1 << 20) stdoutBuffer_.clear(); // guard against runaway output
}

void MainWindow::onReadyReadStderr() {
    const QString text = QString::fromUtf8(process_->readAllStandardError()).trimmed();
    if (text.isEmpty()) return;
    appendLog(text, theme::kDanger);
    statusBar()->showMessage(text.section('\n', 0, 0), 8000);
}

void MainWindow::handleLine(const QString& line) {
    if (line.startsWith(QLatin1String("@metrics "))) {
        applyMetrics(line.mid(9).toUtf8());
        return;
    }
    if (line.startsWith(QLatin1String("@status "))) {
        setState(line.mid(8).trimmed());
        return;
    }
    QString color;
    if (line.contains(QLatin1String("exceeds"))) color = theme::kWarning;
    else if (line.contains(QLatin1String("error"), Qt::CaseInsensitive) ||
             line.contains(QLatin1String("Failed"))) color = theme::kDanger;
    else if (line.contains(QLatin1String("Success"))) color = theme::kSuccess;
    appendLog(line, color);
}

void MainWindow::applyMetrics(const QByteArray& json) {
    const QJsonObject o = QJsonDocument::fromJson(json).object();
    if (o.isEmpty()) return;
    cpuCard_->setPercent(o.value("cpu").toString().toDouble());
    ramCard_->setPercent(o.value("ram").toString().toDouble());
    hddCard_->setPercent(o.value("hddUtilization").toString().toDouble());
    hostLabel_->setText(o.value("hostname").toString());
    ipLabel_->setText(o.value("ipAddress").toString());
    macLabel_->setText(o.value("macAddress").toString());
    const QString net = o.value("netstate").toString();
    netLabel_->setText(net);
    netLabel_->setStyleSheet(QStringLiteral("color: %1;").arg(net == "connected" ? theme::kSuccess : theme::kDanger));
    lastUpdateLabel_->setText(QDateTime::currentDateTime().toString("HH:mm:ss"));
}

void MainWindow::setState(const QString& state) {
    const bool running = process_->state() != QProcess::NotRunning;
    if (state == "connected") {
        theme::setPill(statusPill_, tr("Connected"), theme::kSuccess);
    } else if (state == "connecting") {
        theme::setPill(statusPill_, tr("Connecting"), theme::kAccent);
    } else if (state == "disconnected") {
        theme::setPill(statusPill_, tr("Reconnecting"), theme::kWarning);
    } else if (state == "auth_failed") {
        theme::setPill(statusPill_, tr("Auth failed"), theme::kDanger);
    } else {
        theme::setPill(statusPill_, tr("Stopped"), theme::kMuted);
    }
    startButton_->setText(running ? tr("Stop client") : tr("Start client"));
    startButton_->setObjectName(running ? "danger" : "primary");
    startButton_->style()->unpolish(startButton_);
    startButton_->style()->polish(startButton_);
    configEdit_->setEnabled(!running);
    browseButton_->setEnabled(!running);
}

void MainWindow::onProcessFinished(int exitCode, QProcess::ExitStatus status) {
    onReadyReadStdout();
    const QString why = status == QProcess::CrashExit ? tr("crashed / killed")
                       : exitCode == 2              ? tr("authentication failed")
                       : exitCode == 0              ? tr("exited normally")
                                                    : tr("exited with code %1").arg(exitCode);
    appendLog(tr("Client stopped (%1).").arg(why), exitCode == 0 ? theme::kMuted : theme::kDanger);
    startButton_->setEnabled(true);
    setState(exitCode == 2 ? "auth_failed" : "stopped");
    statusBar()->showMessage(tr("Client stopped"), 5000);
}

void MainWindow::onProcessError(QProcess::ProcessError error) {
    if (error == QProcess::FailedToStart) {
        appendLog(tr("Failed to start client: %1").arg(process_->errorString()), theme::kDanger);
        startButton_->setEnabled(true);
        setState("stopped");
    }
}

void MainWindow::appendLog(const QString& text, const QString& color) {
    const QString ts = QDateTime::currentDateTime().toString("HH:mm:ss");
    const QString escaped = text.toHtmlEscaped().replace('\n', "<br>");
    const QString body = color.isEmpty() ? escaped : QStringLiteral("<span style='color:%1'>%2</span>").arg(color, escaped);
    console_->appendHtml(QStringLiteral("<span style='color:#64748b'>%1</span>&nbsp;&nbsp;%2").arg(ts, body));
    console_->verticalScrollBar()->setValue(console_->verticalScrollBar()->maximum());
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (process_->state() != QProcess::NotRunning) {
        process_->terminate();
        if (!process_->waitForFinished(kStopGraceMs)) process_->kill();
    }
    event->accept();
}
