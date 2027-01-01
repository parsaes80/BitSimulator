#!/usr/bin/env bash
# Makes the .bitsim circuits of the Examples tab again, e.g. after changing an example's HDL (build the make_examples target first)
# Usage: ./make_examples.sh [RISC-V CPU folder]     without the folder, the RISC-V circuits stay as they are
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
tool="${MAKE_EXAMPLES:-$here/../../build/tests/tests/make_examples}"
cpu="${1:+$(realpath "$1")}"
export QT_QPA_PLATFORM="${QT_QPA_PLATFORM:-offscreen}"
cd "$here"

make() { echo "$1"; time "$tool" "$@"; }
TIMEFORMAT="  %1R s"

# The three inputs walk through all eight combinations
make full_adder.bitsim a=wave/1/01 b=wave/2/01 carry_in=wave/4/01 full_adder.v
make counter.bitsim counter.v
make traffic_light.bitsim rst=once/1/10 traffic_light.v
make sort_network.bitsim a=random/2 sort_network.sv

[[ -z "$cpu" ]] && exit 0

# The CPU's ROM is filled from prog.hex when it is compiled, so each program gets its own copy of the CPU
for program in fibonacci sort clock; do
    work="$(mktemp -d)"
    trap 'rm -rf "$work"' EXIT
    cp "$cpu"/*.sv "$work"
    cp -r "$cpu/CompileC" "$work"
    python3 -I "$here/slim_cpu.py" "$work/RISCV.sv"
    "$work/CompileC/compile.sh" "$here/riscv_$program.c"
    make "riscv_$program.bitsim" rst=once/1/10 "riscv_${program}_top.sv" "$work"/*.sv
    rm -rf "$work"
done
