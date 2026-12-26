/* -*- c++ -*- */
/*
 * Gqrx SDR: Software defined radio receiver powered by GNU Radio and Qt
 *           https://gqrx.dk/
 *
 * Gqrx is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3, or (at your option)
 * any later version.
 *
 * Gqrx is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Gqrx; see the file COPYING.  If not, write to
 * the Free Software Foundation, Inc., 51 Franklin Street,
 * Boston, MA 02110-1301, USA.
 */
#include <iostream>

#include <QDateTime>
#include <QDebug>
#include <QHostAddress>
#include <QJsonDocument>
#include <QtEndian>

#include "audio_stream_server.h"

#define PROTOCOL_VERSION    1
#define DEFAULT_PORT        7357
#define DEFAULT_HANG_MS     500
#define POLL_INTERVAL_MS    20
#define PING_INTERVAL_MS    5000
#define MAX_BACKLOG         (4 * 1024 * 1024)   /* about 2 minutes of audio */

static QByteArray jsonLine(const QJsonObject &obj)
{
    return QJsonDocument(obj).toJson(QJsonDocument::Compact) + '\n';
}

static QString isoTime(qint64 ms)
{
    return QDateTime::fromMSecsSinceEpoch(ms, Qt::UTC).toString(Qt::ISODateWithMs);
}

AudioStreamServer::AudioStreamServer(audio_tap_f_sptr tap, QObject *parent) :
    QObject(parent),
    d_tap(tap),
    d_port(DEFAULT_PORT),
    d_allowed_hosts("127.0.0.1"),
    d_freq(0),
    d_new_freq(0),
    d_active(false),
    d_id(0),
    d_start_ms(0)
{
    connect(&d_server, &QTcpServer::newConnection, this, &AudioStreamServer::acceptConnection);
    connect(&d_poll_timer, &QTimer::timeout, this, &AudioStreamServer::poll);
    connect(&d_ping_timer, &QTimer::timeout, this, &AudioStreamServer::ping);
}

AudioStreamServer::~AudioStreamServer()
{
    setEnabled(false);
}

void AudioStreamServer::readSettings(QSettings *settings)
{
    bool ok;

    settings->beginGroup("audio_stream");

    int port = settings->value("port", DEFAULT_PORT).toInt(&ok);
    if (ok && port > 0 && port < 65536)
        d_port = port;
    else
        qWarning() << "Invalid audio_stream/port, using" << d_port;

    d_allowed_hosts = settings->value("allowed_hosts", d_allowed_hosts).toStringList();

    int hang = settings->value("hang_ms", DEFAULT_HANG_MS).toInt(&ok);
    d_tap->set_hang_time(ok ? qBound(0, hang, 5000) : DEFAULT_HANG_MS);

    settings->endGroup();
}

bool AudioStreamServer::setEnabled(bool enabled)
{
    if (enabled == isEnabled())
        return true;

    if (enabled)
    {
        if (!d_server.listen(QHostAddress::Any, d_port))
        {
            qWarning() << "Audio stream: can not listen on port" << d_port
                       << "-" << d_server.errorString();
            return false;
        }
        d_tap->set_enabled(true);
        d_poll_timer.start(POLL_INTERVAL_MS);
        d_ping_timer.start(PING_INTERVAL_MS);
        std::cout << "Audio stream on TCP port " << d_port << std::endl;
        return true;
    }

    d_server.close();
    d_poll_timer.stop();
    d_ping_timer.stop();
    d_tap->set_enabled(false);
    sendEvents();

    const auto clients = d_clients;
    d_clients.clear();
    for (auto socket : clients)
        socket->disconnectFromHost();   // sends what is still buffered first

    return true;
}

void AudioStreamServer::setTuning(qint64 freq, const QString &mode)
{
    // One remote command can change the frequency in several steps. Taking
    // over only the last one in poll() keeps the steps from reaching clients.
    d_new_freq = freq;
    d_new_mode = mode;
}

void AudioStreamServer::endTransmission()
{
    d_tap->split();
}

void AudioStreamServer::poll()
{
    if (d_new_freq != d_freq || d_new_mode != d_mode)
    {
        d_tap->split();
        sendEvents();   // everything up to here belongs to the old tuning
        d_freq = d_new_freq;
        d_mode = d_new_mode;
    }
    sendEvents();
}

void AudioStreamServer::ping()
{
    broadcast(jsonLine({{"type", "ping"}}));
}

void AudioStreamServer::sendEvents()
{
    const auto events = d_tap->take_events();

    for (const auto &ev : events)
    {
        switch (ev.type)
        {
        case audio_tap_f::EVENT_START:
            d_active = true;
            d_id++;
            d_start_ms = ev.time_ms;
            broadcast(startMessage(false));
            break;

        case audio_tap_f::EVENT_AUDIO:
        {
            QByteArray pcm((int)(ev.audio.size() * sizeof(int16_t)), Qt::Uninitialized);
            for (size_t i = 0; i < ev.audio.size(); i++)
                qToLittleEndian<qint16>(ev.audio[i], pcm.data() + i * sizeof(int16_t));
            broadcast(jsonLine({
                {"type", "audio"},
                {"id", d_id},
                {"offset", (qint64)ev.samples},
                {"bytes", (qint64)pcm.size()},
            }) + pcm);
            break;
        }

        case audio_tap_f::EVENT_END:
            broadcast(jsonLine({
                {"type", "end"},
                {"id", d_id},
                {"time", isoTime(ev.time_ms)},
                {"samples", (qint64)ev.samples},
            }));
            d_active = false;
            break;
        }
    }
}

QByteArray AudioStreamServer::startMessage(bool partial) const
{
    return jsonLine({
        {"type", "start"},
        {"id", d_id},
        {"time", isoTime(d_start_ms)},
        {"frequency", d_freq},
        {"mode", d_mode},
        {"partial", partial},
    });
}

void AudioStreamServer::broadcast(const QByteArray &data)
{
    const auto clients = d_clients; // send() can remove a client
    for (auto socket : clients)
        send(socket, data);
}

void AudioStreamServer::send(QTcpSocket *socket, const QByteArray &data)
{
    if (socket->bytesToWrite() > MAX_BACKLOG)
    {
        qWarning() << "Audio stream: client too slow, disconnecting"
                   << socket->peerAddress().toString();
        socket->abort();    // removed by the disconnected() handler
        return;
    }
    socket->write(data);
}

void AudioStreamServer::acceptConnection()
{
    while (auto socket = d_server.nextPendingConnection())
    {
        bool allowed = false;
        for (const auto &host : d_allowed_hosts)
            allowed = allowed || socket->peerAddress().isEqual(QHostAddress(host));

        connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        if (!allowed)
        {
            std::cout << "*** Audio stream connection attempt from "
                      << socket->peerAddress().toString().toStdString()
                      << " (not in allowed list)" << std::endl;
            socket->abort();
            continue;
        }

        connect(socket, &QTcpSocket::disconnected, this,
                [this, socket]() { d_clients.remove(socket); });
        // Clients have nothing to say; throw it away so it can't pile up
        connect(socket, &QTcpSocket::readyRead, socket,
                [socket]() { socket->readAll(); });

        d_clients.insert(socket);
        send(socket, jsonLine({
            {"type", "hello"},
            {"version", PROTOCOL_VERSION},
            {"rate", d_tap->sample_rate()},
            {"channels", 1},
            {"format", "s16le"},
        }));
        if (d_active)
            send(socket, startMessage(true));
    }
}
