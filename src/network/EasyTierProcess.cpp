/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 HandsomeTurtle0307
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License.
 */

#include "EasyTierProcess.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QOverload>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QStringList>
#include <QStandardPaths>
#include <QTimer>
#include <QByteArray>

#include <exception>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {

QStringList publicPeerUrls()
{
    // EasyTier 官方公共节点域名已多次变动/失效，这里使用多个社区公共共享节点
    // 同时作为初始对端，任意一个可用即可完成发现与中转。
    return {
        QStringLiteral("tcp://et-hk.clickor.click:11010"),
        QStringLiteral("tcp://225284.xyz:11010"),
        QStringLiteral("tcp://us01.225284.xyz:11010"),
        QStringLiteral("tcp://161.33.207.13:51010"),
        QStringLiteral("tcp://183.230.36.171:11010"),
        QStringLiteral("tcp://ros.scpsl.com.cn:11010"),
    };
}

QString maskedArgumentList(const QStringList &arguments)
{
    QStringList printable;
    printable.reserve(arguments.size());
    for (int i = 0; i < arguments.size(); ++i) {
        if (arguments.at(i) == QStringLiteral("--network-secret")
            && i + 1 < arguments.size()) {
            printable << arguments.at(i) << QStringLiteral("******");
            ++i;
            continue;
        }
        printable << arguments.at(i);
    }
    return printable.join(QLatin1Char(' '));
}

QString normalizedMetric(const QString &text)
{
    const QString value = text.trimmed();
    if (value.isEmpty() || value == QStringLiteral("-") || value == QStringLiteral("*")) {
        return QString();
    }
    return value;
}

qint64 parseByteCount(const QString &text)
{
    static const QRegularExpression pattern(
        QStringLiteral("^([0-9]+(?:\\.[0-9]+)?)\\s*([A-Za-z]*)$"));
    const QRegularExpressionMatch match = pattern.match(text.trimmed());
    if (!match.hasMatch()) {
        return -1;
    }
    const double number = match.captured(1).toDouble();
    const QString unit = match.captured(2).toLower();
    double multiplier = 1.0;
    if (unit.startsWith(QLatin1Char('k'))) {
        multiplier = 1024.0;
    } else if (unit.startsWith(QLatin1Char('m'))) {
        multiplier = 1024.0 * 1024.0;
    } else if (unit.startsWith(QLatin1Char('g'))) {
        multiplier = 1024.0 * 1024.0 * 1024.0;
    }
    return qint64(number * multiplier);
}

QString normalizedVirtualIp(const QString &value)
{
    QString ip = value.trimmed();
    if (ip.isEmpty()) {
        return QStringLiteral("10.126.126.1/24");
    }
    if (!ip.contains(QLatin1Char('/'))) {
        ip += QStringLiteral("/24");
    }
    return ip;
}

QString encodedNetworkName(const QString &name)
{
    bool hasNonAscii = false;
    for (const QChar character : name) {
        if (character.unicode() > 0x7F) {
            hasNonAscii = true;
            break;
        }
    }
    if (!hasNonAscii) {
        return name;
    }
    const QByteArray bytes = name.toUtf8().toBase64(
        QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
    return QStringLiteral("mt-") + QString::fromLatin1(bytes);
}

} // namespace

