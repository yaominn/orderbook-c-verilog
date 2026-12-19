`timescale 1ns/1ps

module book #(
    parameter N_LEVELS = 32
) (
    input             clk,
    input             reset,
    input             msg_valid,
    input             msg_invalid,
    input      [7:0]  msg_type,
    input      [7:0]  msg_id,
    input      [7:0]  msg_side,
    input      [31:0] msg_price,
    input      [23:0] msg_qty,

    output reg        bbo_valid,
    output     [31:0] bid_price,
    output     [30:0] bid_qty,
    output     [31:0] ask_price,
    output     [30:0] ask_qty,
    output            overflow
);
    localparam [7:0] TYPE_ADD     = 8'h41;  // 'A'
    localparam [7:0] TYPE_CANCEL  = 8'h58;  // 'X'
    localparam [7:0] TYPE_EXECUTE = 8'h45;  // 'E'
    localparam [7:0] SIDE_BUY     = 8'h42;  // 'B'

    // order table, indexed by ID
    reg        t_valid [0:255];
    reg        t_bid   [0:255];   // 1 = bid, 0 = ask
    reg [31:0] t_price [0:255];
    reg [23:0] t_qty   [0:255];

    // the stored order for this message's ID
    wire        o_valid = t_valid[msg_id];
    wire        o_bid   = t_bid[msg_id];
    wire [31:0] o_price = t_price[msg_id];
    wire [23:0] o_qty   = t_qty[msg_id];
    wire        full    = msg_qty >= o_qty;   // EXECUTE removes the whole order

    wire do_add     = msg_valid && msg_type == TYPE_ADD     && !o_valid;
    wire do_cancel  = msg_valid && msg_type == TYPE_CANCEL  &&  o_valid;
    wire do_execute = msg_valid && msg_type == TYPE_EXECUTE &&  o_valid;

    // the one operation sent to a level array
    reg        op_en, op_add, op_bid;
    reg [31:0] op_price;
    reg [23:0] op_amt;

    always @(*) begin
        op_en    = 1'b0;
        op_add   = 1'b0;
        op_bid   = 1'b0;
        op_price = 32'd0;
        op_amt   = 24'd0;

        if (do_add) begin
            op_en    = 1'b1;
            op_add   = 1'b1;
            op_bid   = (msg_side == SIDE_BUY);
            op_price = msg_price;
            op_amt   = msg_qty;
        end
        else if (do_cancel) begin
            op_en    = 1'b1;
            op_bid   = o_bid;
            op_price = o_price;
            op_amt   = o_qty;
        end
        else if (do_execute) begin
            op_en    = 1'b1;
            op_bid   = o_bid;
            op_price = o_price;
            op_amt   = full ? o_qty : msg_qty;
        end
    end

    integer i;

    always @(posedge clk) begin
        if (reset) begin
            for (i = 0; i < 256; i = i + 1) t_valid[i] <= 1'b0;
            bbo_valid <= 1'b0;
        end
        else begin
            bbo_valid <= msg_valid | msg_invalid;   // a line for every message

            if (do_add) begin
                t_valid[msg_id] <= 1'b1;
                t_bid[msg_id]   <= (msg_side == SIDE_BUY);
                t_price[msg_id] <= msg_price;
                t_qty[msg_id]   <= msg_qty;
            end
            else if (do_cancel) begin
                t_valid[msg_id] <= 1'b0;
            end
            else if (do_execute) begin
                if (full) t_valid[msg_id] <= 1'b0;
                else      t_qty[msg_id]   <= o_qty - msg_qty;
            end
        end
    end

    wire bid_overflow, ask_overflow;
    assign overflow = bid_overflow | ask_overflow;

    level_array #(.N(N_LEVELS), .IS_BID(1)) bids (
        .clk(clk),
        .reset(reset),
        .en(op_en && op_bid),
        .is_add(op_add),
        .p(op_price),
        .amt(op_amt),
        .best_price(bid_price),
        .best_qty(bid_qty),
        .overflow(bid_overflow)
    );

    level_array #(.N(N_LEVELS), .IS_BID(0)) asks (
        .clk(clk),
        .reset(reset),
        .en(op_en && !op_bid),
        .is_add(op_add),
        .p(op_price),
        .amt(op_amt),
        .best_price(ask_price),
        .best_qty(ask_qty),
        .overflow(ask_overflow)
    );

endmodule