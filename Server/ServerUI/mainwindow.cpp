#include "mainwindow.h"

#include <QCloseEvent>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QScrollBar>
#include <QSettings>
#include <QSqlDatabase>
#include <QSqlError>
#include <QStatusBar>
#include <QStyle>
#include <QVBoxLayout>

#include "Theme.h"
#include "datawindow.h"
#include "dbconfig.h"
#include "graphwindow.h"
#include "overviewpage.h"

namespace {
const QString kDbConnName = QStringLiteral("monitoring_server_ui");
constexpr int kMaxConsoleLines = 3000;
constexpr int kStopGraceMs = 4000;
constexpr int kAutoRefreshMs = 5000;
} // namespace

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent), process_(new QProcess(this)), refreshTimer_(new QTimer(this)) {
    setupUi();

    connect(process_, &QProcess::readyReadStandardOutput, this, &MainWindow::onReadyReadStdout);
    connect(process_, &QProcess::readyReadStandardError, this, &MainWindow::onReadyReadStderr);
    connect(process_, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            &MainWindow::onProcessFinished);
    connect(process_, &QProcess::errorOccurred, this, &MainWindow::onProcessError);

    refreshTimer_->setInterval(kAutoRefreshMs);
    connect(refreshTimer_, &QTimer::timeout, this, &MainWindow::refreshAll);

    QSettings settings;
    const QString saved = settings.value("server/configPath").toString();
    if (!saved.isEmpty()) {
        configEdit_->setText(saved);
    }

    updateServerState(false);
    updateDbState(false);
}

MainWindow::~MainWindow() {
    if (process_->state() != QProcess::NotRunning) {
        process_->terminate();
        if (!process_->waitForFinished(kStopGraceMs)) process_->kill();
    }
    disconnectDatabase();
}