EasyTierProcess::EasyTierProcess(QObject *parent)
    : QObject(parent)
{
    m_process.setProcessChannelMode(QProcess::MergedChannels);
    connect(&m_process, &QProcess::readyReadStandardOutput,
            this, &EasyTierProcess::readOutput);
    connect(&m_process, &QProcess::readyReadStandardError,
            this, &EasyTierProcess::readOutput);
    connect(&m_process, &QProcess::started, this, [this]() {
        setState(QStringLiteral("starting"));
        attachJobObject();
        emit logLine(QStringLiteral("EasyTier 进程已启动，正在连接共享节点..."));
        if (m_peerTimer) {
            m_peerTimer->start();
        }
        QTimer::singleShot(1200, this, &EasyTierProcess::queryPeers);
    });
    connect(&m_process, &QProcess::errorOccurred, this,
            [this](QProcess::ProcessError error) {
        if (m_stopping) {
            return;
        }
        const QString message = QStringLiteral("EasyTier 进程错误：%1")
                                    .arg(m_process.errorString());
        emit logLine(message);
        if (error != QProcess::Crashed) {
            emit errorOccurred(message);
        }
    });
    connect(&m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this](int exitCode, QProcess::ExitStatus status) {
        if (m_stopping) {
            return;
        }
        const QString message = QStringLiteral("EasyTier 进程已退出，代码 %1（%2）")
                                    .arg(exitCode)
                                    .arg(status == QProcess::CrashExit
                                             ? QStringLiteral("崩溃")
                                             : QStringLiteral("正常退出"));
        emit logLine(message);
        stopPeerMonitor();
        setState(QStringLiteral("error"));
        emit errorOccurred(message);
    });

    m_peerTimer = new QTimer(this);
    m_peerTimer->setInterval(2200);
    connect(m_peerTimer, &QTimer::timeout,
            this, &EasyTierProcess::queryPeers);

    // aboutToQuit also fires when the main window closes. It is a final safety
    // net in addition to the page destructor.
    if (QCoreApplication::instance()) {
        connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit,
                this, &EasyTierProcess::stop);
    }
}

EasyTierProcess::~EasyTierProcess()
{
    stop();
#ifdef Q_OS_WIN
    if (m_jobHandle) {
        CloseHandle(static_cast<HANDLE>(m_jobHandle));
        m_jobHandle = nullptr;
    }
#endif
}

void EasyTierProcess::attachJobObject()
{
#ifdef Q_OS_WIN
    if (!m_jobHandle) {
        m_jobHandle = CreateJobObjectW(nullptr, nullptr);
        if (m_jobHandle) {
            JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
            info.BasicLimitInformation.LimitFlags =
                JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
            SetInformationJobObject(static_cast<HANDLE>(m_jobHandle),
                                    JobObjectExtendedLimitInformation,
                                    &info, sizeof(info));
        }
    }
    if (!m_jobHandle) {
        return;
    }
    const DWORD pid = static_cast<DWORD>(m_process.processId());
    HANDLE processHandle = OpenProcess(
        PROCESS_SET_QUOTA | PROCESS_TERMINATE | PROCESS_QUERY_INFORMATION,
        FALSE, pid);
    if (!processHandle) {
        return;
    }
    if (!AssignProcessToJobObject(static_cast<HANDLE>(m_jobHandle),
                                  processHandle)) {
        emit logLine(QStringLiteral(
            "无法将 EasyTier 加入清理任务组；关闭启动器时仍会尝试正常结束进程。"));
    }
    CloseHandle(processHandle);
#endif
}

void EasyTierProcess::setBinaryPath(const QString &path)
{
    m_binaryPath = path;
}

QString EasyTierProcess::binaryPath() const
{
    return m_binaryPath;
}

bool EasyTierProcess::isRunning() const
{
    return m_process.state() != QProcess::NotRunning;
}

void EasyTierProcess::startCreate(const QString &roomName,
                                  const QString &password,
                                  const QString &virtualIp)
{
    m_localVirtualIp = normalizedVirtualIp(virtualIp).section(QLatin1Char('/'), 0, 0);
    const QString networkName = encodedNetworkName(roomName);
    if (networkName != roomName) {
        emit logLine(QStringLiteral(
            "房间名包含非 ASCII 字符，已使用 Base64 URL-safe 编码传给 EasyTier。"));
    }
    QStringList arguments;
    arguments << QStringLiteral("--network-name") << networkName
              << QStringLiteral("--network-secret") << password
              << QStringLiteral("-i") << normalizedVirtualIp(virtualIp);
    for (const QString &peer : publicPeerUrls()) {
        arguments << QStringLiteral("-p") << peer;
    }
    startWithArguments(arguments);
}

