/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 HandsomeTurtle0307
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License.
 */

#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QPair>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <QVector>

class QTimer;

struct EasyTierPeerInfo
{
    QString ipv4;
    QString hostname;
    QString cost;
    QString latencyText;
    QString lossText;
    QString tunnel;
    QString natType;
    qint64 rxBytesPerSecond = -1;
    qint64 txBytesPerSecond = -1;
    bool isLocal = false;
    bool isPublicServer = false;
};

class EasyTierProcess : public QObject
{
    Q_OBJECT

public:
    explicit EasyTierProcess(QObject *parent = nullptr);
    ~EasyTierProcess() override;

    void setBinaryPath(const QString &path);
    QString binaryPath() const;

    bool isRunning() const;
    void startCreate(const QString &roomName, const QString &password,
                     const QString &virtualIp);
    void startJoin(const QString &networkName, const QString &password);
    void stop();

signals:
    void logLine(const QString &line);
    void stateChanged(const QString &state);
    void errorOccurred(const QString &message);
    void peersUpdated(const QVector<EasyTierPeerInfo> &peers);

private:
    void startWithArguments(const QStringList &arguments);
    void cleanupOldProcesses();
    void readOutput();
    void handleLine(const QString &line);
    void setState(const QString &state);
    void attachJobObject();
    void queryPeers();
    void stopPeerMonitor();

    QProcess m_process;
    QProcess *m_cliProcess = nullptr;
    QTimer *m_peerTimer = nullptr;
    QString m_binaryPath;
    QString m_state = QStringLiteral("disconnected");
    QString m_localVirtualIp;
    bool m_stopping = false;
    bool m_connectedEmitted = false;
    bool m_cliAvailable = true;
    bool m_cliErrorLogged = false;
    QHash<QString, QPair<qint64, qint64>> m_previousTraffic;
    QElapsedTimer m_trafficClock;
#ifdef Q_OS_WIN
    void *m_jobHandle = nullptr;
#endif
};
