`timescale 1ns/1ps

// one side of the book: sorted price levels, slot 0 = best
module level_array #(
    parameter N      = 32,
    parameter IS_BID = 1        // 1: higher price is better, 0: lower is better
) (
    input             clk,
    input             reset,
    input             en,       // 1 for one cycle: apply this operation
    input             is_add,   // 1 = add amt at p, 0 = subtract amt at p
    input      [31:0] p,
    input      [23:0] amt,
    output     [31:0] best_price,
    output     [30:0] best_qty,
    output reg        overflow
);

    reg        occ   [0:N-1];
    reg [31:0] price [0:N-1];
    reg [30:0] total [0:N-1];

    reg [N-1:0] ahead, match, zero;

    wire [30:0] amt31 = {7'd0, amt};   // amt widened to a level total's width
    integer i;

    always @(*) begin
        for (i = 0; i < N; i = i + 1) begin
            ahead[i] = occ[i] && (IS_BID ? price[i] > p : price[i] < p);
            match[i] = occ[i] && price[i] == p;
            zero[i]  = match[i] && total[i] == amt31;
        end
    end

    wire any_match = |match;
    wire any_zero  = |zero;

    always @(posedge clk) begin
        if (reset) begin
            for (i = 0; i < N; i = i + 1) occ[i] <= 1'b0;
            overflow <= 1'b0;
        end
        else if (en) begin
            if (is_add && !any_match && occ[N-1])
                overflow <= 1'b1;

            for (i = 0; i < N; i = i + 1) begin
                if (is_add && any_match) begin                    // add to existing level
                    if (match[i]) total[i] <= total[i] + amt31;
                end
                else if (is_add) begin                            // insert new level
                    if (!ahead[i] && (i == 0 || ahead[i-1])) begin
                        occ[i]   <= 1'b1;
                        price[i] <= p;
                        total[i] <= amt31;
                    end
                    else if (i > 0 && !ahead[i-1]) begin
                        occ[i]   <= occ[i-1];
                        price[i] <= price[i-1];
                        total[i] <= total[i-1];
                    end
                end
                else if (!any_zero) begin                         // subtract, level survives
                    if (match[i]) total[i] <= total[i] - amt31;
                end
                else begin                                        // subtract, level empties
                    if (!ahead[i]) begin
                        if (i == N-1) begin
                            occ[i] <= 1'b0;
                        end
                        else begin
                            occ[i]   <= occ[i+1];
                            price[i] <= price[i+1];
                            total[i] <= total[i+1];
                        end
                    end
                end
            end
        end
    end

    assign best_price = occ[0] ? price[0] : 32'd0;
    assign best_qty   = occ[0] ? total[0] : 31'd0;

endmodule