void EasyTierProcess::startJoin(const QString &networkName,
                                const QString &password)
{
    m_localVirtualIp.clear();
    const QString encodedName = encodedNetworkName(networkName);
    if (encodedName != networkName) {
        emit logLine(QStringLiteral(
            "房间名包含非 ASCII 字符，已使用 Base64 URL-safe 编码传给 EasyTier。"));
    }
    QStringList arguments;
    arguments << QStringLiteral("--network-name") << encodedName
              << QStringLiteral("--network-secret") << password
              << QStringLiteral("-d");
    for (const QString &peer : publicPeerUrls()) {
        arguments << QStringLiteral("-p") << peer;
    }
    startWithArguments(arguments);
}

void EasyTierProcess::cleanupOldProcesses()
{
#ifdef Q_OS_WIN
    emit logLine(QStringLiteral("正在强制清理旧的 EasyTier 进程..."));
    try {
        QString taskkill = QStandardPaths::findExecutable(QStringLiteral("taskkill.exe"));
        if (taskkill.isEmpty()) {
            taskkill = QStringLiteral("taskkill.exe");
        }
        QProcess process;
        process.setProgram(taskkill);
        process.setArguments({QStringLiteral("/F"),
                              QStringLiteral("/IM"),
                              QStringLiteral("easytier-core.exe")});
        process.setProcessChannelMode(QProcess::MergedChannels);
        process.start();
        if (!process.waitForStarted(2000)) {
            emit logLine(QStringLiteral("无法启动 taskkill，跳过旧进程清理。"));
            return;
        }
        if (!process.waitForFinished(5000)) {
            process.kill();
            process.waitForFinished(1000);
            emit logLine(QStringLiteral("清理 EasyTier 旧进程超时，继续尝试启动。"));
            return;
        }

        const QString output = QString::fromLocal8Bit(process.readAll()).trimmed();
        if (process.exitCode() == 0) {
            emit logLine(QStringLiteral("已强制结束残留的 EasyTier 进程。"));
        } else if (output.contains(QStringLiteral("not found"), Qt::CaseInsensitive)
                   || output.contains(QStringLiteral("没有运行"))
                   || output.contains(QStringLiteral("找不到"))) {
            emit logLine(QStringLiteral("没有发现需要清理的 EasyTier 旧进程。"));
        } else {
            emit logLine(QStringLiteral("EasyTier 旧进程清理返回代码 %1：%2")
                             .arg(process.exitCode())
                             .arg(output));
        }
    } catch (const std::exception &exception) {
        emit logLine(QStringLiteral("清理 EasyTier 旧进程时出错：%1")
                         .arg(QString::fromLocal8Bit(exception.what())));
    } catch (...) {
        emit logLine(QStringLiteral("清理 EasyTier 旧进程时发生未知错误，继续尝试启动。"));
    }
#else
    emit logLine(QStringLiteral("当前平台不使用 taskkill 清理 EasyTier。"));
#endif
}

void EasyTierProcess::startWithArguments(const QStringList &arguments)
{
    stop();
    if (m_binaryPath.trimmed().isEmpty()
        || !QFileInfo::exists(m_binaryPath)) {
        const QString message = QStringLiteral("EasyTier 可执行文件不存在：%1")
                                    .arg(m_binaryPath);
        emit logLine(message);
        emit errorOccurred(message);
        setState(QStringLiteral("error"));
        return;
    }

    m_stopping = false;
    m_connectedEmitted = false;
    m_cliAvailable = QFileInfo(QFileInfo(m_binaryPath).absolutePath()
                                   + QStringLiteral("/easytier-cli.exe"))
                         .exists();
    if (!m_cliAvailable) {
        emit logLine(QStringLiteral(
            "未找到 easytier-cli.exe，无法查询真实对端节点；将暂时使用日志状态判断。"));
    }

    try {
        cleanupOldProcesses();

        m_process.setWorkingDirectory(QFileInfo(m_binaryPath).absolutePath());
        m_process.setProgram(m_binaryPath);

        QStringList finalArguments = arguments;
        const int listenPort = QRandomGenerator::global()->bounded(20000, 60001);
        finalArguments << QStringLiteral("-l") << QString::number(listenPort);
        emit logLine(QStringLiteral("EasyTier 本地监听端口：%1").arg(listenPort));

        m_process.setArguments(finalArguments);
        emit logLine(QStringLiteral("启动 EasyTier：%1 %2")
                         .arg(QFileInfo(m_binaryPath).fileName(),
                              maskedArgumentList(finalArguments)));
        m_process.start();
    } catch (const std::exception &exception) {
        const QString message = QStringLiteral("启动 EasyTier 时出错：%1")
                                    .arg(QString::fromLocal8Bit(exception.what()));
        emit logLine(message);
        emit errorOccurred(message);
        setState(QStringLiteral("error"));
    } catch (...) {
        const QString message = QStringLiteral("启动 EasyTier 时发生未知错误。");
        emit logLine(message);
        emit errorOccurred(message);
        setState(QStringLiteral("error"));
    }
}

