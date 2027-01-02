/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 HandsomeTurtle0307
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License.
 */

#include "HomeWidgetBoard.h"

#include "AccentButton.h"
#include "CardWidget.h"
#include "DialogBackground.h"
#include "IconFactory.h"
#include "ModernInputs.h"
#include "Theme.h"
#include "platform/WindowEffects.h"
#include "settings/GlobalSettings.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QDateTime>
#include <QDialog>
#include <QDir>
#include <QElapsedTimer>
#include <QDirIterator>
#include <QEnterEvent>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QFrame>
#include <QLayout>
#include <QFutureWatcher>
#include <QHash>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QMessageBox>
#include <QMouseEvent>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPainter>
#include <QPlainTextEdit>
#include <QProcess>
#include <QRegularExpression>
#include <QStorageInfo>
#include <QPainterPath>
#include <QPointer>
#include <QPushButton>
#include <QResizeEvent>
#include <QSaveFile>
#include <QScrollArea>
#include <QSizePolicy>
#include <QShowEvent>
#include <QStandardPaths>
#include <QThread>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QUrlQuery>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

#ifdef Q_OS_WIN
#include <QSettings>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <ws2ipdef.h>
#include <iphlpapi.h>
#include <windows.h>
#endif

#include <functional>

namespace {

constexpr int kCols = 12;
constexpr int kRows = 6;
constexpr int kGap = 8;
constexpr int kPad = 2;
constexpr int kMinW = 3;
constexpr int kMinH = 2;
constexpr int kResizeZone = 12;

const QColor kCardAccent = QColor(0x6E, 0xE7, 0xB7);

struct WidgetTypeInfo {
    const char *type;
    const char *title;
    const char *description;
    const char *category;
    Icons::Type icon;
    int w;
    int h;
    int minW;
};

const QVector<WidgetTypeInfo> &widgetTypes()
{
    static const QVector<WidgetTypeInfo> types = {
        {"cpu", "CPU 使用率", "实时处理器占用百分比", "系统", Icons::Type::Cpu, 3, 2, 3},
        {"memory", "内存占用", "已用内存与物理内存总量", "系统", Icons::Type::Memory, 3, 2, 3},
        {"swap", "交换空间", "已用交换空间（提交内存）占比", "系统", Icons::Type::Boxes, 3, 2, 3},
        {"cpuFreq", "CPU 频率", "处理器基础频率与线程数", "系统", Icons::Type::Sparkles, 3, 2, 3},
        {"netSpeed", "网络速率", "实时下载与上传速度", "系统", Icons::Type::Download, 3, 2, 3},
        {"disk", "磁盘占用", "系统盘已用空间与总量", "系统", Icons::Type::Boxes, 3, 2, 3},
        {"uptime", "运行时间", "系统开机时长与开机时间", "系统", Icons::Type::Clock, 3, 2, 3},
        {"power", "电源状态", "电池电量与供电方式", "系统", Icons::Type::Sparkles, 3, 2, 3},
        {"ping", "网络延迟", "到 223.5.5.5 的实时延迟", "系统", Icons::Type::Refresh, 3, 2, 3},
        {"clock", "时钟", "当前时间、日期与星期", "日常", Icons::Type::Clock, 4, 2, 4},
        {"weather", "天气", "按手动选择的城市显示当前天气", "日常", Icons::Type::Sun, 4, 2, 4},
        {"timer", "计时器", "自定义时长的倒计时与正计时", "日常", Icons::Type::Clock, 4, 2, 4},
        {"yearProgress", "年度进度", "今年已经过去的比例与天数", "日常", Icons::Type::Sparkles, 3, 2, 3},
        {"countdownDays", "倒数日", "目标日期的剩余或已过天数", "日常", Icons::Type::Clock, 4, 2, 4},
        {"notes", "便签", "随手记录一段文字，自动保存", "日常", Icons::Type::Image, 4, 3, 4},
        {"saveSize", "存档大小", "saves 目录占用与存档数量", "游戏", Icons::Type::Folder, 3, 2, 3},
        {"saveAge", "存档存活", "最早存档已存在的天数", "游戏", Icons::Type::Clock, 3, 2, 3},
        {"latestSave", "最近存档", "最近修改过的存档与时间", "游戏", Icons::Type::Folder, 3, 2, 3},
        {"junkSize", "游戏垃圾", "logs 与 crash-reports 占用", "游戏", Icons::Type::Package, 3, 2, 3},
    };
    return types;
}

const WidgetTypeInfo *findWidgetType(const QString &type)
{
    for (const WidgetTypeInfo &info : widgetTypes()) {
        if (type == QLatin1String(info.type)) {
            return &info;
        }
    }
    return nullptr;
}

QColor colorForCategory(const char *category)
{
    if (qstrcmp(category, "系统") == 0) {
        return Theme::Accent;
    }
    if (qstrcmp(category, "游戏") == 0) {
        return Theme::Amber;
    }
    return Theme::Blue;
}

QColor colorForPercent(double percent)
{
    if (percent >= 90.0) {
        return Theme::Danger;
    }
    if (percent >= 70.0) {
        return Theme::Amber;
    }
    return Theme::Accent;
}

QString formatBytes(quint64 bytes)
{
    static const char *units[] = {"B", "KB", "MB", "GB", "TB"};
    double value = double(bytes);
    int unit = 0;
    while (value >= 1024.0 && unit < 4) {
        value /= 1024.0;
        ++unit;
    }
    if (unit == 0) {
        return QStringLiteral("%1 B").arg(bytes);
    }
    const int precision = value >= 100.0 ? 0 : 1;
    return QStringLiteral("%1 %2").arg(value, 0, 'f', precision)
        .arg(QString::fromLatin1(units[unit]));
}

QString formatGigabytes(quint64 bytes)
{
    return QStringLiteral("%1 GB").arg(double(bytes) / (1024.0 * 1024.0 * 1024.0), 0, 'f', 1);
}

QString formatByteRate(double bytesPerSecond)
{
    if (bytesPerSecond < 0.0) {
        return QStringLiteral("—");
    }
    static const char *units[] = {"B/s", "KB/s", "MB/s", "GB/s"};
    double value = bytesPerSecond;
    int unit = 0;
    while (value >= 1024.0 && unit < 3) {
        value /= 1024.0;
        ++unit;
    }
    if (unit == 0) {
        return QStringLiteral("%1 B/s").arg(qRound(value));
    }
    return QStringLiteral("%1 %2").arg(value, 0, 'f', value >= 100.0 ? 0 : 1)
        .arg(QString::fromLatin1(units[unit]));
}

QString formatUptime(qint64 seconds)
{
    seconds = qMax<qint64>(0, seconds);
    const qint64 days = seconds / 86400;
    const qint64 hours = (seconds % 86400) / 3600;
    const qint64 minutes = (seconds % 3600) / 60;
    if (days > 0) {
        return QStringLiteral("%1 天 %2 小时").arg(days).arg(hours);
    }
    if (hours > 0) {
        return QStringLiteral("%1 小时 %2 分").arg(hours).arg(minutes);
    }
    return QStringLiteral("%1 分钟").arg(minutes);
}

QString formatRelativeMs(qint64 pastMs, qint64 nowMs)
{
    if (pastMs <= 0) {
        return QStringLiteral("—");
    }
    const qint64 seconds = qMax<qint64>(0, (nowMs - pastMs) / 1000);
    if (seconds < 60) {
        return QStringLiteral("刚刚");
    }
    if (seconds < 3600) {
        return QStringLiteral("%1 分钟前").arg(seconds / 60);
    }
    if (seconds < 86400) {
        return QStringLiteral("%1 小时前").arg(seconds / 3600);
    }
    return QStringLiteral("%1 天前").arg(seconds / 86400);
}

QString shortWorldName(const QString &name)
{
    return name.size() > 10 ? name.left(9) + QStringLiteral("…") : name;
}

QString formatClock(int seconds, bool showHours)
{
    seconds = qMax(0, seconds);
    if (showHours || seconds >= 3600) {
        return QStringLiteral("%1:%2:%3")
            .arg(seconds / 3600)
            .arg((seconds / 60) % 60, 2, 10, QLatin1Char('0'))
            .arg(seconds % 60, 2, 10, QLatin1Char('0'));
    }
    return QStringLiteral("%1:%2")
        .arg(seconds / 60, 2, 10, QLatin1Char('0'))
        .arg(seconds % 60, 2, 10, QLatin1Char('0'));
}

bool parseClockInput(const QString &input, int *secondsOut)
{
    QString text = input.trimmed();
    text.replace(QChar(0xFF1A), QLatin1Char(':'));
    if (text.isEmpty()) {
        return false;
    }
    const QStringList parts = text.split(QLatin1Char(':'));
    if (parts.size() < 2 || parts.size() > 3) {
        return false;
    }
    QVector<int> values;
    for (const QString &rawPart : parts) {
        const QString part = rawPart.trimmed();
        if (part.isEmpty() || part.size() > 3) {
            return false;
        }
        for (const QChar ch : part) {
            if (!ch.isDigit()) {
                return false;
            }
        }
        bool ok = false;
        const int value = part.toInt(&ok);
        if (!ok || value < 0) {
            return false;
        }
        values.append(value);
    }
    int hours = 0;
    int minutes = 0;
    int seconds = 0;
    if (values.size() == 2) {
        minutes = values.at(0);
        seconds = values.at(1);
    } else {
        hours = values.at(0);
        minutes = values.at(1);
        seconds = values.at(2);
    }
    if (minutes > 59 || seconds > 59 || hours > 99) {
        return false;
    }
    const int total = hours * 3600 + minutes * 60 + seconds;
    if (total <= 0) {
        return false;
    }
    if (secondsOut) {
        *secondsOut = total;
    }
    return true;
}

QString weatherText(int code)
{
    switch (code) {
    case 0: return QStringLiteral("晴");
    case 1: return QStringLiteral("少云");
    case 2: return QStringLiteral("多云");
    case 3: return QStringLiteral("阴");
    case 45: case 48: return QStringLiteral("雾");
    case 51: case 53: case 55: case 56: case 57:
        return QStringLiteral("毛毛雨");
    case 61: case 63: case 65: case 66: case 67:
        return QStringLiteral("雨");
    case 71: case 73: case 75: case 77:
        return QStringLiteral("雪");
    case 80: case 81: case 82: return QStringLiteral("阵雨");
    case 85: case 86: return QStringLiteral("阵雪");
    case 95: case 96: case 99: return QStringLiteral("雷阵雨");
    default: return QStringLiteral("未知");
    }
}

struct GridMetrics {
    qreal cellW = 0.0;
    qreal cellH = 0.0;
};

GridMetrics metricsFor(const QSize &size)
{
    const qreal w = qMax(100, size.width() - 2 * kPad - (kCols - 1) * kGap);
    const qreal h = qMax(80, size.height() - 2 * kPad - (kRows - 1) * kGap);
    return {w / kCols, h / kRows};
}

QRectF cellRectFor(const QSize &size, int x, int y, int w, int h)
{
    const GridMetrics m = metricsFor(size);
    return QRectF(kPad + x * (m.cellW + kGap),
                  kPad + y * (m.cellH + kGap),
                  w * m.cellW + (w - 1) * kGap,
                  h * m.cellH + (h - 1) * kGap);
}

QString layoutFilePath()
{
    QString directory =
        QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    if (directory.isEmpty()) {
        directory = QDir::homePath() + QStringLiteral("/.mysticturtle");
    }
    return QDir(directory).filePath(QStringLiteral("home-widgets.json"));
}

struct DirectoryUsage {
    quint64 bytes = 0;
    qint64 latestMs = 0;
};

DirectoryUsage scanDirectoryUsage(const QString &path)
{
    DirectoryUsage usage;
    QDirIterator it(path, QDir::Files | QDir::Hidden | QDir::System,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        const QFileInfo info = it.fileInfo();
        usage.bytes += quint64(qMax<qint64>(0, info.size()));
        const qint64 modified = info.lastModified().toMSecsSinceEpoch();
        if (modified > usage.latestMs) {
            usage.latestMs = modified;
        }
    }
    return usage;
}

quint64 directoryBytes(const QString &path)
{
    return scanDirectoryUsage(path).bytes;
}

struct GameStats {
    quint64 savesBytes = 0;
    int savesCount = 0;
    qint64 oldestMs = 0;
    QString oldestWorld;
    qint64 latestMs = 0;
    QString latestWorld;
    quint64 junkBytes = 0;
};

GameStats scanGameStats(const QString &gameDirectory)
{
    GameStats stats;
    const QDir root(gameDirectory);
    const QDir saves(root.filePath(QStringLiteral("saves")));
    if (saves.exists()) {
        QDateTime earliest;
        const QFileInfoList worlds = saves.entryInfoList(
            QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const QFileInfo &world : worlds) {
            ++stats.savesCount;
            const DirectoryUsage usage = scanDirectoryUsage(world.absoluteFilePath());
            stats.savesBytes += usage.bytes;
            QDateTime born = world.birthTime();
            if (!born.isValid()) {
                born = world.lastModified();
            }
            if (born.isValid() && (!earliest.isValid() || born < earliest)) {
                earliest = born;
                stats.oldestWorld = world.fileName();
            }
            qint64 latest = usage.latestMs;
            const qint64 dirModified = world.lastModified().toMSecsSinceEpoch();
            if (dirModified > latest) {
                latest = dirModified;
            }
            if (latest > stats.latestMs) {
                stats.latestMs = latest;
                stats.latestWorld = world.fileName();
            }
        }
        if (earliest.isValid()) {
            stats.oldestMs = earliest.toMSecsSinceEpoch();
        }
    }
    stats.junkBytes = directoryBytes(root.filePath(QStringLiteral("logs")))
        + directoryBytes(root.filePath(QStringLiteral("crash-reports")));
    return stats;
}

QPushButton *makeMiniButton(const QString &text, QWidget *parent,
                            bool accent = false, int width = 0)
{
    auto *button = new QPushButton(text, parent);
    button->setCursor(Qt::PointingHandCursor);
    button->setFocusPolicy(Qt::NoFocus);
    button->setFixedHeight(22);
    if (width > 0) {
        button->setFixedWidth(width);
    }
    button->setFont(Theme::font(11, accent ? QFont::DemiBold : QFont::Normal));
    button->setStyleSheet(accent
        ? QStringLiteral(
              "QPushButton { background: rgba(110, 231, 183, 24);"
              " border: 1px solid rgba(110, 231, 183, 70); border-radius: 7px;"
              " color: #A7F3D0; font-weight: 600; padding: 0 8px; }"
              "QPushButton:hover { background: rgba(110, 231, 183, 40); }"
              "QPushButton:pressed { background: rgba(110, 231, 183, 55); }")
        : QStringLiteral(
              "QPushButton { background: rgba(255, 255, 255, 8);"
              " border: 1px solid rgba(255, 255, 255, 18); border-radius: 7px;"
              " color: #A4B1B9; padding: 0 6px; }"
              "QPushButton:hover { background: rgba(255, 255, 255, 14); color: #F1F6F3; }"
              "QPushButton:disabled { color: rgba(164, 177, 185, 90); }"));
    return button;
}

class MeterBar : public QWidget
{
public:
    explicit MeterBar(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setFixedHeight(6);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
    }

