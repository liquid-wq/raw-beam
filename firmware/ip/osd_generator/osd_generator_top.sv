//
// Copyright (C) 2019-2020  Markus Hiienkari <mhiienka@niksula.hut.fi>
// Modified in 2026 by Liqui (github.com/liquid-wq) for RAW-BEAM:
// popup box with frame, rounded corners and floating symbols.
//
// This file is part of Open Source Scan Converter project.
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.
//

module osd_generator_top (
    // common
    input clk_i,
    input rst_i,
    // avalon slave
    input [31:0] avalon_s_writedata,
    output [31:0] avalon_s_readdata,
    input [7:0] avalon_s_address,
    input [3:0] avalon_s_byteenable,
    input avalon_s_write,
    input avalon_s_read,
    input avalon_s_chipselect,
    output avalon_s_waitrequest_n,
    // OSD interface
    input vclk,
    input [11:0] xpos,
    input [10:0] ypos,
    output reg osd_enable,
    output reg [2:0] osd_color
);

localparam CHAR_ROWS = 30;
localparam CHAR_COLS = 16;
localparam CHAR_SECTIONS = 2;
localparam CHAR_SEC_SEPARATOR = 2;

localparam BG_BLACK =   3'h0;
localparam BG_BLUE =    3'h1;
localparam BG_YELLOW =  3'h6;
localparam BG_WHITE =   3'h7;

localparam OSD_CONFIG_REGNUM =          8'hf0;
localparam OSD_ROW_LSEC_ENABLE_REGNUM = 8'hf1;
localparam OSD_ROW_RSEC_ENABLE_REGNUM = 8'hf2;
localparam OSD_ROW_COLOR_REGNUM =       8'hf3;

reg [31:0] osd_config;
reg [31:0] config_reg[OSD_ROW_LSEC_ENABLE_REGNUM:OSD_ROW_COLOR_REGNUM] /* synthesis ramstyle = "logic" */;

reg [11:0] xpos_osd_area_scaled, xpos_text_scaled;
reg [10:0] ypos_osd_area_scaled, ypos_text_scaled;
reg [7:0] x_ptr[2:5], y_ptr[2:5] /* synthesis ramstyle = "logic" */;
reg osd_text_act_lsec_x_hit, osd_text_act_lsec_en, osd_text_act_rsec_x_hit, osd_text_act_rsec_en, osd_text_act_y_hit;
reg osd_act_lsec_x_hit, osd_act_lsec_en, osd_act_rsec_x_hit, osd_act_rsec_en, osd_act_y_hit;
reg osd_text_act_pp[3:6], osd_act_pp[4:6];
reg [14:0] to_ctr, to_ctr_ms;
reg char_px;

// popup box (osd_config[21])
wire popup_style = osd_config[21];
wire [5:0] sec_sep = popup_style ? 6'd0 : CHAR_SEC_SEPARATOR;   // popup rows are continuous
reg starcol_pp[2:6], frame_pp[4:6], inbox_pp[3:6], corner_pp[4:6], sym_pp[4:6];
wire [4:0] area_row = ypos_osd_area_scaled[7:3];
// The y position only changes at the first pixel of a line, left of everything
// that is drawn, so row lookups may take extra cycles.
reg [4:0] area_row_m1;
reg area_row_nz, row_color;
reg row_en, row_en_prev, side_l, side_r, frame_x, frame_top, band_top;
reg [1:0] cdx;
reg [2:0] area_y;
wire band_bot = area_y[2] & ~row_en & row_en_prev;
wire [1:0] cdy = band_top ? area_y[1:0] : ~area_y[1:0];

wire render_enable = osd_config[0];
wire status_refresh = osd_config[1];
wire menu_active = osd_config[2];
wire [1:0] status_timeout = osd_config[4:3];
wire [2:0] x_offset = osd_config[7:5];
wire [2:0] y_offset = osd_config[10:8];
wire [1:0] x_size = osd_config[12:11];
wire [1:0] y_size = osd_config[14:13];
wire [2:0] border_color = osd_config[17:15];
wire [2:0] highlight_color = osd_config[20:18];

