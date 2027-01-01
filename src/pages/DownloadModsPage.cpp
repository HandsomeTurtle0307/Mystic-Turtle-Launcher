/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 HandsomeTurtle0307
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License.
 */

#include "DownloadModsPage.h"

#include "AccentButton.h"
#include "BackgroundStore.h"
#include "CardWidget.h"
#include "IconFactory.h"
#include "LoadingIndicator.h"
#include "MinecraftPaths.h"
#include "SearchField.h"
#include "Theme.h"
#include "minecraft/LocalVersionScanner.h"
#include "minecraft/ModpackInstaller.h"
#include "minecraft/VersionManifest.h"
#include "network/DownloadTask.h"
#include "settings/GlobalSettings.h"
#include "ModernInputs.h"
#include "ModernSelectionDialog.h"
#include "platform/WindowEffects.h"

#include <QDateTime>
#include <QDialog>
#include <QDesktopServices>
#include <QDir>
#include <QEnterEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QImage>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMap>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QProgressBar>
#include <QProgressDialog>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QRegularExpression>
#include <QResizeEvent>
#include <QVersionNumber>
#include <QSettings>
#include <QSharedPointer>
#include <QSizePolicy>
#include <QScrollArea>
#include <QStandardPaths>
#include <QUrl>
#include <QUrlQuery>
#include <QVBoxLayout>
#include <QVariantAnimation>
#include <QPointer>
#include <QShowEvent>

#include <algorithm>
#include <functional>

namespace {

const QUrl kModrinthApi(QStringLiteral("https://api.modrinth.com/v2"));
const QString kUserAgent = QStringLiteral("MysticTurtle/2.0 (mod downloader)");
constexpr int kProjectsPerPage = 20;

QColor blendColors(const QColor &from, const QColor &to, qreal amount)
{
    const qreal t = qBound(0.0, amount, 1.0);
    return QColor::fromRgbF(from.redF() + (to.redF() - from.redF()) * t,
                            from.greenF() + (to.greenF() - from.greenF()) * t,
                            from.blueF() + (to.blueF() - from.blueF()) * t,
                            from.alphaF() + (to.alphaF() - from.alphaF()) * t);
}

// Resource packs, shaders and datapacks have no loader concept; only mods and
// modpacks should show loader chips.
bool projectTypeUsesLoaders(const QString &projectType)
{
    return projectType == QStringLiteral("mod")
        || projectType == QStringLiteral("modpack");
}

class ElidedLabel : public QLabel
{
public:
    explicit ElidedLabel(const QString &fullText, QWidget *parent = nullptr)
        : QLabel(parent)
        , m_fullText(fullText)
    {
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        setToolTip(fullText);
        setText(fullText);
    }

protected:
    void resizeEvent(QResizeEvent *event) override
    {
        QLabel::resizeEvent(event);
        const QString elided =
            fontMetrics().elidedText(m_fullText, Qt::ElideRight, width());
        if (text() != elided) {
            setText(elided);
        }
    }

private:
    QString m_fullText;
};

// Modern search-result card: a self-drawn rounded surface with hover animation.
class SearchResultCard : public QPushButton
{
public:
    explicit SearchResultCard(QWidget *parent = nullptr)
        : QPushButton(parent)
        , m_hoverAnimation(new QVariantAnimation(this))
    {
        setFlat(true);
        setCursor(Qt::PointingHandCursor);
        setAttribute(Qt::WA_Hover, true);
        setAttribute(Qt::WA_NoSystemBackground, true);
        setAutoFillBackground(false);
        setMinimumHeight(86);

        m_hoverAnimation->setDuration(Theme::MotionNormal);
        m_hoverAnimation->setEasingCurve(QEasingCurve::OutCubic);
        connect(m_hoverAnimation, &QVariantAnimation::valueChanged, this,
                [this](const QVariant &value) {
            m_hover = qBound(0.0, value.toReal(), 1.0);
            update();
        });
    }

    void setChevron(QLabel *chevron)
    {
        m_chevron = chevron;
        refreshChevron();
    }

protected:
    void enterEvent(QEnterEvent *event) override
    {
        QPushButton::enterEvent(event);
        m_hovered = true;
        animateHover(1.0);
        refreshChevron();
    }

    void leaveEvent(QEvent *event) override
    {
        QPushButton::leaveEvent(event);
        m_hovered = false;
        animateHover(0.0);
        refreshChevron();
    }

    void changeEvent(QEvent *event) override
    {
        QPushButton::changeEvent(event);
        if (event->type() == QEvent::EnabledChange) {
            refreshChevron();
        }
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);

        const QRectF card = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        const qreal hover = m_hover;
        const bool pressed = isDown() && isEnabled();
        const QColor accent = Theme::Accent;

        // Flat solid surface, same visual language as CardWidget.
        QColor fill = blendColors(QColor(255, 255, 255, 8),
                                  QColor(255, 255, 255, 12), hover);
        if (pressed) {
            fill = QColor(255, 255, 255, 5);
        }

        QPainterPath clip;
        clip.addRoundedRect(card, 12.0, 12.0);
        painter.setClipPath(clip);
        painter.setPen(Qt::NoPen);
        painter.setBrush(fill);
        painter.drawRect(card);
        if (hover > 0.01) {
            QColor tint = accent;
            tint.setAlphaF(0.05 * hover);
            painter.setBrush(tint);
            painter.drawRect(card);
        }
        painter.setClipping(false);

        QColor border = blendColors(QColor(255, 255, 255, 24),
                                    QColor(accent.red(), accent.green(), accent.blue(), 110),
                                    hover);
        if (hasFocus() && isEnabled()) {
            border = blendColors(border, accent, 0.5);
        }
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(border, 1.0));
        painter.drawRoundedRect(card, 12.0, 12.0);
    }

private:
    void animateHover(qreal target)
    {
        m_hoverAnimation->stop();
        if (!Theme::animationsEnabled()) {
            m_hover = target;
            update();
            return;
        }
        m_hoverAnimation->setStartValue(m_hover);
        m_hoverAnimation->setEndValue(target);
        m_hoverAnimation->start();
    }

    void refreshChevron()
    {
        if (!m_chevron) {
            return;
        }
        const bool active = isEnabled() && (m_hovered || isDown());
        const QIcon icon = Icons::icon(Icons::Type::ChevronRight,
                                       active ? Theme::Accent : Theme::TextMuted, 16);
        m_chevron->setPixmap(icon.pixmap(QSize(16, 16), 2.0));
    }

    QVariantAnimation *m_hoverAnimation = nullptr;
    QLabel *m_chevron = nullptr;
    qreal m_hover = 0.0;
    bool m_hovered = false;
};

// Flat list row used by the details dialog (group headers and version rows).
class FlatListButton : public QPushButton
{
public:
    explicit FlatListButton(QWidget *parent = nullptr,
                            qreal radius = 10.0,
                            int baseAlpha = 6)
        : QPushButton(parent)
        , m_hoverAnimation(new QVariantAnimation(this))
        , m_radius(radius)
        , m_baseAlpha(baseAlpha)
    {
        setFlat(true);
        setCursor(Qt::PointingHandCursor);
        setAttribute(Qt::WA_Hover, true);
        setAttribute(Qt::WA_NoSystemBackground, true);
        setAutoFillBackground(false);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

        m_hoverAnimation->setDuration(Theme::MotionNormal);
        m_hoverAnimation->setEasingCurve(QEasingCurve::OutCubic);
        connect(m_hoverAnimation, &QVariantAnimation::valueChanged, this,
                [this](const QVariant &value) {
            m_hover = qBound(0.0, value.toReal(), 1.0);
            update();
        });
    }

protected:
    void enterEvent(QEnterEvent *event) override
    {
        QPushButton::enterEvent(event);
        animateHover(1.0);
    }

    void leaveEvent(QEvent *event) override
    {
        QPushButton::leaveEvent(event);
        animateHover(0.0);
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);

        const QRectF card = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        const qreal hover = m_hover;
        const bool pressed = isDown() && isEnabled();
        const bool checked = isCheckable() && isChecked();
        const bool active = hover > 0.01 || checked;

        int alpha = int(m_baseAlpha + 4 * hover);
        if (pressed) {
            alpha = 4;
        }
        if (checked) {
            alpha = qMax(alpha, m_baseAlpha + 2);
        }

        QPainterPath clip;
        clip.addRoundedRect(card, m_radius, m_radius);
        painter.setClipPath(clip);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(255, 255, 255, alpha));
        painter.drawRect(card);
        if (active) {
            QColor tint = Theme::Accent;
            tint.setAlphaF((checked ? 0.055 : 0.04) * qMax(hover, checked ? 1.0 : 0.0));
            painter.setBrush(tint);
            painter.drawRect(card);
        }
        painter.setClipping(false);

        QColor border = blendColors(QColor(255, 255, 255, 20),
                                    QColor(Theme::Accent.red(), Theme::Accent.green(),
                                           Theme::Accent.blue(), 110),
                                    hover);
        if (checked) {
            border = blendColors(border, Theme::Accent, 0.28);
        }
        if (hasFocus() && isEnabled()) {
            border = blendColors(border, Theme::Accent, 0.5);
        }
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(border, 1.0));
        painter.drawRoundedRect(card, m_radius, m_radius);
    }

private:
    void animateHover(qreal target)
    {
        m_hoverAnimation->stop();
        if (!Theme::animationsEnabled()) {
            m_hover = target;
            update();
            return;
        }
        m_hoverAnimation->setStartValue(m_hover);
        m_hoverAnimation->setEndValue(target);
        m_hoverAnimation->start();
    }

    QVariantAnimation *m_hoverAnimation = nullptr;
    qreal m_radius = 10.0;
    int m_baseAlpha = 6;
    qreal m_hover = 0.0;
};

QLabel *makeChip(const QString &text,
                 const QString &foreground,
                 const QString &background,
                 const QString &border,
                 QWidget *parent,
                 int pixelSize = 10)
{
    auto *chip = new QLabel(text, parent);
    chip->setFont(Theme::font(pixelSize, QFont::DemiBold));
    chip->setAlignment(Qt::AlignCenter);
    chip->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    chip->setStyleSheet(QStringLiteral(
        "QLabel { color: %1; background: %2; border: 1px solid %3;"
        " border-radius: 8px; padding: 1px 7px; }")
        .arg(foreground, background, border));
    return chip;
}

QString safeDownloadFileName(QString name, const QString &fallback)
{
    name.replace(QRegularExpression(QStringLiteral("[<>:\"/\\\\|?*\\x00-\\x1F]")),
                 QStringLiteral("_"));
    while (name.endsWith(QLatin1Char('.')) || name.endsWith(QLatin1Char(' '))) {
        name.chop(1);
    }
    if (name.isEmpty() || name == QStringLiteral(".")
        || name == QStringLiteral("..")) {
        name = fallback;
    }
    const QString deviceName =
        QFileInfo(name).fileName().section(QLatin1Char('.'), 0, 0).toUpper();
    static const QRegularExpression reservedDevice(
        QStringLiteral("^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])$"));
    if (reservedDevice.match(deviceName).hasMatch()) {
        name.prepend(QLatin1Char('_'));
    }
    if (name.size() > 240) {
        const QString suffix = QFileInfo(name).suffix();
        const int suffixLength = suffix.isEmpty() ? 0 : suffix.size() + 1;
        name = name.left(qMax(1, 240 - suffixLength));
        if (!suffix.isEmpty()) {
            name += QStringLiteral(".") + suffix;
        }
    }
    return name;
}

