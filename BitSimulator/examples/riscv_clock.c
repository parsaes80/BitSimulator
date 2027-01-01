// A digital clock, running on the RISC-V CPU of this circuit (compiled with GCC for RV32I).
// The CPU has no screen: these two variables live in registers the circuit's displays are wired to
register unsigned show asm("s11");   // 0x00HHMMSS: each digit has four bits of its own
register unsigned days asm("s10");

// Adds 1 to the two digits at bit `shift`; returns 1 when they wrap past `last`
static int tick(unsigned* time, int shift, unsigned last) {
    unsigned field = (*time >> shift) & 0xff;
    if (field == last) field = 0;
    else if ((field & 0xf) == 9) field += 7;   // 09 -> 10: skip hex a-f
    else field += 1;
    *time = (*time & ~(0xffu << shift)) | (field << shift);
    return field == 0;
}

int main(void) {
    show = 0x235950;   // ten seconds to midnight
    days = 0;
    for (;;) {
        for (volatile int wait = 0; wait < 3; wait++) {}   // a pause, so a second isn't too short to see
        unsigned time = show;
        if (tick(&time, 0, 0x59) && tick(&time, 8, 0x59) && tick(&time, 16, 0x23)) days++;
        show = time;
    }
}
