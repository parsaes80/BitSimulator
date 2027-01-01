// The Fibonacci numbers, running on the RISC-V CPU of this circuit (compiled with GCC for RV32I).
// The CPU has no screen: these two variables live in registers the circuit's displays are wired to
register unsigned fibonacci asm("s11");
register unsigned n         asm("s10");

int main(void) {
    for (;;) {
        unsigned next = 1;
        fibonacci = 0;
        n = 0;
        while (n < 47) {   // the 48th no longer fits in 32 bits
            unsigned sum = fibonacci + next;
            fibonacci = next;
            next = sum;
            n++;
        }
    }
}
