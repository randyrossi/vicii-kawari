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

`timescale 1ns / 1ps

`include "common.vh"

// For our hires 80 column mode, we don't need another cycle type
// counter.  We can re-use the VIC's by fetching chars, pixels and
// colors all within each half cycle of phi.  We can access
// our dedicated video ram at a much highr speed and we don't have to
// share it with the CPU.  So we will fetch these 3 pieces of info on
// C and G cycles regardless of their type.  So that means we fetch on:
// VIC_LG, VIC_HRC, VIC_HGC, VIC_HGI & VIC_HRX. Any other cycle type
// is unused (but could be used for other things later)
// This module not only generates the addresses, but it also handles
// fetching the data read from video memory. The data is then handed
// to the pixel sequencer.
//
// ENHANCED SPRITES (see doc/ENHANCED_SPRITES.md)
//
// Outside of the display fetch window above, this module also fetches
// two extra bitplanes for sprites that have their enhanced sprite
// enable bit set. This happens on the same half cycles the legacy
// sprite data bytes are fetched from DRAM (VIC_HS1, VIC_LS2, VIC_HS3)
// so one byte for each extra plane arrives along side every legacy
// sprite byte:
//
//    On [2] set plane 1 addr for fetch on [4]
//    On [6] set plane 2 addr for fetch on [8]
//
// NOTE: hires_color_data and hires_pixel_data are re-used to carry
// this data to the sprite module, so despite their names:
//
//    Inside the display window (cycle 14 high to cycle 54 low)
//        hires_color_data = color data (or 1st pixel byte, 32k modes)
//        hires_pixel_data = pixel data
//    During an enhanced sprite's s-access half cycles
//        hires_color_data = sprite bitplane 1 byte
//        hires_pixel_data = sprite bitplane 2 byte
//
// Both are valid by [8] and held until [4] of the next half cycle so
// sprites.v can shift them in on [0] at the same time it shifts in
// the legacy byte. The two uses never overlap since no sprite fetch
// cycle falls inside the display window. The hires pixel sequencer
// ignores anything fetched outside the display window.
//
// The extra planes can be anywhere in video memory. Each sprite has a
// 9 bit base (sprite_enh_base) that is added to its 8 bit legacy sprite
// pointer. The 9 bit sum (the carry is dropped) selects one of 512
// blocks of 128 bytes, plane 1 in the first 64 bytes and plane 2 in
// the last 64:
//
//    e       : (sprite_enh_base[sprite] + sprite_ptr) & 511
//    plane 1 : e * 128 + mc
//    plane 2 : e * 128 + 64 + mc
//
// So a program that animates a sprite by changing the legacy sprite
// pointer gets the matching extra planes with no other register write.

module hires_addressgen
           #(
           parameter ram_width = `VIDEO_RAM_WIDTH
           )
           (
           input clk_dot4x,
           input clk_phi,
	   input [15:0] phi_phase_start,
           input [6:0] cycle_num,
           input [2:0] char_pixel_base,
           input [3:0] matrix_base,
           input [3:0] color_base,
           input [2:0] rc,
           input [10:0] vc,
           input [14:0] fvc,
           input char_case, // this comes from the existing cb[0]
           output reg [ram_width-1:0] video_mem_addr, // extended video ram address
	   input [7:0] video_mem_data,
	   input [2:0] hires_mode,
`ifdef ENHANCED_SPRITES
           input [3:0] cycle_type,
           input [2:0] sprite_cnt,
           input [13:0] sprite_s_addr, // {sprite ptr, mc} from addressgen
           input [7:0] sprite_enh, // per sprite enhanced enable
           input [63:0] sprite_enh_base_lo, // per sprite plane base 7:0
           input [7:0] sprite_enh_base_hi, // per sprite plane base bit 8
`endif
	   output reg [7:0] hires_pixel_data,
	   output reg [7:0] hires_color_data
       );

`ifdef ENHANCED_SPRITES
// cycle_type, sprite_cnt, the sprite pointer and sprite_mc are all
// set on phi_phase_start[0] and are valid from [1].
// The legacy address generator already selects them for the current
// sprite so we take them from there.
wire [7:0] sprite_ptr_cur;
wire [5:0] sprite_mc_cur;
assign sprite_ptr_cur = sprite_s_addr[13:6];
assign sprite_mc_cur = sprite_s_addr[5:0];

