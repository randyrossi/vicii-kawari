create_clock -period 69.84 -name clk_col4x_ntsc [get_ports clk_col4x_ntsc]
create_clock -period 56.38 -name clk_col4x_pal [get_ports clk_col4x_pal]

create_clock -period 30.55 -name clk_dot4x_ntsc
create_clock -period 17.46 -name clk_col16x_ntsc
create_clock -period 37.6 -name clk_dvi_ntsc
create_clock -period 3.76 -name clk_dvi10x_ntsc

create_clock -period 31.71 -name clk_dot4x_pal
create_clock -period 14.09 -name clk_col16x_pal
create_clock -period 6.35 -name clk_dot20x_pal
create_clock -period 36.2 -name clk_dvi_pal
create_clock -period 3.62 -name clk_dvi10x_pal

set_clock_groups -exclusive -group {clk_col4x_ntsc clk_dot4x_ntsc clk_col16x_ntsc clk_dvi_ntsc clk_dvi10x_ntsc}
set_clock_groups -exclusive -group {clk_col4x_pal clk_dot4x_pal clk_col16x_pal clk_dot20x_pal clk_dvi_pal clk_dvi10x_pal}

set_false_path -from clk_dot4x_ntsc -to clk_col16x_ntsc
set_false_path -from clk_dot4x_pal -to clk_col16x_pal
set_false_path -from clk_dot4x_pal -to clk_dvi_pal
set_false_path -from clk_dot4x_ntsc -to clk_dvi_ntsc

# TMDS outputs are LVDS x1 bypass (unregistered).  Timing the flop-to-pad
# route lets us screen seeds on output delay.  The -max value is a knob, not
# a board number: it is negative because the launch clock insertion delay
# (~5.3-5.5ns) is charged to the path.  -4.0 caps the flop-to-pad route at
# about 1.5ns.  The placer does not move the flops in response to this, so
# treat it as a pass/fail check when picking seeds.  See TMDS.md.
set_output_delay -clock clk_dvi10x_pal -max -4.0 [get_ports {tmds_data_r tmds_data_g tmds_data_b tmds_clock}]
set_output_delay -clock clk_dvi10x_pal -min 0 [get_ports {tmds_data_r tmds_data_g tmds_data_b tmds_clock}]

# The serializer finds the pixel boundary itself and loads the TMDS words
# 4 to 8 fast cycles after the pixel clock edge that launched them, so
# anything going from the pixel clock to the 10x clock has 3 fast cycles
# to get there. See hdl/efinix_trion/dvi/serializer.v and TMDS.md.
set_multicycle_path -setup -from clk_dvi_pal -to clk_dvi10x_pal 3
set_multicycle_path -hold -end -from clk_dvi_pal -to clk_dvi10x_pal 2
set_multicycle_path -setup -from clk_dvi_ntsc -to clk_dvi10x_ntsc 3
set_multicycle_path -hold -end -from clk_dvi_ntsc -to clk_dvi10x_ntsc 2
