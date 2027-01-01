/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 HandsomeTurtle0307
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License.
 */

#pragma once

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QUrl>

class QNetworkAccessManager;
class QNetworkReply;

namespace MultiSource {

// Returns the official URL plus any known mirrors (currently Modrinth's
// MCIM API mirror) that serve the same JSON payload.
QList<QUrl> modrinthApiUrls(const QUrl &officialUrl);

} // namespace MultiSource

// Sends the same JSON request to several equivalent endpoints concurrently and
// resolves with the first valid JSON response. Remaining requests are aborted
// once a winner is found.
class RacingJsonRequest : public QObject
{
    Q_OBJECT

public:
    explicit RacingJsonRequest(QNetworkAccessManager *network,
                               const QList<QUrl> &urls,
                               QObject *parent = nullptr);

    void start();
    void abort();
    bool isFinished() const;

signals:
    void succeeded(const QByteArray &body, const QUrl &sourceUrl);
    void failed(const QString &reason);

private:
    void handleReply(QNetworkReply *reply);

    QNetworkAccessManager *m_network = nullptr;
    QList<QUrl> m_urls;
    QList<QPointer<QNetworkReply>> m_replies;
    QStringList m_errors;
    int m_pending = 0;
    bool m_started = false;
    bool m_done = false;
};