class ModDetailsDialog : public QDialog
{
public:
    explicit ModDetailsDialog(QWidget *parent)
        : QDialog(parent)
    {
        setAttribute(Qt::WA_NoSystemBackground);
        setAutoFillBackground(false);
        loadBackground();
        WindowEffects::setModernFrame(this);
        connect(&BackgroundStore::instance(), &BackgroundStore::changed,
                this, &ModDetailsDialog::loadBackground);
    }

protected:
    void showEvent(QShowEvent *event) override
    {
        QDialog::showEvent(event);
        loadBackground();
    }

    void paintEvent(QPaintEvent *event) override
    {
        Q_UNUSED(event)
        QPainter painter(this);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        painter.fillRect(rect(), Theme::BackgroundDeep);

        if (m_background.isNull() || m_opacity <= 0 || width() <= 0 || height() <= 0) {
            return;
        }

        const qreal targetAspect = static_cast<qreal>(width()) / height();
        const qreal imageAspect = static_cast<qreal>(m_background.width())
            / m_background.height();
        QRectF sourceRect(m_background.rect());
        if (imageAspect > targetAspect) {
            const qreal croppedWidth = m_background.height() * targetAspect;
            sourceRect.setLeft((m_background.width() - croppedWidth) / 2.0);
            sourceRect.setWidth(croppedWidth);
        } else {
            const qreal croppedHeight = m_background.width() / targetAspect;
            sourceRect.setTop((m_background.height() - croppedHeight) / 2.0);
            sourceRect.setHeight(croppedHeight);
        }

        painter.setOpacity(m_opacity / 100.0);
        painter.drawImage(rect(), m_background, sourceRect);
    }

private:
    void loadBackground()
    {
        m_background = BackgroundStore::instance().image();
        m_opacity = BackgroundStore::instance().opacity();
        update();
    }

    QImage m_background;
    int m_opacity = 35;
};

QNetworkRequest apiRequest(const QUrl &url)
{
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader, kUserAgent);
    request.setTransferTimeout(30000);
    return request;
}

QString formattedDownloads(qint64 downloads)
{
    return QLocale().toString(downloads);
}

QString formattedDateShort(const QString &value)
{
    const QDateTime date = QDateTime::fromString(value, Qt::ISODateWithMs).isValid()
        ? QDateTime::fromString(value, Qt::ISODateWithMs)
        : QDateTime::fromString(value, Qt::ISODate);
    return date.isValid() ? date.toLocalTime().toString(QStringLiteral("yyyy-MM-dd"))
                          : QStringLiteral("未知");
}

QString prettyLoader(const QString &loader)
{
    if (loader == QStringLiteral("fabric")) {
        return QStringLiteral("Fabric");
    }
    if (loader == QStringLiteral("neoforge")) {
        return QStringLiteral("NeoForge");
    }
    if (loader == QStringLiteral("forge")) {
        return QStringLiteral("Forge");
    }
    if (loader == QStringLiteral("liteloader")) {
        return QStringLiteral("LiteLoader");
    }
    return loader;
}