void MainWindow::setupUi() {
    setWindowTitle(tr("System Monitor — Server Console"));
    resize(1180, 760);
    setMinimumSize(920, 620);

    auto* central = new QWidget(this);
    auto* root = new QVBoxLayout(central);
    root->setContentsMargins(24, 20, 24, 14);
    root->setSpacing(14);

    // Header ------------------------------------------------------------------
    auto* header = new QHBoxLayout();
    auto* titles = new QVBoxLayout();
    titles->setSpacing(2);
    auto* title = new QLabel(tr("System Monitor"), central);
    title->setObjectName("appTitle");
    auto* subtitle = new QLabel(tr("Central server control, live fleet overview, charts and telemetry explorer"), central);
    subtitle->setObjectName("appSubtitle");
    titles->addWidget(title);
    titles->addWidget(subtitle);

    serverPill_ = new QLabel(central);
    dbPill_ = new QLabel(central);

    header->addLayout(titles);
    header->addStretch();
    header->addWidget(dbPill_, 0, Qt::AlignVCenter);
    header->addSpacing(8);
    header->addWidget(serverPill_, 0, Qt::AlignVCenter);
    root->addLayout(header);

    // Control bar -------------------------------------------------------------
    auto* controlCard = theme::makeCard(central);
    auto* controls = new QHBoxLayout(controlCard);
    controls->setContentsMargins(16, 12, 16, 12);
    controls->setSpacing(10);

    auto* cfgLabel = new QLabel(tr("Configuration"), controlCard);
    cfgLabel->setObjectName("cardTitle");
    configEdit_ = new QLineEdit(controlCard);
    configEdit_->setPlaceholderText(tr("Select the server config.json…"));
    configEdit_->setClearButtonEnabled(true);
    browseButton_ = new QPushButton(tr("Browse…"), controlCard);
    connectDbButton_ = new QPushButton(tr("Connect DB"), controlCard);
    startButton_ = new QPushButton(tr("Start server"), controlCard);
    startButton_->setObjectName("primary");
    startButton_->setMinimumWidth(130);
    autoRefreshCheck_ = new QCheckBox(tr("Auto-refresh (5s)"), controlCard);
    autoRefreshCheck_->setChecked(true);

    controls->addWidget(cfgLabel);
    controls->addWidget(configEdit_, 1);
    controls->addWidget(browseButton_);
    controls->addWidget(connectDbButton_);
    controls->addWidget(startButton_);
    controls->addWidget(autoRefreshCheck_);
    root->addWidget(controlCard);

    // Main tabs ---------------------------------------------------------------
    tabs_ = new QTabWidget(central);
    {
        QFont tabFont = tabs_->tabBar()->font();
        tabFont.setWeight(QFont::DemiBold);
        tabs_->tabBar()->setFont(tabFont);
    }

    overviewPage_ = new OverviewPage(kDbConnName, tabs_);
    graphPage_ = new GraphWindow(kDbConnName, tabs_);
    dataPage_ = new DataWindow(kDbConnName, tabs_);

    auto* logsPage = new QWidget(tabs_);
    auto* logsLayout = new QVBoxLayout(logsPage);
    logsLayout->setContentsMargins(0, 12, 0, 0);
    logsLayout->setSpacing(10);
    auto* logBar = new QHBoxLayout();
    auto* logTitle = new QLabel(tr("Server output"), logsPage);
    logTitle->setObjectName("sectionTitle");
    auto* clearLogsBtn = new QPushButton(tr("Clear"), logsPage);
    logBar->addWidget(logTitle);
    logBar->addStretch();
    logBar->addWidget(clearLogsBtn);
    console_ = new QPlainTextEdit(logsPage);
    console_->setObjectName("console");
    console_->setReadOnly(true);
    console_->setMaximumBlockCount(kMaxConsoleLines);
    logsLayout->addLayout(logBar);
    logsLayout->addWidget(console_, 1);

    tabs_->addTab(overviewPage_, tr("Overview"));
    tabs_->addTab(graphPage_, tr("Charts"));
    tabs_->addTab(dataPage_, tr("Data Explorer"));
    tabs_->addTab(logsPage, tr("Server Logs"));
    root->addWidget(tabs_, 1);

    setCentralWidget(central);
    statusBar()->showMessage(tr("Select a server config.json to start or connect to the database."));

    connect(browseButton_, &QPushButton::clicked, this, &MainWindow::browseConfig);
    connect(connectDbButton_, &QPushButton::clicked, this, &MainWindow::connectDatabase);
    connect(startButton_, &QPushButton::clicked, this, &MainWindow::toggleServer);
    connect(clearLogsBtn, &QPushButton::clicked, console_, &QPlainTextEdit::clear);
    connect(autoRefreshCheck_, &QCheckBox::toggled, this, [this](bool on) {
        if (on && QSqlDatabase::database(kDbConnName, false).isOpen()) {
            refreshTimer_->start();
        } else {
            refreshTimer_->stop();
        }
    });
    connect(overviewPage_, &OverviewPage::clientActivated, this, [this](const QString& mac) {
        graphPage_->selectClient(mac);
        tabs_->setCurrentWidget(graphPage_);
    });
    connect(overviewPage_, &OverviewPage::statusMessage, this, [this](const QString& m) {
        statusBar()->showMessage(m, 6000);
    });
    connect(graphPage_, &GraphWindow::statusMessage, this, [this](const QString& m) {
        statusBar()->showMessage(m, 6000);
    });
    connect(dataPage_, &DataWindow::statusMessage, this, [this](const QString& m) {
        statusBar()->showMessage(m, 6000);
    });
}

void MainWindow::browseConfig() {
    const QString start = configEdit_->text().isEmpty() ? QDir::homePath() : QFileInfo(configEdit_->text()).path();
    const QString file = QFileDialog::getOpenFileName(this, tr("Select server configuration"), start,
                                                      tr("JSON files (*.json);;All files (*)"));
    if (!file.isEmpty()) configEdit_->setText(file);
}

QString MainWindow::serverExecutable() const {
    const QDir appDir(QCoreApplication::applicationDirPath());
    for (const QString& candidate : {appDir.filePath("Server"), appDir.filePath("../Server/Server")}) {
        QFileInfo fi(candidate);
        if (fi.exists() && fi.isExecutable()) return fi.canonicalFilePath();
    }
    return QString();
}

