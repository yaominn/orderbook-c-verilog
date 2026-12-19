`timescale 1ns/1ps

module tb_level_array;
    localparam N = 5;

    reg         clk = 0;
    reg         reset = 1;
    reg         en = 0;
    reg         is_add = 0;
    reg  [31:0] p = 0;
    reg  [23:0] amt = 0;

    wire [31:0] best_price;
    wire [30:0] best_qty;
    wire        overflow;

    level_array #(.N(N), .IS_BID(1)) dut (
        .clk(clk),
        .reset(reset),
        .en(en),
        .is_add(is_add),
        .p(p),
        .amt(amt),
        .best_price(best_price),
        .best_qty(best_qty),
        .overflow(overflow)
    );

    always #5 clk = ~clk;

    integer k;

    // apply one operation for one cycle, then print every slot
    task op(input a, input [31:0] price_in, input [23:0] amt_in);
        begin
            @(negedge clk);
            en = 1; is_add = a; p = price_in; amt = amt_in;
            @(negedge clk);
            en = 0;

            $write("%s %0d %0d ->", a ? "ADD" : "SUB", price_in, amt_in);
            for (k = 0; k < N; k = k + 1) begin
                if (dut.occ[k]) $write(" [%0d:%0d]", dut.price[k], dut.total[k]);
                else            $write(" [-]");
            end
            $display("  best %0d %0d  overflow=%0d", best_price, best_qty, overflow);
        end
    endtask

    initial begin
        $dumpfile("hw/level_array.vcd");
        $dumpvars(0, tb_level_array);

        @(negedge clk);
        reset = 0;

        op(1, 10000, 300);   // first level
        op(1, 10005, 100);   // insert at front
        op(1, 10002, 50);    // insert in middle
        op(1, 10001, 70);    // insert in middle
        op(1, 10002, 5);     // add to existing level
        op(0, 10002, 55);    // delete middle level
        op(0, 10005, 40);    // subtract, level survives
        op(0, 10005, 60);    // delete front level
        op(1, 9000, 1);
        op(1, 8000, 1);
        op(1, 7000, 1);      // array full
        op(1, 6000, 1);      // overflow

        $finish;
    end

endmodule