QList<QUrl> iconSourceUrls(const QUrl &original)
{
    QList<QUrl> sources;
    sources.append(original);
    if (original.host().compare(QStringLiteral("cdn.modrinth.com"), Qt::CaseInsensitive) != 0) {
        return sources;
    }

    const QString target = QStringLiteral("cdn.modrinth.com") + original.path()
        + (original.hasQuery() ? QStringLiteral("?") + original.query(QUrl::FullyEncoded)
                               : QString());

    // wsrv.nl image proxy (Cloudflare-fronted, usually reachable when
    // Modrinth's Fastly CDN is slow or blocked).
    QUrl proxied(QStringLiteral("https://wsrv.nl/"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("url"), target);
    query.addQueryItem(QStringLiteral("w"), QStringLiteral("192"));
    query.addQueryItem(QStringLiteral("h"), QStringLiteral("192"));
    query.addQueryItem(QStringLiteral("fit"), QStringLiteral("inside"));
    query.addQueryItem(QStringLiteral("output"), QStringLiteral("png"));
    proxied.setQuery(query);
    sources.append(proxied);

    // Additional public image proxies as fallbacks.
    sources.append(QUrl(QStringLiteral("https://cdn.statically.io/img/") + target));
    sources.append(QUrl(QStringLiteral("https://i0.wp.com/") + target));
    return sources;
}

void setRemoteIcon(QNetworkAccessManager *network,
                   const QString &url,
                   QLabel *label,
                   const QSize &size)
{
    if (!network || url.isEmpty() || !label) {
        return;
    }
    const QUrl original(url);
    if (!original.isValid() || original.scheme().isEmpty()) {
        return;
    }

    auto *indicator = new LoadingIndicator(label, Theme::Accent);
    indicator->setFixedSize(20, 20);
    indicator->move((label->width() - indicator->width()) / 2,
                    (label->height() - indicator->height()) / 2);

    const QPointer<QLabel> safeLabel(label);
    const QPointer<LoadingIndicator> safeIndicator(indicator);

    struct IconFetchState {
        bool done = false;
        int pending = 0;
        QList<QPointer<QNetworkReply>> replies;
    };
    auto state = QSharedPointer<IconFetchState>::create();
    const QList<QUrl> sources = iconSourceUrls(original);
    state->pending = sources.size();

    for (const QUrl &source : sources) {
        QNetworkRequest request = apiRequest(source);
        request.setTransferTimeout(8000);
        QNetworkReply *reply = network->get(request);
        if (!reply) {
            --state->pending;
            continue;
        }
        state->replies.append(reply);
        QObject::connect(reply, &QNetworkReply::finished, network,
                         [reply, state, safeLabel, safeIndicator, size]() {
            reply->deleteLater();
            if (state->done) {
                return;
            }
            QImage image;
            const bool ok = reply->error() == QNetworkReply::NoError
                && image.loadFromData(reply->readAll());
            if (!ok) {
                --state->pending;
                if (state->pending <= 0) {
                    state->done = true;
                    if (safeIndicator) {
                        safeIndicator->hide();
                    }
                }
                return;
            }
            state->done = true;
            if (safeIndicator) {
                safeIndicator->hide();
            }
            for (const QPointer<QNetworkReply> &other : state->replies) {
                if (other && other.data() != reply && other->isRunning()) {
                    other->abort();
                }
            }
            if (safeLabel) {
                safeLabel->setPixmap(QPixmap::fromImage(image).scaled(
                    size, Qt::KeepAspectRatio, Qt::SmoothTransformation));
            }
        });
    }
    if (state->pending <= 0 && !state->done) {
        state->done = true;
        if (safeIndicator) {
            safeIndicator->hide();
        }
    }
}

QLabel *mutedLabel(const QString &text, QWidget *parent)
{
    return Theme::label(text, 11, QFont::Normal, Theme::TextMuted, parent);
}

void requestProjectVersions(const QString &projectId,
                            const QString &projectTitle,
                            const QString &categoryName,
                            const QString &projectType,
                            QWidget *dialog,
                            QVBoxLayout *recommendationLayout,
                            QVBoxLayout *versionsLayout,
                            const QString &gameDirectory,
                            const QStringList &gameVersionOrder,
                            const QString &preferredGameVersion,
                            const QString &preferredLoader,
                            const std::function<bool(const QUrl &,
                                                     const QString &,
                                                     const QByteArray &,
                                                     const QString &)> &download)
{
    auto *network = new QNetworkAccessManager(dialog);
    QUrl url(kModrinthApi.toString() + QStringLiteral("/project/")
             + QString::fromUtf8(QUrl::toPercentEncoding(projectId))
             + QStringLiteral("/version"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("include_changelog"), QStringLiteral("false"));
    url.setQuery(query);
    auto *loadingRow = new QWidget(dialog);
    auto *loadingLayout = new QHBoxLayout(loadingRow);
    loadingLayout->setContentsMargins(0, 0, 0, 0);
    loadingLayout->setSpacing(8);
    auto *indicator = new LoadingIndicator(loadingRow, Theme::Accent);
    indicator->setFixedSize(18, 18);
    loadingLayout->addWidget(indicator);
    auto *status = mutedLabel(QStringLiteral("正在加载版本列表…"), loadingRow);
    loadingLayout->addWidget(status);
    loadingLayout->addStretch();
    versionsLayout->addWidget(loadingRow);

    const auto fail = [dialog, loadingRow, indicator, status, recommendationLayout,
                       preferredGameVersion, preferredLoader,
                       categoryName](const QString &message) {
        indicator->hide();
        status->setText(message);
        if (!preferredGameVersion.isEmpty() || !preferredLoader.isEmpty()) {
            recommendationLayout->addWidget(mutedLabel(
                QStringLiteral("推荐版本加载失败，请在下方完整列表中重试。"),
                dialog));
            recommendationLayout->addStretch(1);
        }
        QMessageBox::warning(dialog, QStringLiteral("%1详情加载失败").arg(categoryName),
                             message);
    };
    auto *race = new RacingJsonRequest(network, MultiSource::modrinthApiUrls(url), dialog);
    QObject::connect(race, &RacingJsonRequest::failed, dialog,
                     [race, fail, categoryName](const QString &reason) {
        race->deleteLater();
        fail(QStringLiteral("加载%1版本失败：%2").arg(categoryName, reason));
    });
    QObject::connect(race, &RacingJsonRequest::succeeded, dialog,
                     [race, dialog, loadingRow, recommendationLayout, versionsLayout,
                      gameDirectory,
                      gameVersionOrder, preferredGameVersion, preferredLoader,
                      download, fail, categoryName, projectTitle,
                      projectType](const QByteArray &body, const QUrl &) {
        race->deleteLater();
        QJsonParseError parseError;
        const QJsonDocument document = QJsonDocument::fromJson(body, &parseError);
        if (parseError.error != QJsonParseError::NoError || !document.isArray()) {
            fail(QStringLiteral("Modrinth 返回了无效的%1版本数据。").arg(categoryName));
            return;
        }

        loadingRow->deleteLater();
        QMap<QString, QVector<QJsonObject>> groups;
        for (const QJsonValue &value : document.array()) {
            if (!value.isObject()) {
                continue;
            }
            const QJsonObject version = value.toObject();
            const QJsonArray gameVersions =
                version.value(QStringLiteral("game_versions")).toArray();
            if (gameVersions.isEmpty()) {
                groups[QStringLiteral("其他版本")].append(version);
                continue;
            }
            for (const QJsonValue &gameVersion : gameVersions) {
                const QString gameVersionId = gameVersion.toString().trimmed();
                if (!gameVersionId.isEmpty()) {
                    groups[gameVersionId].append(version);
                }
            }
        }

        if (groups.isEmpty()) {
            versionsLayout->addWidget(mutedLabel(
                QStringLiteral("该%1暂无可用版本。").arg(categoryName), dialog));
            return;
        }

        QStringList gameVersionKeys = groups.keys();
        std::sort(gameVersionKeys.begin(), gameVersionKeys.end(),
                  [&gameVersionOrder](const QString &left, const QString &right) {
            if (left == QStringLiteral("其他版本")) {
                return false;
            }
            if (right == QStringLiteral("其他版本")) {
                return true;
            }
            const QVersionNumber leftVersion = QVersionNumber::fromString(left);
            const QVersionNumber rightVersion = QVersionNumber::fromString(right);
            if (!leftVersion.isNull() && !rightVersion.isNull()
                && leftVersion != rightVersion) {
                return QVersionNumber::compare(leftVersion, rightVersion) > 0;
            }
            const bool leftPrerelease =
                left.contains(QStringLiteral("-pre"), Qt::CaseInsensitive)
                || left.contains(QStringLiteral("-rc"), Qt::CaseInsensitive);
            const bool rightPrerelease =
                right.contains(QStringLiteral("-pre"), Qt::CaseInsensitive)
                || right.contains(QStringLiteral("-rc"), Qt::CaseInsensitive);
            if (leftPrerelease != rightPrerelease) {
                return !leftPrerelease;
            }
            const int leftIndex = gameVersionOrder.indexOf(left);
            const int rightIndex = gameVersionOrder.indexOf(right);
            if (leftIndex >= 0 && rightIndex >= 0 && leftIndex != rightIndex) {
                return leftIndex < rightIndex;
            }
            return QString::localeAwareCompare(left, right) > 0;
        });

        const auto renderVersionGroup =
            [dialog, gameDirectory, download, projectTitle,
             categoryName, projectType](
                QVBoxLayout *targetLayout,
                const QString &gameVersionId,
                const QString &groupTitle,
                QVector<QJsonObject> versions,
                const QString &loaderFilter,
                bool expanded) {
            std::sort(versions.begin(), versions.end(),
                      [&loaderFilter](const QJsonObject &left,
                                      const QJsonObject &right) {
                if (!loaderFilter.isEmpty()) {
                    const auto matchesLoader = [&loaderFilter](const QJsonObject &version) {
                        for (const QJsonValue &loader :
                             version.value(QStringLiteral("loaders")).toArray()) {
                            if (loader.toString() == loaderFilter) {
                                return true;
                            }
                        }
                        return false;
                    };
                    const bool leftMatches = matchesLoader(left);
                    const bool rightMatches = matchesLoader(right);
                    if (leftMatches != rightMatches) {
                        return leftMatches;
                    }
                }
                return left.value(QStringLiteral("date_published")).toString()
                    > right.value(QStringLiteral("date_published")).toString();
            });

            auto *group = new QWidget(dialog);
            auto *groupLayout = new QVBoxLayout(group);
            groupLayout->setContentsMargins(0, 0, 0, 6);
            groupLayout->setSpacing(6);

            auto *toggle = new FlatListButton(group, 11.0, 8);
            toggle->setCheckable(true);
            toggle->setChecked(expanded);
            toggle->setMinimumHeight(44);
            auto *toggleLayout = new QHBoxLayout(toggle);
            toggleLayout->setContentsMargins(14, 8, 12, 8);
            toggleLayout->setSpacing(8);
            toggleLayout->addWidget(Theme::label(groupTitle, 14, QFont::DemiBold,
                                                 Theme::TextPrimary, toggle),
                                    0, Qt::AlignVCenter);
            toggleLayout->addWidget(
                makeChip(QStringLiteral("%1 个版本").arg(versions.size()),
                         Theme::TextSecondary.name(),
                         QStringLiteral("rgba(255, 255, 255, 10)"),
                         QStringLiteral("rgba(255, 255, 255, 16)"), toggle, 10),
                0, Qt::AlignVCenter);
            toggleLayout->addStretch();
            auto *toggleChevron = new QLabel(toggle);
            toggleChevron->setFixedSize(18, 18);
            toggleChevron->setAlignment(Qt::AlignCenter);
            toggleChevron->setAttribute(Qt::WA_TransparentForMouseEvents);
            toggleLayout->addWidget(toggleChevron, 0, Qt::AlignVCenter);
            const auto updateToggleChevron = [toggleChevron](bool open) {
                const QIcon icon = Icons::icon(
                    open ? Icons::Type::ChevronDown : Icons::Type::ChevronRight,
                    Theme::TextSecondary, 16);
                toggleChevron->setPixmap(icon.pixmap(QSize(16, 16), 2.0));
            };
            updateToggleChevron(expanded);
            groupLayout->addWidget(toggle);

            auto *items = new QWidget(group);
            auto *itemsLayout = new QVBoxLayout(items);
            itemsLayout->setContentsMargins(0, 0, 0, 2);
            itemsLayout->setSpacing(5);

            for (const QJsonObject &version : versions) {
                const QJsonArray files = version.value(QStringLiteral("files")).toArray();
                QJsonObject file;
                for (const QJsonValue &fileValue : files) {
                    const QJsonObject candidate = fileValue.toObject();
                    if (candidate.value(QStringLiteral("primary")).toBool()) {
                        file = candidate;
                        break;
                    }
                }
                if (file.isEmpty() && !files.isEmpty()) {
                    file = files.first().toObject();
                }
                const QString fileUrl = file.value(QStringLiteral("url")).toString();
                const QString fileName = file.value(QStringLiteral("filename")).toString();
                if (fileUrl.isEmpty() || fileName.isEmpty()) {
                    continue;
                }

                const QString actionText =
                    projectType == QStringLiteral("modpack")
                        ? QStringLiteral("安装整合包")
                        : projectType == QStringLiteral("mod")
                              ? QStringLiteral("下载")
                              : QStringLiteral("安装");
                const QString actionDescription =
                    projectType == QStringLiteral("modpack")
                        ? QStringLiteral("安装整合包")
                        : projectType == QStringLiteral("resourcepack")
                              ? QStringLiteral("下载并安装到 resourcepacks 文件夹")
                              : projectType == QStringLiteral("shader")
                                    ? QStringLiteral("下载并安装到 shaderpacks 文件夹")
                                    : projectType == QStringLiteral("datapack")
                                          ? QStringLiteral("下载并安装到 datapacks 文件夹")
                                          : QStringLiteral("下载");

                auto *versionButton = new FlatListButton(items, 10.0, 5);
                versionButton->setToolTip(QStringLiteral("%1\n%2").arg(fileName, actionDescription));
                versionButton->setMinimumHeight(56);
                auto *versionLayout = new QHBoxLayout(versionButton);
                versionLayout->setContentsMargins(14, 9, 12, 9);
                versionLayout->setSpacing(10);

                auto *versionText = new QVBoxLayout();
                versionText->setContentsMargins(0, 0, 0, 0);
                versionText->setSpacing(5);
                const QString number =
                    version.value(QStringLiteral("version_number")).toString();
                versionText->addWidget(Theme::label(
                    number.isEmpty() ? QStringLiteral("未命名版本") : number,
                    13, QFont::DemiBold, Theme::TextPrimary, versionButton));
                QJsonArray loaders = version.value(QStringLiteral("loaders")).toArray();
                QStringList loaderNames;
                QStringList versionLoaders;
                for (const QJsonValue &loader : loaders) {
                    const QString loaderId = loader.toString();
                    versionLoaders.append(loaderId);
                    loaderNames.append(prettyLoader(loaderId));
                }

                auto *versionMeta = new QHBoxLayout();
                versionMeta->setContentsMargins(0, 0, 0, 0);
                versionMeta->setSpacing(5);
                if (projectTypeUsesLoaders(projectType)) {
                    if (loaderNames.isEmpty()) {
                        versionMeta->addWidget(makeChip(
                            QStringLiteral("加载器未标注"), Theme::TextMuted.name(),
                            QStringLiteral("rgba(255, 255, 255, 9)"),
                            QStringLiteral("rgba(255, 255, 255, 14)"), versionButton));
                    } else {
                        for (const QString &loaderName : loaderNames) {
                            versionMeta->addWidget(makeChip(
                                loaderName, Theme::Accent.name(),
                                QStringLiteral("rgba(110, 231, 183, 20)"),
                                QStringLiteral("rgba(110, 231, 183, 55)"), versionButton));
                        }
                    }
                }
                versionMeta->addWidget(makeChip(
                    formattedDateShort(
                        version.value(QStringLiteral("date_published")).toString()),
                    Theme::TextSecondary.name(),
                    QStringLiteral("rgba(255, 255, 255, 10)"),
                    QStringLiteral("rgba(255, 255, 255, 16)"), versionButton));
                versionMeta->addStretch();
                versionText->addLayout(versionMeta);
                versionLayout->addLayout(versionText, 1);

                auto *actionLabel = new QLabel(actionText, versionButton);
                actionLabel->setFont(Theme::font(11, QFont::DemiBold));
                actionLabel->setAlignment(Qt::AlignCenter);
                actionLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
                actionLabel->setStyleSheet(QStringLiteral(
                    "QLabel { color: %1; background: rgba(110, 231, 183, 20);"
                    "border: 1px solid rgba(110, 231, 183, 55); border-radius: 9px;"
                    "padding: 4px 11px; }")
                    .arg(Theme::Accent.name()));
                versionLayout->addWidget(actionLabel, 0, Qt::AlignVCenter);
                itemsLayout->addWidget(versionButton);

                const QByteArray sha1 =
                    file.value(QStringLiteral("hashes")).toObject()
                        .value(QStringLiteral("sha1")).toString().toLatin1();
                const QString targetName = fileName;
                const QUrl targetUrl(fileUrl);
                const QString versionId = gameVersionId;
                QObject::connect(versionButton, &QPushButton::clicked, dialog,
                                 [dialog, gameDirectory, versionId, targetName,
                                  targetUrl, sha1, loaderFilter, versionLoaders,
                                  download, projectType, projectTitle,
                                  categoryName]() {
                    const auto loaderMatches =
                        [loaderFilter, versionLoaders](const QString &installedLoader) {
                        if (!loaderFilter.isEmpty()
                            && installedLoader.compare(loaderFilter,
                                                       Qt::CaseInsensitive) != 0) {
                            return false;
                        }
                        if (versionLoaders.isEmpty()) {
                            return true;
                        }
                        for (const QString &loader : versionLoaders) {
                            if (installedLoader.compare(loader,
                                                        Qt::CaseInsensitive) == 0) {
                                return true;
                            }
                        }
                        return false;
                    };
                    QString startDirectory =
                        QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
                    if (startDirectory.isEmpty()) {
                        startDirectory = QDir::homePath();
                    }
                    if (projectType != QStringLiteral("mod")) {
                        if (gameDirectory.isEmpty()) {
                            QMessageBox::warning(
                                dialog, QStringLiteral("无法安装%1").arg(categoryName),
                                QStringLiteral("请先在设置中配置 Minecraft 游戏目录。"));
                            return;
                        }
                        if (projectType == QStringLiteral("modpack")) {
                            if (download(targetUrl, targetName, sha1, projectTitle)) {
                                dialog->close();
                            }
                            return;
                        }
                        const QString directoryName =
                            projectType == QStringLiteral("resourcepack")
                                ? QStringLiteral("resourcepacks")
                                : projectType == QStringLiteral("shader")
                                    ? QStringLiteral("shaderpacks")
                                    : QStringLiteral("datapacks");
                        QString gameDataDirectory = gameDirectory;
                        const GlobalSettings globalSettings = GlobalSettings::load();
                        const LocalVersionScanner::Result installedVersions =
                            LocalVersionScanner::scan(gameDirectory);
                        QVector<VersionInfo> matchingVersions;
                        if (versionId != QStringLiteral("其他版本")) {
                            for (const VersionInfo &installed : installedVersions.versions) {
                                if (installed.minecraft == versionId
                                    && loaderMatches(installed.loader)) {
                                    matchingVersions.append(installed);
                                }
                            }
                        }
                        if (globalSettings.versionIsolation != QStringLiteral("none")) {
                            if (matchingVersions.isEmpty()) {
                                QMessageBox::warning(
                                    dialog, QStringLiteral("无法安装%1").arg(categoryName),
                                    QStringLiteral("当前启用了版本隔离，但没有找到已安装的 Minecraft %1 "
                                                   "目标版本。请先安装该版本，再进行下载。")
                                        .arg(versionId == QStringLiteral("其他版本")
                                                 ? QStringLiteral("对应")
                                                 : versionId));
                                return;
                            }

                            QStringList choices;
                            QVector<QString> directories;
                            for (const VersionInfo &installed : matchingVersions) {
                                const QString directory =
                                    installed.gameDataDirectory.isEmpty()
                                        ? gameDirectory
                                        : installed.gameDataDirectory;
                                if (directories.contains(directory)) {
                                    continue;
                                }
                                directories.append(directory);
                                const QString label =
                                    installed.displayName.isEmpty()
                                        ? installed.versionId
                                        : installed.displayName;
                                choices.append(QStringLiteral("%1 · %2 · %3")
                                                   .arg(label, installed.loader,
                                                        installed.versionId));
                            }

                            int selectedIndex = 0;
                            if (choices.size() > 1) {
                                bool accepted = false;
                                const QString selected = ModernSelectionDialog::getItem(
                                    dialog, QStringLiteral("选择安装版本"),
                                    QStringLiteral("请选择资源安装到的本地版本："),
                                    choices, 0, &accepted);
                                if (!accepted) {
                                    return;
                                }
                                selectedIndex = choices.indexOf(selected);
                            }
                            if (selectedIndex < 0 || selectedIndex >= directories.size()) {
                                QMessageBox::warning(
                                    dialog, QStringLiteral("无法安装%1").arg(categoryName),
                                    QStringLiteral("未能确定目标版本的数据目录。"));
                                return;
                            }
                            gameDataDirectory = directories.at(selectedIndex);
                        }
                        const QString installDirectory =
                            QDir(gameDataDirectory).filePath(directoryName);
                        if (!QDir().mkpath(installDirectory)) {
                            QMessageBox::warning(
                                dialog, QStringLiteral("无法安装%1").arg(categoryName),
                                QStringLiteral("无法创建安装目录：\n%1")
                                    .arg(installDirectory));
                            return;
                        }
                        const QString safeName = safeDownloadFileName(
                            targetName, QStringLiteral("download"));
                        if (download(targetUrl,
                                     QDir(installDirectory).filePath(safeName),
                                     sha1, safeName)) {
                            dialog->close();
                        }
                        return;
                    }
                    QString createdModsDirectory;
                    QString modsDirectoryError;
                    if (!gameDirectory.isEmpty() && versionId != QStringLiteral("其他版本")) {
                        const LocalVersionScanner::Result scan =
                            LocalVersionScanner::scan(gameDirectory);
                        for (const VersionInfo &installed : scan.versions) {
                            if (installed.minecraft == versionId
                                && loaderMatches(installed.loader)) {
                                const QString gameData = installed.gameDataDirectory.isEmpty()
                                    ? gameDirectory
                                    : installed.gameDataDirectory;
                                const QString installedMods =
                                    QDir(gameData).filePath(QStringLiteral("mods"));
                                const bool modsDirectoryExists = QDir(installedMods).exists();
                                if (QDir().mkpath(installedMods)) {
                                    startDirectory = installedMods;
                                    if (!modsDirectoryExists) {
                                        createdModsDirectory = installedMods;
                                    }
                                } else {
                                    modsDirectoryError = installedMods;
                                }
                                break;
                            }
                        }
                    }
                    if (!modsDirectoryError.isEmpty()) {
                        QMessageBox::warning(
                            dialog, QStringLiteral("无法打开模组目录"),
                            QStringLiteral("无法创建或访问该游戏版本的 mods 目录：\n%1")
                                .arg(modsDirectoryError));
                        return;
                    }

                    const QString safeName =
                        safeDownloadFileName(targetName, QStringLiteral("mod.jar"));
                    const QString suggested = QDir(startDirectory).filePath(safeName);
                    const QString destination = QFileDialog::getSaveFileName(
                        dialog, QStringLiteral("选择模组保存位置"), suggested,
                        QStringLiteral("模组文件 (*.jar);;所有文件 (*)"));
                    if (destination.isEmpty()) {
                        if (!createdModsDirectory.isEmpty()) {
                            QDir().rmdir(createdModsDirectory);
                        }
                        return;
                    }
                    QString destinationPath = destination;
                    if (!destinationPath.endsWith(QStringLiteral(".jar"), Qt::CaseInsensitive)) {
                        destinationPath += QStringLiteral(".jar");
                    }
                    if (QFileInfo::exists(destinationPath)
                        && QMessageBox::question(
                               dialog, QStringLiteral("确认覆盖"),
                               QStringLiteral("文件已存在，是否覆盖？\n%1")
                                   .arg(destinationPath),
                               QMessageBox::Yes | QMessageBox::No,
                               QMessageBox::No) != QMessageBox::Yes) {
                        if (!createdModsDirectory.isEmpty()) {
                            QDir().rmdir(createdModsDirectory);
                        }
                        return;
                    }
                    if (download(targetUrl, destinationPath, sha1, targetName)) {
                        dialog->close();
                    }
                });
            }

            items->setVisible(expanded);
            groupLayout->addWidget(items);
            QObject::connect(toggle, &QPushButton::toggled, group,
                             [items, updateToggleChevron](bool expanded) {
                updateToggleChevron(expanded);
                if (!Theme::animationsEnabled()) {
                    items->setVisible(expanded);
                    items->setMaximumHeight(QWIDGETSIZE_MAX);
                    return;
                }

                if (auto *running = items->findChild<QPropertyAnimation *>(
                        QStringLiteral("versionListAnimation"))) {
                    running->stop();
                    running->deleteLater();
                }

                const int startHeight = items->isVisible() ? items->height() : 0;
                // Measure the full content height while unconstrained. Set the
                // height limit *before* showing the widget so it cannot flash at
                // full height for one frame.
                items->setMaximumHeight(QWIDGETSIZE_MAX);
                const int targetHeight = expanded ? items->sizeHint().height() : 0;
                if (expanded) {
                    items->setMaximumHeight(startHeight);
                    items->setVisible(true);
                }
                auto *animation = new QPropertyAnimation(items, "maximumHeight", items);
                animation->setObjectName(QStringLiteral("versionListAnimation"));
                animation->setDuration(Theme::MotionNormal + 20);
                animation->setStartValue(startHeight);
                animation->setEndValue(targetHeight);
                animation->setEasingCurve(QEasingCurve::InOutCubic);
                QObject::connect(animation, &QPropertyAnimation::finished, items,
                                 [items, expanded, animation]() {
                    if (expanded) {
                        // Keep the measured value instead of immediately setting
                        // QWIDGETSIZE_MAX, which can cause a final-frame jump.
                        animation->deleteLater();
                        return;
                    }
                    items->setVisible(false);
                    items->setMaximumHeight(QWIDGETSIZE_MAX);
                    animation->deleteLater();
                });
                animation->start();
            });
            targetLayout->addWidget(group);
        };

        const bool hasFilter =
            !preferredGameVersion.isEmpty() || !preferredLoader.isEmpty();
        if (hasFilter) {
            int recommendedCount = 0;
            for (const QString &gameVersionId : gameVersionKeys) {
                if (!preferredGameVersion.isEmpty()
                    && gameVersionId != preferredGameVersion) {
                    continue;
                }

                QVector<QJsonObject> recommended;
                for (const QJsonObject &version : groups.value(gameVersionId)) {
                    bool loaderMatches = preferredLoader.isEmpty();
                    for (const QJsonValue &loader :
                         version.value(QStringLiteral("loaders")).toArray()) {
                        if (preferredLoader.isEmpty()
                            || loader.toString().compare(preferredLoader,
                                                         Qt::CaseInsensitive) == 0) {
                            loaderMatches = true;
                            break;
                        }
                    }
                    if (loaderMatches) {
                        recommended.append(version);
                    }
                }
                if (recommended.isEmpty()) {
                    continue;
                }

                std::sort(recommended.begin(), recommended.end(),
                          [](const QJsonObject &left, const QJsonObject &right) {
                    return left.value(QStringLiteral("date_published")).toString()
                        > right.value(QStringLiteral("date_published")).toString();
                });

                QString groupTitle = gameVersionId;
                if (!preferredLoader.isEmpty()) {
                    groupTitle += QStringLiteral(" · %1").arg(
                        prettyLoader(preferredLoader));
                }
                renderVersionGroup(recommendationLayout, gameVersionId, groupTitle,
                                   recommended, preferredLoader, true);
                ++recommendedCount;
            }

            if (recommendedCount == 0) {
                recommendationLayout->addWidget(mutedLabel(
                    QStringLiteral("没有完全匹配当前筛选条件的版本，请在下方查看全部版本。"),
                    dialog));
            }
            recommendationLayout->addStretch(1);
        }

        QStringList displayKeys = gameVersionKeys;
        for (const QString &gameVersionId : displayKeys) {
            renderVersionGroup(versionsLayout, gameVersionId, gameVersionId,
                               groups.value(gameVersionId), QString(), false);
        }
        versionsLayout->addStretch(1);
    });
    race->start();
}

} // namespace

DownloadModsPage::DownloadModsPage(const QString &projectType,
                                   const QString &categoryName,
                                   QWidget *parent)
    : QWidget(parent)
    , m_network(new QNetworkAccessManager(this))
    , m_gameDirectory(MinecraftPaths::savedGameDirectory())
    , m_projectType(projectType)
    , m_categoryName(categoryName)
{
    setAttribute(Qt::WA_NoSystemBackground);
    setAutoFillBackground(false);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(20, 14, 20, 12);
    root->setSpacing(0);

    auto *header = new QHBoxLayout();
    header->setContentsMargins(0, 0, 0, 0);
    header->setSpacing(12);
    auto *headerText = new QVBoxLayout();
    headerText->setContentsMargins(0, 0, 0, 0);
    headerText->setSpacing(3);
    headerText->addWidget(Theme::label(m_categoryName, 23, QFont::DemiBold,
                                       Theme::TextPrimary, this, true));
    headerText->addWidget(Theme::label(
                                       QStringLiteral("搜索 Modrinth %1 并选择兼容版本下载。")
                                           .arg(m_categoryName),
                                       12, QFont::Normal, Theme::TextMuted, this));
    header->addLayout(headerText);
    header->addStretch();
    header->addWidget(Theme::badge(QStringLiteral("数据来源：Modrinth"),
                                   Theme::Accent, QColor(Theme::Accent.red(),
                                                         Theme::Accent.green(),
                                                         Theme::Accent.blue(), 18),
                                   this, QColor(Theme::Accent.red(), Theme::Accent.green(),
                                                Theme::Accent.blue(), 45)),
                      0, Qt::AlignVCenter);
    root->addLayout(header);
    root->addSpacing(10);

    auto *downloadPanel = new CardWidget(this);
    downloadPanel->setAccentColor(Theme::Accent);
    downloadPanel->setCornerRadius(14);
    m_downloadPanel = downloadPanel;
    auto *downloadLayout = new QVBoxLayout(m_downloadPanel);
    downloadLayout->setContentsMargins(16, 10, 16, 10);
    downloadLayout->setSpacing(6);
    auto *downloadTop = new QHBoxLayout();
    downloadTop->setContentsMargins(0, 0, 0, 0);
    m_downloadName = Theme::label(QString(), 11, QFont::DemiBold,
                                  Theme::TextPrimary, m_downloadPanel);
    m_downloadSpeed = mutedLabel(QString(), m_downloadPanel);
    downloadTop->addWidget(m_downloadName, 1);
    downloadTop->addWidget(m_downloadSpeed);
    m_cancelModDownloadButton = new QPushButton(QStringLiteral("取消下载"),
                                                m_downloadPanel);
    m_cancelModDownloadButton->setCursor(Qt::PointingHandCursor);
    m_cancelModDownloadButton->setStyleSheet(QStringLiteral(
        "QPushButton { background: transparent; color: %1; border: 1px solid %2;"
        "border-radius: 7px; padding: 4px 9px; }"
        "QPushButton:hover:enabled { background: rgba(110,231,183,16); }"
        "QPushButton:disabled { color: %3; }")
        .arg(Theme::TextPrimary.name(), Theme::borderCss(), Theme::TextMuted.name()));
    m_cancelModDownloadButton->hide();
    downloadTop->addWidget(m_cancelModDownloadButton);
    downloadLayout->addLayout(downloadTop);
    m_downloadProgress = new QProgressBar(m_downloadPanel);
    m_downloadProgress->setRange(0, 100);
    Theme::setProgressValue(m_downloadProgress, 0);
    m_downloadProgress->setTextVisible(false);
    downloadLayout->addWidget(m_downloadProgress);
    m_downloadPanel->hide();
    root->addWidget(m_downloadPanel);
    root->addSpacing(10);

    auto *filterCard = new CardWidget(this);
    filterCard->setAccentColor(Theme::Blue);
    filterCard->setInteractive(false);
    auto *filterLayout = new QVBoxLayout(filterCard);
    filterLayout->setContentsMargins(16, 11, 16, 11);
    filterLayout->setSpacing(9);
    filterLayout->addWidget(Theme::label(
                                         QStringLiteral("筛选%1").arg(m_categoryName),
                                         14, QFont::DemiBold,
                                         Theme::TextPrimary, filterCard));

    m_nameEdit = new ModernLineEdit(filterCard);
    m_nameEdit->setPlaceholderText(QStringLiteral("输入%1名称或关键词")
                                        .arg(m_categoryName));
    m_nameEdit->setClearButtonEnabled(true);
    m_nameEdit->setFixedHeight(40);

    m_gameVersionCombo = new ModernComboBox(filterCard);
    m_gameVersionCombo->setEditable(true);
    m_gameVersionCombo->setPlaceholderText(QStringLiteral("全部（也可自行输入）"));
    m_gameVersionCombo->addItem(QStringLiteral("全部"));
    m_gameVersionCombo->setFixedHeight(40);

    m_loaderCombo = new ModernComboBox(filterCard);
    m_loaderCombo->addItem(QStringLiteral("任意 Mod 加载器"), QString());
    m_loaderCombo->addItem(QStringLiteral("Forge"), QStringLiteral("forge"));
    m_loaderCombo->addItem(QStringLiteral("NeoForge"), QStringLiteral("neoforge"));
    m_loaderCombo->addItem(QStringLiteral("Fabric"), QStringLiteral("fabric"));
    m_loaderCombo->addItem(QStringLiteral("LiteLoader"), QStringLiteral("liteloader"));
    m_loaderCombo->setFixedHeight(40);

    auto *firstRow = new QHBoxLayout();
    firstRow->setContentsMargins(0, 0, 0, 0);
    firstRow->setSpacing(8);
    auto *nameField = new QWidget(filterCard);
    auto *nameFieldLayout = new QVBoxLayout(nameField);
    nameFieldLayout->setContentsMargins(0, 0, 0, 0);
    nameFieldLayout->setSpacing(5);
    nameFieldLayout->addWidget(Theme::label(QStringLiteral("名称"), 10, QFont::DemiBold,
                                            Theme::TextSecondary, nameField));
    nameFieldLayout->addWidget(m_nameEdit);
    firstRow->addWidget(nameField, 1);

    auto *searchButton = new AccentButton(QStringLiteral("搜索"), filterCard);
    searchButton->setVariant(AccentButton::Variant::Primary);
    searchButton->setFixedHeight(40);
    searchButton->setMinimumWidth(96);
    auto *resetButton = new AccentButton(QStringLiteral("重置"), filterCard);
    resetButton->setVariant(AccentButton::Variant::Secondary);
    resetButton->setFixedHeight(40);
    resetButton->setMinimumWidth(88);
    firstRow->addWidget(searchButton, 0, Qt::AlignBottom);
    firstRow->addWidget(resetButton, 0, Qt::AlignBottom);
    filterLayout->addLayout(firstRow);

    auto *secondRow = new QHBoxLayout();
    secondRow->setContentsMargins(0, 0, 0, 0);
    secondRow->setSpacing(10);
    auto *versionField = new QWidget(filterCard);
    versionField->setFixedWidth(190);
    auto *versionFieldLayout = new QVBoxLayout(versionField);
    versionFieldLayout->setContentsMargins(0, 0, 0, 0);
    versionFieldLayout->setSpacing(5);
    versionFieldLayout->addWidget(Theme::label(QStringLiteral("游戏版本"), 10, QFont::DemiBold,
                                               Theme::TextSecondary, versionField));
    versionFieldLayout->addWidget(m_gameVersionCombo);
    secondRow->addWidget(versionField);

    auto *loaderField = new QWidget(filterCard);
    loaderField->setFixedWidth(190);
    auto *loaderFieldLayout = new QVBoxLayout(loaderField);
    loaderFieldLayout->setContentsMargins(0, 0, 0, 0);
    loaderFieldLayout->setSpacing(5);
    loaderFieldLayout->addWidget(Theme::label(QStringLiteral("加载器"), 10, QFont::DemiBold,
                                              Theme::TextSecondary, loaderField));
    loaderFieldLayout->addWidget(m_loaderCombo);
    secondRow->addWidget(loaderField);
    loaderField->setVisible(m_projectType == QStringLiteral("mod"));

    auto *versionLoadingRow = new QWidget(filterCard);
    auto *versionLoadingLayout = new QHBoxLayout(versionLoadingRow);
    versionLoadingLayout->setContentsMargins(0, 0, 0, 0);
    versionLoadingLayout->setSpacing(7);
    m_versionLoadingIndicator = new LoadingIndicator(versionLoadingRow, Theme::Accent);
    m_versionLoadingIndicator->setFixedSize(22, 22);
    versionLoadingLayout->addWidget(m_versionLoadingIndicator);
    m_versionLoadingLabel = mutedLabel(
        QStringLiteral("正在获取 Minecraft 版本清单…"), versionLoadingRow);
    versionLoadingLayout->addWidget(m_versionLoadingLabel);
    m_retryVersionManifestButton = new QPushButton(QStringLiteral("重试"),
                                                    versionLoadingRow);
    m_retryVersionManifestButton->setCursor(Qt::PointingHandCursor);
    m_retryVersionManifestButton->setStyleSheet(QStringLiteral(
        "QPushButton { background: transparent; color: %1; border: 1px solid %2;"
        "border-radius: 7px; padding: 3px 8px; }"
        "QPushButton:hover { background: rgba(110,231,183,16); }")
        .arg(Theme::TextPrimary.name(), Theme::borderCss()));
    m_retryVersionManifestButton->hide();
    versionLoadingLayout->addWidget(m_retryVersionManifestButton);
    versionLoadingLayout->addStretch();
    secondRow->addWidget(versionLoadingRow, 1, Qt::AlignBottom);
    filterLayout->addLayout(secondRow);

    root->addWidget(filterCard);
    root->addSpacing(10);

    auto *resultHeader = new QHBoxLayout();
    resultHeader->setContentsMargins(2, 0, 2, 0);
    resultHeader->addWidget(Theme::label(QStringLiteral("搜索结果"), 14, QFont::DemiBold,
                                         Theme::TextPrimary, this));
    m_countLabel = mutedLabel(QString(), this);
    resultHeader->addWidget(m_countLabel);
    resultHeader->addStretch();
    m_searchStatus = mutedLabel(QStringLiteral("设置筛选条件后点击“搜索”。"), this);
    resultHeader->addWidget(m_searchStatus);
    root->addLayout(resultHeader);
    root->addSpacing(7);

    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->viewport()->setAutoFillBackground(false);
    m_resultsContent = new QWidget();
    m_resultsContent->setAttribute(Qt::WA_NoSystemBackground);
    m_resultsLayout = new QVBoxLayout(m_resultsContent);
    m_resultsLayout->setContentsMargins(0, 0, 7, 4);
    m_resultsLayout->setSpacing(9);
    m_resultsLayout->addStretch(1);
    m_loadingWidget = new QWidget(m_resultsContent);
    auto *loadingLayout = new QVBoxLayout(m_loadingWidget);
    loadingLayout->setContentsMargins(0, 20, 0, 20);
    loadingLayout->setSpacing(10);
    loadingLayout->addStretch(1);
    auto *loadingIndicator = new LoadingIndicator(m_loadingWidget, Theme::Accent);
    loadingIndicator->setFixedSize(30, 30);
    loadingLayout->addWidget(loadingIndicator, 0, Qt::AlignHCenter);
    auto *loadingLabel = mutedLabel(
                                    QStringLiteral("正在从 Modrinth 加载%1…")
                                        .arg(m_categoryName),
                                    m_loadingWidget);
    loadingLabel->setAlignment(Qt::AlignCenter);
    loadingLayout->addWidget(loadingLabel);
    loadingLayout->addStretch(1);
    m_loadingWidget->hide();
    scroll->setWidget(m_resultsContent);
    root->addWidget(scroll, 1);

    auto *pagination = new QHBoxLayout();
    pagination->setContentsMargins(2, 7, 7, 0);
    pagination->setSpacing(8);
    pagination->addStretch();
    m_previousPageButton = new QPushButton(QStringLiteral("上一页"), this);
    m_previousPageButton->setCursor(Qt::PointingHandCursor);
    m_previousPageButton->setStyleSheet(QStringLiteral(
        "QPushButton { background: transparent; color: %1; border: 1px solid %2;"
        "border-radius: 9px; padding: 7px 14px; }"
        "QPushButton:hover:enabled { background: rgba(110,231,183,16); }"
        "QPushButton:disabled { color: %3; border-color: %4; }")
        .arg(Theme::TextPrimary.name(), Theme::borderCss(),
             Theme::TextMuted.name(), Theme::borderCss()));
    m_pageLabel = mutedLabel(QString(), this);
    m_nextPageButton = new QPushButton(QStringLiteral("下一页"), this);
    m_nextPageButton->setCursor(Qt::PointingHandCursor);
    m_nextPageButton->setStyleSheet(m_previousPageButton->styleSheet());
    pagination->addWidget(m_previousPageButton);
    pagination->addWidget(m_pageLabel);
    pagination->addWidget(m_nextPageButton);
    m_previousPageButton->hide();
    m_pageLabel->hide();
    m_nextPageButton->hide();
    root->addLayout(pagination);

    connect(searchButton, &QAbstractButton::clicked,
            this, &DownloadModsPage::searchProjects);
    connect(m_nameEdit, &QLineEdit::returnPressed,
            this, &DownloadModsPage::searchProjects);
    const auto invalidateResults = [this]() {
        if (m_totalHits == 0) {
            return;
        }
        m_currentPage = 0;
        m_totalHits = 0;
        m_countLabel->clear();
        m_previousPageButton->hide();
        m_pageLabel->hide();
        m_nextPageButton->hide();
        setSearchStatus(QStringLiteral("筛选条件已修改，请重新搜索。"));
    };
    connect(m_nameEdit, &QLineEdit::textChanged, this,
            [invalidateResults](const QString &) { invalidateResults(); });
    connect(m_gameVersionCombo, &ModernComboBox::currentTextChanged, this,
            [invalidateResults](const QString &) { invalidateResults(); });
    connect(m_loaderCombo, &ModernComboBox::currentIndexChanged, this,
            [invalidateResults](int) { invalidateResults(); });
    connect(resetButton, &QAbstractButton::clicked, this, [this]() {
        cancelSearchRequest();
        clearResults();
        m_nameEdit->clear();
        m_gameVersionCombo->setCurrentText(QStringLiteral("全部"));
        m_loaderCombo->setCurrentIndex(0);
        m_currentPage = 0;
        m_totalHits = 0;
        m_countLabel->clear();
        setSearchStatus(QStringLiteral("筛选条件已重置，请点击“搜索”。"));
        m_resultsLayout->addStretch(1);
        m_previousPageButton->hide();
        m_pageLabel->hide();
        m_nextPageButton->hide();
    });

    connect(m_previousPageButton, &QPushButton::clicked, this, [this]() {
        if (m_currentPage > 0) {
            --m_currentPage;
            fetchSearchPage();
        }
    });
    connect(m_nextPageButton, &QPushButton::clicked, this, [this]() {
        if ((m_currentPage + 1) * kProjectsPerPage < m_totalHits) {
            ++m_currentPage;
            fetchSearchPage();
        }
    });

    m_manifestClient = new VersionManifestClient(this);
    connect(m_manifestClient, &VersionManifestClient::ready, this,
            [this](const MinecraftVersionManifest &result) {
        m_versionLoadingIndicator->hide();
        m_versionLoadingLabel->hide();
        m_retryVersionManifestButton->hide();
        const QString typedText = m_gameVersionCombo->currentText();
        m_gameVersionIds.clear();
        m_gameVersionCombo->clear();
        m_gameVersionCombo->addItem(QStringLiteral("全部"));
        for (const MinecraftVersionEntry &version : result.versions) {
            m_gameVersionIds.append(version.id);
            m_gameVersionCombo->addItem(version.id);
        }
        m_gameVersionCombo->setCurrentText(typedText);
    });
    connect(m_manifestClient, &VersionManifestClient::failed, this,
            [this](const QString &reason) {
        m_versionLoadingIndicator->hide();
        m_versionLoadingLabel->setText(QStringLiteral("Minecraft 版本清单加载失败。"));
        m_retryVersionManifestButton->show();
        setSearchStatus(QStringLiteral("无法加载 Minecraft 版本清单：%1").arg(reason));
        m_pendingLoadError =
            QStringLiteral("无法加载 Minecraft 版本清单：%1").arg(reason);
        if (isVisible()) {
            QMessageBox::warning(this, QStringLiteral("版本清单加载失败"),
                                 m_pendingLoadError);
            m_pendingLoadError.clear();
        }
    });
    connect(m_retryVersionManifestButton, &QPushButton::clicked, this, [this]() {
        m_versionLoadingIndicator->show();
        m_versionLoadingLabel->setText(
            QStringLiteral("正在获取 Minecraft 版本清单…"));
        m_versionLoadingLabel->show();
        m_retryVersionManifestButton->hide();
        m_manifestClient->fetch();
    });
}

void DownloadModsPage::setGameDirectory(const QString &directory)
{
    const QString trimmed = directory.trimmed();
    if (!trimmed.isEmpty()) {
        m_gameDirectory = QDir(trimmed).absolutePath();
    }
}

void DownloadModsPage::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    if (!m_pendingLoadError.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("加载失败"), m_pendingLoadError);
        m_pendingLoadError.clear();
    }
    if (!m_initialSearchStarted) {
        m_initialSearchStarted = true;
        if (m_manifestClient && !m_manifestClient->isFetching()
            && m_gameVersionIds.isEmpty() && m_pendingLoadError.isEmpty()) {
            m_versionLoadingIndicator->show();
            m_versionLoadingLabel->setText(
                QStringLiteral("正在获取 Minecraft 版本清单…"));
            m_versionLoadingLabel->show();
            m_manifestClient->fetch();
        }
        searchProjects();
    }
}

