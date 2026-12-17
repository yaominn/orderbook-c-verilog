// tb_parser.v: testbench for parser.v
`timescale 1ns/1ps

module tb_parser;//has no ports 
    reg clk = 0; //these are the testbench's own signals which are connected to the parser's ports 
    reg reset = 1;
    reg [7:0] in = 0;

    wire msg_valid, msg_invalid;
    wire [7:0] msg_type, msg_side, msg_id;
    wire [31:0] msg_price;
    wire [23:0] msg_qty; 
    
    parser dut (
        .clk(clk),
        .reset(reset),
        .in(in),
        .msg_valid(msg_valid),
        .msg_invalid(msg_invalid),
        .msg_type(msg_type),
        .msg_id(msg_id),
        .msg_side(msg_side),
        .msg_price(msg_price),
        .msg_qty(msg_qty)
    );//plugs the parser's port to the test bench's signals 

    always #5 clk = ~clk; // every 5ns is one flip, half a cycle 

    reg [8*256-1:0] in_name, out_name;   // file names from the command line
    integer in_file, out_file;
    integer c;                           // one byte from the file, or -1 at the end
    reg     cut_off;                     // 1 if the file ended mid-message\
    
    //prints decoded message 
    always @(posedge clk) begin 
        if (msg_valid) begin
            if (msg_type == "A") 
                $fdisplay(out_file, "A %0d %s %0d %0d", msg_id, msg_side, msg_price, msg_qty);
            else if (msg_type == "X")
                $fdisplay(out_file, "X %0d", msg_id);
            else if(msg_type == "E")
                $fdisplay(out_file, "E %0d %0d", msg_id, msg_qty);
        end

        if (msg_invalid) 
            $fdisplay(out_file, "INVALID");
    end


    //feeding the file in, 1 byte per clock 
    initial begin
        // get the filenames and open it 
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

        $dumpfile("hw/parser.vcd");       // waveform for Surfer
        $dumpvars(0, tb_parser);

        // hold reset for one rising edge
        @(negedge clk);
        reset = 0;

        // one byte per clock, changed on the falling edge so it is
        // steady at the rising edge
        c = $fgetc(in_file);
        while (c != -1) begin
            in = c[7:0];
            @(negedge clk);
            c = $fgetc(in_file);
        end

        cut_off = (dut.state == 1'b1);

        // one more rising edge so the last message's pulse gets printed
        @(posedge clk);
        #1;
        if (cut_off)
            $fdisplay(out_file, "INVALID");

        $fclose(in_file);
        $fclose(out_file);
        $finish;
    end

endmodule 