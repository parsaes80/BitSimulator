// The RISC-V CPU with displays on the registers riscv_sort.c shows its digits in (slim_cpu.py brings them out)
module riscv_sort (
    input  logic        clk,
    input  logic        rst,
    output logic [3:0]  digit1, digit2, digit3, digit4, digit5, digit6, digit7, digit8,
    output logic [3:0]  swaps,
    output logic [11:0] pc
);
    RISCV cpu (.clk(clk), .rst(rst), .pc(pc), .s10(swaps),
               .s11({digit1, digit2, digit3, digit4, digit5, digit6, digit7, digit8}));
endmodule