void DownloadModsPage::setSearchStatus(const QString &message)
{
    if (m_searchStatus) {
        m_searchStatus->setText(message);
    }
}

void DownloadModsPage::clearResults()
{
    while (m_resultsLayout->count() > 0) {
        QLayoutItem *item = m_resultsLayout->takeAt(0);
        if (QWidget *widget = item->widget()) {
            if (widget == m_loadingWidget) {
                widget->hide();
            } else {
                widget->deleteLater();
            }
        }
        delete item;
    }
}

void DownloadModsPage::searchProjects()
{
    QString gameVersion = m_gameVersionCombo->currentText().trimmed();
    if (gameVersion == QStringLiteral("全部")) {
        gameVersion.clear();
    }
    if (!gameVersion.isEmpty()) {
        if (m_gameVersionIds.isEmpty()) {
            setSearchStatus(QStringLiteral("Minecraft 版本清单仍在加载，请稍后重试。"));
            return;
        }
        if (!m_gameVersionIds.contains(gameVersion)) {
            setSearchStatus(QStringLiteral("Minecraft 版本“%1”不存在，请检查输入。")
                                .arg(gameVersion));
            return;
        }
    }

    m_currentPage = 0;
    m_totalHits = 0;
    fetchSearchPage();
}

void DownloadModsPage::cancelSearchRequest()
{
    if (m_searchRace) {
        m_searchRace->abort();
        m_searchRace->deleteLater();
        m_searchRace = nullptr;
    }
}