void MainWindow::disconnectDatabase() {
    refreshTimer_->stop();
    if (overviewPage_) overviewPage_->clear();
    if (graphPage_) graphPage_->clear();
    if (dataPage_) dataPage_->clear();
    if (QSqlDatabase::contains(kDbConnName)) {
        {
            QSqlDatabase db = QSqlDatabase::database(kDbConnName, /*open=*/false);
            if (db.isOpen()) db.close();
        }
        QSqlDatabase::removeDatabase(kDbConnName);
    }
    updateDbState(false);
}

void MainWindow::connectDatabase() {
    const QString configPath = configEdit_->text().trimmed();
    QFileInfo cfg(configPath);
    if (configPath.isEmpty() || !cfg.isFile() || !cfg.isReadable()) {
        statusBar()->showMessage(tr("Choose a readable server config.json first."), 5000);
        return;
    }

    DbConfig dbCfg;
    QString err;
    if (!DbConfig::load(cfg.absoluteFilePath(), dbCfg, err)) {
        appendLog(tr("Config error: %1").arg(err), theme::kDanger);
        statusBar()->showMessage(err, 6000);
        return;
    }

    QSettings().setValue("server/configPath", cfg.absoluteFilePath());
    disconnectDatabase();

    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QMYSQL"), kDbConnName);
    db.setHostName(dbCfg.host);
    db.setPort(dbCfg.port);
    db.setUserName(dbCfg.user);
    db.setPassword(dbCfg.password);
    db.setDatabaseName(dbCfg.name);
    db.setConnectOptions(QStringLiteral("MYSQL_OPT_CONNECT_TIMEOUT=5"));

    if (!db.open()) {
        const QString msg = db.lastError().text();
        appendLog(tr("Database connection failed: %1").arg(msg), theme::kDanger);
        statusBar()->showMessage(tr("DB connection failed: %1").arg(msg), 8000);
        disconnectDatabase();
        return;
    }

    updateDbState(true);
    appendLog(tr("Connected to database %1@%2:%3/%4")
                  .arg(dbCfg.user, dbCfg.host)
                  .arg(dbCfg.port)
                  .arg(dbCfg.name),
              theme::kSuccess);
    statusBar()->showMessage(tr("Connected to database %1").arg(dbCfg.name), 5000);
    refreshAll();
    if (autoRefreshCheck_->isChecked()) refreshTimer_->start();
}

void MainWindow::refreshAll() {
    if (!QSqlDatabase::database(kDbConnName, /*open=*/false).isOpen()) return;
    overviewPage_->refresh();
    graphPage_->refreshClients();
    dataPage_->refresh();
}

void MainWindow::toggleServer() {
    if (process_->state() != QProcess::NotRunning) {
        stopServer();
        return;
    }

    const QString configPath = configEdit_->text().trimmed();
    QFileInfo cfg(configPath);
    if (configPath.isEmpty() || !cfg.isFile() || !cfg.isReadable()) {
        statusBar()->showMessage(tr("Please choose a readable configuration file."), 5000);
        appendLog(tr("Configuration file not found: %1").arg(configPath), theme::kDanger);
        return;
    }

    const QString exe = serverExecutable();
    if (exe.isEmpty()) {
        appendLog(tr("Server executable not found next to the UI (%1).").arg(QCoreApplication::applicationDirPath()),
                  theme::kDanger);
        return;
    }

    QSettings().setValue("server/configPath", cfg.absoluteFilePath());
    process_->setWorkingDirectory(cfg.absolutePath());
    process_->start(exe, {cfg.absoluteFilePath()});
    appendLog(tr("Starting server with %1").arg(cfg.absoluteFilePath()), theme::kMuted);
    updateServerState(true);

    // Try to open the DB view automatically once the server initializes the schema.
    QTimer::singleShot(1200, this, [this]() {
        if (!QSqlDatabase::database(kDbConnName, false).isOpen()) {
            connectDatabase();
        }
    });
}