// Block of 128 bytes holding both extra planes of the current sprite.
reg [8:0] sprite_enh_base_cur;
wire [8:0] sprite_enh_blk;
// An explicit 8 way mux. An indexed part select of the 64 bit vector
// synthesizes to something much larger.
always @*
    case (sprite_cnt)
    3'd0: sprite_enh_base_cur = {sprite_enh_base_hi[0], sprite_enh_base_lo[7:0]};
    3'd1: sprite_enh_base_cur = {sprite_enh_base_hi[1], sprite_enh_base_lo[15:8]};
    3'd2: sprite_enh_base_cur = {sprite_enh_base_hi[2], sprite_enh_base_lo[23:16]};
    3'd3: sprite_enh_base_cur = {sprite_enh_base_hi[3], sprite_enh_base_lo[31:24]};
    3'd4: sprite_enh_base_cur = {sprite_enh_base_hi[4], sprite_enh_base_lo[39:32]};
    3'd5: sprite_enh_base_cur = {sprite_enh_base_hi[5], sprite_enh_base_lo[47:40]};
    3'd6: sprite_enh_base_cur = {sprite_enh_base_hi[6], sprite_enh_base_lo[55:48]};
    3'd7: sprite_enh_base_cur = {sprite_enh_base_hi[7], sprite_enh_base_lo[63:56]};
    endcase
assign sprite_enh_blk = sprite_enh_base_cur + {1'b0, sprite_ptr_cur};

wire sprite_plane_fetch;
assign sprite_plane_fetch = sprite_enh[sprite_cnt] &&
    (cycle_type == `VIC_HS1 || cycle_type == `VIC_LS2 ||
     cycle_type == `VIC_HS3);
`endif

always @(posedge clk_dot4x)
begin
    if ((cycle_num == 14 && clk_phi) ||
	    (cycle_num > 14 && cycle_num < 54) ||
                    (cycle_num == 54 && ~clk_phi)) begin
            // Note, it takes 2 cycles from the time we set
	    // an address for block ram to have set our data.
            // On [2] set color addr for fetch on [4]
	    // On [4] set char ptr addr for fetch on [6]
            // On [6] set char pixel addr for fetch on [8]
	    if (phi_phase_start[2])
                case (hires_mode)
		3'b000, 3'b001:
		   // TEXT mode or 16k bitmap w/ 16 color. Color data.
                   video_mem_addr <= {`BIT_EXT_64K color_base, vc};
                3'b010, 3'b011: begin
                   // 32k Bitmap modes, 1st pixel data byte fetch
                   video_mem_addr <= {`BIT_EXT2_64K fvc};
                   end
                default:
                   ; // unused in this mode
                endcase
	    else if (phi_phase_start[4]) begin
                // Only used for 000 text mode
                video_mem_addr <= {`BIT_EXT_64K matrix_base, vc};
                // NOTE: For modes 10 and 11, this is pixel data, not color.
                // For mode 01, this is unused.
		hires_color_data <= video_mem_data;
            end else if (phi_phase_start[6]) begin
		case (hires_mode)
		3'b000:
		   // TEXT mode pixel fetch
                   // No need to store the char ptr. We fetch it every
		   // time anyway.
                   video_mem_addr <= {`BIT_EXT_64K char_pixel_base,
                                      char_case |
                                      hires_color_data[`HIRES_ALTC_BIT],
                                      video_mem_data, rc};
                3'b001, 3'b100:
                   // 16k Bitmap mode. Pixel data fetch. Take 14:1 for 16k counter.
                   video_mem_addr <= {`BIT_EXT3_64K fvc[14:1]};
                3'b010, 3'b011:
                   // 32k Bitmap modes, 2nd byte pixel data fetch.
                   video_mem_addr <= {`BIT_EXT2_64K fvc | 15'b1};
                default:
                   ; // Invalid mode
                endcase
	    end else if (phi_phase_start[8])
		hires_pixel_data <= video_mem_data;  // ready by 10
        end
`ifdef ENHANCED_SPRITES
        else if (sprite_plane_fetch) begin
            // Enhanced sprite bitplane fetches. See notes at top.
            if (phi_phase_start[2])
                // plane 1, first half of the block
                video_mem_addr <= {sprite_enh_blk, 1'b0, sprite_mc_cur};
            else if (phi_phase_start[4])
                hires_color_data <= video_mem_data; // plane 1
            else if (phi_phase_start[6])
                // plane 2, second half of the block
                video_mem_addr <= {sprite_enh_blk, 1'b1, sprite_mc_cur};
            else if (phi_phase_start[8])
                hires_pixel_data <= video_mem_data; // plane 2
        end
`endif
end

endmodule