    void setValue(qreal value)
    {
        m_value = qBound(0.0, value, 1.0);
        update();
    }

    void setColor(const QColor &color)
    {
        m_color = color;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        const QRectF r(0.0, 0.0, width(), height());
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(255, 255, 255, 20));
        painter.drawRoundedRect(r, 3.0, 3.0);
        if (m_value > 0.001) {
            QRectF filled = r;
            filled.setWidth(qMax(qreal(6.0), r.width() * m_value));
            painter.setBrush(m_color);
            painter.drawRoundedRect(filled, 3.0, 3.0);
        }
    }

private:
    qreal m_value = 0.0;
    QColor m_color = Theme::Accent;
};

class WidgetCard : public QWidget
{
public:
    WidgetCard(const WidgetTypeInfo &info, const QJsonObject &initialConfig,
               QWidget *parent)
        : QWidget(parent)
        , type(QString::fromLatin1(info.type))
        , config(initialConfig)
        , accent(colorForCategory(info.category))
    {
        setAttribute(Qt::WA_NoSystemBackground);
        setMouseTracking(true);
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);

        auto *outer = new QVBoxLayout(this);
        outer->setContentsMargins(12, 8, 12, 12);
        outer->setSpacing(0);

        auto *header = new QHBoxLayout();
        header->setContentsMargins(0, 0, 0, 0);
        header->setSpacing(6);

        auto *iconLabel = new QLabel(this);
        iconLabel->setPixmap(Icons::icon(info.icon, accent, 14).pixmap(14, 14));
        iconLabel->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        header->addWidget(iconLabel);

        auto *titleLabel = Theme::label(QString::fromUtf8(info.title), 12,
                                        QFont::DemiBold, Theme::TextSecondary, this);
        titleLabel->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        header->addWidget(titleLabel);
        header->addStretch(1);

        removeButton = new QToolButton(this);
        removeButton->setText(QStringLiteral("×"));
        removeButton->setToolTip(QStringLiteral("移除组件"));
        removeButton->setCursor(Qt::PointingHandCursor);
        removeButton->setFixedSize(20, 20);
        removeButton->setFocusPolicy(Qt::NoFocus);
        removeButton->setStyleSheet(QStringLiteral(
            "QToolButton { background: transparent; border: none; border-radius: 6px;"
            " color: rgba(255, 255, 255, 78); font-size: 14px; }"
            "QToolButton:hover { background: rgba(255, 255, 255, 16);"
            " color: #F1F6F3; }"));
        header->addWidget(removeButton);
        outer->addLayout(header);

        body = new QVBoxLayout();
        body->setContentsMargins(0, 4, 0, 0);
        body->setSpacing(2);
        outer->addLayout(body, 1);
    }

    QString type;
    QJsonObject config;
    QColor accent;
    int gridX = 0;
    int gridY = 0;
    int gridW = 3;
    int gridH = 2;

    QToolButton *removeButton = nullptr;
    QVBoxLayout *body = nullptr;
    QLabel *valueLabel = nullptr;
    QLabel *subLabel = nullptr;
    QLabel *detailLabel = nullptr;
    MeterBar *meter = nullptr;
    QPushButton *actionButton = nullptr;
    QPlainTextEdit *notesEdit = nullptr;
    QVector<QPushButton *> scaledButtons;
    int valueBasePx = 24;
    int subBasePx = 12;
    int detailBasePx = 11;

    int timerTotalSeconds = 1500;
    int timerRemainingSeconds = 1500;
    bool timerRunning = false;
    bool timerCountUp = false;
    QPushButton *timerToggle = nullptr;
    QPushButton *timerSet = nullptr;
    QPushButton *timerModeDown = nullptr;
    QPushButton *timerModeUp = nullptr;

    void updateScale()
    {
        const qreal scale = qBound(0.85,
                                   qMin(width() / 152.0, height() / 128.0), 1.8);
        if (valueLabel && valueBasePx > 0) {
            QFont font = valueLabel->font();
            font.setPixelSize(qMax(13, qRound(valueBasePx * scale)));
            valueLabel->setFont(font);
        }
        if (subLabel && subBasePx > 0) {
            QFont font = subLabel->font();
            font.setPixelSize(qMax(10, qRound(subBasePx * scale)));
            subLabel->setFont(font);
        }
        if (detailLabel && detailBasePx > 0) {
            QFont font = detailLabel->font();
            font.setPixelSize(qMax(9, qRound(detailBasePx * scale)));
            detailLabel->setFont(font);
        }
        if (meter) {
            meter->setFixedHeight(qBound(6, qRound(6 * scale), 10));
        }
        for (QPushButton *button : scaledButtons) {
            if (!button) {
                continue;
            }
            button->setFixedHeight(qBound(20, qRound(22 * scale), 30));
            QFont font = button->font();
            font.setPixelSize(qBound(10, qRound(11 * scale), 14));
            button->setFont(font);
        }
        if (actionButton) {
            actionButton->setFixedHeight(qBound(18, qRound(20 * scale), 26));
            QFont font = actionButton->font();
            font.setPixelSize(qBound(10, qRound(11 * scale), 14));
            actionButton->setFont(font);
        }
        if (notesEdit) {
            QFont font = notesEdit->font();
            font.setPixelSize(qBound(11, qRound(12 * scale), 17));
            notesEdit->setFont(font);
        }
    }

protected:
    void resizeEvent(QResizeEvent *event) override
    {
        QWidget::resizeEvent(event);
        updateScale();
    }

    void enterEvent(QEnterEvent *event) override
    {
        QWidget::enterEvent(event);
        update();
    }

    void leaveEvent(QEvent *event) override
    {
        QWidget::leaveEvent(event);
        update();
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        const bool hover = underMouse();
        // 不透明底色：盖住卡片背后的网格，避免网格线透过卡片。
        painter.setPen(QPen(hover ? QColor(255, 255, 255, 48)
                                  : QColor(255, 255, 255, 26), 1.0));
        painter.setBrush(hover ? QColor(29, 40, 51)
                               : QColor(24, 33, 43));
        painter.drawRoundedRect(r, 12.0, 12.0);

        // resize grip in the bottom-right corner
        painter.setPen(QPen(QColor(255, 255, 255, 52), 1.2));
        const qreal rx = width() - 4.0;
        const qreal ry = height() - 4.0;
        for (int i = 0; i < 3; ++i) {
            const qreal d = 4.0 + i * 4.0;
            painter.drawLine(QPointF(rx - d, ry), QPointF(rx, ry - d));
        }
    }
};

class WidgetCanvas : public QWidget
{
public:
    explicit WidgetCanvas(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setAttribute(Qt::WA_NoSystemBackground);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        const QSize s = size();
        for (int y = 0; y < kRows; ++y) {
            for (int x = 0; x < kCols; ++x) {
                const QRectF cell = cellRectFor(s, x, y, 1, 1);
                painter.setPen(QPen(QColor(255, 255, 255, 7), 1.0));
                painter.setBrush(QColor(255, 255, 255, 3));
                painter.drawRoundedRect(cell.adjusted(0.5, 0.5, -0.5, -0.5), 9.0, 9.0);
            }
        }
    }
};

class BoardDialog : public QDialog
{
public:
    BoardDialog(QWidget *parent, const QString &title, const QString &description,
                int width, int height)
        : QDialog(parent)
    {
        setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
        setAttribute(Qt::WA_NoSystemBackground);
        setAutoFillBackground(false);
        setModal(true);
        resize(width, height);

        auto *outer = new QVBoxLayout(this);
        outer->setContentsMargins(0, 0, 0, 0);

        m_card = new CardWidget(this);
        m_card->setAccentColor(Theme::Accent);
        m_card->setCornerRadius(18);
        m_card->setInteractive(false);
        auto *layout = new QVBoxLayout(m_card);
        layout->setContentsMargins(18, 16, 18, 16);
        layout->setSpacing(10);

        auto *titleRow = new QHBoxLayout();
        titleRow->setContentsMargins(0, 0, 0, 0);
        titleRow->setSpacing(8);
        titleRow->addWidget(Theme::label(title, 15, QFont::DemiBold,
                                         Theme::TextPrimary, m_card), 1);
        auto *closeButton = new AccentButton(QString(), Icons::Type::Close, m_card);
        closeButton->setVariant(AccentButton::Variant::Ghost);
        closeButton->setCompact(true);
        closeButton->setFixedSize(30, 30);
        connect(closeButton, &QAbstractButton::clicked, this, &QDialog::reject);
        titleRow->addWidget(closeButton);
        layout->addLayout(titleRow);

        auto *descriptionLabel = Theme::label(description, 12, QFont::Normal,
                                              Theme::TextMuted, m_card);
        descriptionLabel->setWordWrap(true);
        layout->addWidget(descriptionLabel);

        contentLayout = new QVBoxLayout();
        contentLayout->setContentsMargins(0, 0, 0, 0);
        contentLayout->setSpacing(8);
        layout->addLayout(contentLayout, 1);

        outer->addWidget(m_card);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        DialogBackground::paint(this, painter);
    }

    void showEvent(QShowEvent *event) override
    {
        QDialog::showEvent(event);
        WindowEffects::setModernFrame(this);
    }

public:
    CardWidget *m_card = nullptr;
    QVBoxLayout *contentLayout = nullptr;
};

