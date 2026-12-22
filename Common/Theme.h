#pragma once
// Shared look & feel for the Server and Client desktop UIs (header-only).

#include <QApplication>
#include <QColor>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPalette>
#include <QProgressBar>
#include <QStyleFactory>
#include <QVBoxLayout>

namespace theme {

constexpr const char* kBackground = "#0f172a";
constexpr const char* kSurface    = "#1e293b";
constexpr const char* kBorder     = "#334155";
constexpr const char* kText       = "#e2e8f0";
constexpr const char* kMuted      = "#94a3b8";
constexpr const char* kAccent     = "#6366f1";
constexpr const char* kSuccess    = "#22c55e";
constexpr const char* kWarning    = "#f59e0b";
constexpr const char* kDanger     = "#ef4444";

inline void apply(QApplication& app) {
    app.setStyle(QStyleFactory::create("Fusion"));

    QPalette p;
    p.setColor(QPalette::Window, QColor(kBackground));
    p.setColor(QPalette::WindowText, QColor(kText));
    p.setColor(QPalette::Base, QColor(kSurface));
    p.setColor(QPalette::AlternateBase, QColor("#172033"));
    p.setColor(QPalette::Text, QColor(kText));
    p.setColor(QPalette::Button, QColor(kBorder));
    p.setColor(QPalette::ButtonText, QColor(kText));
    p.setColor(QPalette::Highlight, QColor(kAccent));
    p.setColor(QPalette::HighlightedText, Qt::white);
    p.setColor(QPalette::ToolTipBase, QColor(kSurface));
    p.setColor(QPalette::ToolTipText, QColor(kText));
    p.setColor(QPalette::PlaceholderText, QColor(kMuted));
    app.setPalette(p);

    app.setStyleSheet(QStringLiteral(R"(
        QWidget { background: #0f172a; color: #e2e8f0; font-size: 10pt; }
        QToolTip { background: #1e293b; color: #e2e8f0; border: 1px solid #334155; padding: 4px; }
        QFrame#card { background: #1e293b; border: 1px solid #334155; border-radius: 12px; }
        QFrame#card QLabel, QFrame#card QCheckBox { background: transparent; }
        QLabel#appTitle { font-size: 17pt; font-weight: 700; }
        QLabel#appSubtitle { color: #94a3b8; }
        QLabel#cardTitle { color: #94a3b8; font-size: 8.5pt; font-weight: 600; letter-spacing: 1px; }
        QLabel#cardValue { font-size: 22pt; font-weight: 700; }
        QLabel#cardHint { color: #94a3b8; font-size: 9pt; }
        QLabel#sectionTitle { font-size: 11pt; font-weight: 600; }
        QLabel#pill { border-radius: 11px; padding: 3px 12px; font-weight: 600; font-size: 9pt; }
        QPushButton { background: #334155; color: #e2e8f0; border: none; border-radius: 8px; padding: 8px 16px; }
        QPushButton:hover { background: #475569; }
        QPushButton:pressed { background: #1e293b; }
        QPushButton:disabled { color: #64748b; background: #1e293b; border: 1px solid #334155; }
        QPushButton#primary { background: #6366f1; color: white; font-weight: 600; }
        QPushButton#primary:hover { background: #818cf8; }
        QPushButton#danger { background: #ef4444; color: white; font-weight: 600; }
        QPushButton#danger:hover { background: #f87171; }
        QLineEdit, QComboBox, QSpinBox {
            background: #0f172a; border: 1px solid #334155; border-radius: 8px; padding: 6px 10px;
            selection-background-color: #6366f1;
        }
        QLineEdit:focus, QComboBox:focus, QSpinBox:focus { border: 1px solid #6366f1; }
        QComboBox QAbstractItemView { background: #1e293b; border: 1px solid #334155; selection-background-color: #4f46e5; }
        QPlainTextEdit#console {
            background: #020617; color: #cbd5e1; border: 1px solid #1e293b; border-radius: 10px;
            font-family: "JetBrains Mono", "Fira Code", "DejaVu Sans Mono", monospace; font-size: 9pt; padding: 6px;
        }
        QProgressBar { background: #0f172a; border: none; border-radius: 4px; max-height: 8px; min-height: 8px; }
        QProgressBar::chunk { border-radius: 4px; background: #6366f1; }
        QTableView {
            background: #1e293b; alternate-background-color: #172033; gridline-color: transparent;
            border: 1px solid #334155; border-radius: 10px; selection-background-color: #4f46e5;
        }
        QTableView::item { padding: 6px 10px; border: none; }
        QHeaderView::section {
            background: #0f172a; color: #94a3b8; border: none; border-bottom: 1px solid #334155;
            padding: 8px 10px; font-weight: 600;
        }
        QTableCornerButton::section { background: #0f172a; border: none; }
        QTabWidget::pane { border: none; border-top: 1px solid #1e293b; top: -1px; }
        QTabBar::tab {
            background: transparent; color: #94a3b8; padding: 10px 22px; margin-right: 4px;
            border-bottom: 2px solid transparent;
        }
        QTabBar::tab:hover { color: #e2e8f0; }
        QTabBar::tab:selected { color: #e2e8f0; border-bottom: 2px solid #6366f1; }
        QStatusBar { background: #0b1222; color: #94a3b8; }
        QScrollBar:vertical { background: transparent; width: 10px; margin: 2px; }
        QScrollBar::handle:vertical { background: #334155; border-radius: 4px; min-height: 24px; }
        QScrollBar::add-line, QScrollBar::sub-line { height: 0; width: 0; }
        QScrollBar:horizontal { background: transparent; height: 10px; margin: 2px; }
        QScrollBar::handle:horizontal { background: #334155; border-radius: 4px; min-width: 24px; }
    )"));
}

inline QString colorForPercent(double value, double warnAt = 70.0, double dangerAt = 90.0) {
    if (value >= dangerAt) return kDanger;
    if (value >= warnAt) return kWarning;
    return kSuccess;
}

// Small rounded status badge.
inline void setPill(QLabel* pill, const QString& text, const QString& color) {
    pill->setObjectName("pill");
    pill->setText(QStringLiteral("\u25CF  ") + text);
    pill->setStyleSheet(QStringLiteral("QLabel#pill { color: %1; background: %2; }")
                            .arg(color, QColor(color).darker(330).name()));
}

inline QFrame* makeCard(QWidget* parent = nullptr) {
    auto* card = new QFrame(parent);
    card->setObjectName("card");
    return card;
}

// Card showing a percentage with a coloured progress bar.
class MetricCard : public QFrame {
public:
    explicit MetricCard(const QString& title, QWidget* parent = nullptr) : QFrame(parent) {
        setObjectName("card");
        setMinimumWidth(170);
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(18, 16, 18, 16);
        layout->setSpacing(8);

        auto* titleLabel = new QLabel(title.toUpper(), this);
        titleLabel->setObjectName("cardTitle");
        value_ = new QLabel(QStringLiteral("—"), this);
        value_->setObjectName("cardValue");
        bar_ = new QProgressBar(this);
        bar_->setRange(0, 1000);
        bar_->setTextVisible(false);
        bar_->setValue(0);
        hint_ = new QLabel(this);
        hint_->setObjectName("cardHint");

        layout->addWidget(titleLabel);
        layout->addWidget(value_);
        layout->addWidget(bar_);
        layout->addWidget(hint_);
    }

    void setPercent(double v, double warnAt = 70.0) {
        const QString color = colorForPercent(v, warnAt);
        value_->setText(QString::number(v, 'f', 1) + QStringLiteral("%"));
        value_->setStyleSheet(QStringLiteral("color: %1;").arg(color));
        bar_->setValue(static_cast<int>(v * 10));
        bar_->setStyleSheet(QStringLiteral("QProgressBar::chunk { background: %1; border-radius: 4px; }").arg(color));
        hint_->setText(v >= warnAt ? QStringLiteral("Above %1% threshold").arg(warnAt) : QStringLiteral("Normal"));
    }

    void setText(const QString& value, const QString& hint = QString()) {
        value_->setText(value);
        value_->setStyleSheet(QString());
        hint_->setText(hint);
    }

    void clear() {
        value_->setText(QStringLiteral("—"));
        value_->setStyleSheet(QString());
        bar_->setValue(0);
        hint_->clear();
    }

    void hideBar() { bar_->hide(); }

private:
    QLabel* value_;
    QProgressBar* bar_;
    QLabel* hint_;
};

} // namespace theme
