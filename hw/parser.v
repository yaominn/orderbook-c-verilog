`timescale 1ns/1ps

module parser (
    input             clk,
    input             reset,        // synchronous, active-high
    input      [7:0]  in,           // one byte per clock

    output reg        msg_valid,    // 1 for one cycle: a good message was decoded
    output reg        msg_invalid,  // 1 for one cycle: a bad message was skipped
    output reg [7:0]  msg_type,     // 'A', 'X' or 'E'
    output reg [7:0]  msg_id,       // order ID, 0..255
    output reg [7:0]  msg_side,     // 'B' or 'S' (ADD only)
    output reg [31:0] msg_price,    // price in cents (ADD only)
    output reg [23:0] msg_qty       // quantity (ADD and EXECUTE)
);

    localparam LEN  = 1'b0;           
    localparam BODY = 1'b1;                 

    reg state, next_state;

    // type and side bytes are ASCII codes
    localparam [7:0] TYPE_ADD     = 8'h41;  // 'A'
    localparam [7:0] TYPE_CANCEL  = 8'h58;  // 'X'
    localparam [7:0] TYPE_EXECUTE = 8'h45;  // 'E'
    localparam [7:0] SIDE_BUY     = 8'h42;  // 'B'
    localparam [7:0] SIDE_SELL    = 8'h53;  // 'S'

    // body length (bytes after the length byte) each type must have
    localparam [7:0] LEN_ADD     = 8'd10;
    localparam [7:0] LEN_CANCEL  = 8'd2;
    localparam [7:0] LEN_EXECUTE = 8'd5;

    // largest allowed quantity
    localparam [23:0] MAX_QTY = 24'd8388607;

    reg [7:0] len;                       
    reg [7:0] pos;                      

    wire last_byte = (pos == len - 8'd1); // 1 when pos is the last byte 

    wire [23:0] qty_final = {msg_qty[15:0], in};
    wire        qty_ok    = (qty_final != 24'd0) && (qty_final <= MAX_QTY);
    wire good =
        (msg_type == TYPE_ADD     && len == LEN_ADD
                                  && (msg_side == SIDE_BUY || msg_side == SIDE_SELL)
                                  && msg_price != 32'd0
                                  && qty_ok)
     || (msg_type == TYPE_CANCEL  && len == LEN_CANCEL)
     || (msg_type == TYPE_EXECUTE && len == LEN_EXECUTE
                                  && qty_ok);


//state register block 
    always @(posedge clk) begin 
        if (reset) state <= LEN;
        else state <= next_state;
    end 

//next_state logic block     
    always @(*) begin 
        case (state) 
            LEN: next_state = (in == 8'd0) ? LEN : BODY;
            BODY: next_state = (last_byte) ? LEN : BODY;
            default: next_state = LEN;
        endcase
    end

//datapath block 

    always @(posedge clk) begin
        if (reset) begin
            len <= 8'd0;
            pos <= 8'd0;
        end
        else if (state == LEN) begin
            len <= in;                      // save the length byte
            pos <= 8'd0;                    // the next byte is pos 0, the type
        end
        else begin                          // BODY: store the byte, then count
            if      (pos == 8'd0)                         msg_type  <= in;
            else if (pos == 8'd1)                         msg_id    <= in;
            else if (msg_type == TYPE_ADD && pos == 8'd2) msg_side  <= in;
            else if (msg_type == TYPE_ADD && pos <= 8'd6) msg_price <= {msg_price[23:0], in};
            else if (msg_type == TYPE_ADD)                msg_qty   <= {msg_qty[15:0], in};
            else if (msg_type == TYPE_EXECUTE)            msg_qty   <= {msg_qty[15:0], in};

            pos <= pos + 8'd1;              // next byte gets the next position
        end
    end


//msg_valid or msg_invalid pulses 
    always @(posedge clk) begin 
        msg_valid <= 1'b0;
        msg_invalid <= 1'b0;

        if (reset) begin 
            // nothing , msgvalid and msginvalid stays 0 
        end

        else begin 
            if (state == LEN && in == 8'd0) begin 
                msg_invalid <= 1'b1;
            end
            else if (state == BODY && last_byte) begin
                msg_valid <= good;
                msg_invalid <= !good; 
            end
        end
    end


endmodule 
