// Constructor method tables reside in ROM.
#define WORD(address) (*(volatile unsigned *)(address))

void ctor_000c(void) { WORD(0x0300000c) = 0x0800f618; }
void ctor_0018(void) { WORD(0x03000018) = 0x0800f484; }
void ctor_empty(void) {}
void ctor_00d8(void) { WORD(0x030000d8) = 0x0800f434; }
void ctor_00e4(void) {
    WORD(0x030000e4) = 0x0800f678;
    WORD(0x030000e8) = 0x0800f568;
}
void ctor_00ec(void) { WORD(0x030000ec) = 0x0800f388; }
void ctor_00fc(void) {
    WORD(0x030000fc) = 0x0800f598;
    WORD(0x03000104) = 0x0800f5fc;
}
void ctor_010c(void) { WORD(0x0300010c) = 0x0800f3f8; }
void ctor_0590(void) { WORD(0x03000590) = 0x0800f41c; }
void ctor_0598(void) {
    WORD(0x03000598) = 0x0800f4b4;
    WORD(0x03004b84) = 0;
}
void ctor_05a0(void) { WORD(0x030005a0) = 0x0800f5cc; }
void ctor_05b8(void) { WORD(0x030005b8) = 0x0800f4e4; }
void ctor_05c0(void) {
    WORD(0x030005c0) = 0x0800f5b4;
    WORD(0x030005c8) = 0x0800f660;
}
void ctor_05d4(void) {
    WORD(0x030005d4) = 0x0800f4fc;
    WORD(0x030005dc) = 0x0800f54c;
}
void ctor_05e4(void) { WORD(0x030005e4) = 0x0800f630; }
void ctor_060c(void) { WORD(0x0300060c) = 0; }
void ctor_07f0(void) { WORD(0x030007f0) = 0x0800f4cc; }
void ctor_0808(void) { WORD(0x03000808) = 0x0800f514; }
void ctor_0814(void) { WORD(0x03000814) = 0x0800f46c; }
void ctor_0858(void) { WORD(0x03000858) = 0x0800f3e0; }
void ctor_0860(void) { WORD(0x03000860) = 0x0800f52c; }
void ctor_0864(void) { WORD(0x03000864) = 0x0800f3c0; }
void ctor_0878(void) { WORD(0x03000878) = 0; }
void ctor_0a10(void) { WORD(0x03000a10) = 0; }
void ctor_3b64(void) { WORD(0x03003b64) = 0x0800f370; }
void ctor_4820(void) { WORD(0x03004820) = 0x0800f580; }
void ctor_4b04(void) { WORD(0x03004b04) = 0x0800f5e4; }
void ctor_4b0c(void) { WORD(0x03004b0c) = 0x0800f648; }

// 0800e8e8  Relative offsets follow the order at 0800f2e8 through 0800f357.
void run_constructors(void) {
    static void (*const entries[])(void) = {
        ctor_000c, ctor_0018, ctor_empty, ctor_00d8, ctor_00e4, ctor_00ec, ctor_00fc,
        ctor_010c, ctor_0590, ctor_0598,  ctor_05a0, ctor_05b8, ctor_05c0, ctor_05d4,
        ctor_05e4, ctor_060c, ctor_07f0,  ctor_0808, ctor_0814, ctor_0858, ctor_0860,
        ctor_0864, ctor_0878, ctor_0a10,  ctor_3b64, ctor_4820, ctor_4b04, ctor_4b0c};
    for (unsigned i = 0; i < sizeof entries / sizeof *entries; ++i)
        entries[i]();
}