void DownloadModsPage::fetchSearchPage()
{
    cancelSearchRequest();

    m_previousPageButton->setEnabled(false);
    m_nextPageButton->setEnabled(false);
    m_previousPageButton->hide();
    m_pageLabel->hide();
    m_nextPageButton->hide();

    QUrl url(kModrinthApi.toString() + QStringLiteral("/search"));
    QUrlQuery query;
    const QString name = m_nameEdit->text().trimmed();
    QString gameVersion = m_gameVersionCombo->currentText().trimmed();
    if (gameVersion == QStringLiteral("全部")) {
        gameVersion.clear();
    }
    if (!name.isEmpty()) {
        query.addQueryItem(QStringLiteral("query"), name);
    }

    QJsonArray facets;
    facets.append(QJsonArray{QStringLiteral("project_type:%1").arg(m_projectType)});
    if (!gameVersion.isEmpty()) {
        facets.append(QJsonArray{QStringLiteral("versions:%1").arg(gameVersion)});
    }
    const QString loader = m_loaderCombo->currentData().toString();
    if (m_projectType == QStringLiteral("mod") && !loader.isEmpty()) {
        facets.append(QJsonArray{QStringLiteral("categories:%1").arg(loader)});
    }
    query.addQueryItem(QStringLiteral("facets"),
                       QString::fromUtf8(QJsonDocument(facets).toJson(QJsonDocument::Compact)));
    query.addQueryItem(QStringLiteral("limit"), QString::number(kProjectsPerPage));
    query.addQueryItem(QStringLiteral("offset"),
                       QString::number(m_currentPage * kProjectsPerPage));
    query.addQueryItem(QStringLiteral("index"), QStringLiteral("relevance"));
    url.setQuery(query);

    m_countLabel->clear();
    clearResults();
    m_resultsLayout->addStretch(1);
    m_resultsLayout->addWidget(m_loadingWidget, 0, Qt::AlignCenter);
    m_resultsLayout->addStretch(1);
    m_loadingWidget->show();
    setSearchStatus(QStringLiteral("正在加载第 %1 页…").arg(m_currentPage + 1));

    auto *race = new RacingJsonRequest(m_network, MultiSource::modrinthApiUrls(url), this);
    m_searchRace = race;
    connect(race, &RacingJsonRequest::succeeded, this,
            [this, race](const QByteArray &body, const QUrl &) {
        if (race != m_searchRace) {
            return;
        }
        m_searchRace = nullptr;
        race->deleteLater();
        handleSearchBody(body);
    });
    connect(race, &RacingJsonRequest::failed, this,
            [this, race](const QString &reason) {
        if (race != m_searchRace) {
            return;
        }
        m_searchRace = nullptr;
        race->deleteLater();
        const QString message = QStringLiteral("搜索失败：%1").arg(reason);
        clearResults();
        m_resultsLayout->addStretch(1);
        setSearchStatus(message);
        QMessageBox::warning(this, QStringLiteral("%1搜索失败").arg(m_categoryName), message);
    });
    race->start();
}