class AddWidgetDialog : public BoardDialog
{
public:
    explicit AddWidgetDialog(QWidget *parent)
        : BoardDialog(parent, QStringLiteral("添加小组件"),
                      QStringLiteral("选择要放到主页的组件，添加后可以自由拖动和缩放。"),
                      440, 560)
    {
        auto *scroll = new QScrollArea(m_card);
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll->setStyleSheet(QStringLiteral(
            "QScrollArea { background: transparent; border: none; }"
            "QScrollArea > QWidget > QWidget { background: transparent; }"
            "QScrollBar:vertical { width: 6px; background: transparent; margin: 2px 0; }"
            "QScrollBar::handle:vertical { background: rgba(255, 255, 255, 26);"
            " border-radius: 3px; min-height: 24px; }"
            "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }"));

        auto *content = new QWidget(scroll);
        content->setAttribute(Qt::WA_NoSystemBackground);
        auto *listLayout = new QVBoxLayout(content);
        listLayout->setContentsMargins(0, 0, 4, 0);
        listLayout->setSpacing(8);

        QString currentCategory;
        for (const WidgetTypeInfo &info : widgetTypes()) {
            if (currentCategory != QString::fromUtf8(info.category)) {
                currentCategory = QString::fromUtf8(info.category);
                auto *categoryLabel = Theme::label(currentCategory, 11,
                                                   QFont::DemiBold,
                                                   Theme::TextMuted, content);
                listLayout->addWidget(categoryLabel);
            }
            auto *button = new QPushButton(content);
            button->setCursor(Qt::PointingHandCursor);
            button->setFocusPolicy(Qt::NoFocus);
            button->setFixedHeight(50);
            button->setStyleSheet(QStringLiteral(
                "QPushButton { background: rgba(255, 255, 255, 6);"
                " border: 1px solid rgba(255, 255, 255, 16); border-radius: 10px; }"
                "QPushButton:hover { background: rgba(255, 255, 255, 11);"
                " border-color: rgba(110, 231, 183, 70); }"));
            auto *buttonLayout = new QHBoxLayout(button);
            buttonLayout->setContentsMargins(12, 6, 12, 6);
            buttonLayout->setSpacing(10);

            auto *icon = new QLabel(button);
            icon->setPixmap(Icons::icon(info.icon, colorForCategory(info.category), 18)
                                .pixmap(18, 18));
            icon->setAttribute(Qt::WA_TransparentForMouseEvents, true);
            buttonLayout->addWidget(icon, 0, Qt::AlignVCenter);

            auto *textLayout = new QVBoxLayout();
            textLayout->setContentsMargins(0, 0, 0, 0);
            textLayout->setSpacing(1);
            auto *title = Theme::label(QString::fromUtf8(info.title), 13,
                                       QFont::DemiBold, Theme::TextPrimary, button);
            title->setAttribute(Qt::WA_TransparentForMouseEvents, true);
            auto *description = Theme::label(QString::fromUtf8(info.description), 11,
                                             QFont::Normal, Theme::TextMuted, button);
            description->setAttribute(Qt::WA_TransparentForMouseEvents, true);
            textLayout->addWidget(title);
            textLayout->addWidget(description);
            buttonLayout->addLayout(textLayout, 1);

            const QString type = QString::fromLatin1(info.type);
            connect(button, &QPushButton::clicked, this, [this, type]() {
                m_selectedType = type;
                accept();
            });
            listLayout->addWidget(button);
        }
        listLayout->addStretch(1);
        scroll->setWidget(content);
        contentLayout->addWidget(scroll, 1);
    }

    QString selectedType() const { return m_selectedType; }

private:
    QString m_selectedType;
};

struct WeatherPlace {
    QString name;
    double latitude = 0.0;
    double longitude = 0.0;
};

struct GeoResult {
    QString name;
    QString subtitle;
    double latitude = 0.0;
    double longitude = 0.0;
};

class WeatherLocationDialog : public BoardDialog
{
public:
    explicit WeatherLocationDialog(QWidget *parent, const WeatherPlace &current)
        : BoardDialog(parent, QStringLiteral("选择天气位置"),
                      QStringLiteral("搜索城市或地区，天气组件会按所选位置刷新。"),
                      440, 520)
    {
        auto *searchRow = new QHBoxLayout();
        searchRow->setContentsMargins(0, 0, 0, 0);
        searchRow->setSpacing(8);
        m_search = new ModernLineEdit(m_card);
        m_search->setPlaceholderText(QStringLiteral("输入城市名，例如 杭州 / Tokyo"));
        m_search->setClearButtonEnabled(true);
        m_search->setFixedHeight(38);
        searchRow->addWidget(m_search, 1);
        m_searchButton = new AccentButton(QStringLiteral("搜索"), Icons::Type::Search,
                                          m_card);
        m_searchButton->setVariant(AccentButton::Variant::Primary);
        m_searchButton->setCompact(true);
        m_searchButton->setFixedHeight(38);
        searchRow->addWidget(m_searchButton);
        contentLayout->addLayout(searchRow);

        m_status = Theme::label(QString(), 12, QFont::Normal, Theme::TextMuted, m_card);
        m_status->setWordWrap(true);
        contentLayout->addWidget(m_status);

        m_list = new QListWidget(m_card);
        m_list->setFrameShape(QFrame::NoFrame);
        m_list->setSelectionMode(QAbstractItemView::SingleSelection);
        m_list->setEditTriggers(QAbstractItemView::NoEditTriggers);
        m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        m_list->setStyleSheet(QStringLiteral(
            "QListWidget { background: transparent; border: none; color: %1;"
            " outline: 0; padding: 0; }"
            "QListWidget::item { min-height: 38px; padding: 5px 10px; border-radius: 8px; }"
            "QListWidget::item:hover { background: rgba(255, 255, 255, 8); }"
            "QListWidget::item:selected { background: rgba(110, 231, 183, 24); color: %2; }")
            .arg(Theme::TextSecondary.name(), Theme::TextPrimary.name()));
        contentLayout->addWidget(m_list, 1);

        auto *buttons = new QHBoxLayout();
        buttons->setContentsMargins(0, 0, 0, 0);
        buttons->setSpacing(8);
        buttons->addStretch(1);
        auto *cancelButton = new AccentButton(QStringLiteral("取消"),
                                              Icons::Type::Close, m_card);
        cancelButton->setVariant(AccentButton::Variant::Ghost);
        cancelButton->setCompact(true);
        connect(cancelButton, &QAbstractButton::clicked, this, &QDialog::reject);
        buttons->addWidget(cancelButton);
        m_confirmButton = new AccentButton(QStringLiteral("确定"),
                                           Icons::Type::Check, m_card);
        m_confirmButton->setVariant(AccentButton::Variant::Primary);
        m_confirmButton->setCompact(true);
        m_confirmButton->setEnabled(false);
        buttons->addWidget(m_confirmButton);
        contentLayout->addLayout(buttons);

        m_network = new QNetworkAccessManager(this);
        connect(m_searchButton, &QAbstractButton::clicked, this,
                [this]() { startSearch(m_search->text()); });
        connect(m_search, &QLineEdit::returnPressed, this,
                [this]() { startSearch(m_search->text()); });
        connect(m_confirmButton, &QAbstractButton::clicked, this,
                [this]() { acceptCurrent(); });
        connect(m_list, &QListWidget::itemDoubleClicked, this,
                [this](QListWidgetItem *) { acceptCurrent(); });
        connect(m_list, &QListWidget::currentRowChanged, this,
                [this](int row) { m_confirmButton->setEnabled(row >= 0); });

        if (!current.name.isEmpty()) {
            m_search->setPlaceholderText(current.name);
        }
        QTimer::singleShot(0, m_search, [this]() { m_search->setFocus(); });
    }

    WeatherPlace selectedPlace() const { return m_selected; }

private:
    void startSearch(const QString &query)
    {
        const QString trimmed = query.trimmed();
        if (trimmed.isEmpty()) {
            m_status->setText(QStringLiteral("请输入城市名。"));
            return;
        }
        if (m_reply) {
            m_reply->abort();
            m_reply->deleteLater();
            m_reply = nullptr;
        }
        m_status->setText(QStringLiteral("正在搜索…"));
        m_list->clear();
        m_results.clear();
        m_confirmButton->setEnabled(false);

        QUrl url(QStringLiteral("https://geocoding-api.open-meteo.com/v1/search"));
        QUrlQuery q;
        q.addQueryItem(QStringLiteral("name"), trimmed);
        q.addQueryItem(QStringLiteral("count"), QStringLiteral("8"));
        q.addQueryItem(QStringLiteral("language"), QStringLiteral("zh"));
        q.addQueryItem(QStringLiteral("format"), QStringLiteral("json"));
        url.setQuery(q);
        QNetworkRequest request(url);
        request.setHeader(QNetworkRequest::UserAgentHeader,
                          QStringLiteral("MysticTurtle/" MYSTIC_TURTLE_VERSION));
        request.setTransferTimeout(12000);
        m_reply = m_network->get(request);
        QNetworkReply *reply = m_reply;
        connect(reply, &QNetworkReply::finished, this, [this, reply]() {
            reply->deleteLater();
            if (m_reply == reply) {
                m_reply = nullptr;
            }
            if (reply->error() != QNetworkReply::NoError) {
                m_status->setText(QStringLiteral("搜索失败：%1").arg(reply->errorString()));
                return;
            }
            QJsonParseError parseError;
            const QJsonDocument document =
                QJsonDocument::fromJson(reply->readAll(), &parseError);
            if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
                m_status->setText(QStringLiteral("搜索结果无效。"));
                return;
            }
            const QJsonArray results =
                document.object().value(QStringLiteral("results")).toArray();
            if (results.isEmpty()) {
                m_status->setText(QStringLiteral("没有找到匹配的城市，换个关键词试试。"));
                return;
            }
            m_status->setText(QStringLiteral("选择下方结果后点击确定。"));
            for (const QJsonValue &value : results) {
                const QJsonObject obj = value.toObject();
                GeoResult result;
                result.name = obj.value(QStringLiteral("name")).toString();
                const QString admin = obj.value(QStringLiteral("admin1")).toString();
                const QString country = obj.value(QStringLiteral("country")).toString();
                result.latitude = obj.value(QStringLiteral("latitude")).toDouble();
                result.longitude = obj.value(QStringLiteral("longitude")).toDouble();
                QStringList parts;
                if (!admin.isEmpty() && admin != result.name) {
                    parts << admin;
                }
                if (!country.isEmpty()) {
                    parts << country;
                }
                result.subtitle = parts.join(QStringLiteral(" · "));
                if (result.name.isEmpty()) {
                    continue;
                }
                m_results.append(result);
                const QString text = result.subtitle.isEmpty()
                    ? result.name
                    : QStringLiteral("%1  ·  %2").arg(result.name, result.subtitle);
                m_list->addItem(text);
            }
            if (m_list->count() > 0) {
                m_list->setCurrentRow(0);
            } else {
                m_status->setText(QStringLiteral("没有找到匹配的城市，换个关键词试试。"));
            }
        });
    }

    void acceptCurrent()
    {
        const int row = m_list->currentRow();
        if (row < 0 || row >= m_results.size()) {
            return;
        }
        const GeoResult &result = m_results.at(row);
        m_selected.name = result.name;
        m_selected.latitude = result.latitude;
        m_selected.longitude = result.longitude;
        accept();
    }

    ModernLineEdit *m_search = nullptr;
    AccentButton *m_searchButton = nullptr;
    AccentButton *m_confirmButton = nullptr;
    QLabel *m_status = nullptr;
    QListWidget *m_list = nullptr;
    QNetworkAccessManager *m_network = nullptr;
    QPointer<QNetworkReply> m_reply;
    QVector<GeoResult> m_results;
    WeatherPlace m_selected;
};

class TimerSetDialog : public BoardDialog
{
public:
    TimerSetDialog(QWidget *parent, int currentSeconds)
        : BoardDialog(parent, QStringLiteral("设置计时时长"),
                      QStringLiteral("倒计时会按这个时长开始计时；正计时不需要设定。"),
                      400, 250)
    {
        auto *row = new QHBoxLayout();
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(8);
        row->addWidget(Theme::label(QStringLiteral("时长"), 13, QFont::DemiBold,
                                    Theme::TextSecondary, m_card));
        m_edit = new ModernLineEdit(m_card);
        m_edit->setPlaceholderText(QStringLiteral("例如 05:30 或 1:30:00"));
        m_edit->setText(formatClock(currentSeconds, currentSeconds >= 3600));
        m_edit->setClearButtonEnabled(true);
        m_edit->setFixedHeight(38);
        row->addWidget(m_edit, 1);
        contentLayout->addLayout(row);

        auto *hint = Theme::label(
            QStringLiteral("格式：分:秒 或 时:分:秒，最长 99:59:59。"),
            12, QFont::Normal, Theme::TextMuted, m_card);
        contentLayout->addWidget(hint);

        m_error = Theme::label(QString(), 12, QFont::Normal, Theme::Danger, m_card);
        contentLayout->addWidget(m_error);
        contentLayout->addStretch(1);

        auto *buttons = new QHBoxLayout();
        buttons->setContentsMargins(0, 0, 0, 0);
        buttons->setSpacing(8);
        buttons->addStretch(1);
        auto *cancelButton = new AccentButton(QStringLiteral("取消"),
                                              Icons::Type::Close, m_card);
        cancelButton->setVariant(AccentButton::Variant::Ghost);
        cancelButton->setCompact(true);
        connect(cancelButton, &QAbstractButton::clicked, this, &QDialog::reject);
        buttons->addWidget(cancelButton);
        auto *confirmButton = new AccentButton(QStringLiteral("确定"),
                                               Icons::Type::Check, m_card);
        confirmButton->setVariant(AccentButton::Variant::Primary);
        confirmButton->setCompact(true);
        buttons->addWidget(confirmButton);
        contentLayout->addLayout(buttons);

        connect(confirmButton, &QAbstractButton::clicked, this,
                [this]() { tryAccept(); });
        connect(m_edit, &QLineEdit::returnPressed, this,
                [this]() { tryAccept(); });
        QTimer::singleShot(0, m_edit, [this]() {
            m_edit->setFocus();
            m_edit->selectAll();
        });
    }

