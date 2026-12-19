// tb_latency.v: counts clock cycles per message type, from the rising edge
// that reads a message's length byte to the rising edge that puts the new
// best bid/ask on the outputs (bbo_valid goes high)
`timescale 1ns/1ps

module tb_latency;
    reg clk = 0;
    reg reset = 1;
    reg [7:0] in = 0;

    wire        bbo_valid, overflow;
    wire [31:0] bid_price, ask_price;
    wire [30:0] bid_qty, ask_qty;

    top dut (
        .clk(clk),
        .reset(reset),
        .in(in),
        .bbo_valid(bbo_valid),
        .bid_price(bid_price),
        .bid_qty(bid_qty),
        .ask_price(ask_price),
        .ask_qty(ask_qty),
        .overflow(overflow)
    );

    always #5 clk = ~clk;

    integer cycle = 0;       // index of the current rising edge

    // ADD 1 BUY 10000 300, EXECUTE 1 100, CANCEL 1, sent back to back
    reg [7:0] bytes [0:19];
    initial begin
        bytes[0]  = 8'h0a; bytes[1]  = "A"; bytes[2]  = 8'd1; bytes[3]  = "B";
        bytes[4]  = 8'h00; bytes[5]  = 8'h00; bytes[6] = 8'h27; bytes[7] = 8'h10;
        bytes[8]  = 8'h00; bytes[9]  = 8'h01; bytes[10] = 8'h2c;
        bytes[11] = 8'h05; bytes[12] = "E"; bytes[13] = 8'd1;
        bytes[14] = 8'h00; bytes[15] = 8'h00; bytes[16] = 8'd100;
        bytes[17] = 8'h02; bytes[18] = "X"; bytes[19] = 8'd1;
    end

    reg [8*8-1:0] name [0:2];
    integer len   [0:2];
    integer start [0:3];     // edge that read each message's length byte
    integer n_start = 0, n_done = 0;
    initial begin
        name[0] = "ADD";     len[0] = 11;
        name[1] = "EXECUTE"; len[1] = 6;
        name[2] = "CANCEL";  len[2] = 3;
    end

    // At each rising edge: a parser in LEN reads a length byte now; a high
    // bbo_valid means the outputs were updated at the previous edge.
    always @(posedge clk) begin
        if (!reset) begin
            if (dut.u_parser.state == 1'b0 && n_start < 4) begin
                start[n_start] = cycle;
                n_start = n_start + 1;
            end
            if (bbo_valid && n_done < 3) begin
                $display("%-7s %2d bytes: %2d cycles  (bbo %0d %0d %0d %0d)",
                         name[n_done], len[n_done], cycle - start[n_done],
                         bid_price, bid_qty, ask_price, ask_qty);
                n_done = n_done + 1;
                if (n_done == 3) $finish;
            end
        end
        cycle = cycle + 1;
    end

    integer k;
    initial begin
        @(negedge clk);
        reset = 0;
        for (k = 0; k < 20; k = k + 1) begin
            in = bytes[k];
            @(negedge clk);
        end
        repeat (5) @(negedge clk);
        $display("timed out");
        $finish;
    end

endmodule
