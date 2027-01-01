// Bubble sort, running on the RISC-V CPU of this circuit (compiled with GCC for RV32I).
// The CPU has no screen: these two variables live in registers the circuit's displays are wired to
register unsigned show  asm("s11");   // digit1 ... digit8, four bits each
register unsigned swaps asm("s10");

unsigned char digits[8] = {5, 2, 7, 4, 1, 8, 6, 3};

static void display(void) {
    unsigned packed = 0;
    for (int i = 0; i < 8; i++) packed = (packed << 4) | digits[i];
    show = packed;
}

int main(void) {
    swaps = 0;
    display();
    for (int end = 7; end > 0; end--) {
        for (int i = 0; i < end; i++) {
            if (digits[i] > digits[i + 1]) {
                unsigned char t = digits[i];
                digits[i] = digits[i + 1];
                digits[i + 1] = t;
                swaps++;
                display();
            }
        }
    }
    return swaps;
}