    int seconds() const { return m_seconds; }

private:
    void tryAccept()
    {
        int value = 0;
        if (!parseClockInput(m_edit->text(), &value)) {
            m_error->setText(QStringLiteral("时间格式不正确，例如 05:30 或 1:30:00。"));
            return;
        }
        m_seconds = value;
        accept();
    }

    ModernLineEdit *m_edit = nullptr;
    QLabel *m_error = nullptr;
    int m_seconds = 1500;
};

class CountdownDialog : public BoardDialog
{
public:
    CountdownDialog(QWidget *parent, const QString &initialTitle,
                    const QDate &initialDate)
        : BoardDialog(parent, QStringLiteral("设置倒数日"),
                      QStringLiteral("填写事件名称和目标日期，卡片会显示距今天数。"),
                      400, 300)
    {
        auto *titleRow = new QHBoxLayout();
        titleRow->setContentsMargins(0, 0, 0, 0);
        titleRow->setSpacing(8);
        titleRow->addWidget(Theme::label(QStringLiteral("名称"), 13, QFont::DemiBold,
                                         Theme::TextSecondary, m_card));
        m_title = new ModernLineEdit(m_card);
        m_title->setPlaceholderText(QStringLiteral("例如 期末考试"));
        m_title->setText(initialTitle);
        m_title->setFixedHeight(38);
        m_title->setClearButtonEnabled(true);
        titleRow->addWidget(m_title, 1);
        contentLayout->addLayout(titleRow);

        auto *dateRow = new QHBoxLayout();
        dateRow->setContentsMargins(0, 0, 0, 0);
        dateRow->setSpacing(8);
        dateRow->addWidget(Theme::label(QStringLiteral("日期"), 13, QFont::DemiBold,
                                        Theme::TextSecondary, m_card));
        m_date = new ModernLineEdit(m_card);
        m_date->setPlaceholderText(QStringLiteral("2027-12-31"));
        m_date->setText(initialDate.isValid() ? initialDate.toString(QStringLiteral("yyyy-MM-dd"))
                                              : QString());
        m_date->setFixedHeight(38);
        m_date->setClearButtonEnabled(true);
        dateRow->addWidget(m_date, 1);
        contentLayout->addLayout(dateRow);

        auto *hint = Theme::label(
            QStringLiteral("日期格式：年-月-日，例如 2027-12-31。"),
            12, QFont::Normal, Theme::TextMuted, m_card);
        contentLayout->addWidget(hint);

        m_error = Theme::label(QString(), 12, QFont::Normal, Theme::Danger, m_card);
        contentLayout->addWidget(m_error);
        contentLayout->addStretch(1);

        auto *buttons = new QHBoxLayout();
        buttons->setContentsMargins(0, 0, 0, 0);
        buttons->setSpacing(8);
        buttons->addStretch(1);
        auto *cancelButton = new AccentButton(QStringLiteral("取消"),
                                              Icons::Type::Close, m_card);
        cancelButton->setVariant(AccentButton::Variant::Ghost);
        cancelButton->setCompact(true);
        connect(cancelButton, &QAbstractButton::clicked, this, &QDialog::reject);
        buttons->addWidget(cancelButton);
        auto *confirmButton = new AccentButton(QStringLiteral("确定"),
                                               Icons::Type::Check, m_card);
        confirmButton->setVariant(AccentButton::Variant::Primary);
        confirmButton->setCompact(true);
        buttons->addWidget(confirmButton);
        contentLayout->addLayout(buttons);

        connect(confirmButton, &QAbstractButton::clicked, this,
                [this]() { tryAccept(); });
        connect(m_title, &QLineEdit::returnPressed, this,
                [this]() { tryAccept(); });
        connect(m_date, &QLineEdit::returnPressed, this,
                [this]() { tryAccept(); });
        QTimer::singleShot(0, m_title, [this]() {
            if (m_title->text().isEmpty()) {
                m_title->setFocus();
            } else {
                m_date->setFocus();
                m_date->selectAll();
            }
        });
    }

    QString title() const { return m_titleText; }
    QDate date() const { return m_dateValue; }

private:
    void tryAccept()
    {
        QString text = m_date->text().trimmed();
        text.replace(QLatin1Char('/'), QLatin1Char('-'));
        text.replace(QLatin1Char('.'), QLatin1Char('-'));
        const QDate date = QDate::fromString(text, QStringLiteral("yyyy-MM-dd"));
        if (!date.isValid()) {
            m_error->setText(QStringLiteral("日期格式不正确，请输入 2027-12-31 这样的日期。"));
            return;
        }
        m_titleText = m_title->text().trimmed();
        m_dateValue = date;
        accept();
    }

    ModernLineEdit *m_title = nullptr;
    ModernLineEdit *m_date = nullptr;
    QLabel *m_error = nullptr;
    QString m_titleText;
    QDate m_dateValue;
};

using NotifyFn = std::function<void(const QString &)>;

} // namespace

struct HomeWidgetBoard::Private : public QObject
{
    explicit Private(HomeWidgetBoard *board)
        : QObject(board)
        , q(board)
    {
    }

    HomeWidgetBoard *q = nullptr;
    WidgetCanvas *canvas = nullptr;
    QLabel *emptyLabel = nullptr;
    QVector<WidgetCard *> cards;
    QTimer *tickTimer = nullptr;
    QTimer *weatherTimer = nullptr;
    QTimer *gameTimer = nullptr;
    QTimer *pingTimer = nullptr;
    QTimer *saveDebounce = nullptr;
    QNetworkAccessManager *network = nullptr;
    QHash<WidgetCard *, QPointer<QNetworkReply>> weatherReplies;
    QHash<WidgetCard *, qint64> weatherUpdatedAt;

    QString gameDirectory;
    QString versionName;
    bool scanningGame = false;
    int gameScanGeneration = 0;

    bool hasCpuPrev = false;
    quint64 prevIdle = 0;
    quint64 prevKernel = 0;
    quint64 prevUser = 0;
    double cpuPercent = -1.0;
    quint64 memUsed = 0;
    quint64 memTotal = 0;
    quint64 swapUsed = 0;
    quint64 swapTotal = 0;
    double cpuFreqGhz = -1.0;

    QElapsedTimer netClock;
    quint64 netPrevIn = 0;
    quint64 netPrevOut = 0;
    bool hasNetPrev = false;
    double netInRate = -1.0;
    double netOutRate = -1.0;
    qint64 uptimeSeconds = 0;
    bool hasBattery = false;
    bool acOnline = false;
    bool batteryCharging = false;
    int batteryPercent = -1;
    double diskPercent = -1.0;
    quint64 diskUsed = 0;
    quint64 diskTotal = 0;
    QString diskName;
    bool pingInProgress = false;
    int pingMs = -1;

    WidgetCard *activeCard = nullptr;
    bool dragMode = false;
    bool resizeMode = false;
    bool resizeHorizontal = false;
    bool resizeVertical = false;
    QPoint pressGlobal;
    int origX = 0;
    int origY = 0;
    int origW = 0;
    int origH = 0;

    void init();
    void installToolbar(QLayout *root);
    WidgetCard *createCard(const QString &type, int x, int y, int w, int h,
                           const QJsonObject &config);
    void setupCard(WidgetCard *card);
    void loadLayout();
    void createDefaultLayout();
    void saveLayout();
    void relayout();
    void updateEmptyState();
    void addWidgetInteractive();
    void removeCard(WidgetCard *card);
    void resetLayout();
    bool collides(WidgetCard *self, int x, int y, int w, int h) const;
    QPoint findFreeSlot(int w, int h) const;
    void tick();
    void tickTimerCard(WidgetCard *card);
    void setTimerMode(WidgetCard *card, bool countUp);
    void openTimerSettings(WidgetCard *card);
    void updateTimerCard(WidgetCard *card);
    void openCountdownSettings(WidgetCard *card);
    void updateCountdownCard(WidgetCard *card);
    void updateYearProgressCard(WidgetCard *card);
    void refreshPing();
    void applyPingResult(int milliseconds);
    void scheduleSave();
    void refreshSystemSnapshot();
    void updateSystemCards();
    void refreshGameStats();
    void applyGameStats(const GameStats &stats);
    void refreshWeatherCards(bool force);
    void requestWeather(WidgetCard *card);
    void updateWeatherCard(WidgetCard *card);
    void chooseWeatherPlace(WidgetCard *card);
    bool eventFilter(QObject *watched, QEvent *event) override;
};

void HomeWidgetBoard::Private::init()
{
    q->setAttribute(Qt::WA_NoSystemBackground);
    q->setAutoFillBackground(false);

    auto *root = new QVBoxLayout(q);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(10);
    installToolbar(root);

    canvas = new WidgetCanvas(q);
    canvas->installEventFilter(this);
    root->addWidget(canvas, 1);

    emptyLabel = new QLabel(QStringLiteral(
        "还没有小组件\n点击右上角「添加组件」开始布置你的面板"), canvas);
    emptyLabel->setAlignment(Qt::AlignCenter);
    emptyLabel->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    emptyLabel->setStyleSheet(QStringLiteral(
        "QLabel { color: rgba(164, 177, 185, 140); font-size: 14px;"
        " background: transparent; line-height: 1.7; }"));

    network = new QNetworkAccessManager(q);

    tickTimer = new QTimer(q);
    tickTimer->setInterval(1000);
    QObject::connect(tickTimer, &QTimer::timeout, q, [this]() { tick(); });

    weatherTimer = new QTimer(q);
    weatherTimer->setInterval(10 * 60 * 1000);
    QObject::connect(weatherTimer, &QTimer::timeout, q, [this]() {
        refreshWeatherCards(false);
    });

    gameTimer = new QTimer(q);
    gameTimer->setInterval(30 * 1000);
    QObject::connect(gameTimer, &QTimer::timeout, q, [this]() {
        if (q->isVisible()) {
            refreshGameStats();
        }
    });

    pingTimer = new QTimer(q);
    pingTimer->setInterval(10 * 1000);
    QObject::connect(pingTimer, &QTimer::timeout, q, [this]() { refreshPing(); });

    saveDebounce = new QTimer(q);
    saveDebounce->setSingleShot(true);
    saveDebounce->setInterval(700);
    QObject::connect(saveDebounce, &QTimer::timeout, q, [this]() { saveLayout(); });

    loadLayout();
    tick();
    updateEmptyState();
}

void HomeWidgetBoard::Private::installToolbar(QLayout *root)
{
    auto *bar = new QHBoxLayout();
    bar->setContentsMargins(0, 0, 0, 0);
    bar->setSpacing(8);

    bar->addWidget(Theme::label(QStringLiteral("小组件"), 15, QFont::DemiBold,
                                Theme::TextPrimary, q));
    auto *hint = Theme::label(QStringLiteral("拖动卡片移动，右下角缩放"), 12,
                              QFont::Normal, Theme::TextMuted, q);
    bar->addWidget(hint);
    bar->addStretch(1);

    auto *resetButton = new AccentButton(QStringLiteral("恢复默认"),
                                         Icons::Type::Refresh, q);
    resetButton->setVariant(AccentButton::Variant::Ghost);
    resetButton->setCompact(true);
    resetButton->setFixedHeight(30);
    QObject::connect(resetButton, &QAbstractButton::clicked, q,
                     [this]() { resetLayout(); });
    bar->addWidget(resetButton);

    auto *addButton = new AccentButton(QStringLiteral("添加组件"),
                                       Icons::Type::Grid, q);
    addButton->setVariant(AccentButton::Variant::Primary);
    addButton->setCompact(true);
    addButton->setFixedHeight(30);
    QObject::connect(addButton, &QAbstractButton::clicked, q,
                     [this]() { addWidgetInteractive(); });
    bar->addWidget(addButton);

    root->addItem(bar);
}

WidgetCard *HomeWidgetBoard::Private::createCard(const QString &type,
                                                 int x, int y, int w, int h,
                                                 const QJsonObject &config)
{
    const WidgetTypeInfo *info = findWidgetType(type);
    if (!info) {
        return nullptr;
    }
    auto *card = new WidgetCard(*info, config, canvas);
    card->gridX = x;
    card->gridY = y;
    card->gridW = w;
    card->gridH = h;
    setupCard(card);
    card->updateScale();
    card->installEventFilter(this);
    QObject::connect(card->removeButton, &QToolButton::clicked, q,
                     [this, card]() { removeCard(card); });
    cards.append(card);
    card->show();
    card->raise();
    card->setGeometry(cellRectFor(canvas->size(), x, y, w, h).toRect());
    updateEmptyState();
    return card;
}

