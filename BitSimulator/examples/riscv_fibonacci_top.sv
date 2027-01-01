// The RISC-V CPU with displays on the registers riscv_fibonacci.c counts in (slim_cpu.py brings them out)
module riscv_fibonacci (
    input  logic        clk,
    input  logic        rst,
    output logic [31:0] fibonacci,
    output logic [5:0]  n,
    output logic [11:0] pc
);
    RISCV #(.S10_BITS(6)) cpu (.clk(clk), .rst(rst), .pc(pc), .s10(n), .s11(fibonacci));
endmodule