void EasyTierProcess::stop()
{
    m_stopping = true;
    stopPeerMonitor();
    if (m_process.state() != QProcess::NotRunning) {
        m_process.kill();
        m_process.waitForFinished(1500);
    }
    m_stopping = false;
    m_connectedEmitted = false;
    m_previousTraffic.clear();
    m_trafficClock.invalidate();
    emit peersUpdated(QVector<EasyTierPeerInfo>());
    if (m_state != QStringLiteral("disconnected")) {
        setState(QStringLiteral("disconnected"));
    }
}

void EasyTierProcess::readOutput()
{
    const QByteArray data = m_process.readAllStandardOutput()
        + m_process.readAllStandardError();
    if (data.isEmpty()) {
        return;
    }
    const QString text = QString::fromLocal8Bit(data);
    const QStringList lines = text.split(QRegularExpression(QStringLiteral("[\r\n]+")),
                                         Qt::SkipEmptyParts);
    for (const QString &line : lines) {
        emit logLine(line);
        handleLine(line);
    }
}

void EasyTierProcess::handleLine(const QString &line)
{
    const QString lower = line.toLower();
    if (lower.contains(QStringLiteral("error"))
        || lower.contains(QStringLiteral("failed"))
        || lower.contains(QStringLiteral("panic"))) {
        emit logLine(QStringLiteral("EasyTier 输出包含错误信息，请检查上方日志。"));
    }

    const bool connected =
        lower.contains(QStringLiteral("p2p connection established"))
        || lower.contains(QStringLiteral("connection established"))
        || (lower.contains(QStringLiteral("connected"))
            && !lower.contains(QStringLiteral("disconnected"))
            && !lower.contains(QStringLiteral("connect failed")));
    if (connected && !m_connectedEmitted) {
        m_connectedEmitted = true;
        // The log only tells us the local node reached the network. Wait for
        // easytier-cli to report an actual peer before showing the green state.
        if (m_cliAvailable) {
            setState(QStringLiteral("waiting"));
        } else {
            setState(QStringLiteral("connected"));
        }
    }
}

void EasyTierProcess::setState(const QString &state)
{
    if (m_state == state) {
        return;
    }
    m_state = state;
    emit stateChanged(state);
}