void DownloadModsPage::handleSearchBody(const QByteArray &body)
{
    const auto showFailure = [this](const QString &message) {
        clearResults();
        m_resultsLayout->addStretch(1);
        setSearchStatus(message);
        QMessageBox::warning(this, QStringLiteral("%1搜索失败").arg(m_categoryName), message);
    };

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(body, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        showFailure(QStringLiteral("搜索失败：Modrinth 返回了无效数据。"));
        return;
    }

    const QJsonArray hits = document.object().value(QStringLiteral("hits")).toArray();
    m_totalHits =
        document.object().value(QStringLiteral("total_hits")).toInt(hits.size());
    clearResults();

    int displayed = 0;
    for (const QJsonValue &value : hits) {
        if (!value.isObject()) {
            continue;
        }
        const QJsonObject project = value.toObject();
        const QString projectId = project.value(QStringLiteral("project_id")).toString();
        const QString title = project.value(QStringLiteral("title")).toString();
        if (projectId.isEmpty() || title.isEmpty()) {
            continue;
        }

        auto *row = new SearchResultCard(m_resultsContent);
        row->setToolTip(QStringLiteral("查看%1详情").arg(m_categoryName));
        auto *layout = new QHBoxLayout(row);
        layout->setContentsMargins(14, 11, 12, 11);
        layout->setSpacing(12);

        auto *icon = new QLabel(row);
        icon->setFixedSize(48, 48);
        icon->setAlignment(Qt::AlignCenter);
        icon->setAttribute(Qt::WA_TransparentForMouseEvents);
        icon->setFont(Theme::font(18, QFont::DemiBold));
        icon->setStyleSheet(QStringLiteral(
            "QLabel { background: rgba(255, 255, 255, 9);"
            "border: 1px solid rgba(255, 255, 255, 16); border-radius: 11px;"
            "color: rgba(241, 246, 243, 140); }"));
        icon->setText(title.left(1).toUpper());
        layout->addWidget(icon, 0, Qt::AlignVCenter);
        setRemoteIcon(m_network, project.value(QStringLiteral("icon_url")).toString(),
                      icon, QSize(36, 36));

        auto *text = new QVBoxLayout();
        text->setContentsMargins(0, 0, 0, 0);
        text->setSpacing(3);
        auto *titleRow = new QHBoxLayout();
        titleRow->setContentsMargins(0, 0, 0, 0);
        titleRow->setSpacing(7);
        titleRow->addWidget(Theme::label(title, 15, QFont::DemiBold,
                                         Theme::TextPrimary, row),
                            0, Qt::AlignVCenter);
        const QString slug = project.value(QStringLiteral("slug")).toString();
        if (!slug.isEmpty() && slug.compare(title, Qt::CaseInsensitive) != 0) {
            auto *slugLabel = new QLabel(slug, row);
            slugLabel->setFont(Theme::font(10, QFont::DemiBold));
            slugLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
            slugLabel->setStyleSheet(QStringLiteral(
                "QLabel { color: %1; background: rgba(255, 255, 255, 8);"
                "border: 1px solid rgba(255, 255, 255, 12); border-radius: 6px;"
                "padding: 1px 6px; }")
                .arg(Theme::TextMuted.name()));
            titleRow->addWidget(slugLabel, 0, Qt::AlignVCenter);
        }
        titleRow->addStretch();
        text->addLayout(titleRow);

        const QString descriptionText =
            project.value(QStringLiteral("description")).toString();
        if (!descriptionText.isEmpty()) {
            auto *description = new ElidedLabel(descriptionText, row);
            description->setFont(Theme::font(12, QFont::Normal));
            description->setAttribute(Qt::WA_TransparentForMouseEvents);
            description->setStyleSheet(
                QStringLiteral("color: %1; background: transparent;")
                    .arg(Theme::TextSecondary.name()));
            text->addWidget(description);
        }

        QStringList loaderNames;
        for (const QJsonValue &category :
             project.value(QStringLiteral("categories")).toArray()) {
            const QString value = category.toString();
            if (value == QStringLiteral("forge") || value == QStringLiteral("neoforge")
                || value == QStringLiteral("fabric")
                || value == QStringLiteral("liteloader")) {
                loaderNames.append(prettyLoader(value));
            }
        }
        const QJsonArray versions = project.value(QStringLiteral("versions")).toArray();
        const QString versionText = versions.isEmpty()
            ? QStringLiteral("未标注游戏版本")
            : versions.first().toString()
                + (versions.size() > 1 ? QStringLiteral(" 等") : QString());
        const QString downloadsText = QStringLiteral("%1 次下载").arg(
            formattedDownloads(project.value(QStringLiteral("downloads"))
                                   .toVariant().toLongLong()));
        const QString updatedText =
            QStringLiteral("更新于 %1")
                .arg(formattedDateShort(
                    project.value(QStringLiteral("date_modified")).toString()));

        auto *metaRow = new QHBoxLayout();
        metaRow->setContentsMargins(0, 1, 0, 0);
        metaRow->setSpacing(5);
        if (projectTypeUsesLoaders(m_projectType)) {
            if (loaderNames.isEmpty()) {
                metaRow->addWidget(makeChip(QStringLiteral("加载器未标注"),
                                            Theme::TextMuted.name(),
                                            QStringLiteral("rgba(255, 255, 255, 9)"),
                                            QStringLiteral("rgba(255, 255, 255, 14)"), row));
            } else {
                for (const QString &loaderName : loaderNames) {
                    metaRow->addWidget(makeChip(loaderName, Theme::Accent.name(),
                                                QStringLiteral("rgba(110, 231, 183, 20)"),
                                                QStringLiteral("rgba(110, 231, 183, 55)"), row));
                }
            }
        }
        const QString neutralFg = Theme::TextSecondary.name();
        const QString neutralBg = QStringLiteral("rgba(255, 255, 255, 10)");
        const QString neutralBorder = QStringLiteral("rgba(255, 255, 255, 16)");
        metaRow->addWidget(makeChip(versionText, neutralFg, neutralBg, neutralBorder, row));
        metaRow->addWidget(makeChip(downloadsText, neutralFg, neutralBg, neutralBorder, row));
        metaRow->addWidget(makeChip(updatedText, neutralFg, neutralBg, neutralBorder, row));
        metaRow->addStretch();
        text->addLayout(metaRow);
        layout->addLayout(text, 1);

        auto *chevron = new QLabel(row);
        chevron->setFixedSize(18, 18);
        chevron->setAlignment(Qt::AlignCenter);
        chevron->setAttribute(Qt::WA_TransparentForMouseEvents);
        layout->addWidget(chevron, 0, Qt::AlignVCenter);
        row->setChevron(chevron);

        connect(row, &QPushButton::clicked, this,
                [this, project]() { showProjectDetails(project); });
        m_resultsLayout->addWidget(row);
        ++displayed;
    }
    m_resultsLayout->addStretch(1);
    const int totalPages = (m_totalHits + kProjectsPerPage - 1) / kProjectsPerPage;
    m_countLabel->setText(QStringLiteral("共 %1 个%2").arg(m_totalHits).arg(m_categoryName));
    m_pageLabel->setText(
        QStringLiteral("第 %1 / %2 页").arg(m_currentPage + 1).arg(qMax(1, totalPages)));
    const bool multiplePages = totalPages > 1;
    m_previousPageButton->setEnabled(m_currentPage > 0);
    m_nextPageButton->setEnabled(m_currentPage + 1 < totalPages);
    m_previousPageButton->setVisible(multiplePages);
    m_pageLabel->setVisible(multiplePages);
    m_nextPageButton->setVisible(multiplePages);
    setSearchStatus(displayed == 0
                        ? QStringLiteral("没有找到匹配的%1，请尝试调整筛选条件。")
                              .arg(m_categoryName)
                        : QStringLiteral("点击列表项查看详情和可下载版本。"));
}

