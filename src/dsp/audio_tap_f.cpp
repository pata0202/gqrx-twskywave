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
#include <chrono>
#include <cmath>
#include <gnuradio/io_signature.h>
#include "dsp/audio_tap_f.h"
#include "dsp/squelch_tagger_cc.h"

/* Audio is dropped when this many events are waiting (10 s at 20 ms each) */
#define MAX_QUEUED_EVENTS 500

audio_tap_f_sptr make_audio_tap_f(int sample_rate)
{
    return gnuradio::get_initial_sptr(new audio_tap_f(sample_rate));
}

audio_tap_f::audio_tap_f(int sample_rate)
    : gr::sync_block("audio_tap_f",
          gr::io_signature::make(1, 1, sizeof(float)),
          gr::io_signature::make(0, 0, 0)),
      d_rate(sample_rate),
      d_chunk(sample_rate / 50),
      d_enabled(false),
      d_open(false),
      d_active(false),
      d_hang(sample_rate / 2),
      d_hang_left(0),
      d_samples(0)
{
}

bool audio_tap_f::start()
{
    // squelch_tagger_cc sends the real state with the first sample
    std::lock_guard<std::mutex> lock(d_mutex);
    d_open = false;
    return true;
}

void audio_tap_f::set_enabled(bool enabled)
{
    std::lock_guard<std::mutex> lock(d_mutex);
    if (!enabled)
        end_transmission();
    d_enabled = enabled;
}

void audio_tap_f::set_hang_time(int ms)
{
    std::lock_guard<std::mutex> lock(d_mutex);
    d_hang = (int64_t)ms * d_rate / 1000;
}

void audio_tap_f::split()
{
    std::lock_guard<std::mutex> lock(d_mutex);
    end_transmission();
}

std::deque<audio_tap_f::event> audio_tap_f::take_events()
{
    std::deque<event> events;
    std::lock_guard<std::mutex> lock(d_mutex);
    events.swap(d_events);
    return events;
}

void audio_tap_f::push(event_type type, uint64_t samples)
{
    using namespace std::chrono;
    event ev;
    ev.type = type;
    ev.time_ms = duration_cast<milliseconds>(
                     system_clock::now().time_since_epoch()).count();
    ev.samples = samples;
    d_events.push_back(std::move(ev));
}

void audio_tap_f::flush_audio()
{
    if (!d_buf.empty() && d_events.size() < MAX_QUEUED_EVENTS)
    {
        push(EVENT_AUDIO, d_samples - d_buf.size());
        d_events.back().audio = d_buf;
    }
    d_buf.clear();
}

void audio_tap_f::end_transmission()
{
    if (!d_active)
        return;

    flush_audio();
    push(EVENT_END, d_samples);
    d_active = false;
}

int audio_tap_f::work(int noutput_items,
                      gr_vector_const_void_star &input_items,
                      gr_vector_void_star &output_items)
{
    const float *in = (const float *) input_items[0];
    const uint64_t first = nitems_read(0);

    std::vector<gr::tag_t> tags;
    get_tags_in_window(tags, 0, 0, noutput_items, squelch_tag_key());
    // stable: tags moved to the same sample by the resampler keep their order
    std::stable_sort(tags.begin(), tags.end(), gr::tag_t::offset_compare);
    size_t next_tag = 0;

    std::lock_guard<std::mutex> lock(d_mutex);
    for (int i = 0; i < noutput_items; i++)
    {
        while (next_tag < tags.size() && tags[next_tag].offset <= first + i)
            d_open = pmt::to_bool(tags[next_tag++].value);

        if (!d_enabled)
            continue;

        if (d_open)
        {
            if (!d_active)
            {
                d_active = true;
                d_samples = 0;
                push(EVENT_START, 0);
            }
            d_hang_left = d_hang;
        }
        else if (d_active && d_hang_left-- <= 0)
        {
            end_transmission();
        }

        if (d_active)
        {
            float s = std::max(-1.0f, std::min(1.0f, in[i]));
            d_buf.push_back((int16_t)std::lrint(s * 32767.0f));
            d_samples++;
            if (d_buf.size() >= d_chunk)
                flush_audio();
        }
    }

    return noutput_items;
}
