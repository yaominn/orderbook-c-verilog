// tb_book.v: testbench for top.v (parser + book)
`timescale 1ns/1ps

module tb_book;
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

    reg [8*256-1:0] in_name, out_name;
    integer in_file, out_file;
    integer c;
    reg     cut_off;

    // last line printed, repeated if the file ends mid-message
    reg [31:0] last_bid_price = 0, last_ask_price = 0;
    reg [30:0] last_bid_qty = 0,   last_ask_qty = 0;

    // one line per message: bid_price bid_qty ask_price ask_qty
    always @(posedge clk) begin
        if (bbo_valid) begin
            $fdisplay(out_file, "%0d %0d %0d %0d", bid_price, bid_qty, ask_price, ask_qty);
            last_bid_price = bid_price;
            last_bid_qty   = bid_qty;
            last_ask_price = ask_price;
            last_ask_qty   = ask_qty;
        end
    end

    initial begin
        if (!$value$plusargs("in=%s", in_name) || !$value$plusargs("out=%s", out_name)) begin
            $display("Usage: vvp sim +in=FILE.bin +out=FILE.txt");
            $finish;
        end
        in_file  = $fopen(in_name, "rb");
        out_file = $fopen(out_name, "w");
        if (in_file == 0) begin
            $display("Can't open %0s", in_name);
            $finish;
        end

        $dumpfile("hw/book.vcd");
        $dumpvars(0, tb_book);

        @(negedge clk);
        reset = 0;

        // one byte per clock, changed on the falling edge
        c = $fgetc(in_file);
        while (c != -1) begin
            in = c[7:0];
            @(negedge clk);
            c = $fgetc(in_file);
        end

        cut_off = (dut.u_parser.state == 1'b1);

        // two more rising edges: parser pulse, then the book's line
        @(posedge clk);
        @(posedge clk);
        #1;
        if (cut_off)
            $fdisplay(out_file, "%0d %0d %0d %0d",
                      last_bid_price, last_bid_qty, last_ask_price, last_ask_qty);

        if (overflow)
            $display("OVERFLOW: more price levels than N_LEVELS");

        $fclose(in_file);
        $fclose(out_file);
        $finish;
    end

endmodule