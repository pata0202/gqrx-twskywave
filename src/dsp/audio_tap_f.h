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
#ifndef AUDIO_TAP_F_H
#define AUDIO_TAP_F_H

#include <cstdint>
#include <deque>
#include <mutex>
#include <vector>
#include <gnuradio/sync_block.h>

class audio_tap_f;

#if GNURADIO_VERSION < 0x030900
typedef boost::shared_ptr<audio_tap_f> audio_tap_f_sptr;
#else
typedef std::shared_ptr<audio_tap_f> audio_tap_f_sptr;
#endif

/*! \brief Return a shared_ptr to a new instance of audio_tap_f.
 *  \param sample_rate Input sample rate.
 */
audio_tap_f_sptr make_audio_tap_f(int sample_rate);

/*! \brief Cut demodulated audio into transmissions for the audio stream server.
 *  \ingroup DSP
 *
 * A transmission starts when the squelch opens (tags from squelch_tagger_cc)
 * and ends when it has been closed for the hang time, so short fades do not
 * split it. The result is queued as events until somebody calls take_events().
 */
class audio_tap_f : public gr::sync_block
{
    friend audio_tap_f_sptr make_audio_tap_f(int sample_rate);

protected:
    audio_tap_f(int sample_rate);

public:
    enum event_type { EVENT_START, EVENT_AUDIO, EVENT_END };

    struct event
    {
        event_type           type;
        int64_t              time_ms; /*!< START, END: wall clock, ms since epoch */
        uint64_t             samples; /*!< AUDIO: offset in transmission. END: length */
        std::vector<int16_t> audio;   /*!< AUDIO: at most 20 ms */
    };

    bool start() override;
    int work(int noutput_items,
             gr_vector_const_void_star &input_items,
             gr_vector_void_star &output_items) override;

    int  sample_rate() const { return d_rate; }
    void set_enabled(bool enabled);
    void set_hang_time(int ms);

    /*! \brief End the current transmission now.
     *
     * If the squelch is open a new one starts with the next sample.
     */
    void split();

    /*! \brief Return the queued events and empty the queue. */
    std::deque<event> take_events();

private:
    void push(event_type type, uint64_t samples);
    void flush_audio();
    void end_transmission();

    std::mutex           d_mutex;
    const int            d_rate;
    const size_t         d_chunk;       /*!< Samples per AUDIO event */
    bool                 d_enabled;
    bool                 d_open;        /*!< Squelch state */
    bool                 d_active;      /*!< Transmission in progress */
    int64_t              d_hang;        /*!< Hang time in samples */
    int64_t              d_hang_left;
    uint64_t             d_samples;     /*!< Length of transmission so far */
    std::vector<int16_t> d_buf;
    std::deque<event>    d_events;
};

#endif /* AUDIO_TAP_F_H */
