// The RISC-V CPU with displays on the registers riscv_clock.c shows the time in (slim_cpu.py brings them out)
module riscv_clock (
    input  logic        clk,
    input  logic        rst,
    output logic [3:0]  hours_tens, hours, minutes_tens, minutes, seconds_tens, seconds,
    output logic [3:0]  days,
    output logic [11:0] pc
);
    logic [7:0] unused;
    RISCV cpu (.clk(clk), .rst(rst), .pc(pc), .s10(days),
               .s11({unused, hours_tens, hours, minutes_tens, minutes, seconds_tens, seconds}));
endmodule
