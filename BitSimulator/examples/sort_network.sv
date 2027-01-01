// Sorts 16 numbers in a single clock cycle: 120 compare-and-swap blocks in 16 columns.
// Every column compares neighbours, alternating between the pairs (0,1)(2,3)... and (1,2)(3,4)...

// Compare and swap: the smaller number leaves on lo, the larger on hi
module cas (input logic [15:0] x, y, output logic [15:0] lo, hi);
    assign {lo, hi} = x > y ? {y, x} : {x, y};
endmodule

module word_register (input logic clk, input logic [15:0] d, output logic [15:0] q);
    always_ff @(posedge clk) q <= d;
endmodule

module sort_network (
    input  logic        clk,
    input  logic [15:0] a [15:0],
    output logic [15:0] b [15:0]    // b[0] is the smallest
);
    logic [15:0] v [16:0][15:0];    // v[s]: the numbers entering column s
    assign v[0] = a;

    for (genvar s = 0; s < 16; s++) begin : column
        for (genvar i = s % 2; i < 15; i += 2) begin : pair
            cas swap (.x(v[s][i]), .y(v[s][i+1]), .lo(v[s+1][i]), .hi(v[s+1][i+1]));
        end
        if (s % 2 == 1) begin : ends    // the first and last number have no neighbour here
            assign v[s+1][0]  = v[s][0];
            assign v[s+1][15] = v[s][15];
        end
    end

    for (genvar i = 0; i < 16; i++) begin : out
        word_register r (.clk(clk), .d(v[16][i]), .q(b[i]));
    end
endmodule
