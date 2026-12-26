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
#ifndef UDP_AUDIO_SINK_H
#define UDP_AUDIO_SINK_H

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <gnuradio/sync_block.h>
#include <sys/socket.h>

class udp_audio_sink;

#if GNURADIO_VERSION < 0x030900
typedef boost::shared_ptr<udp_audio_sink> udp_audio_sink_sptr;
#else
typedef std::shared_ptr<udp_audio_sink> udp_audio_sink_sptr;
#endif

/*! \brief Return a shared_ptr to a new instance of udp_audio_sink.
 *  \param host Destination host name or address.
 *  \param port Destination UDP port.
 *  \param gain Linear gain applied before conversion to 16 bit.
 *
 * Throws std::runtime_error if the destination can not be resolved.
 */
udp_audio_sink_sptr make_udp_audio_sink(const std::string &host, int port, float gain);

/*! \brief Send mono audio over UDP, e.g. to a speech recognizer.
 *  \ingroup DSP
 *
 * Headerless signed 16 bit little endian samples at the audio rate, the same
 * format upstream gqrx uses. Sending never blocks: if nobody is listening the
 * packets are lost and the receiver is not affected.
 *
 * When muted, one empty datagram is sent and then nothing until unmuted (as
 * opposed to closed squelch, which is sent as silence), so the listener can
 * tell a scanner hopping between channels from a pause in the conversation.
 * Gaps in time alone can not be used for that, because the audio device may
 * make the flow graph run in bursts.
 */
class udp_audio_sink : public gr::sync_block
{
    friend udp_audio_sink_sptr make_udp_audio_sink(const std::string &host, int port, float gain);

protected:
    udp_audio_sink(const std::string &host, int port, float gain);

public:
    ~udp_audio_sink();

    int work(int noutput_items,
             gr_vector_const_void_star &input_items,
             gr_vector_void_star &output_items);

    void set_muted(bool muted) { d_muted = muted; }

    /*! \brief Samples per packet (10 ms at 48 kHz). */
    static const int PACKET_SAMPLES = 480;

private:
    void send_packet();

    int                     d_socket;
    struct sockaddr_storage d_addr;
    socklen_t               d_addr_len;
    float                   d_gain;
    std::atomic<bool>       d_muted;
    bool                    d_mute_sent;  /*!< Empty datagram sent for current mute. */
    std::vector<uint8_t>    d_packet;
};

#endif /* UDP_AUDIO_SINK_H */
