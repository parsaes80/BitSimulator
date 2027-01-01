"""Gives a copy of RISCV.sv a short port list, for the RISC-V examples: slim_cpu.py <RISCV.sv>

The CPU brings every internal signal out for debugging, over 1,500 pins, which makes its block far too tall to show.
The signals stay, inside the block; only the clock, the reset, the pc and the two registers the programs display in remain.
"""
import re
import sys

path = sys.argv[1]
source = open(path).read()
header = re.search(r"module RISCV \((.*?)\n\);\n", source, re.S)
assert header, "no module RISCV ( ... ); in " + path

signals = re.findall(r"^\s*output\s+(.+?),?\s*$", header.group(1), re.M)
assert any(signal.startswith("logic [31:0] regfile_regs [31:0]") for signal in signals), "no regfile_regs output"
slim = """module RISCV #(parameter int S10_BITS = 4) (
    input  logic        clk,
    input  logic        rst,
    output logic [11:0] pc,
    output logic [S10_BITS-1:0] s10,
    output logic [31:0] s11
);
""" + "".join(f"    {signal};\n" for signal in signals) + """
    assign pc  = pc_reg[11:0];
    assign s10 = regfile_regs[26][S10_BITS-1:0];
    assign s11 = regfile_regs[27];
"""
open(path, "w").write(source[:header.start()] + slim + source[header.end():])
