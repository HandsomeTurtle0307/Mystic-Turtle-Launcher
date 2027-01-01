/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 HandsomeTurtle0307
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License.
 */

#pragma once

#include <QDateTime>
#include <QMetaType>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QUrl>
#include <QVector>

#include "network/RacingJsonRequest.h"

class QNetworkAccessManager;
class QNetworkReply;

struct MinecraftVersionEntry
{
    QString id;
    QString type;
    QUrl jsonUrl;
    QString jsonSha1;
    QDateTime releaseTime;
};

struct MinecraftVersionManifest
{
    QString latestRelease;
    QString latestSnapshot;
    QVector<MinecraftVersionEntry> versions;
};

Q_DECLARE_METATYPE(MinecraftVersionManifest);

// Maps the manifest's raw type ("release", "snapshot", "old_beta",
// "old_alpha") to the Chinese category used by the UI.
QString versionCategory(const QString &type);

// Fetches the complete Mojang version manifest from the official endpoint,
// the BMCLAPI mirror, and any other configured source concurrently, using the
// first valid response.
class VersionManifestClient : public QObject
{
    Q_OBJECT

public:
    explicit VersionManifestClient(QObject *parent = nullptr);

    void fetch();
    bool isFetching() const;

signals:
    void ready(const MinecraftVersionManifest &manifest);
    void failed(const QString &reason);

private:
    QNetworkAccessManager *m_network = nullptr;
    QPointer<RacingJsonRequest> m_race;
    bool m_fetching = false;
};
