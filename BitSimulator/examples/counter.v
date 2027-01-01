// Four flip-flops that add 1 on every rising clock edge; after 15 they wrap to 0
module counter (
    input  wire       clk,
    output reg  [3:0] count
);
    initial count = 0;

    always @(posedge clk)
        count <= count + 1;
endmodule