void DownloadModsPage::showProjectDetails(const QJsonObject &project)
{
    const QString projectId = project.value(QStringLiteral("project_id")).toString();
    const QString title = project.value(QStringLiteral("title")).toString();
    if (projectId.isEmpty() || title.isEmpty()) {
        emit notifyRequested(QStringLiteral("%1信息缺失，无法打开详情。").arg(m_categoryName));
        return;
    }
    QString preferredGameVersion = m_gameVersionCombo->currentText().trimmed();
    if (preferredGameVersion == QStringLiteral("全部")) {
        preferredGameVersion.clear();
    }
    const QString preferredLoader = m_projectType == QStringLiteral("mod")
        ? m_loaderCombo->currentData().toString()
        : QString();

    auto *dialog = new ModDetailsDialog(window());
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setModal(true);
    dialog->setWindowTitle(title);
    dialog->resize(900, 720);
    auto *root = new QVBoxLayout(dialog);
    root->setContentsMargins(18, 18, 18, 18);
    root->setSpacing(10);

    auto *summary = new CardWidget(dialog);
    summary->setInteractive(false);
    auto *summaryLayout = new QVBoxLayout(summary);
    summaryLayout->setContentsMargins(20, 18, 20, 18);
    summaryLayout->setSpacing(12);

    auto *summaryTop = new QHBoxLayout();
    summaryTop->setContentsMargins(0, 0, 0, 0);
    summaryTop->setSpacing(16);
    auto *icon = new QLabel(summary);
    icon->setFixedSize(68, 68);
    icon->setAlignment(Qt::AlignCenter);
    icon->setAttribute(Qt::WA_TransparentForMouseEvents);
    icon->setFont(Theme::font(24, QFont::DemiBold));
    icon->setStyleSheet(QStringLiteral(
        "QLabel { background: rgba(255, 255, 255, 9);"
        "border: 1px solid rgba(255, 255, 255, 16); border-radius: 15px;"
        "color: rgba(241, 246, 243, 140); }"));
    icon->setText(title.left(1).toUpper());
    summaryTop->addWidget(icon, 0, Qt::AlignTop);
    setRemoteIcon(m_network, project.value(QStringLiteral("icon_url")).toString(),
                  icon, QSize(52, 52));

    auto *titleBlock = new QVBoxLayout();
    titleBlock->setContentsMargins(0, 0, 0, 0);
    titleBlock->setSpacing(5);

    const QString slug = project.value(QStringLiteral("slug")).toString();
    auto *titleRow = new QHBoxLayout();
    titleRow->setContentsMargins(0, 0, 0, 0);
    titleRow->setSpacing(8);
    titleRow->addWidget(Theme::label(title, 22, QFont::DemiBold,
                                     Theme::TextPrimary, summary),
                        0, Qt::AlignVCenter);
    if (!slug.isEmpty()) {
        auto *slugLabel = new QLabel(slug, summary);
        slugLabel->setFont(Theme::font(11, QFont::DemiBold));
        slugLabel->setToolTip(QStringLiteral("Modrinth 项目 ID：%1").arg(slug));
        slugLabel->setStyleSheet(QStringLiteral(
            "QLabel { color: %1; background: rgba(255, 255, 255, 9);"
            "border: 1px solid rgba(255, 255, 255, 14); border-radius: 7px;"
            "padding: 1px 7px; }")
            .arg(Theme::TextMuted.name()));
        titleRow->addWidget(slugLabel, 0, Qt::AlignVCenter);
    } else {
        titleRow->addWidget(makeChip(QStringLiteral("Modrinth %1 项目").arg(m_categoryName),
                                     Theme::TextMuted.name(),
                                     QStringLiteral("rgba(255, 255, 255, 9)"),
                                     QStringLiteral("rgba(255, 255, 255, 14)"),
                                     summary, 11),
                            0, Qt::AlignVCenter);
    }
    titleRow->addStretch();
    titleBlock->addLayout(titleRow);

    const QString descriptionText =
        project.value(QStringLiteral("description")).toString();
    if (!descriptionText.isEmpty()) {
        auto *descriptionLabel = Theme::label(descriptionText, 13, QFont::Normal,
                                              Theme::TextSecondary, summary);
        descriptionLabel->setWordWrap(true);
        titleBlock->addWidget(descriptionLabel);
    }

    QStringList loaders;
    for (const QJsonValue &category : project.value(QStringLiteral("categories")).toArray()) {
        const QString value = category.toString();
        if (value == QStringLiteral("forge") || value == QStringLiteral("neoforge")
            || value == QStringLiteral("fabric") || value == QStringLiteral("liteloader")) {
            loaders.append(prettyLoader(value));
        }
    }
    auto *metaRow = new QHBoxLayout();
    metaRow->setContentsMargins(0, 2, 0, 0);
    metaRow->setSpacing(6);
    metaRow->addWidget(makeChip(m_categoryName, Theme::Blue.name(),
                                QStringLiteral("rgba(137, 168, 255, 20)"),
                                QStringLiteral("rgba(137, 168, 255, 55)"),
                                summary, 11));
    if (projectTypeUsesLoaders(m_projectType)) {
        if (loaders.isEmpty()) {
            metaRow->addWidget(makeChip(QStringLiteral("加载器未标注"),
                                        Theme::TextMuted.name(),
                                        QStringLiteral("rgba(255, 255, 255, 9)"),
                                        QStringLiteral("rgba(255, 255, 255, 14)"),
                                        summary, 11));
        } else {
            for (const QString &loaderName : loaders) {
                metaRow->addWidget(makeChip(loaderName, Theme::Accent.name(),
                                            QStringLiteral("rgba(110, 231, 183, 20)"),
                                            QStringLiteral("rgba(110, 231, 183, 55)"),
                                            summary, 11));
            }
        }
    }
    const QString neutralFg = Theme::TextSecondary.name();
    const QString neutralBg = QStringLiteral("rgba(255, 255, 255, 10)");
    const QString neutralBorder = QStringLiteral("rgba(255, 255, 255, 16)");
    metaRow->addWidget(makeChip(
        QStringLiteral("%1 次下载").arg(formattedDownloads(
            project.value(QStringLiteral("downloads")).toVariant().toLongLong())),
        neutralFg, neutralBg, neutralBorder, summary, 11));
    metaRow->addWidget(makeChip(
        QStringLiteral("更新于 %1").arg(formattedDateShort(
            project.value(QStringLiteral("date_modified")).toString())),
        neutralFg, neutralBg, neutralBorder, summary, 11));
    metaRow->addStretch();
    titleBlock->addLayout(metaRow);
    summaryTop->addLayout(titleBlock, 1);

    auto *modrinthButton = new AccentButton(QStringLiteral("转到 Modrinth"),
                                             Icons::Type::External, summary);
    modrinthButton->setVariant(AccentButton::Variant::Secondary);
    modrinthButton->setCompact(true);
    QString projectRoute = m_projectType;
    if (projectRoute == QStringLiteral("shader")) {
        projectRoute = QStringLiteral("shaders");
    } else if (projectRoute == QStringLiteral("resourcepack")) {
        projectRoute = QStringLiteral("resourcepacks");
    } else if (projectRoute == QStringLiteral("datapack")) {
        projectRoute = QStringLiteral("datapacks");
    } else if (projectRoute == QStringLiteral("modpack")) {
        projectRoute = QStringLiteral("modpacks");
    }
    const QString projectUrl = QStringLiteral("https://modrinth.com/%1/").arg(projectRoute)
        + (slug.isEmpty() ? projectId : slug);
    connect(modrinthButton, &QAbstractButton::clicked, dialog,
            [projectUrl]() { QDesktopServices::openUrl(QUrl(projectUrl)); });
    summaryTop->addWidget(modrinthButton, 0, Qt::AlignTop);
    summaryLayout->addLayout(summaryTop);
    root->addWidget(summary);

    const bool hasFilter =
        !preferredGameVersion.isEmpty() || !preferredLoader.isEmpty();
    auto *recommendationCard = new CardWidget(dialog);
    recommendationCard->setInteractive(false);
    recommendationCard->setAccentColor(Theme::Accent);
    recommendationCard->setCornerRadius(14);
    recommendationCard->setVisible(hasFilter);
    auto *recommendationCardLayout = new QVBoxLayout(recommendationCard);
    recommendationCardLayout->setContentsMargins(14, 12, 14, 12);
    recommendationCardLayout->setSpacing(7);

    auto *recommendationHeader = new QHBoxLayout();
    recommendationHeader->setContentsMargins(0, 0, 0, 0);
    recommendationHeader->setSpacing(8);
    recommendationHeader->addWidget(Theme::label(QStringLiteral("推荐下载"), 14,
                                                 QFont::DemiBold, Theme::Accent,
                                                 recommendationCard));
    recommendationHeader->addStretch();
    if (!preferredGameVersion.isEmpty()) {
        recommendationHeader->addWidget(Theme::badge(
            QStringLiteral("Minecraft %1").arg(preferredGameVersion),
            Theme::Accent, QColor(Theme::Accent.red(), Theme::Accent.green(),
                                  Theme::Accent.blue(), 20),
            recommendationCard,
            QColor(Theme::Accent.red(), Theme::Accent.green(),
                   Theme::Accent.blue(), 55)));
    }
    if (!preferredLoader.isEmpty()) {
        recommendationHeader->addWidget(Theme::badge(
            prettyLoader(preferredLoader), Theme::Blue,
            QColor(Theme::Blue.red(), Theme::Blue.green(), Theme::Blue.blue(), 20),
            recommendationCard,
            QColor(Theme::Blue.red(), Theme::Blue.green(), Theme::Blue.blue(), 55)));
    }
    recommendationCardLayout->addLayout(recommendationHeader);
    recommendationCardLayout->addWidget(mutedLabel(
        QStringLiteral("仅显示匹配当前筛选条件的版本。"),
        recommendationCard));

    auto *recommendationScroll = new QScrollArea(recommendationCard);
    recommendationScroll->setWidgetResizable(true);
    recommendationScroll->setFrameShape(QFrame::NoFrame);
    recommendationScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    recommendationScroll->setMaximumHeight(250);
    recommendationScroll->viewport()->setAutoFillBackground(false);
    auto *recommendationContent = new QWidget();
    recommendationContent->setAttribute(Qt::WA_NoSystemBackground);
    auto *recommendationLayout = new QVBoxLayout(recommendationContent);
    recommendationLayout->setContentsMargins(0, 0, 7, 0);
    recommendationLayout->setSpacing(3);
    recommendationScroll->setWidget(recommendationContent);
    recommendationCardLayout->addWidget(recommendationScroll);
    root->addWidget(recommendationCard);

    auto *versionHeader = new QHBoxLayout();
    versionHeader->setContentsMargins(2, 2, 2, 0);
    versionHeader->setSpacing(10);
    versionHeader->addWidget(Theme::label(QStringLiteral("选择版本"), 16,
                                          QFont::DemiBold, Theme::TextPrimary, dialog));
    versionHeader->addStretch();
    versionHeader->addWidget(mutedLabel(QStringLiteral("点击版本即可下载或安装"), dialog));
    root->addLayout(versionHeader);

    auto *versionScroll = new QScrollArea(dialog);
    versionScroll->setWidgetResizable(true);
    versionScroll->setFrameShape(QFrame::NoFrame);
    versionScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    versionScroll->viewport()->setAutoFillBackground(false);
    auto *versionsContent = new QWidget();
    versionsContent->setAttribute(Qt::WA_NoSystemBackground);
    auto *versionsLayout = new QVBoxLayout(versionsContent);
    versionsLayout->setContentsMargins(0, 0, 7, 0);
    versionsLayout->setSpacing(7);
    versionScroll->setWidget(versionsContent);
    root->addWidget(versionScroll, 1);

    const auto downloadCallback =
        [this](const QUrl &url, const QString &path, const QByteArray &sha1,
               const QString &modName) {
            return startDownload(url, path, sha1, modName);
        };
    requestProjectVersions(projectId, title, m_categoryName, m_projectType,
                           dialog, recommendationLayout, versionsLayout,
                           m_gameDirectory, m_gameVersionIds,
                           preferredGameVersion, preferredLoader, downloadCallback);
    dialog->show();
}

