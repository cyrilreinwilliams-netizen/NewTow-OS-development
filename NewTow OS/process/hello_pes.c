/* hello_pes.c — compiled and objcopy'd into a raw .text blob, then wrapped
 * with a pes_header_t to become hello.pes. This is NOT part of the kernel
 * build; see tools/build_pes_blobs.sh for how it turns into embedded bytes.
 *
 * Deliberately has zero absolute-address data references (no string
 * literals, no globals, no calls to other functions) -- every value here
 * is either an immediate constant or a legitimate fixed absolute address
 * (VGA hardware memory, or the proof-of-execution scratch address below),
 * not something needing relocation. That makes the compiled code
 * position-independent enough to run correctly from wherever the .pes
 * loader's kmalloc happens to place it, with no relocation step required.
 *
 * Writes a known magic value to a fixed physical address in addition to
 * the VGA text -- the kernel reads that back afterward to confirm this
 * code really executed. This is more reliable than screenshotting the VGA
 * text directly: the kernel's own terminal output can scroll the whole
 * screen buffer (including whatever this code wrote) before anyone gets a
 * chance to look at it.
 */
#define PROOF_ADDR 0x90000u
#define PROOF_MAGIC 0xC0DEC0DEu

void _pes_entry(void) {
    volatile unsigned int *proof = (volatile unsigned int *)PROOF_ADDR;
    *proof = PROOF_MAGIC;

    volatile unsigned short *vga = (volatile unsigned short *)(0xB8000 + 2 * 80 * 20);
    unsigned short attr = 0x0E00; /* yellow on black */

    vga[0]  = (unsigned short)'H' | attr;
    vga[1]  = (unsigned short)'e' | attr;
    vga[2]  = (unsigned short)'l' | attr;
    vga[3]  = (unsigned short)'l' | attr;
    vga[4]  = (unsigned short)'o' | attr;
    vga[5]  = (unsigned short)' ' | attr;
    vga[6]  = (unsigned short)'f' | attr;
    vga[7]  = (unsigned short)'r' | attr;
    vga[8]  = (unsigned short)'o' | attr;
    vga[9]  = (unsigned short)'m' | attr;
    vga[10] = (unsigned short)' ' | attr;
    vga[11] = (unsigned short)'.' | attr;
    vga[12] = (unsigned short)'p' | attr;
    vga[13] = (unsigned short)'e' | attr;
    vga[14] = (unsigned short)'s' | attr;
    vga[15] = (unsigned short)'!' | attr;
}
