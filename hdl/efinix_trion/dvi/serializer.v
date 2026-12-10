// This file is part of the vicii-kawari distribution
// (https://github.com/randyrossi/vicii-kawari)
// Copyright (c) 2022 Randy Rossi.
// 
// This program is free software: you can redistribute it and/or modify  
// it under the terms of the GNU General Public License as published by  
// the Free Software Foundation, version 3.
//
// This program is distributed in the hope that it will be useful, but 
// WITHOUT ANY WARRANTY; without even the implied warranty of 
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU 
// General Public License for more details.
//
// You should have received a copy of the GNU General Public License 
// along with this program. If not, see <http://www.gnu.org/licenses/>.

// This is a modified DVI encoder module originally
// written by Sameer Puri.  It is a verilog version
// with all HDMI logic removed, hard coded to
// 3 data channels and uses no vendor IP blocks. It
// also uses a 10x pixel to drive serialization rather
// than a 5x clock. It is expected the tmds and
// tmds_clock outputs will be passed to a differential
// buffer (vendor specific).
//
// https://github.com/sameer
// https://github.com/hdl-util/hdmi
// 
// Serializer - does not use any vendor IP so there
// may be limits on how fast clk_pixel_x10 can be
// due to component switching limits.
//
// CLOCK DOMAIN CROSSING
//
// The three 10 bit words arrive from the clk_pixel domain and are
// loaded into the shift registers once per pixel in the clk_pixel_x10
// domain. The load must not happen while the words are changing.
//
// The load point is found by the fast domain itself. clk_pixel toggles
// pix_toggle on every pixel. The fast domain puts it through a
// synchronizer and looks for the change, which marks (to within one
// fast cycle) where the pixel boundary is. The words are loaded a few
// fast cycles after that, in the middle of the 10 fast cycles they
// are stable for:
//
//    fast edge    0  1  2  3  4  5  6  7  8  9  10
//    words        X--<======== stable ========>--X
//    load                    ^^^^^^^^^^^^^
//
// Counting fast edges from the clk_pixel edge that launched the words,
// pix_toggle is seen on edge 1 to 3 and the load follows 4 edges later
// (give or take the one that is tolerated), so it lands on edge 4 to 8.
// The words are stable from edge 3 to edge 10 provided they and
// pix_toggle reach the fast domain within 3 fast cycles. That is what the
// set_multicycle_path lines in the sdc file allow, so those paths no
// longer need to make it across in a single 3.4ns fast cycle and the
// serializer does not have to be placed right next to the encoders.
// See boards/rev_4G/TMDS.md.
//
// The position within the pixel (ring) free runs and is only forced
// when the detected pixel boundary is more than one fast cycle away
// from where it is expected. It therefore starts by itself, recovers
// by itself if it is ever upset, and is not disturbed by the boundary
// being seen one cycle early or late. Nothing here depends on reset
// or on the phase between the two clocks.
module serializer
(
    input clk_pixel,
    input clk_pixel_x10,
    input reset, // unused
    input [9:0] tmds_internal0,
    input [9:0] tmds_internal1,
    input [9:0] tmds_internal2,
    output reg [2:0] tmds,
    output reg tmds_clock
);

    reg [9:0] tmds_shift0;
    reg [9:0] tmds_shift1;
    reg [9:0] tmds_shift2;

    // Changes on the same clk_pixel edge the tmds words do.
    reg pix_toggle = 1'b0;
    always @(posedge clk_pixel) pix_toggle <= ~pix_toggle;

    // Bring it into the fast domain and find the change.
    (* async_reg="true" *) reg [2:0] pix_toggle_s = 3'b0;
    always @(posedge clk_pixel_x10)
        pix_toggle_s <= { pix_toggle_s[1:0], pix_toggle };

    reg pix_edge = 1'b0;
    always @(posedge clk_pixel_x10)
        pix_edge <= pix_toggle_s[2] ^ pix_toggle_s[1];

    // One hot position within the pixel. ring[0] marks the fast cycle
    // the words are loaded in. pix_edge is expected while ring[9] is set,
    // which makes the next fast cycle the load. One cycle either side is
    // left alone.
    //
    // The decision to force the ring is registered, so the ring is forced
    // one cycle later and to the position one further on. That keeps the
    // compare and the ten way fanout of the force in separate fast cycles.
    reg [9:0] ring = 10'b0;
    reg ring_force = 1'b0;
    always @(posedge clk_pixel_x10)
        ring_force <= pix_edge & ~(ring[8] | ring[9] | ring[0]);
    always @(posedge clk_pixel_x10)
        if (ring_force)
            ring <= 10'b0000000010;
        else
            ring <= { ring[8:0], ring[9] };

    // LOAD PULSE
    //
    // The load pulse is taken from ring[8] and passed through two flops,
    // so it arrives in the same fast cycle ring[0] is set. The second
    // flop is one per shift register. Each copy only drives the ten
    // flops of its own shift register and can be placed next to them,
    // and the ring no longer has to be within one fast cycle of all four
    // shift registers at once. syn_preserve keeps synthesis from merging
    // the copies back into one.
    //
    // When the ring is forced the pulses already in these flops are not
    // corrected, so a pixel or two around a resync can be loaded at the
    // wrong time. That only happens at start up or after an upset, when
    // the output is wrong anyway.
    (* syn_preserve = "true" *) reg load_pre = 1'b0;
    (* syn_preserve = "true" *) reg load0 = 1'b0;
    (* syn_preserve = "true" *) reg load1 = 1'b0;
    (* syn_preserve = "true" *) reg load2 = 1'b0;
    (* syn_preserve = "true" *) reg loadc = 1'b0;
    always @(posedge clk_pixel_x10) begin
        load_pre <= ring[8];
        load0 <= load_pre;
        load1 <= load_pre;
        load2 <= load_pre;
        loadc <= load_pre;
    end

    // Fast clock picks up the data on load signal, just as we finished
    // shifting out the last bit from the previous load.
    always @(posedge clk_pixel_x10) tmds_shift0 <= load0 ? tmds_internal0 : tmds_shift0 >> 1;
    always @(posedge clk_pixel_x10) tmds_shift1 <= load1 ? tmds_internal1 : tmds_shift1 >> 1;
    always @(posedge clk_pixel_x10) tmds_shift2 <= load2 ? tmds_internal2 : tmds_shift2 >> 1;

    // This is a fast clock generator signal
    reg [9:0] tmds_shift_clk_pixel = 10'b0000011111;
    always @(posedge clk_pixel_x10)
        tmds_shift_clk_pixel <=
            loadc ? 10'b0000011111 : tmds_shift_clk_pixel >> 1;

    // OUTPUT PIPELINE
    //
    // The four serial streams go through a few plain flops on their way
    // to the output flops. All four get the same delay, so this changes
    // nothing but latency. It is there for placement: the output flops
    // have to sit at the TMDS pads, but the shift registers get placed
    // next to the encoders, which follow the rest of the clk_pixel video
    // logic and can end up on the far side of the device. Without these
    // stages the gap has to be crossed in one fast cycle, by the stream
    // bits or by the load pulse, and it can be too far for that (every
    // seed of the 27MHZ-S build failed this way). With them each stage
    // is a single fanout net that only has to cover part of the distance.
    // See boards/rev_4G/TMDS.md.
    wire [3:0] ser;
    assign ser = { tmds_shift_clk_pixel[0],
                   tmds_shift2[0], tmds_shift1[0], tmds_shift0[0] };

    (* syn_preserve = "true" *) reg [3:0] ser_p1;
    (* syn_preserve = "true" *) reg [3:0] ser_p2;
    (* syn_preserve = "true" *) reg [3:0] ser_p3;
    always @(posedge clk_pixel_x10) begin
        ser_p1 <= ser;
        ser_p2 <= ser_p1;
        ser_p3 <= ser_p2;
    end

    // Final output for both data and clock signals.
    always @(posedge clk_pixel_x10) tmds[0] <= ser_p3[0];
    always @(posedge clk_pixel_x10) tmds[1] <= ser_p3[1];
    always @(posedge clk_pixel_x10) tmds[2] <= ser_p3[2];
    always @(posedge clk_pixel_x10) tmds_clock <= ser_p3[3];
endmodule
