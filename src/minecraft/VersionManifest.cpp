/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 HandsomeTurtle0307
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License.
 */

#include "VersionManifest.h"

#include "network/RacingJsonRequest.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QNetworkAccessManager>

namespace {

const QUrl kOfficialManifestUrl(
    QStringLiteral("https://piston-meta.mojang.com/mc/game/version_manifest_v2.json"));
const QUrl kMirrorManifestUrl(
    QStringLiteral("https://bmclapi2.bangbang93.com/mc/game/version_manifest_v2.json"));

} // namespace

QString versionCategory(const QString &type)
{
    if (type == QStringLiteral("release")) {
        return QStringLiteral("正式版");
    }
    if (type == QStringLiteral("snapshot")) {
        return QStringLiteral("快照版");
    }
    if (type == QStringLiteral("old_beta") || type == QStringLiteral("old_alpha")) {
        return QStringLiteral("远古版");
    }
    return QString();
}

namespace {

bool parseManifestBody(const QByteArray &body,
                       MinecraftVersionManifest *manifest,
                       QString *errorReason)
{
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(body, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        *errorReason = QStringLiteral("版本清单 JSON 解析失败");
        return false;
    }

    const QJsonObject root = document.object();
    const QJsonObject latest = root.value(QStringLiteral("latest")).toObject();
    manifest->latestRelease =
        latest.value(QStringLiteral("release")).toString().trimmed();
    manifest->latestSnapshot =
        latest.value(QStringLiteral("snapshot")).toString().trimmed();

    const QJsonArray versions = root.value(QStringLiteral("versions")).toArray();
    manifest->versions.reserve(versions.size());
    for (const QJsonValue &value : versions) {
        if (!value.isObject()) {
            continue;
        }
        const QJsonObject entry = value.toObject();
        const QString id = entry.value(QStringLiteral("id")).toString().trimmed();
        const QString type = entry.value(QStringLiteral("type")).toString().trimmed();
        const QString url = entry.value(QStringLiteral("url")).toString().trimmed();
        const QString sha1 =
            entry.value(QStringLiteral("sha1")).toString().trimmed().toLower();
        if (id.isEmpty() || url.isEmpty() || sha1.isEmpty()
            || versionCategory(type).isEmpty()) {
            continue;
        }

        MinecraftVersionEntry version;
        version.id = id;
        version.type = type;
        version.jsonUrl = QUrl(url);
        version.jsonSha1 = sha1;
        version.releaseTime = QDateTime::fromString(
            entry.value(QStringLiteral("releaseTime")).toString(), Qt::ISODate);
        if (!version.jsonUrl.isValid()) {
            continue;
        }
        manifest->versions.append(version);
    }

    if (manifest->versions.isEmpty()) {
        *errorReason = QStringLiteral("版本清单中没有可用版本");
        return false;
    }
    return true;
}

} // namespace

VersionManifestClient::VersionManifestClient(QObject *parent)
    : QObject(parent)
    , m_network(new QNetworkAccessManager(this))
{
}

void VersionManifestClient::fetch()
{
    if (m_race) {
        m_race->abort();
        m_race->deleteLater();
        m_race = nullptr;
    }

    m_fetching = true;

    QList<QUrl> urls;
    urls.append(kOfficialManifestUrl);
    urls.append(kMirrorManifestUrl);

    auto *race = new RacingJsonRequest(m_network, urls, this);
    m_race = race;
    connect(race, &RacingJsonRequest::succeeded, this,
            [this, race](const QByteArray &body, const QUrl &) {
        if (race != m_race) {
            return;
        }
        m_race = nullptr;
        race->deleteLater();
        if (!m_fetching) {
            return;
        }
        MinecraftVersionManifest manifest;
        QString errorReason;
        if (!parseManifestBody(body, &manifest, &errorReason)) {
            m_fetching = false;
            emit failed(QStringLiteral("获取版本清单失败：%1。").arg(errorReason));
            return;
        }
        m_fetching = false;
        emit ready(manifest);
    });
    connect(race, &RacingJsonRequest::failed, this,
            [this, race](const QString &reason) {
        if (race != m_race) {
            return;
        }
        m_race = nullptr;
        race->deleteLater();
        if (!m_fetching) {
            return;
        }
        m_fetching = false;
        emit failed(QStringLiteral("获取版本清单失败：%1。").arg(reason));
    });
    race->start();
}

bool VersionManifestClient::isFetching() const
{
    return m_fetching;
}
