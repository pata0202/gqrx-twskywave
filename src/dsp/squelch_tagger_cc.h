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
#ifndef SQUELCH_TAGGER_CC_H
#define SQUELCH_TAGGER_CC_H

#include <gnuradio/sync_block.h>
#include <pmt/pmt.h>

class squelch_tagger_cc;

#if GNURADIO_VERSION < 0x030900
typedef boost::shared_ptr<squelch_tagger_cc> squelch_tagger_cc_sptr;
#else
typedef std::shared_ptr<squelch_tagger_cc> squelch_tagger_cc_sptr;
#endif

/*! \brief Key of the stream tag, the value is a pmt bool (true = open). */
const pmt::pmt_t &squelch_tag_key();

squelch_tagger_cc_sptr make_squelch_tagger_cc();

/*! \brief Mark squelch open/close with stream tags.
 *  \ingroup DSP
 *
 * Goes right after simple_squelch_cc, which outputs exact zeros while muted.
 * The samples pass through unchanged. The tags travel with the samples, so
 * blocks further down know the squelch state at the right point in the audio,
 * no matter how much is buffered in between.
 *
 * The state is also tagged on the first sample after every flow graph start.
 */
class squelch_tagger_cc : public gr::sync_block
{
    friend squelch_tagger_cc_sptr make_squelch_tagger_cc();

protected:
    squelch_tagger_cc();

public:
    bool start() override;
    int work(int noutput_items,
             gr_vector_const_void_star &input_items,
             gr_vector_void_star &output_items) override;

private:
    bool d_open;
    bool d_first;   /*!< No tag sent since start */
};

#endif /* SQUELCH_TAGGER_CC_H */
