/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 HandsomeTurtle0307
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License.
 */

#include "RacingJsonRequest.h"

#include <QJsonDocument>
#include <QJsonParseError>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>

namespace {

constexpr int kTransferTimeoutMs = 12000;

QString defaultUserAgent()
{
    return QStringLiteral("MysticTurtle/" MYSTIC_TURTLE_VERSION " (mod downloader)");
}

} // namespace

namespace MultiSource {

QList<QUrl> modrinthApiUrls(const QUrl &officialUrl)
{
    QList<QUrl> urls;
    urls.append(officialUrl);
    if (officialUrl.host().compare(QStringLiteral("api.modrinth.com"),
                                   Qt::CaseInsensitive) == 0) {
        QUrl mirror = officialUrl;
        mirror.setScheme(QStringLiteral("https"));
        mirror.setHost(QStringLiteral("mod.mcimirror.top"));
        mirror.setPath(QStringLiteral("/modrinth") + officialUrl.path());
        urls.append(mirror);
    }
    return urls;
}

} // namespace MultiSource

RacingJsonRequest::RacingJsonRequest(QNetworkAccessManager *network,
                                     const QList<QUrl> &urls,
                                     QObject *parent)
    : QObject(parent)
    , m_network(network)
    , m_urls(urls)
{
}

void RacingJsonRequest::start()
{
    if (m_started || m_done) {
        return;
    }
    m_started = true;

    if (!m_network || m_urls.isEmpty()) {
        m_done = true;
        emit failed(QStringLiteral("无法发起网络请求。"));
        return;
    }

    for (const QUrl &url : m_urls) {
        QNetworkRequest request(url);
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                             QNetworkRequest::NoLessSafeRedirectPolicy);
        request.setHeader(QNetworkRequest::UserAgentHeader, defaultUserAgent());
        request.setTransferTimeout(kTransferTimeoutMs);

        QNetworkReply *reply = m_network->get(request);
        if (!reply) {
            m_errors.append(QStringLiteral("无法发起请求"));
            continue;
        }
        ++m_pending;
        m_replies.append(reply);
        connect(reply, &QNetworkReply::finished, this,
                [this, reply]() { handleReply(reply); });
    }

    if (m_pending == 0) {
        m_done = true;
        emit failed(m_errors.isEmpty() ? QStringLiteral("无法发起网络请求。")
                                       : m_errors.join(QStringLiteral("；")));
    }
}

void RacingJsonRequest::abort()
{
    if (m_done) {
        return;
    }
    m_done = true;
    for (const QPointer<QNetworkReply> &reply : m_replies) {
        if (!reply) {
            continue;
        }
        if (reply->isRunning()) {
            reply->abort();
        }
        reply->deleteLater();
    }
}

bool RacingJsonRequest::isFinished() const
{
    return m_done;
}

void RacingJsonRequest::handleReply(QNetworkReply *reply)
{
    if (!reply) {
        return;
    }
    reply->deleteLater();
    if (m_done) {
        return;
    }

    const QUrl sourceUrl = reply->request().url();
    if (reply->error() != QNetworkReply::NoError) {
        m_errors.append(reply->errorString());
        --m_pending;
    } else {
        const int status =
            reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status < 200 || status >= 300) {
            m_errors.append(QStringLiteral("HTTP %1").arg(status));
            --m_pending;
        } else {
            const QByteArray body = reply->readAll();
            QJsonParseError parseError;
            QJsonDocument::fromJson(body, &parseError);
            if (parseError.error != QJsonParseError::NoError) {
                m_errors.append(QStringLiteral("返回内容不是有效的 JSON"));
                --m_pending;
            } else {
                m_done = true;
                for (const QPointer<QNetworkReply> &other : m_replies) {
                    if (other && other.data() != reply && other->isRunning()) {
                        other->abort();
                    }
                }
                emit succeeded(body, sourceUrl);
                return;
            }
        }
    }

    if (m_pending <= 0 && !m_done) {
        m_done = true;
        emit failed(m_errors.isEmpty()
                        ? QStringLiteral("请求失败。")
                        : m_errors.join(QStringLiteral("；")));
    }
}
