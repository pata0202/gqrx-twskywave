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
#ifndef AUDIO_STREAM_SERVER_H
#define AUDIO_STREAM_SERVER_H

#include <QJsonObject>
#include <QObject>
#include <QSet>
#include <QSettings>
#include <QString>
#include <QStringList>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

#include "dsp/audio_tap_f.h"

/*! \brief TCP server that sends received transmissions to other programs.
 *
 * Meant for speech recognition and the like. Clients only listen. The
 * protocol is described in resources/audio-stream.md.
 */
class AudioStreamServer : public QObject
{
    Q_OBJECT

public:
    explicit AudioStreamServer(audio_tap_f_sptr tap, QObject *parent = nullptr);
    ~AudioStreamServer() override;

    void readSettings(QSettings *settings);

    /*! \brief Start or stop the server.
     *  \returns false if the port could not be opened.
     */
    bool setEnabled(bool enabled);
    bool isEnabled() const { return d_server.isListening(); }

    /*! \brief Set frequency and mode reported to clients.
     *
     * A change ends the transmission in progress.
     */
    void setTuning(qint64 freq, const QString &mode);

    /*! \brief End the transmission in progress, e.g. when the receiver stops. */
    void endTransmission();

private slots:
    void acceptConnection();
    void poll();
    void ping();

private:
    void sendEvents();
    void send(QTcpSocket *socket, const QByteArray &data);
    void broadcast(const QByteArray &data);
    QByteArray startMessage(bool partial) const;

    audio_tap_f_sptr   d_tap;
    QTcpServer         d_server;
    QSet<QTcpSocket *> d_clients;
    QTimer             d_poll_timer;
    QTimer             d_ping_timer;

    int                d_port;
    QStringList        d_allowed_hosts;

    qint64             d_freq;
    QString            d_mode;
    qint64             d_new_freq;     /*!< Applied by poll() */
    QString            d_new_mode;     /*!< Applied by poll() */

    /* current transmission */
    bool               d_active;
    qint64             d_id;
    qint64             d_start_ms;
};

#endif // AUDIO_STREAM_SERVER_H