void HomeWidgetBoard::Private::setupCard(WidgetCard *card)
{
    auto *body = card->body;

    const auto addValue = [&](int px, bool mono = false) -> QLabel * {
        auto *label = Theme::label(QString(), px, QFont::DemiBold,
                                   Theme::TextPrimary, card);
        if (mono) {
            QFont font(QStringLiteral("Cascadia Mono"));
            font.setStyleHint(QFont::Monospace);
            font.setPixelSize(px);
            font.setWeight(QFont::DemiBold);
            label->setFont(font);
        }
        label->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        label->setMinimumWidth(0);
        body->addWidget(label);
        card->valueLabel = label;
        card->valueBasePx = px;
        return label;
    };
    const auto addSub = [&]() -> QLabel * {
        auto *label = Theme::label(QString(), 12, QFont::Normal,
                                   Theme::TextSecondary, card);
        label->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        label->setMinimumWidth(0);
        body->addWidget(label);
        card->subLabel = label;
        card->subBasePx = 12;
        return label;
    };
    const auto addDetail = [&]() -> QLabel * {
        auto *label = Theme::label(QString(), 11, QFont::Normal,
                                   Theme::TextMuted, card);
        label->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        label->setMinimumWidth(0);
        body->addWidget(label);
        card->detailLabel = label;
        card->detailBasePx = 11;
        return label;
    };

    if (card->type == QStringLiteral("cpu")
        || card->type == QStringLiteral("memory")
        || card->type == QStringLiteral("swap")) {
        addValue(24, card->type == QStringLiteral("cpu"));
        addSub();
        body->addStretch(1);
        card->meter = new MeterBar(card);
        card->meter->setColor(card->accent);
        body->addWidget(card->meter);
        return;
    }

    if (card->type == QStringLiteral("cpuFreq")) {
        addValue(22, true);
        addSub();
        body->addStretch(1);
        return;
    }

    if (card->type == QStringLiteral("netSpeed")) {
        addValue(18, false);
        addSub();
        body->addStretch(1);
        return;
    }

    if (card->type == QStringLiteral("disk")) {
        addValue(24, false);
        addSub();
        body->addStretch(1);
        card->meter = new MeterBar(card);
        card->meter->setColor(card->accent);
        body->addWidget(card->meter);
        return;
    }

    if (card->type == QStringLiteral("uptime")) {
        addValue(20, false);
        addSub();
        body->addStretch(1);
        return;
    }

    if (card->type == QStringLiteral("power")) {
        addValue(20, false);
        addSub();
        body->addStretch(1);
        card->meter = new MeterBar(card);
        card->meter->setColor(card->accent);
        body->addWidget(card->meter);
        return;
    }

    if (card->type == QStringLiteral("ping")) {
        addValue(23, true);
        addSub();
        body->addStretch(1);
        return;
    }

    if (card->type == QStringLiteral("yearProgress")) {
        addValue(24, false);
        addSub();
        body->addStretch(1);
        card->meter = new MeterBar(card);
        card->meter->setColor(card->accent);
        body->addWidget(card->meter);
        return;
    }

    if (card->type == QStringLiteral("countdownDays")) {
        addValue(24, false);
        addSub();
        body->addStretch(1);
        auto *button = new QPushButton(card);
        button->setCursor(Qt::PointingHandCursor);
        button->setFocusPolicy(Qt::NoFocus);
        button->setFixedHeight(20);
        button->setFont(Theme::font(11));
        button->setStyleSheet(QStringLiteral(
            "QPushButton { background: transparent; border: none; padding: 0;"
            " color: #8FA8FF; text-align: left; }"
            "QPushButton:hover { color: #B9CBFF; }"));
        card->actionButton = button;
        body->addWidget(button, 0, Qt::AlignLeft);
        QObject::connect(button, &QPushButton::clicked, q,
                         [this, card]() { openCountdownSettings(card); });
        updateCountdownCard(card);
        return;
    }

    if (card->type == QStringLiteral("notes")) {
        auto *edit = new QPlainTextEdit(card);
        edit->setFrameShape(QFrame::NoFrame);
        edit->setStyleSheet(QStringLiteral(
            "QPlainTextEdit { background: transparent; border: none; padding: 0;"
            " color: #A4B1B9; selection-background-color: rgba(110, 231, 183, 60); }"
            "QScrollBar:vertical { width: 5px; background: transparent; margin: 0; }"
            "QScrollBar::handle:vertical { background: rgba(255, 255, 255, 26);"
            " border-radius: 2px; min-height: 16px; }"
            "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }"));
        edit->setFont(Theme::font(12));
        edit->setPlaceholderText(QStringLiteral("写点什么…内容会自动保存"));
        edit->setPlainText(card->config.value(QStringLiteral("text")).toString());
        card->notesEdit = edit;
        body->addWidget(edit, 1);
        QObject::connect(edit, &QPlainTextEdit::textChanged, q, [this, card]() {
            if (card->notesEdit) {
                card->config.insert(QStringLiteral("text"),
                                    card->notesEdit->toPlainText());
                scheduleSave();
            }
        });
        return;
    }

    if (card->type == QStringLiteral("clock")) {
        body->addStretch(1);
        addValue(26, true);
        addSub();
        body->addStretch(1);
        return;
    }

    if (card->type == QStringLiteral("weather")) {
        addValue(24, false);
        addSub();
        addDetail();
        body->addStretch(1);
        auto *button = new QPushButton(card);
        button->setCursor(Qt::PointingHandCursor);
        button->setFocusPolicy(Qt::NoFocus);
        button->setFixedHeight(20);
        button->setFont(Theme::font(11));
        button->setStyleSheet(QStringLiteral(
            "QPushButton { background: transparent; border: none; padding: 0;"
            " color: #8FA8FF; text-align: left; }"
            "QPushButton:hover { color: #B9CBFF; }"));
        card->actionButton = button;
        body->addWidget(button, 0, Qt::AlignLeft);
        QObject::connect(button, &QPushButton::clicked, q,
                         [this, card]() { chooseWeatherPlace(card); });
        updateWeatherCard(card);
        return;
    }

    if (card->type == QStringLiteral("timer")) {
        int totalSeconds = 25 * 60;
        if (card->config.contains(QStringLiteral("seconds"))) {
            totalSeconds = card->config.value(QStringLiteral("seconds")).toInt(25 * 60);
        } else if (card->config.contains(QStringLiteral("minutes"))) {
            totalSeconds = card->config.value(QStringLiteral("minutes")).toInt(25) * 60;
        }
        totalSeconds = qBound(1, totalSeconds, 99 * 3600 + 59 * 60 + 59);
        card->timerTotalSeconds = totalSeconds;
        card->timerCountUp = card->config.value(QStringLiteral("countUp")).toBool(false);
        card->timerRemainingSeconds = card->timerCountUp ? 0 : totalSeconds;
        card->timerRunning = false;

        addValue(24, true);

        auto *modeRow = new QHBoxLayout();
        modeRow->setContentsMargins(0, 3, 0, 0);
        modeRow->setSpacing(4);
        card->timerModeDown = makeMiniButton(QStringLiteral("倒计时"), card, false);
        card->timerModeUp = makeMiniButton(QStringLiteral("正计时"), card, false);
        card->timerSet = makeMiniButton(QStringLiteral("设定"), card, false);
        modeRow->addWidget(card->timerModeDown);
        modeRow->addWidget(card->timerModeUp);
        modeRow->addStretch(1);
        modeRow->addWidget(card->timerSet);
        body->addLayout(modeRow);

        auto *actionRow = new QHBoxLayout();
        actionRow->setContentsMargins(0, 3, 0, 0);
        actionRow->setSpacing(4);
        auto *resetButton = makeMiniButton(QStringLiteral("↺"), card, false, 22);
        resetButton->setToolTip(QStringLiteral("重置"));
        card->timerToggle = makeMiniButton(QStringLiteral("开始"), card, true);
        card->timerToggle->setMinimumWidth(56);
        card->scaledButtons << card->timerModeDown << card->timerModeUp
                            << card->timerSet << resetButton << card->timerToggle;
        actionRow->addWidget(resetButton);
        actionRow->addStretch(1);
        actionRow->addWidget(card->timerToggle);
        body->addLayout(actionRow);

        QObject::connect(card->timerModeDown, &QPushButton::clicked, q,
                         [this, card]() { setTimerMode(card, false); });
        QObject::connect(card->timerModeUp, &QPushButton::clicked, q,
                         [this, card]() { setTimerMode(card, true); });
        QObject::connect(card->timerSet, &QPushButton::clicked, q,
                         [this, card]() { openTimerSettings(card); });
        QObject::connect(resetButton, &QPushButton::clicked, q,
                         [this, card]() {
            card->timerRunning = false;
            card->timerRemainingSeconds = card->timerCountUp
                ? 0 : card->timerTotalSeconds;
            updateTimerCard(card);
        });
        QObject::connect(card->timerToggle, &QPushButton::clicked, q,
                         [this, card]() {
            if (!card->timerCountUp && !card->timerRunning
                && card->timerRemainingSeconds <= 0) {
                card->timerRemainingSeconds = card->timerTotalSeconds;
            }
            card->timerRunning = !card->timerRunning;
            updateTimerCard(card);
        });
        updateTimerCard(card);
        return;
    }

    // Game related widgets (saveSize / saveAge / junkSize)
    addValue(21, true);
    addSub();
    body->addStretch(1);
    card->valueLabel->setText(QStringLiteral("—"));
    if (card->type == QStringLiteral("saveSize")
        || card->type == QStringLiteral("saveAge")
        || card->type == QStringLiteral("latestSave")) {
        card->subLabel->setText(QStringLiteral("正在扫描…"));
    } else {
        card->subLabel->setText(QStringLiteral("logs / crash-reports"));
    }
}

void HomeWidgetBoard::Private::setTimerMode(WidgetCard *card, bool countUp)
{
    if (!card || card->timerCountUp == countUp) {
        return;
    }
    card->timerRunning = false;
    card->timerCountUp = countUp;
    card->timerRemainingSeconds = countUp ? 0 : card->timerTotalSeconds;
    card->config.insert(QStringLiteral("countUp"), countUp);
    updateTimerCard(card);
    saveLayout();
}

void HomeWidgetBoard::Private::openTimerSettings(WidgetCard *card)
{
    if (!card || card->timerRunning || card->timerCountUp) {
        return;
    }
    TimerSetDialog dialog(q->window() ? q->window() : q, card->timerTotalSeconds);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    card->timerTotalSeconds = dialog.seconds();
    card->timerRemainingSeconds = card->timerTotalSeconds;
    card->timerRunning = false;
    card->config.insert(QStringLiteral("seconds"), card->timerTotalSeconds);
    card->config.remove(QStringLiteral("minutes"));
    updateTimerCard(card);
    saveLayout();
}

void HomeWidgetBoard::Private::updateTimerCard(WidgetCard *card)
{
    if (!card || !card->valueLabel) {
        return;
    }
    const int value = qMax(0, card->timerRemainingSeconds);
    const bool showHours = card->timerCountUp ? value >= 3600
                                              : card->timerTotalSeconds >= 3600;
    card->valueLabel->setText(formatClock(value, showHours));

    if (card->timerToggle) {
        const bool finished = !card->timerCountUp && value <= 0;
        card->timerToggle->setText(card->timerRunning
                                       ? QStringLiteral("暂停")
                                       : finished ? QStringLiteral("重来")
                                                  : QStringLiteral("开始"));
    }

    const auto modeStyle = [](bool active) {
        return active
            ? QStringLiteral(
                  "QPushButton { background: rgba(110, 231, 183, 24);"
                  " border: 1px solid rgba(110, 231, 183, 70); border-radius: 7px;"
                  " color: #A7F3D0; font-size: 11px; font-weight: 600; padding: 0 8px; }")
            : QStringLiteral(
                  "QPushButton { background: rgba(255, 255, 255, 6);"
                  " border: 1px solid rgba(255, 255, 255, 14); border-radius: 7px;"
                  " color: #8493A0; font-size: 11px; padding: 0 8px; }"
                  "QPushButton:hover { background: rgba(255, 255, 255, 12); color: #A4B1B9; }");
    };
    if (card->timerModeDown && card->timerModeUp) {
        card->timerModeDown->setStyleSheet(modeStyle(!card->timerCountUp));
        card->timerModeUp->setStyleSheet(modeStyle(card->timerCountUp));
    }
    if (card->timerSet) {
        card->timerSet->setEnabled(!card->timerCountUp && !card->timerRunning);
        card->timerSet->setToolTip(
            card->timerCountUp
                ? QStringLiteral("正计时无需设定时长")
                : card->timerRunning ? QStringLiteral("请先暂停计时")
                                     : QStringLiteral("输入倒计时时长"));
    }
}

void HomeWidgetBoard::Private::tickTimerCard(WidgetCard *card)
{
    if (!card || !card->timerRunning) {
        return;
    }
    if (card->timerCountUp) {
        ++card->timerRemainingSeconds;
    } else {
        if (card->timerRemainingSeconds > 0) {
            --card->timerRemainingSeconds;
        }
        if (card->timerRemainingSeconds <= 0) {
            card->timerRemainingSeconds = 0;
            card->timerRunning = false;
            QApplication::beep();
            emit q->notifyRequested(QStringLiteral("计时结束"));
        }
    }
    updateTimerCard(card);
}