void MainWindow::stopServer() {
    if (process_->state() == QProcess::NotRunning) return;
    appendLog(tr("Stopping server…"), theme::kMuted);
    startButton_->setEnabled(false);
    process_->terminate();
    QTimer::singleShot(kStopGraceMs, process_, [p = process_]() {
        if (p->state() != QProcess::NotRunning) p->kill();
    });
}

void MainWindow::onReadyReadStdout() {
    const QString text = QString::fromUtf8(process_->readAllStandardOutput()).trimmed();
    if (text.isEmpty()) return;
    for (const QString& line : text.split('\n', Qt::SkipEmptyParts)) {
        QString color;
        if (line.contains(QLatin1String("SERVER STARTED")) || line.contains(QLatin1String("authorized"))) {
            color = theme::kSuccess;
        } else if (line.contains(QLatin1String("Invalid")) || line.contains(QLatin1String("Rejected")) ||
                   line.contains(QLatin1String("refused"))) {
            color = theme::kWarning;
        } else if (line.contains(QLatin1String("failed"), Qt::CaseInsensitive) ||
                   line.contains(QLatin1String("error"), Qt::CaseInsensitive)) {
            color = theme::kDanger;
        }
        appendLog(line, color);
    }
}

void MainWindow::onReadyReadStderr() {
    const QString text = QString::fromUtf8(process_->readAllStandardError()).trimmed();
    if (text.isEmpty()) return;
    for (const QString& line : text.split('\n', Qt::SkipEmptyParts)) {
        const QString color = line.startsWith(QLatin1String("WARNING:")) ? theme::kWarning : theme::kDanger;
        appendLog(line, color);
    }
    statusBar()->showMessage(text.section('\n', 0, 0), 8000);
}

void MainWindow::onProcessFinished(int exitCode, QProcess::ExitStatus status) {
    onReadyReadStdout();
    onReadyReadStderr();
    const QString why = status == QProcess::CrashExit ? tr("crashed / killed")
                       : exitCode == 0              ? tr("exited normally")
                                                    : tr("exited with code %1").arg(exitCode);
    appendLog(tr("Server stopped (%1).").arg(why), exitCode == 0 ? theme::kMuted : theme::kDanger);
    startButton_->setEnabled(true);
    updateServerState(false);
    statusBar()->showMessage(tr("Server stopped"), 5000);
}

void MainWindow::onProcessError(QProcess::ProcessError error) {
    if (error == QProcess::FailedToStart) {
        appendLog(tr("Failed to start server: %1").arg(process_->errorString()), theme::kDanger);
        startButton_->setEnabled(true);
        updateServerState(false);
    }
}

void MainWindow::updateServerState(bool running) {
    theme::setPill(serverPill_, running ? tr("Server running") : tr("Server stopped"),
                   running ? theme::kSuccess : theme::kMuted);
    startButton_->setText(running ? tr("Stop server") : tr("Start server"));
    startButton_->setObjectName(running ? "danger" : "primary");
    startButton_->style()->unpolish(startButton_);
    startButton_->style()->polish(startButton_);
    configEdit_->setEnabled(!running);
    browseButton_->setEnabled(!running);
}

void MainWindow::updateDbState(bool connected) {
    theme::setPill(dbPill_, connected ? tr("DB connected") : tr("DB offline"),
                   connected ? theme::kAccent : theme::kMuted);
}

void MainWindow::appendLog(const QString& text, const QString& color) {
    const QString ts = QDateTime::currentDateTime().toString("HH:mm:ss");
    const QString escaped = text.toHtmlEscaped();
    const QString body = color.isEmpty() ? escaped : QStringLiteral("<span style='color:%1'>%2</span>").arg(color, escaped);
    console_->appendHtml(QStringLiteral("<span style='color:#64748b'>%1</span>&nbsp;&nbsp;%2").arg(ts, body));
    console_->verticalScrollBar()->setValue(console_->verticalScrollBar()->maximum());
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (process_->state() != QProcess::NotRunning) {
        process_->terminate();
        if (!process_->waitForFinished(kStopGraceMs)) process_->kill();
    }
    disconnectDatabase();
    event->accept();
}
