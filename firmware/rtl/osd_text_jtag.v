//
// Copyright (C) 2026  Liqui (github.com/liquid-wq)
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

// 4-byte mailbox from the JTAG port to the CPU, built on a virtual JTAG node
// (type 8, manufacturer 110, instance 0x52).
//
// Virtual IR 1 (DATA): 32-bit DR, LSB first.
//   Capture-DR loads {14'h0000, key, 4'hA, 2'b00, shown, busy, 8'h00}.
//   Update-DR stores the shifted word in the mailbox if busy was 0 at capture.
// Virtual IR 2 (STATUS): same 32-bit capture, nothing is stored.
// Other virtual IR values select a 1-bit bypass register.
//
// key: remote control key reported by the CPU (0 = none), read by the host.
// shown: a popup window is on screen (popup mode), read by the host.
//
// CPU side: rx_status = {echo, empty, mailbox byte selected by byte_sel}.
// The CPU toggles pop_toggle after reading the four bytes; echo follows
// pop_toggle once the mailbox state has been updated.

module osd_text_jtag (
    input clk,
    input pop_toggle,
    input [1:0] byte_sel,
    input [1:0] key,
    input shown,
    output [9:0] rx_status
);

localparam IR_DATA = 2'd1;
localparam IR_STATUS = 2'd2;

wire tck, tdi;
wire [1:0] ir_in;
wire vs_cdr, vs_sdr, vs_udr;
wire ir_word = (ir_in == IR_DATA) || (ir_in == IR_STATUS);

reg [31:0] sr;
reg bypass;
reg [31:0] mbox;
reg wr_tog = 1'b0;
reg ack_tog = 1'b0;
reg ack_s1, ack_s2, accepted;

wire busy = wr_tog ^ ack_s2;

sld_virtual_jtag #(
    .sld_auto_instance_index("NO"),
    .sld_instance_index(8'h52),
    .sld_ir_width(2)
) vjtag (
    .tck(tck),
    .tdi(tdi),
    .ir_in(ir_in),
    .tdo(ir_word ? sr[0] : bypass),
    .ir_out(2'b00),
    .virtual_state_cdr(vs_cdr),
    .virtual_state_sdr(vs_sdr),
    .virtual_state_e1dr(),
    .virtual_state_pdr(),
    .virtual_state_e2dr(),
    .virtual_state_udr(vs_udr),
    .virtual_state_cir(),
    .virtual_state_uir(),
    .tms(),
    .jtag_state_tlr(),
    .jtag_state_rti(),
    .jtag_state_sdrs(),
    .jtag_state_cdr(),
    .jtag_state_sdr(),
    .jtag_state_e1dr(),
    .jtag_state_pdr(),
    .jtag_state_e2dr(),
    .jtag_state_udr(),
    .jtag_state_sirs(),
    .jtag_state_cir(),
    .jtag_state_sir(),
    .jtag_state_e1ir(),
    .jtag_state_pir(),
    .jtag_state_e2ir(),
    .jtag_state_uir()
);

// JTAG side
reg [1:0] key_s1, key_s2;
reg shown_s1, shown_s2;

always @(posedge tck) begin
    ack_s1 <= ack_tog;
    ack_s2 <= ack_s1;
    key_s1 <= key;
    key_s2 <= key_s1;
    shown_s1 <= shown;
    shown_s2 <= shown_s1;

    if (vs_cdr) begin
        sr <= {14'h0000, key_s2, 4'hA, 2'b00, shown_s2, busy, 8'h00};
        accepted <= ~busy;
        bypass <= 1'b0;
    end else if (vs_sdr) begin
        sr <= {tdi, sr[31:1]};
        bypass <= tdi;
    end else if (vs_udr && (ir_in == IR_DATA) && accepted) begin
        mbox <= sr;
        wr_tog <= ~wr_tog;
        accepted <= 1'b0;
    end
end

// CPU side (clk domain, same as the PIO driving pop_toggle and byte_sel)
reg wr_s1, wr_s2, pop_prev, echo;
reg [1:0] settle;
wire empty = ~(wr_s2 ^ ack_tog);

always @(posedge clk) begin
    wr_s1 <= wr_tog;
    wr_s2 <= wr_s1;

    if (pop_toggle != pop_prev) begin
        pop_prev <= pop_toggle;
        ack_tog <= wr_s2;
        settle <= 2'd3;
    end else if (settle != 2'd0) begin
        settle <= settle - 1'b1;
        if (settle == 2'd1)
            echo <= pop_prev;
    end
end

// mbox only changes while empty is set, so the byte read by the CPU is stable
assign rx_status = {echo, empty, mbox[8*byte_sel +: 8]};

endmodule