void HomeWidgetBoard::Private::openCountdownSettings(WidgetCard *card)
{
    if (!card) {
        return;
    }
    const QString title = card->config.value(QStringLiteral("title")).toString();
    const QDate date = QDate::fromString(card->config.value(QStringLiteral("date")).toString(),
                                          QStringLiteral("yyyy-MM-dd"));
    CountdownDialog dialog(q->window() ? q->window() : q, title, date);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    card->config.insert(QStringLiteral("title"), dialog.title());
    card->config.insert(QStringLiteral("date"),
                        dialog.date().toString(QStringLiteral("yyyy-MM-dd")));
    updateCountdownCard(card);
    saveLayout();
}

void HomeWidgetBoard::Private::updateCountdownCard(WidgetCard *card)
{
    if (!card || !card->valueLabel) {
        return;
    }
    const QDate target = QDate::fromString(
        card->config.value(QStringLiteral("date")).toString(),
        QStringLiteral("yyyy-MM-dd"));
    const QString title = card->config.value(QStringLiteral("title")).toString();
    if (!target.isValid()) {
        card->valueLabel->setText(QStringLiteral("—"));
        card->subLabel->setText(QStringLiteral("未设置日期"));
        if (card->actionButton) {
            card->actionButton->setText(QStringLiteral("设置日期"));
        }
        return;
    }
    const qint64 days = QDate::currentDate().daysTo(target);
    const QString label = title.isEmpty() ? target.toString(QStringLiteral("yyyy-MM-dd"))
                                          : title;
    if (days > 0) {
        card->valueLabel->setText(QStringLiteral("%1 天").arg(days));
        card->subLabel->setText(QStringLiteral("还有 · %1").arg(label));
    } else if (days < 0) {
        card->valueLabel->setText(QStringLiteral("%1 天").arg(-days));
        card->subLabel->setText(QStringLiteral("已过 · %1").arg(label));
    } else {
        card->valueLabel->setText(QStringLiteral("就是今天"));
        card->subLabel->setText(label);
    }
    card->subLabel->setToolTip(target.toString(QStringLiteral("yyyy年M月d日")));
    if (card->actionButton) {
        card->actionButton->setText(title.isEmpty() ? QStringLiteral("设置日期")
                                                    : QStringLiteral("修改"));
    }
}

void HomeWidgetBoard::Private::updateYearProgressCard(WidgetCard *card)
{
    if (!card || !card->valueLabel) {
        return;
    }
    const QDate today = QDate::currentDate();
    const int dayOfYear = today.dayOfYear();
    const int daysInYear = qMax(1, today.daysInYear());
    const double percent = 100.0 * double(dayOfYear) / double(daysInYear);
    card->valueLabel->setText(QStringLiteral("%1%").arg(qRound(percent)));
    card->subLabel->setText(
        QStringLiteral("第 %1 天 / 共 %2 天").arg(dayOfYear).arg(daysInYear));
    if (card->meter) {
        card->meter->setValue(percent / 100.0);
        card->meter->setColor(card->accent);
    }
}

void HomeWidgetBoard::Private::applyPingResult(int milliseconds)
{
    pingInProgress = false;
    pingMs = milliseconds;
    for (WidgetCard *card : cards) {
        if (card->type != QStringLiteral("ping") || !card->valueLabel) {
            continue;
        }
        if (milliseconds >= 0) {
            card->valueLabel->setText(QStringLiteral("%1 ms").arg(milliseconds));
            card->valueLabel->setStyleSheet(
                QStringLiteral("color: %1; background: transparent;")
                    .arg(Theme::TextPrimary.name()));
        } else {
            card->valueLabel->setText(QStringLiteral("超时"));
            card->valueLabel->setStyleSheet(
                QStringLiteral("color: %1; background: transparent;")
                    .arg(Theme::Danger.name()));
        }
        card->subLabel->setText(QStringLiteral("223.5.5.5"));
    }
}

void HomeWidgetBoard::Private::refreshPing()
{
    if (pingInProgress) {
        return;
    }
    bool hasPingCard = false;
    for (WidgetCard *card : cards) {
        if (card->type == QStringLiteral("ping")) {
            hasPingCard = true;
            break;
        }
    }
    if (!hasPingCard) {
        return;
    }
    pingInProgress = true;
    auto *process = new QProcess(q);
    process->setProcessChannelMode(QProcess::MergedChannels);
    QObject::connect(process,
                     QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
                     q, [this, process](int, QProcess::ExitStatus) {
        const QString output = QString::fromLocal8Bit(process->readAll());
        process->deleteLater();
        static const QRegularExpression pattern(
            QStringLiteral("(?:time|时间)\\s*[=<]\\s*(\\d+)\\s*ms"),
            QRegularExpression::CaseInsensitiveOption);
        const QRegularExpressionMatch match = pattern.match(output);
        applyPingResult(match.hasMatch() ? match.captured(1).toInt() : -1);
    });
    QObject::connect(process, &QProcess::errorOccurred, q,
                     [this, process](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            process->deleteLater();
            applyPingResult(-1);
        }
    });
#ifdef Q_OS_WIN
    process->start(QStringLiteral("ping"),
                   {QStringLiteral("-n"), QStringLiteral("1"),
                    QStringLiteral("-w"), QStringLiteral("1200"),
                    QStringLiteral("223.5.5.5")});
#else
    process->start(QStringLiteral("ping"),
                   {QStringLiteral("-c"), QStringLiteral("1"),
                    QStringLiteral("-W"), QStringLiteral("1"),
                    QStringLiteral("223.5.5.5")});
#endif
    QTimer::singleShot(4000, process, [process]() {
        if (process->state() != QProcess::NotRunning) {
            process->kill();
        }
    });
}

void HomeWidgetBoard::Private::scheduleSave()
{
    if (saveDebounce) {
        saveDebounce->start();
    }
}

void HomeWidgetBoard::Private::refreshSystemSnapshot()
{
#ifdef Q_OS_WIN
    FILETIME idleTime{};
    FILETIME kernelTime{};
    FILETIME userTime{};
    if (GetSystemTimes(&idleTime, &kernelTime, &userTime)) {
        const auto toU64 = [](const FILETIME &ft) -> quint64 {
            ULARGE_INTEGER value{};
            value.LowPart = ft.dwLowDateTime;
            value.HighPart = ft.dwHighDateTime;
            return value.QuadPart;
        };
        const quint64 idle = toU64(idleTime);
        const quint64 kernel = toU64(kernelTime);
        const quint64 user = toU64(userTime);
        if (hasCpuPrev) {
            const quint64 dIdle = idle - prevIdle;
            const quint64 dKernel = kernel - prevKernel;
            const quint64 dUser = user - prevUser;
            const quint64 total = dKernel + dUser;
            if (total > 0) {
                cpuPercent = qBound(0.0, 100.0 * (1.0 - double(dIdle) / double(total)),
                                    100.0);
            }
        }
        prevIdle = idle;
        prevKernel = kernel;
        prevUser = user;
        hasCpuPrev = true;
    }
    MEMORYSTATUSEX memory{};
    memory.dwLength = sizeof(memory);
    if (GlobalMemoryStatusEx(&memory)) {
        memTotal = quint64(memory.ullTotalPhys);
        memUsed = memTotal > memory.ullAvailPhys
            ? memTotal - quint64(memory.ullAvailPhys) : 0;
        swapTotal = quint64(memory.ullTotalPageFile);
        swapUsed = swapTotal > memory.ullAvailPageFile
            ? swapTotal - quint64(memory.ullAvailPageFile) : 0;
    }
    if (cpuFreqGhz < 0.0) {
        QSettings registry(
            QStringLiteral("HKEY_LOCAL_MACHINE\\HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0"),
            QSettings::NativeFormat);
        const double mhz = registry.value(QStringLiteral("~MHz")).toDouble();
        if (mhz > 100.0) {
            cpuFreqGhz = mhz / 1000.0;
        }
    }

    PMIB_IF_TABLE2 table = nullptr;
    if (GetIfTable2(&table) == NO_ERROR && table) {
        quint64 inOctets = 0;
        quint64 outOctets = 0;
        for (ULONG i = 0; i < table->NumEntries; ++i) {
            const MIB_IF_ROW2 &row = table->Table[i];
            if (row.Type == IF_TYPE_SOFTWARE_LOOPBACK) {
                continue;
            }
            if (row.OperStatus != IfOperStatusUp) {
                continue;
            }
            inOctets += row.InOctets;
            outOctets += row.OutOctets;
        }
        FreeMibTable(table);
        if (hasNetPrev) {
            const double elapsed = netClock.isValid()
                ? qMax(0.25, netClock.elapsed() / 1000.0) : 1.0;
            const quint64 deltaIn = inOctets >= netPrevIn ? inOctets - netPrevIn : 0;
            const quint64 deltaOut = outOctets >= netPrevOut ? outOctets - netPrevOut : 0;
            netInRate = double(deltaIn) / elapsed;
            netOutRate = double(deltaOut) / elapsed;
        }
        netPrevIn = inOctets;
        netPrevOut = outOctets;
        hasNetPrev = true;
        netClock.restart();
    }

    SYSTEM_POWER_STATUS powerStatus{};
    if (GetSystemPowerStatus(&powerStatus)) {
        acOnline = powerStatus.ACLineStatus == 1;
        const bool noBattery = (powerStatus.BatteryFlag & 128) != 0
            || powerStatus.BatteryLifePercent == 255;
        hasBattery = !noBattery;
        batteryPercent = hasBattery ? int(powerStatus.BatteryLifePercent) : -1;
        batteryCharging = (powerStatus.BatteryFlag & 8) != 0;
    }
    uptimeSeconds = qint64(GetTickCount64() / 1000ULL);
#else
    cpuPercent = -1.0;
#endif
}