wire [11:0] xpos_scaled_w = (xpos >> x_size)-({3'h0, x_offset} << 3);
wire [10:0] ypos_scaled_w = (ypos >> y_size)-({3'h0, y_offset} << 3);
wire [7:0] rom_rdaddr;
wire [0:7] char_data[7:0];
wire [4:0] char_row = (ypos_text_scaled >> 3);
wire [5:0] char_col = (xpos_text_scaled >> 3) - (((xpos_text_scaled >> 3) >= CHAR_COLS) ? sec_sep : 0);
wire [9:0] char_idx = 32*char_row + char_col;

assign avalon_s_waitrequest_n = 1'b1;

char_array char_array_inst (
    .byteena_a(avalon_s_byteenable),
    .data(avalon_s_writedata),
    .rdaddress(char_idx),
    .rdclock(vclk),
    .wraddress(avalon_s_address),
    .wrclock(clk_i),
    .wren(avalon_s_chipselect && avalon_s_write && (avalon_s_address < CHAR_ROWS*CHAR_COLS*CHAR_SECTIONS)),
    .q(rom_rdaddr)
);

char_rom char_rom_inst (
    .clock(vclk),
    .address(rom_rdaddr),
    .q({char_data[7],char_data[6],char_data[5],char_data[4],char_data[3],char_data[2],char_data[1],char_data[0]})
);

// Pipeline structure
// |    0     |    1     |    2    |    3    |    4    |    5    |   6    |
// |----------|----------|---------|---------|---------|---------|--------|
// > POS_TEXT | POS_AREA |         |         |         |         |        |
// >          |   PTR    |   PTR   |   PTR   |   PTR   |         |        |
// >          |  ENABLE  | ENABLE  | ENABLE  | ENABLE  | ENABLE  | ENABLE |
// >          |  INDEX   |  INDEX  |         |         |         |        |
// >          |          |         | CHARROM | CHARROM | CHAR_PX | COLOR  |
integer idx, pp_idx;
always @(posedge vclk) begin
    xpos_text_scaled <= xpos_scaled_w;
    ypos_text_scaled <= ypos_scaled_w;

    xpos_osd_area_scaled <= xpos_text_scaled + 3'h4;
    ypos_osd_area_scaled <= ypos_text_scaled + 3'h4;

    x_ptr[2] <= xpos_text_scaled[7:0];
    y_ptr[2] <= ypos_text_scaled[7:0];
    for(pp_idx = 3; pp_idx <= 5; pp_idx = pp_idx+1) begin
        x_ptr[pp_idx] <= x_ptr[pp_idx-1];
        y_ptr[pp_idx] <= y_ptr[pp_idx-1];
    end

    osd_text_act_lsec_x_hit <= (xpos_text_scaled < 8*CHAR_COLS);
    osd_text_act_lsec_en <= config_reg[OSD_ROW_LSEC_ENABLE_REGNUM][ypos_text_scaled/8];
    osd_text_act_rsec_x_hit <= (xpos_text_scaled >= 8*(CHAR_COLS+sec_sep)) & (xpos_text_scaled < 8*(2*CHAR_COLS+sec_sep));
    osd_text_act_rsec_en <= config_reg[OSD_ROW_RSEC_ENABLE_REGNUM][ypos_text_scaled/8];
    osd_text_act_y_hit <= (ypos_text_scaled < 8*CHAR_ROWS);
    osd_text_act_pp[3] <= render_enable &
                          (menu_active || (to_ctr_ms > 0)) &
                          ((osd_text_act_lsec_x_hit & osd_text_act_lsec_en) | (osd_text_act_rsec_x_hit & osd_text_act_rsec_en)) & osd_text_act_y_hit;
    for(pp_idx = 4; pp_idx <= 6; pp_idx = pp_idx+1) begin
        osd_text_act_pp[pp_idx] <= osd_text_act_pp[pp_idx-1];
    end

    osd_act_lsec_x_hit <= (xpos_osd_area_scaled/8 < (CHAR_COLS+1));
    osd_act_lsec_en <= config_reg[OSD_ROW_LSEC_ENABLE_REGNUM][area_row_m1];
    osd_act_rsec_x_hit <= (xpos_osd_area_scaled/8 >= (CHAR_COLS+1)) & (xpos_osd_area_scaled/8 < (2*CHAR_COLS+sec_sep+1));
    osd_act_rsec_en <= (config_reg[OSD_ROW_RSEC_ENABLE_REGNUM][area_row_m1] | config_reg[OSD_ROW_RSEC_ENABLE_REGNUM][area_row]);
    area_row_m1 <= (area_row != 0) ? (area_row - 1'b1) : 5'd0;
    area_row_nz <= (area_row != 0);
    row_color <= config_reg[OSD_ROW_COLOR_REGNUM][char_row];
    osd_act_y_hit <= (ypos_osd_area_scaled < 8*(CHAR_ROWS+1));
    osd_act_pp[4] <= render_enable &
                     (menu_active || (to_ctr_ms > 0)) &
                     ((osd_act_lsec_x_hit & osd_act_lsec_en) | (osd_act_rsec_x_hit & osd_act_rsec_en)) & osd_act_y_hit;
    for(pp_idx = 5; pp_idx <= 6; pp_idx = pp_idx+1) begin
        osd_act_pp[pp_idx] <= osd_act_pp[pp_idx-1];
    end

    // Popup style: character columns 0-1 and 30-31 lie outside the box and show
    // only the set pixels of their characters. The box spans text x 14...241 and
    // has a 2-pixel frame (area coordinates start 4 pixels before the text).
    starcol_pp[2] <= (xpos_text_scaled < 16) | ((xpos_text_scaled >= 8*(2*CHAR_COLS-2)) & (xpos_text_scaled < 8*(2*CHAR_COLS)));
    for(pp_idx = 3; pp_idx <= 6; pp_idx = pp_idx+1) begin
        starcol_pp[pp_idx] <= starcol_pp[pp_idx-1];
    end

    row_en <= config_reg[OSD_ROW_LSEC_ENABLE_REGNUM][area_row] | config_reg[OSD_ROW_RSEC_ENABLE_REGNUM][area_row];
    row_en_prev <= area_row_nz & (config_reg[OSD_ROW_LSEC_ENABLE_REGNUM][area_row_m1] | config_reg[OSD_ROW_RSEC_ENABLE_REGNUM][area_row_m1]);
    area_y <= ypos_osd_area_scaled[2:0];
    band_top <= (ypos_osd_area_scaled < 4);
    frame_top <= (ypos_osd_area_scaled < 2);
    side_l <= (xpos_osd_area_scaled >= 18) & (xpos_osd_area_scaled < 22);
    side_r <= (xpos_osd_area_scaled >= 8*(2*CHAR_COLS-2)+2) & (xpos_osd_area_scaled < 8*(2*CHAR_COLS-2)+6);
    // distance from the left (18) or right (8*(2*CHAR_COLS-2)+5) box edge, modulo 4
    cdx <= (xpos_osd_area_scaled < 22) ? (xpos_osd_area_scaled[1:0] - 2'd2) : (2'd1 - xpos_osd_area_scaled[1:0]);
    inbox_pp[3] <= (xpos_osd_area_scaled >= 18) & (xpos_osd_area_scaled < 8*(2*CHAR_COLS-2)+6);
    frame_x <= (xpos_osd_area_scaled < 20) | (xpos_osd_area_scaled >= 8*(2*CHAR_COLS-2)+4);

    frame_pp[4] <= frame_x | frame_top | (band_bot & area_y[1]);
    // rounded corners: pixels outside the curve
    corner_pp[4] <= (side_l | side_r) & (band_top | band_bot) &
                    (((cdy == 2'd0) & (cdx < 2'd2)) | ((cdy == 2'd1) & (cdx == 2'd0)));
    inbox_pp[4] <= inbox_pp[3];
    for(pp_idx = 5; pp_idx <= 6; pp_idx = pp_idx+1) begin
        frame_pp[pp_idx] <= frame_pp[pp_idx-1];
        inbox_pp[pp_idx] <= inbox_pp[pp_idx-1];
        corner_pp[pp_idx] <= corner_pp[pp_idx-1];
    end

    // symbol characters (codes 0x01-0x1f) are always drawn in the frame color
    sym_pp[4] <= (rom_rdaddr != 8'h00) & (rom_rdaddr < 8'h20);
    sym_pp[5] <= sym_pp[4];
    sym_pp[6] <= sym_pp[5];

    char_px <= char_data[y_ptr[5]][x_ptr[5]];

    if (popup_style)
        osd_enable <= inbox_pp[6] ? (osd_act_pp[6] & ~corner_pp[6]) : (osd_text_act_pp[6] & starcol_pp[6] & char_px);
    else
        osd_enable <= osd_act_pp[6];

    if (popup_style) begin
        if (~inbox_pp[6] | frame_pp[6])
            osd_color <= BG_YELLOW;
        else if (osd_text_act_pp[6] & char_px)
            osd_color <= (sym_pp[6] | row_color) ? BG_YELLOW : BG_WHITE;
        else
            osd_color <= BG_BLUE;
    end else if (osd_text_act_pp[6]) begin
        if (char_px) begin
            osd_color <= row_color ? highlight_color : BG_WHITE;
        end else begin
            osd_color <= BG_BLUE;
        end
    end else begin // border
        osd_color <= border_color;
    end
end

// OSD status timeout counters
always @(posedge clk_i)
begin
    if (status_refresh) begin
        to_ctr <= 15'd0;
        case (status_timeout)
            default: to_ctr_ms <= 2000; // 2s
            2'b01:   to_ctr_ms <= 5000; // 5s
            2'b10:   to_ctr_ms <= 10000; // 10s
            2'b11:   to_ctr_ms <= 0;    // off
        endcase
    end else begin
        if (to_ctr == 27000-1) begin
            to_ctr <= 0;
            if (to_ctr_ms != 15'h0)
                to_ctr_ms <= to_ctr_ms - 1'b1;
        end else begin
            to_ctr <= to_ctr + 1'b1;
        end
    end
end

// Avalon register interface
always @(posedge clk_i or posedge rst_i) begin
    if (rst_i) begin
        osd_config <= 32'h0;
    end else begin
        if (avalon_s_chipselect && avalon_s_write && (avalon_s_address==OSD_CONFIG_REGNUM)) begin
            if (avalon_s_byteenable[3])
                osd_config[31:24] <= avalon_s_writedata[31:24];
            if (avalon_s_byteenable[2])
                osd_config[23:16] <= avalon_s_writedata[23:16];
            if (avalon_s_byteenable[1])
                osd_config[15:8] <= avalon_s_writedata[15:8];
            if (avalon_s_byteenable[0])
                osd_config[7:0] <= avalon_s_writedata[7:0];
        end else begin
            osd_config[1] <= 1'b0; // reset timer refresh bit
        end
    end
end

genvar i;
generate
    for (i=OSD_ROW_LSEC_ENABLE_REGNUM; i <= OSD_ROW_COLOR_REGNUM; i++) begin : gen_reg
        always @(posedge clk_i or posedge rst_i) begin
            if (rst_i) begin
                config_reg[i] <= 0;
            end else begin
                if (avalon_s_chipselect && avalon_s_write && (avalon_s_address==i)) begin
                    if (avalon_s_byteenable[3])
                        config_reg[i][31:24] <= avalon_s_writedata[31:24];
                    if (avalon_s_byteenable[2])
                        config_reg[i][23:16] <= avalon_s_writedata[23:16];
                    if (avalon_s_byteenable[1])
                        config_reg[i][15:8] <= avalon_s_writedata[15:8];
                    if (avalon_s_byteenable[0])
                        config_reg[i][7:0] <= avalon_s_writedata[7:0];
                end
            end
        end
    end
endgenerate


always @(*) begin
    if (avalon_s_chipselect && avalon_s_read) begin
        case (avalon_s_address)
            OSD_CONFIG_REGNUM:              avalon_s_readdata = osd_config;
            OSD_ROW_LSEC_ENABLE_REGNUM:     avalon_s_readdata = config_reg[OSD_ROW_LSEC_ENABLE_REGNUM];
            OSD_ROW_RSEC_ENABLE_REGNUM:     avalon_s_readdata = config_reg[OSD_ROW_RSEC_ENABLE_REGNUM];
            OSD_ROW_COLOR_REGNUM:           avalon_s_readdata = config_reg[OSD_ROW_COLOR_REGNUM];
            default:                        avalon_s_readdata = 32'h00000000;
        endcase
    end else begin
        avalon_s_readdata = 32'h00000000;
    end
end

endmodule
