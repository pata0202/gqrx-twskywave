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

/*
 * Self-check for squelch_tagger_cc + audio_tap_f. Run with ctest, or
 * ./src/audio_tap_f_test in the build directory. Exits non-zero on failure.
 *
 * Muted samples are exact zeros, like the output of simple_squelch_cc. The
 * signal has a short fade that must not split the first transmission. The
 * graph includes a decimating filter, as in the receiver.
 */
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <gnuradio/blocks/complex_to_real.h>
#include <gnuradio/blocks/vector_source.h>
#include <gnuradio/filter/fir_filter_blk.h>
#include <gnuradio/top_block.h>
#include "dsp/audio_tap_f.h"
#include "dsp/squelch_tagger_cc.h"

static const int RATE = 16000;
static const int DECIM = 3;
static int failures = 0;

static void check(bool ok, const char *what, long value)
{
    std::printf("%s  %-48s %ld\n", ok ? "PASS" : "FAIL", what, value);
    if (!ok)
        failures++;
}

static void add(std::vector<gr_complex> &v, int ms, float level)
{
    v.insert(v.end(), (size_t)ms * RATE * DECIM / 1000, gr_complex(level, 0.0f));
}

static std::vector<audio_tap_f::event> run(const std::vector<gr_complex> &in,
                                           bool enabled)
{
    auto tb  = gr::make_top_block("test");
    auto src = gr::blocks::vector_source_c::make(in);
    auto tag = make_squelch_tagger_cc();
    auto re  = gr::blocks::complex_to_real::make(1);
    auto dec = gr::filter::fir_filter_fff::make(DECIM, std::vector<float>(1, 1.0f));
    auto tap = make_audio_tap_f(RATE);
    tap->set_enabled(enabled);
    tap->set_hang_time(200);
    tb->connect(src, 0, tag, 0);
    tb->connect(tag, 0, re, 0);
    tb->connect(re, 0, dec, 0);
    tb->connect(dec, 0, tap, 0);
    tb->run();
    tap->split();
    auto ev = tap->take_events();
    return std::vector<audio_tap_f::event>(ev.begin(), ev.end());
}

int main()
{
    std::vector<gr_complex> sig;
    add(sig, 300, 0.0f);
    add(sig, 1000, 0.5f);
    add(sig, 100, 0.0f);    // fade, shorter than the hang time
    add(sig, 500, 0.5f);
    add(sig, 600, 0.0f);
    add(sig, 400, 2.0f);    // clips
    add(sig, 300, 0.0f);

    auto events = run(sig, true);
    std::vector<long> lengths;
    long starts = 0, seen = 0;
    bool order_ok = true, offset_ok = true;
    int peak = 0, first = 0;
    for (auto &ev : events)
    {
        switch (ev.type)
        {
        case audio_tap_f::EVENT_START:
            order_ok = order_ok && starts == (long)lengths.size();
            starts++;
            seen = 0;
            break;
        case audio_tap_f::EVENT_AUDIO:
            order_ok = order_ok && starts == (long)lengths.size() + 1;
            offset_ok = offset_ok && (long)ev.samples == seen;
            if (seen == 0 && starts == 1)
                first = ev.audio[10];
            seen += ev.audio.size();
            for (auto s : ev.audio)
                peak = std::max(peak, std::abs((int)s));
            break;
        case audio_tap_f::EVENT_END:
            offset_ok = offset_ok && (long)ev.samples == seen;
            lengths.push_back(seen * 1000 / RATE);
            break;
        }
    }
    check(starts == 2, "transmissions", starts);
    check(order_ok, "start, audio, end in order", order_ok);
    check(offset_ok, "offsets and lengths match the audio", offset_ok);
    check(lengths.size() == 2 && std::labs(lengths[0] - 1800) <= 2,
          "length with fade and hang [ms] ~1800", lengths.empty() ? -1 : lengths[0]);
    check(lengths.size() == 2 && std::labs(lengths[1] - 600) <= 2,
          "second length [ms] ~600", lengths.size() < 2 ? -1 : lengths[1]);
    check(first == 16384, "scaling: 0.5 -> 16384", first);
    check(peak == 32767, "clipped, not wrapped", peak);

    // squelch open from the first sample
    std::vector<gr_complex> open;
    add(open, 100, 0.1f);
    events = run(open, true);
    check(!events.empty() && events.front().type == audio_tap_f::EVENT_START,
          "open from the start: events", events.size());

    events = run(sig, false);
    check(events.empty(), "disabled: events", events.size());

    return failures ? 1 : 0;
}