bool DownloadModsPage::startDownload(const QUrl &url,
                                     const QString &fileName,
                                     const QByteArray &sha1,
                                     const QString &modName)
{
    if (m_downloadTask || (m_modpackInstaller && m_modpackInstaller->isBusy())) {
        emit notifyRequested(QStringLiteral("已有下载或安装任务正在进行，请等待完成后再试。"));
        return false;
    }
    if (!url.isValid() || url.host().isEmpty()
        || (url.scheme() != QStringLiteral("https")
            && url.scheme() != QStringLiteral("http"))) {
        emit notifyRequested(QStringLiteral("%1下载链接无效。").arg(m_categoryName));
        return false;
    }
    if (m_projectType == QStringLiteral("modpack")) {
        return startModpackInstall(url, fileName, sha1, modName);
    }

    m_downloadName->setText(QStringLiteral("正在下载：%1").arg(modName));
    m_downloadSpeed->setText(QStringLiteral("正在连接…"));
    m_downloadProgress->setRange(0, 100);
    m_downloadProgress->setValue(0);
    m_downloadPanel->show();
    m_previousBytes = 0;
    m_speedClock.restart();

    auto *task = new DownloadTask(url, fileName, sha1, this);
    m_downloadTask = task;
    m_cancelModDownloadButton->setEnabled(true);
    m_cancelModDownloadButton->show();
    disconnect(m_cancelModDownloadButton, nullptr, this, nullptr);
    connect(m_cancelModDownloadButton, &QPushButton::clicked, this, [this, task]() {
        if (m_downloadTask != task || task->isFinished()) {
            return;
        }
        m_cancelModDownloadButton->setEnabled(false);
        m_downloadSpeed->setText(QStringLiteral("正在取消…"));
        task->cancel();
    });
    connect(task, &DownloadTask::bytesProgressChanged, this,
            [this](qint64 received, qint64 total) {
        if (total > 0) {
            const int percent = static_cast<int>(received * 100 / total);
            m_downloadProgress->setRange(0, 100);
            Theme::setProgressValue(m_downloadProgress, qBound(0, percent, 100));
        } else {
            m_downloadProgress->setRange(0, 0);
        }

        const qint64 elapsed = m_speedClock.elapsed();
        if (elapsed >= 500) {
            const qint64 bytesPerSecond =
                qMax<qint64>(0, received - m_previousBytes) * 1000 / elapsed;
            m_previousBytes = received;
            m_speedClock.restart();
            const QString speed = bytesPerSecond >= 1024 * 1024
                ? QStringLiteral("%1 MB/s").arg(bytesPerSecond / 1024.0 / 1024.0, 0, 'f', 2)
                : QStringLiteral("%1 KB/s").arg(bytesPerSecond / 1024.0, 0, 'f', 1);
            const QString totalText = total > 0
                ? QStringLiteral("%1 / %2")
                      .arg(QLocale().formattedDataSize(received),
                           QLocale().formattedDataSize(total))
                : QLocale().formattedDataSize(received);
            m_downloadSpeed->setText(QStringLiteral("%1  ·  %2").arg(speed, totalText));
        }
    });
    connect(task, &DownloadTask::succeeded, this, [this, modName](const QString &path) {
        m_downloadProgress->setRange(0, 100);
        Theme::setProgressValue(m_downloadProgress, 100);
        m_downloadName->setText(QStringLiteral("下载完成：%1").arg(modName));
        m_downloadSpeed->setText(QDir::toNativeSeparators(path));
        emit modsChanged();
        emit notifyRequested(QStringLiteral("%1 下载并安装完成。").arg(modName));
    });
    connect(task, &DownloadTask::failed, this, [this, modName](const QString &reason) {
        if (reason == QStringLiteral("下载已取消。")) {
            m_downloadName->setText(QStringLiteral("已取消：%1").arg(modName));
            m_downloadSpeed->setText(QStringLiteral("下载已中断"));
            m_downloadProgress->setRange(0, 100);
            Theme::setProgressValue(m_downloadProgress, 0);
            emit notifyRequested(QStringLiteral("%1 下载已取消。").arg(modName));
            return;
        }
        m_downloadName->setText(QStringLiteral("下载失败：%1").arg(modName));
        m_downloadSpeed->setText(reason);
        m_downloadProgress->setRange(0, 100);
        emit notifyRequested(QStringLiteral("%1 下载失败：%2").arg(modName, reason));
    });
    connect(task, &DownloadTask::finished, this, [this, task]() {
        if (m_downloadTask == task) {
            m_downloadTask = nullptr;
            m_cancelModDownloadButton->hide();
            m_cancelModDownloadButton->setEnabled(true);
        }
        task->deleteLater();
    });
    task->start();
    return true;
}

bool DownloadModsPage::startModpackInstall(const QUrl &url,
                                           const QString &fileName,
                                           const QByteArray &sha1,
                                           const QString &displayName)
{
    if (m_gameDirectory.isEmpty()) {
        emit notifyRequested(QStringLiteral("请先在设置中配置 Minecraft 游戏目录。"));
        return false;
    }
    if (m_modpackInstaller) {
        m_modpackInstaller->deleteLater();
        m_modpackInstaller = nullptr;
    }
    {
        m_modpackInstaller = new ModpackInstaller(m_gameDirectory, this);
        connect(m_modpackInstaller, &ModpackInstaller::phaseChanged, this,
                [this](const QString &phase) {
            if (m_modpackProgress) {
                m_modpackProgress->setLabelText(phase);
            }
        });
        connect(m_modpackInstaller, &ModpackInstaller::percentChanged, this,
                [this](int percent) {
            if (m_modpackProgress) {
                m_modpackProgress->setValue(qBound(0, percent, 100));
            }
        });
        connect(m_modpackInstaller, &ModpackInstaller::finished, this,
                [this](const QString &) {
            if (m_modpackProgress) {
                m_modpackProgress->hide();
                m_modpackProgress->deleteLater();
                m_modpackProgress = nullptr;
            }
            emit modsChanged();
            emit notifyRequested(QStringLiteral("整合包安装完成，已添加到主页。"));
        });
        connect(m_modpackInstaller, &ModpackInstaller::failed, this,
                [this](const QString &reason) {
            if (m_modpackProgress) {
                m_modpackProgress->hide();
                m_modpackProgress->deleteLater();
                m_modpackProgress = nullptr;
            }
            emit notifyRequested(QStringLiteral("整合包安装失败：%1").arg(reason));
            QMessageBox::warning(this, QStringLiteral("整合包安装失败"), reason);
        });
        connect(m_modpackInstaller, &ModpackInstaller::cancelled, this, [this]() {
            if (m_modpackProgress) {
                m_modpackProgress->hide();
                m_modpackProgress->deleteLater();
                m_modpackProgress = nullptr;
            }
            emit notifyRequested(QStringLiteral("整合包安装已取消。"));
        });
    }
    if (m_modpackInstaller->isBusy()) {
        emit notifyRequested(QStringLiteral("已有整合包正在安装，请等待完成后再试。"));
        return false;
    }
    m_modpackProgress = new QProgressDialog(
        QStringLiteral("正在准备整合包安装"), QStringLiteral("取消安装"),
        0, 100, window());
    m_modpackProgress->setWindowTitle(QStringLiteral("安装整合包"));
    m_modpackProgress->setWindowModality(Qt::WindowModal);
    m_modpackProgress->setAutoClose(false);
    m_modpackProgress->setAutoReset(false);
    m_modpackProgress->setMinimumDuration(0);
    connect(m_modpackProgress, &QProgressDialog::canceled,
            m_modpackInstaller, &ModpackInstaller::cancel);
    m_modpackProgress->show();
    m_modpackInstaller->start(url, safeDownloadFileName(fileName, QStringLiteral("pack.mrpack")),
                              QString::fromLatin1(sha1), displayName);
    return true;
}
