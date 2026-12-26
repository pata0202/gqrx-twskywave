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
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

#include <gnuradio/io_signature.h>
#include <netdb.h>
#include <unistd.h>

#include "dsp/udp_audio_sink.h"

udp_audio_sink_sptr make_udp_audio_sink(const std::string &host, int port, float gain)
{
    return gnuradio::get_initial_sptr(new udp_audio_sink(host, port, gain));
}

udp_audio_sink::udp_audio_sink(const std::string &host, int port, float gain)
    : gr::sync_block("udp_audio_sink",
                     gr::io_signature::make(1, 1, sizeof(float)),
                     gr::io_signature::make(0, 0, 0)),
      d_socket(-1),
      d_addr_len(0),
      d_gain(gain),
      d_muted(false),
      d_mute_sent(false)
{
    struct addrinfo hints;
    struct addrinfo *res = nullptr;

    if (port < 1 || port > 65535)
        throw std::runtime_error("invalid UDP port " + std::to_string(port));

    std::memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_DGRAM;

    int err = getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &res);
    if (err != 0)
        throw std::runtime_error("can not resolve " + host + ": " + gai_strerror(err));

    std::memcpy(&d_addr, res->ai_addr, res->ai_addrlen);
    d_addr_len = res->ai_addrlen;
    d_socket = socket(res->ai_family, SOCK_DGRAM, 0);
    freeaddrinfo(res);

    if (d_socket < 0)
        throw std::runtime_error("can not create UDP socket");

    d_packet.reserve(PACKET_SAMPLES * 2);
}

udp_audio_sink::~udp_audio_sink()
{
    if (d_socket >= 0)
        close(d_socket);
}

void udp_audio_sink::send_packet()
{
    // Errors are ignored on purpose: a missing listener must not disturb the
    // receiver.
    (void) !sendto(d_socket, d_packet.data(), d_packet.size(), MSG_DONTWAIT,
                   (struct sockaddr *)&d_addr, d_addr_len);
    d_packet.clear();
}

int udp_audio_sink::work(int noutput_items,
                         gr_vector_const_void_star &input_items,
                         gr_vector_void_star &output_items)
{
    const float *in = (const float *)input_items[0];

    (void) output_items;

    if (d_muted)
    {
        if (!d_mute_sent)
        {
            d_packet.clear();
            send_packet();
            d_mute_sent = true;
        }
        return noutput_items;
    }
    d_mute_sent = false;

    for (int i = 0; i < noutput_items; i++)
    {
        float x = in[i] * d_gain;
        if (!std::isfinite(x))
            x = 0.0f;
        x = std::max(-1.0f, std::min(1.0f, x));

        const uint16_t s = (uint16_t)(int16_t)std::lrint(x * 32767.0f);
        d_packet.push_back(s & 0xff);
        d_packet.push_back(s >> 8);

        if (d_packet.size() == PACKET_SAMPLES * 2)
            send_packet();
    }

    return noutput_items;
}