void HomeWidgetBoard::Private::updateSystemCards()
{
    bool needed = false;
    bool needDisk = false;
    for (WidgetCard *card : cards) {
        if (card->type == QStringLiteral("cpu")
            || card->type == QStringLiteral("memory")
            || card->type == QStringLiteral("swap")
            || card->type == QStringLiteral("cpuFreq")
            || card->type == QStringLiteral("netSpeed")
            || card->type == QStringLiteral("disk")
            || card->type == QStringLiteral("uptime")
            || card->type == QStringLiteral("power")) {
            needed = true;
        }
        if (card->type == QStringLiteral("disk")) {
            needDisk = true;
        }
        if (needed && needDisk) {
            break;
        }
    }
    if (!needed) {
        return;
    }
    refreshSystemSnapshot();
    if (needDisk) {
        const QStorageInfo storage = QStorageInfo::root();
        diskTotal = storage.isValid() ? quint64(qMax<qint64>(0, storage.bytesTotal())) : 0;
        const quint64 available = storage.isValid()
            ? quint64(qMax<qint64>(0, storage.bytesAvailable())) : 0;
        diskUsed = diskTotal > available ? diskTotal - available : 0;
        diskPercent = diskTotal > 0 ? 100.0 * double(diskUsed) / double(diskTotal) : -1.0;
        diskName = storage.rootPath();
    }
    for (WidgetCard *card : cards) {
        if (card->type == QStringLiteral("cpu")) {
            if (cpuPercent < 0.0 || !card->valueLabel) {
                card->valueLabel->setText(QStringLiteral("—"));
                card->subLabel->setText(QStringLiteral("暂不可用"));
                if (card->meter) {
                    card->meter->setValue(0.0);
                }
            } else {
                card->valueLabel->setText(
                    QStringLiteral("%1%").arg(qRound(cpuPercent)));
                card->subLabel->setText(QStringLiteral("处理器占用"));
                if (card->meter) {
                    card->meter->setValue(cpuPercent / 100.0);
                    card->meter->setColor(colorForPercent(cpuPercent));
                }
            }
        } else if (card->type == QStringLiteral("memory")) {
            if (memTotal == 0 || !card->valueLabel) {
                card->valueLabel->setText(QStringLiteral("—"));
                card->subLabel->setText(QStringLiteral("暂不可用"));
                if (card->meter) {
                    card->meter->setValue(0.0);
                }
            } else {
                const double percent = 100.0 * double(memUsed) / double(memTotal);
                card->valueLabel->setText(
                    QStringLiteral("%1%").arg(qRound(percent)));
                card->subLabel->setText(
                    QStringLiteral("%1 / %2")
                        .arg(formatGigabytes(memUsed), formatGigabytes(memTotal)));
                if (card->meter) {
                    card->meter->setValue(percent / 100.0);
                    card->meter->setColor(colorForPercent(percent));
                }
            }
        } else if (card->type == QStringLiteral("swap")) {
            if (swapTotal == 0 || !card->valueLabel) {
                card->valueLabel->setText(QStringLiteral("—"));
                card->subLabel->setText(QStringLiteral("无交换空间"));
                if (card->meter) {
                    card->meter->setValue(0.0);
                }
            } else {
                const double percent = 100.0 * double(swapUsed) / double(swapTotal);
                card->valueLabel->setText(
                    QStringLiteral("%1%").arg(qRound(percent)));
                card->subLabel->setText(
                    QStringLiteral("%1 / %2")
                        .arg(formatGigabytes(swapUsed), formatGigabytes(swapTotal)));
                if (card->meter) {
                    card->meter->setValue(percent / 100.0);
                    card->meter->setColor(colorForPercent(percent));
                }
            }
        } else if (card->type == QStringLiteral("cpuFreq")) {
            if (cpuFreqGhz > 0.0) {
                card->valueLabel->setText(
                    QStringLiteral("%1 GHz").arg(cpuFreqGhz, 0, 'f', 2));
            } else {
                card->valueLabel->setText(QStringLiteral("—"));
            }
            card->subLabel->setText(
                QStringLiteral("%1 线程 · 基础频率").arg(QThread::idealThreadCount()));
        } else if (card->type == QStringLiteral("netSpeed")) {
            card->valueLabel->setText(
                QStringLiteral("↓ %1").arg(formatByteRate(netInRate)));
            card->subLabel->setText(
                QStringLiteral("↑ %1").arg(formatByteRate(netOutRate)));
            card->subLabel->setToolTip(QStringLiteral("实时网络速率（约每秒刷新）"));
        } else if (card->type == QStringLiteral("disk")) {
            if (diskTotal == 0) {
                card->valueLabel->setText(QStringLiteral("—"));
                card->subLabel->setText(QStringLiteral("无法读取磁盘"));
                if (card->meter) {
                    card->meter->setValue(0.0);
                }
            } else {
                card->valueLabel->setText(
                    QStringLiteral("%1%").arg(qRound(diskPercent)));
                card->subLabel->setText(
                    QStringLiteral("%1 / %2")
                        .arg(formatGigabytes(diskUsed), formatGigabytes(diskTotal)));
                card->valueLabel->setToolTip(
                    QStringLiteral("系统盘 %1").arg(diskName));
                if (card->meter) {
                    card->meter->setValue(diskPercent / 100.0);
                    card->meter->setColor(colorForPercent(diskPercent));
                }
            }
        } else if (card->type == QStringLiteral("uptime")) {
            if (uptimeSeconds <= 0) {
                card->valueLabel->setText(QStringLiteral("—"));
                card->subLabel->setText(QStringLiteral("暂不可用"));
            } else {
                card->valueLabel->setText(formatUptime(uptimeSeconds));
                const QDateTime bootTime = QDateTime::currentDateTime()
                    .addSecs(-uptimeSeconds);
                card->subLabel->setText(
                    QStringLiteral("开机于 %1").arg(
                        bootTime.toString(QStringLiteral("M月d日 HH:mm"))));
            }
        } else if (card->type == QStringLiteral("power")) {
            if (!hasBattery) {
                card->valueLabel->setText(acOnline ? QStringLiteral("接通电源")
                                                   : QStringLiteral("未知"));
                card->subLabel->setText(QStringLiteral("未检测到电池"));
                if (card->meter) {
                    card->meter->setValue(0.0);
                }
            } else {
                card->valueLabel->setText(
                    QStringLiteral("%1%").arg(batteryPercent));
                card->subLabel->setText(
                    batteryCharging ? QStringLiteral("充电中")
                                    : acOnline ? QStringLiteral("已接通电源")
                                               : QStringLiteral("电池供电"));
                if (card->meter) {
                    card->meter->setValue(batteryPercent / 100.0);
                    QColor color = Theme::Accent;
                    if (batteryPercent <= 20) {
                        color = Theme::Danger;
                    } else if (batteryPercent <= 40) {
                        color = Theme::Amber;
                    }
                    card->meter->setColor(color);
                }
            }
        }
    }
}

void HomeWidgetBoard::Private::tick()
{
    const QDateTime now = QDateTime::currentDateTime();
    for (WidgetCard *card : cards) {
        if (card->type == QStringLiteral("clock") && card->valueLabel) {
            card->valueLabel->setText(now.time().toString(QStringLiteral("HH:mm:ss")));
            card->subLabel->setText(
                QLocale(QLocale::Chinese).toString(now.date(),
                                                    QStringLiteral("M月d日 dddd")));
        } else if (card->type == QStringLiteral("timer")) {
            tickTimerCard(card);
        } else if (card->type == QStringLiteral("countdownDays")) {
            updateCountdownCard(card);
        } else if (card->type == QStringLiteral("yearProgress")) {
            updateYearProgressCard(card);
        }
    }
    updateSystemCards();
}

void HomeWidgetBoard::Private::refreshGameStats()
{
    if (scanningGame) {
        return;
    }
    bool hasGameCard = false;
    for (WidgetCard *card : cards) {
        if (card->type == QStringLiteral("saveSize")
            || card->type == QStringLiteral("saveAge")
            || card->type == QStringLiteral("junkSize")) {
            hasGameCard = true;
            break;
        }
    }
    if (!hasGameCard) {
        return;
    }
    if (gameDirectory.trimmed().isEmpty()) {
        applyGameStats(GameStats());
        return;
    }
    scanningGame = true;
    const int generation = ++gameScanGeneration;
    const QString directory = gameDirectory;
    auto *watcher = new QFutureWatcher<GameStats>(q);
    QObject::connect(watcher, &QFutureWatcher<GameStats>::finished, q,
                     [this, watcher, generation]() {
        const GameStats stats = watcher->result();
        watcher->deleteLater();
        if (generation != gameScanGeneration) {
            return;
        }
        scanningGame = false;
        applyGameStats(stats);
    });
    watcher->setFuture(QtConcurrent::run([directory]() {
        return scanGameStats(directory);
    }));
}

void HomeWidgetBoard::Private::applyGameStats(const GameStats &stats)
{
    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    for (WidgetCard *card : cards) {
        if (card->type == QStringLiteral("saveSize")) {
            card->valueLabel->setText(formatBytes(stats.savesBytes));
            card->subLabel->setText(stats.savesCount > 0
                                        ? QStringLiteral("%1 个存档").arg(stats.savesCount)
                                        : QStringLiteral("暂无存档"));
        } else if (card->type == QStringLiteral("saveAge")) {
            if (stats.oldestMs <= 0) {
                card->valueLabel->setText(QStringLiteral("—"));
                card->subLabel->setText(QStringLiteral("暂无存档"));
            } else {
                const qint64 ms = qMax<qint64>(0, nowMs - stats.oldestMs);
                const qint64 days = ms / (24LL * 60 * 60 * 1000);
                if (days < 1) {
                    card->valueLabel->setText(QStringLiteral("不足 1 天"));
                } else {
                    card->valueLabel->setText(QStringLiteral("%1 天").arg(days));
                }
                card->subLabel->setText(
                    QStringLiteral("最早：%1").arg(shortWorldName(stats.oldestWorld)));
            }
        } else if (card->type == QStringLiteral("latestSave")) {
            if (stats.latestMs <= 0 || stats.latestWorld.isEmpty()) {
                card->valueLabel->setText(QStringLiteral("—"));
                card->subLabel->setText(QStringLiteral("暂无存档"));
            } else {
                card->valueLabel->setText(shortWorldName(stats.latestWorld));
                card->subLabel->setText(
                    QStringLiteral("最近修改 · %1")
                        .arg(formatRelativeMs(stats.latestMs, nowMs)));
                card->valueLabel->setToolTip(stats.latestWorld);
            }
        } else if (card->type == QStringLiteral("junkSize")) {
            card->valueLabel->setText(formatBytes(stats.junkBytes));
        }
    }
}

void HomeWidgetBoard::Private::updateWeatherCard(WidgetCard *card)
{
    if (!card || !card->valueLabel) {
        return;
    }
    const QString place = card->config.value(QStringLiteral("place")).toString();
    if (place.isEmpty()) {
        card->valueLabel->setText(QStringLiteral("—"));
        card->subLabel->setText(QStringLiteral("未选择位置"));
        if (card->detailLabel) {
            card->detailLabel->setText(QString());
        }
        if (card->actionButton) {
            card->actionButton->setText(QStringLiteral("选择城市"));
        }
        return;
    }
    if (card->valueLabel->text().isEmpty()
        || card->valueLabel->text() == QStringLiteral("—")) {
        card->valueLabel->setText(QStringLiteral("—°"));
    }
    card->subLabel->setText(place);
    if (card->actionButton) {
        card->actionButton->setText(QStringLiteral("更换城市"));
    }
}

void HomeWidgetBoard::Private::refreshWeatherCards(bool force)
{
    for (WidgetCard *card : cards) {
        if (card->type != QStringLiteral("weather")) {
            continue;
        }
        if (card->config.value(QStringLiteral("place")).toString().isEmpty()) {
            continue;
        }
        if (!force && weatherReplies.value(card)) {
            continue;
        }
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        const qint64 last = weatherUpdatedAt.value(card, 0);
        if (force || last == 0 || now - last > 10 * 60 * 1000) {
            requestWeather(card);
        }
    }
}

void HomeWidgetBoard::Private::requestWeather(WidgetCard *card)
{
    if (!card || !card->config.contains(QStringLiteral("latitude"))
        || !card->config.contains(QStringLiteral("longitude"))) {
        return;
    }
    if (weatherReplies.value(card)) {
        weatherReplies.value(card)->abort();
        weatherReplies.value(card)->deleteLater();
        weatherReplies.remove(card);
    }
    const double latitude = card->config.value(QStringLiteral("latitude")).toDouble();
    const double longitude = card->config.value(QStringLiteral("longitude")).toDouble();
    QUrl url(QStringLiteral("https://api.open-meteo.com/v1/forecast"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("latitude"), QString::number(latitude, 'f', 4));
    query.addQueryItem(QStringLiteral("longitude"), QString::number(longitude, 'f', 4));
    query.addQueryItem(QStringLiteral("current"),
                       QStringLiteral("temperature_2m,relative_humidity_2m,"
                                      "apparent_temperature,weather_code,wind_speed_10m"));
    query.addQueryItem(QStringLiteral("timezone"), QStringLiteral("auto"));
    url.setQuery(query);
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("MysticTurtle/" MYSTIC_TURTLE_VERSION));
    request.setTransferTimeout(10000);

    QNetworkReply *reply = network->get(request);
    weatherReplies.insert(card, reply);
    QPointer<WidgetCard> safeCard(card);
    QObject::connect(reply, &QNetworkReply::finished, q, [this, reply, safeCard]() {
        reply->deleteLater();
        if (!safeCard) {
            return;
        }
        if (weatherReplies.value(safeCard.data()) == reply) {
            weatherReplies.remove(safeCard.data());
        }
        WidgetCard *target = safeCard.data();
        if (reply->error() != QNetworkReply::NoError) {
            if (target->detailLabel) {
                target->detailLabel->setText(QStringLiteral("天气获取失败"));
            }
            return;
        }
        QJsonParseError parseError;
        const QJsonDocument document =
            QJsonDocument::fromJson(reply->readAll(), &parseError);
        if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
            if (target->detailLabel) {
                target->detailLabel->setText(QStringLiteral("天气数据无效"));
            }
            return;
        }
        const QJsonObject current =
            document.object().value(QStringLiteral("current")).toObject();
        if (!current.contains(QStringLiteral("temperature_2m"))) {
            if (target->detailLabel) {
                target->detailLabel->setText(QStringLiteral("天气数据缺失"));
            }
            return;
        }
        const double temperature =
            current.value(QStringLiteral("temperature_2m")).toDouble();
        const int code = current.value(QStringLiteral("weather_code")).toInt();
        const int humidity =
            current.value(QStringLiteral("relative_humidity_2m")).toInt();
        const double wind = current.value(QStringLiteral("wind_speed_10m")).toDouble();
        target->valueLabel->setText(QStringLiteral("%1°").arg(qRound(temperature)));
        const QString place = target->config.value(QStringLiteral("place")).toString();
        target->subLabel->setText(
            place.isEmpty()
                ? weatherText(code)
                : QStringLiteral("%1 · %2").arg(weatherText(code), place));
        if (target->detailLabel) {
            target->detailLabel->setText(
                QStringLiteral("湿度 %1% · 风 %2 m/s")
                    .arg(humidity).arg(wind, 0, 'f', 1));
        }
        weatherUpdatedAt.insert(target, QDateTime::currentMSecsSinceEpoch());
    });
}

void HomeWidgetBoard::Private::chooseWeatherPlace(WidgetCard *card)
{
    WeatherPlace current;
    current.name = card->config.value(QStringLiteral("place")).toString();
    WeatherLocationDialog dialog(q->window() ? q->window() : q, current);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const WeatherPlace place = dialog.selectedPlace();
    if (place.name.isEmpty()) {
        return;
    }
    card->config.insert(QStringLiteral("place"), place.name);
    card->config.insert(QStringLiteral("latitude"), place.latitude);
    card->config.insert(QStringLiteral("longitude"), place.longitude);
    card->valueLabel->setText(QStringLiteral("—°"));
    if (card->detailLabel) {
        card->detailLabel->setText(QStringLiteral("正在获取天气…"));
    }
    card->subLabel->setText(place.name);
    if (card->actionButton) {
        card->actionButton->setText(QStringLiteral("更换城市"));
    }
    weatherUpdatedAt.remove(card);
    saveLayout();
    requestWeather(card);
}

