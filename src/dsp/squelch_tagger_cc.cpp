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
#include <cstring>
#include <gnuradio/io_signature.h>
#include "dsp/squelch_tagger_cc.h"

const pmt::pmt_t &squelch_tag_key()
{
    static const pmt::pmt_t key = pmt::string_to_symbol("gqrx_squelch");
    return key;
}

squelch_tagger_cc_sptr make_squelch_tagger_cc()
{
    return gnuradio::get_initial_sptr(new squelch_tagger_cc());
}

squelch_tagger_cc::squelch_tagger_cc()
    : gr::sync_block("squelch_tagger_cc",
          gr::io_signature::make(1, 1, sizeof(gr_complex)),
          gr::io_signature::make(1, 1, sizeof(gr_complex))),
      d_open(false),
      d_first(true)
{
}

bool squelch_tagger_cc::start()
{
    d_first = true;
    return true;
}

int squelch_tagger_cc::work(int noutput_items,
                            gr_vector_const_void_star &input_items,
                            gr_vector_void_star &output_items)
{
    const gr_complex *in = (const gr_complex *) input_items[0];

    for (int i = 0; i < noutput_items; i++)
    {
        bool open = in[i] != gr_complex(0.0f, 0.0f);
        if (open != d_open || d_first)
        {
            d_open = open;
            d_first = false;
            add_item_tag(0, nitems_written(0) + i, squelch_tag_key(),
                         pmt::from_bool(open));
        }
    }
    std::memcpy(output_items[0], in, sizeof(gr_complex) * noutput_items);

    return noutput_items;
}