void EasyTierProcess::queryPeers()
{
    if (m_process.state() == QProcess::NotRunning || m_cliProcess) {
        return;
    }
    const QFileInfo cliInfo(QFileInfo(m_binaryPath).absolutePath()
                                + QStringLiteral("/easytier-cli.exe"));
    if (!cliInfo.exists()) {
        return;
    }
    m_cliProcess = new QProcess(this);
    m_cliProcess->setWorkingDirectory(cliInfo.absolutePath());
    m_cliProcess->setProcessChannelMode(QProcess::MergedChannels);
    m_cliProcess->setProgram(cliInfo.absoluteFilePath());
    m_cliProcess->setArguments({QStringLiteral("peer")});
    connect(m_cliProcess,
            QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this](int, QProcess::ExitStatus) {
        QProcess *process = m_cliProcess;
        m_cliProcess = nullptr;
        if (!process) {
            return;
        }
        const QString output = QString::fromLocal8Bit(process->readAll());
        process->deleteLater();

        // easytier-cli peer prints a table whose columns start with ipv4,
        // hostname, cost, lat(ms), loss, rx, tx, tunnel, NAT and version.
        int ipv4Column = 0;
        int hostnameColumn = 1;
        int costColumn = 2;
        int latencyColumn = 3;
        int lossColumn = 4;
        int rxColumn = 5;
        int txColumn = 6;
        int tunnelColumn = 7;
        int natColumn = 8;
        bool headerSeen = false;
        const qint64 elapsedMs = m_trafficClock.isValid()
            ? m_trafficClock.elapsed()
            : 0;
        const bool canComputeRate = elapsedMs > 0;
        QHash<QString, QPair<qint64, qint64>> currentTraffic;
        QVector<EasyTierPeerInfo> peers;
        const QRegularExpression ipRegex(
            QStringLiteral("^(?:\\d{1,3}\\.){3}\\d{1,3}$"));
        const QStringList lines = output.split(
            QRegularExpression(QStringLiteral("[\r\n]+")), Qt::SkipEmptyParts);
        for (const QString &line : lines) {
            const QString trimmed = line.trimmed();
            if (!trimmed.startsWith(QLatin1Char('|'))) {
                continue;
            }
            QStringList cells = trimmed.split(QLatin1Char('|'));
            if (!cells.isEmpty() && cells.first().trimmed().isEmpty()) {
                cells.removeFirst();
            }
            if (!cells.isEmpty() && cells.last().trimmed().isEmpty()) {
                cells.removeLast();
            }
            for (QString &cell : cells) {
                cell = cell.trimmed();
            }
            if (!headerSeen) {
                const int ipv4Index = cells.indexOf(QStringLiteral("ipv4"));
                if (ipv4Index < 0) {
                    continue;
                }
                headerSeen = true;
                ipv4Column = ipv4Index;
                const auto findColumn = [&cells](const QStringList &names) {
                    for (int i = 0; i < cells.size(); ++i) {
                        const QString lower = cells.at(i).toLower();
                        for (const QString &name : names) {
                            if (lower == name) {
                                return i;
                            }
                        }
                    }
                    return -1;
                };
                const auto findContains = [&cells](const QString &needle) {
                    for (int i = 0; i < cells.size(); ++i) {
                        if (cells.at(i).toLower().contains(needle)) {
                            return i;
                        }
                    }
                    return -1;
                };
                const int hostnameIndex = findColumn({QStringLiteral("hostname")});
                const int costIndex = findColumn({QStringLiteral("cost")});
                const int latencyIndex = qMax(
                    findColumn({QStringLiteral("lat(ms)"), QStringLiteral("lat_ms"),
                                QStringLiteral("latency")}),
                    findContains(QStringLiteral("lat")));
                const int lossIndex = qMax(
                    findColumn({QStringLiteral("loss"), QStringLiteral("loss_rate")}),
                    findContains(QStringLiteral("loss")));
                const int rxIndex = findColumn({QStringLiteral("rx"), QStringLiteral("rx_bytes")});
                const int txIndex = findColumn({QStringLiteral("tx"), QStringLiteral("tx_bytes")});
                const int tunnelIndex = findColumn({QStringLiteral("tunnel"),
                                                    QStringLiteral("tunnel_proto")});
                const int natIndex = findContains(QStringLiteral("nat"));
                if (hostnameIndex >= 0) hostnameColumn = hostnameIndex;
                if (costIndex >= 0) costColumn = costIndex;
                if (latencyIndex >= 0) latencyColumn = latencyIndex;
                if (lossIndex >= 0) lossColumn = lossIndex;
                if (rxIndex >= 0) rxColumn = rxIndex;
                if (txIndex >= 0) txColumn = txIndex;
                if (tunnelIndex >= 0) tunnelColumn = tunnelIndex;
                if (natIndex >= 0) natColumn = natIndex;
                continue;
            }
            const int maxColumn = qMax(
                ipv4Column,
                qMax(hostnameColumn,
                     qMax(costColumn,
                          qMax(latencyColumn,
                               qMax(lossColumn,
                                    qMax(rxColumn,
                                         qMax(txColumn,
                                              qMax(tunnelColumn, natColumn))))))));
            if (cells.size() <= maxColumn) {
                continue;
            }
            if (!ipRegex.match(cells.at(ipv4Column)).hasMatch()
                && !cells.at(ipv4Column).isEmpty()) {
                continue;
            }
            EasyTierPeerInfo info;
            info.ipv4 = cells.at(ipv4Column);
            info.hostname = cells.at(hostnameColumn);
            info.cost = cells.at(costColumn);
            info.latencyText = normalizedMetric(cells.at(latencyColumn));
            info.lossText = normalizedMetric(cells.at(lossColumn));
            info.tunnel = cells.at(tunnelColumn);
            info.natType = cells.at(natColumn);
            info.isLocal = info.cost.compare(QStringLiteral("Local"),
                                             Qt::CaseInsensitive) == 0;
            info.isPublicServer =
                info.hostname.contains(QStringLiteral("PublicServer"),
                                       Qt::CaseInsensitive)
                || info.hostname.contains(QStringLiteral("public node"),
                                          Qt::CaseInsensitive);
            const qint64 rxBytes = parseByteCount(cells.at(rxColumn));
            const qint64 txBytes = parseByteCount(cells.at(txColumn));
            if (rxBytes >= 0 && txBytes >= 0) {
                const QString key = info.hostname + QLatin1Char('|') + info.ipv4;
                const auto previous = m_previousTraffic.constFind(key);
                if (canComputeRate && previous != m_previousTraffic.constEnd()) {
                    const qint64 rxDelta = qMax<qint64>(0, rxBytes - previous->first);
                    const qint64 txDelta = qMax<qint64>(0, txBytes - previous->second);
                    info.rxBytesPerSecond = rxDelta * 1000 / elapsedMs;
                    info.txBytesPerSecond = txDelta * 1000 / elapsedMs;
                } else {
                    info.rxBytesPerSecond = 0;
                    info.txBytesPerSecond = 0;
                }
                currentTraffic.insert(key, qMakePair(rxBytes, txBytes));
            }
            if (info.ipv4.isEmpty() && !info.isLocal && !info.isPublicServer) {
                continue;
            }
            peers.append(info);
        }
        m_previousTraffic = currentTraffic;
        m_trafficClock.restart();
        emit peersUpdated(peers);

        QStringList peerIps;
        for (const EasyTierPeerInfo &peer : peers) {
            if (peer.isLocal || peer.isPublicServer || peer.ipv4.isEmpty()
                || !ipRegex.match(peer.ipv4).hasMatch()) {
                continue;
            }
            if (peer.ipv4 == QStringLiteral("0.0.0.0")
                || peer.ipv4.startsWith(QStringLiteral("127."))) {
                continue;
            }
            if (!peerIps.contains(peer.ipv4)) {
                peerIps.append(peer.ipv4);
            }
        }

        if (!peerIps.isEmpty()) {
            if (m_state != QStringLiteral("connected")) {
                emit logLine(QStringLiteral("检测到对端节点：%1")
                                 .arg(peerIps.join(QStringLiteral(", "))));
                setState(QStringLiteral("connected"));
            }
        } else if (m_connectedEmitted
                   && (m_state == QStringLiteral("starting")
                       || m_state == QStringLiteral("waiting"))) {
            setState(QStringLiteral("waiting"));
        }
    });
    connect(m_cliProcess, &QProcess::errorOccurred, this,
            [this, cliInfo](QProcess::ProcessError) {
        if (!m_cliErrorLogged) {
            m_cliErrorLogged = true;
            emit logLine(QStringLiteral("easytier-cli peer 执行失败：%1")
                             .arg(cliInfo.absoluteFilePath()));
        }
        if (m_cliProcess) {
            QProcess *process = m_cliProcess;
            m_cliProcess = nullptr;
            process->deleteLater();
        }
    });
    m_cliProcess->start();
}

void EasyTierProcess::stopPeerMonitor()
{
    if (m_peerTimer) {
        m_peerTimer->stop();
    }
    if (m_cliProcess) {
        m_cliProcess->kill();
        m_cliProcess->deleteLater();
        m_cliProcess = nullptr;
    }
}