void HomeWidgetBoard::Private::updateEmptyState()
{
    if (emptyLabel) {
        emptyLabel->setVisible(cards.isEmpty());
        emptyLabel->raise();
        if (canvas) {
            emptyLabel->setGeometry(canvas->rect());
        }
    }
}

void HomeWidgetBoard::Private::relayout()
{
    if (!canvas) {
        return;
    }
    const QSize size = canvas->size();
    for (WidgetCard *card : cards) {
        card->setGeometry(cellRectFor(size, card->gridX, card->gridY,
                                      card->gridW, card->gridH).toRect());
    }
    updateEmptyState();
}

bool HomeWidgetBoard::Private::collides(WidgetCard *self, int x, int y,
                                        int w, int h) const
{
    if (x < 0 || y < 0 || x + w > kCols || y + h > kRows) {
        return true;
    }
    for (WidgetCard *other : cards) {
        if (other == self) {
            continue;
        }
        if (x < other->gridX + other->gridW && x + w > other->gridX
            && y < other->gridY + other->gridH && y + h > other->gridY) {
            return true;
        }
    }
    return false;
}

QPoint HomeWidgetBoard::Private::findFreeSlot(int w, int h) const
{
    for (int y = 0; y <= kRows - h; ++y) {
        for (int x = 0; x <= kCols - w; ++x) {
            if (!collides(nullptr, x, y, w, h)) {
                return QPoint(x, y);
            }
        }
    }
    return QPoint(-1, -1);
}

void HomeWidgetBoard::Private::saveLayout()
{
    QJsonArray array;
    for (WidgetCard *card : cards) {
        QJsonObject obj;
        obj.insert(QStringLiteral("type"), card->type);
        obj.insert(QStringLiteral("x"), card->gridX);
        obj.insert(QStringLiteral("y"), card->gridY);
        obj.insert(QStringLiteral("w"), card->gridW);
        obj.insert(QStringLiteral("h"), card->gridH);
        obj.insert(QStringLiteral("config"), card->config);
        array.append(obj);
    }
    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("widgets"), array);

    const QString path = layoutFilePath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
        file.commit();
    }
}

void HomeWidgetBoard::Private::createDefaultLayout()
{
    for (WidgetCard *card : cards) {
        card->removeEventFilter(this);
        card->hide();
        card->deleteLater();
    }
    cards.clear();

    struct DefaultEntry {
        const char *type;
        int x;
        int y;
        int w;
        int h;
    };
    const DefaultEntry entries[] = {
        {"clock", 0, 0, 4, 2},
        {"weather", 4, 0, 4, 2},
        {"timer", 8, 0, 4, 2},
        {"cpu", 0, 2, 3, 2},
        {"memory", 3, 2, 3, 2},
        {"saveSize", 6, 2, 3, 2},
        {"junkSize", 9, 2, 3, 2},
        {"swap", 0, 4, 3, 2},
        {"cpuFreq", 3, 4, 3, 2},
        {"saveAge", 6, 4, 3, 2},
    };
    for (const DefaultEntry &entry : entries) {
        createCard(QString::fromLatin1(entry.type), entry.x, entry.y,
                   entry.w, entry.h, QJsonObject());
    }
    relayout();
    saveLayout();
}

void HomeWidgetBoard::Private::loadLayout()
{
    bool loaded = false;
    QFile file(layoutFilePath());
    if (file.open(QIODevice::ReadOnly)) {
        QJsonParseError parseError;
        const QJsonDocument document =
            QJsonDocument::fromJson(file.readAll(), &parseError);
        if (parseError.error == QJsonParseError::NoError
            && document.isObject()
            && document.object().value(QStringLiteral("widgets")).isArray()) {
            loaded = true;
            const QJsonArray array =
                document.object().value(QStringLiteral("widgets")).toArray();
            for (const QJsonValue &value : array) {
                const QJsonObject obj = value.toObject();
                const QString type = obj.value(QStringLiteral("type")).toString();
                const WidgetTypeInfo *info = findWidgetType(type);
                if (!info) {
                    continue;
                }
                int w = qBound(info->minW,
                               obj.value(QStringLiteral("w")).toInt(info->w), kCols);
                int h = qBound(kMinH,
                               obj.value(QStringLiteral("h")).toInt(info->h), kRows);
                int x = qBound(0, obj.value(QStringLiteral("x")).toInt(0), kCols - w);
                int y = qBound(0, obj.value(QStringLiteral("y")).toInt(0), kRows - h);
                if (collides(nullptr, x, y, w, h)) {
                    const QPoint free = findFreeSlot(w, h);
                    if (free.x() < 0) {
                        continue;
                    }
                    x = free.x();
                    y = free.y();
                }
                createCard(type, x, y, w, h,
                           obj.value(QStringLiteral("config")).toObject());
            }
        }
    }
    if (!loaded) {
        createDefaultLayout();
    }
    relayout();
}

void HomeWidgetBoard::Private::addWidgetInteractive()
{
    AddWidgetDialog dialog(q->window() ? q->window() : q);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const QString type = dialog.selectedType();
    const WidgetTypeInfo *info = findWidgetType(type);
    if (!info) {
        return;
    }
    const QPoint slot = findFreeSlot(info->w, info->h);
    if (slot.x() < 0) {
        QMessageBox::information(q, QStringLiteral("没有空位"),
                                 QStringLiteral("当前没有足够的空位添加这个组件，请先移除或缩小其他组件。"));
        return;
    }
    WidgetCard *card = createCard(type, slot.x(), slot.y(), info->w, info->h,
                                  QJsonObject());
    if (card) {
        relayout();
        saveLayout();
        if (type == QStringLiteral("weather")) {
            updateWeatherCard(card);
        }
        refreshWeatherCards(true);
        refreshGameStats();
        refreshPing();
        tick();
    }
}

void HomeWidgetBoard::Private::removeCard(WidgetCard *card)
{
    if (!card) {
        return;
    }
    const int index = cards.indexOf(card);
    if (index < 0) {
        return;
    }
    cards.removeAt(index);
    if (weatherReplies.contains(card)) {
        if (weatherReplies.value(card)) {
            weatherReplies.value(card)->abort();
        }
        weatherReplies.remove(card);
    }
    weatherUpdatedAt.remove(card);
    card->removeEventFilter(this);
    card->deleteLater();
    if (activeCard == card) {
        activeCard = nullptr;
        dragMode = resizeMode = false;
        resizeHorizontal = resizeVertical = false;
    }
    updateEmptyState();
    saveLayout();
}

void HomeWidgetBoard::Private::resetLayout()
{
    const QMessageBox::StandardButton answer = QMessageBox::question(
        q, QStringLiteral("恢复默认布局"),
        QStringLiteral("将清空当前所有小组件并恢复默认布局，确定继续吗？"),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes) {
        return;
    }
    for (auto it = weatherReplies.begin(); it != weatherReplies.end(); ++it) {
        if (it.value()) {
            it.value()->abort();
        }
    }
    weatherReplies.clear();
    weatherUpdatedAt.clear();
    createDefaultLayout();
    refreshWeatherCards(true);
    refreshGameStats();
    refreshPing();
    tick();
}

bool HomeWidgetBoard::Private::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == canvas && event->type() == QEvent::Resize) {
        relayout();
        return false;
    }
    auto *card = dynamic_cast<WidgetCard *>(watched);
    if (!card) {
        return false;
    }

    if (event->type() == QEvent::MouseButtonPress) {
        auto *me = static_cast<QMouseEvent *>(event);
        if (me->button() != Qt::LeftButton) {
            return false;
        }
        if (card->removeButton && card->removeButton->isVisible()
            && QRect(card->removeButton->mapTo(card, QPoint(0, 0)),
                     card->removeButton->size()).contains(me->position().toPoint())) {
            return false;
        }
        const QPoint pos = me->position().toPoint();
        activeCard = card;
        pressGlobal = me->globalPosition().toPoint();
        origX = card->gridX;
        origY = card->gridY;
        origW = card->gridW;
        origH = card->gridH;
        const bool nearRight = pos.x() >= card->width() - kResizeZone;
        const bool nearBottom = pos.y() >= card->height() - kResizeZone;
        resizeMode = nearRight || nearBottom;
        resizeHorizontal = nearRight;
        resizeVertical = nearBottom;
        dragMode = !resizeMode;
        card->raise();
        card->setCursor(resizeMode
                            ? (nearRight && nearBottom ? Qt::SizeFDiagCursor
                               : nearRight ? Qt::SizeHorCursor : Qt::SizeVerCursor)
                            : Qt::ClosedHandCursor);
        return true;
    }

    if (activeCard == card && event->type() == QEvent::MouseMove) {
        auto *me = static_cast<QMouseEvent *>(event);
        const GridMetrics m = metricsFor(canvas->size());
        const double stepW = m.cellW + kGap;
        const double stepH = m.cellH + kGap;
        const QPoint delta = me->globalPosition().toPoint() - pressGlobal;
        if (dragMode) {
            const int nx = qBound(0, origX + qRound(double(delta.x()) / stepW),
                                  kCols - card->gridW);
            const int ny = qBound(0, origY + qRound(double(delta.y()) / stepH),
                                  kRows - card->gridH);
            if (nx != card->gridX || ny != card->gridY) {
                card->gridX = nx;
                card->gridY = ny;
                card->setGeometry(cellRectFor(canvas->size(), nx, ny,
                                              card->gridW, card->gridH).toRect());
            }
        } else if (resizeMode) {
            const WidgetTypeInfo *info = findWidgetType(card->type);
            const int minW = info ? info->minW : kMinW;
            int nw = card->gridW;
            int nh = card->gridH;
            if (resizeHorizontal) {
                nw = qBound(minW, origW + qRound(double(delta.x()) / stepW),
                            kCols - card->gridX);
            }
            if (resizeVertical) {
                nh = qBound(kMinH, origH + qRound(double(delta.y()) / stepH),
                            kRows - card->gridY);
            }
            if (nw != card->gridW || nh != card->gridH) {
                card->gridW = nw;
                card->gridH = nh;
                card->setGeometry(cellRectFor(canvas->size(), card->gridX,
                                              card->gridY, nw, nh).toRect());
            }
        }
        return true;
    }

    if (activeCard == card && event->type() == QEvent::MouseButtonRelease) {
        if (dragMode || resizeMode) {
            if (collides(card, card->gridX, card->gridY, card->gridW, card->gridH)) {
                card->gridX = origX;
                card->gridY = origY;
                card->gridW = origW;
                card->gridH = origH;
            }
            card->unsetCursor();
            relayout();
            saveLayout();
        }
        activeCard = nullptr;
        dragMode = false;
        resizeMode = false;
        resizeHorizontal = false;
        resizeVertical = false;
        return true;
    }

    if (!activeCard && event->type() == QEvent::MouseMove) {
        auto *me = static_cast<QMouseEvent *>(event);
        const QPoint pos = me->position().toPoint();
        const bool nearRight = pos.x() >= card->width() - kResizeZone;
        const bool nearBottom = pos.y() >= card->height() - kResizeZone;
        if (nearRight && nearBottom) {
            card->setCursor(Qt::SizeFDiagCursor);
        } else if (nearRight) {
            card->setCursor(Qt::SizeHorCursor);
        } else if (nearBottom) {
            card->setCursor(Qt::SizeVerCursor);
        } else {
            card->setCursor(Qt::OpenHandCursor);
        }
    }
    return false;
}

HomeWidgetBoard::HomeWidgetBoard(QWidget *parent)
    : QWidget(parent)
    , d(new Private(this))
{
    d->init();
}

HomeWidgetBoard::~HomeWidgetBoard() = default;

void HomeWidgetBoard::setGameContext(const QString &gameDirectory,
                                     const QString &versionName)
{
    const bool changed = d->gameDirectory != gameDirectory;
    d->gameDirectory = gameDirectory;
    d->versionName = versionName;
    if (changed) {
        d->scanningGame = false;
        ++d->gameScanGeneration;
    }
    if (isVisible()) {
        d->refreshGameStats();
    }
}

void HomeWidgetBoard::refreshNow()
{
    d->tick();
    d->refreshWeatherCards(false);
    d->refreshGameStats();
    d->refreshPing();
    d->relayout();
}

void HomeWidgetBoard::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    d->tickTimer->start();
    d->weatherTimer->start();
    d->gameTimer->start();
    d->pingTimer->start();
    d->relayout();
    d->tick();
    d->refreshWeatherCards(false);
    d->refreshGameStats();
    d->refreshPing();
}

void HomeWidgetBoard::hideEvent(QHideEvent *event)
{
    QWidget::hideEvent(event);
    d->tickTimer->stop();
    d->weatherTimer->stop();
    d->gameTimer->stop();
    d->pingTimer->stop();
}
