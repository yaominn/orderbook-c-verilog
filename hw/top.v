`timescale 1ns/1ps

module top (
    input         clk,
    input         reset,
    input  [7:0]  in,
    output        bbo_valid,
    output [31:0] bid_price,
    output [30:0] bid_qty,
    output [31:0] ask_price,
    output [30:0] ask_qty,
    output        overflow
);
    wire        msg_valid, msg_invalid;
    wire [7:0]  msg_type, msg_id, msg_side;
    wire [31:0] msg_price;
    wire [23:0] msg_qty;

    parser u_parser (
        .clk(clk), .reset(reset), .in(in),
        .msg_valid(msg_valid), .msg_invalid(msg_invalid),
        .msg_type(msg_type), .msg_id(msg_id), .msg_side(msg_side),
        .msg_price(msg_price), .msg_qty(msg_qty)
    );

    book u_book (
        .clk(clk), .reset(reset),
        .msg_valid(msg_valid), .msg_invalid(msg_invalid),
        .msg_type(msg_type), .msg_id(msg_id), .msg_side(msg_side),
        .msg_price(msg_price), .msg_qty(msg_qty),
        .bbo_valid(bbo_valid),
        .bid_price(bid_price), .bid_qty(bid_qty),
        .ask_price(ask_price), .ask_qty(ask_qty),
        .overflow(overflow)
    );
endmodule