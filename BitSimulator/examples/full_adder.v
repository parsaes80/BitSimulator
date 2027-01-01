// Adds three bits: 1 + 1 + 1 = 3, which is carry 1 and sum 1
module half_adder (input wire a, input wire b, output wire sum, output wire carry);
    assign sum   = a ^ b;
    assign carry = a & b;
endmodule

// Two half adders and an OR. Chain the carries of several full adders to add bigger numbers
module full_adder (
    input  wire a,
    input  wire b,
    input  wire carry_in,
    output wire sum,
    output wire carry_out
);
    wire partial, carry1, carry2;

    half_adder first  (.a(a),       .b(b),        .sum(partial), .carry(carry1));
    half_adder second (.a(partial), .b(carry_in), .sum(sum),     .carry(carry2));

    assign carry_out = carry1 | carry2;
endmodule
