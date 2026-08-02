#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

/*
 * Host-side build tool -- compiled and run on the machine building
 * NEWTOWOS, NOT part of the freestanding kernel. Prepends a pes_header_t
 * to a raw flat binary (as produced by `objcopy -O binary`), producing a
 * loadable .pes file.
 *
 * This intentionally doesn't #include src/kernel/pes_abi.h: that header
 * is meant for freestanding kernel/userprog code, and this tool needs
 * stdio/stdlib, which have no business anywhere near that code. The
 * header layout below is duplicated by hand -- keep it in sync with
 * pes_abi.h if the format ever changes.
 */

#define PES_MAGIC 0x31534550u /* "PES1" */

int main(int argc, char **argv) {
    if (argc != 5) {
        fprintf(stderr, "usage: %s <load_addr hex> <entry_offset dec> <in.bin> <out.pes>\n", argv[0]);
        return 1;
    }

    uint32_t load_addr = (uint32_t)strtoul(argv[1], NULL, 16);
    uint32_t entry_offset = (uint32_t)strtoul(argv[2], NULL, 10);

    FILE *in = fopen(argv[3], "rb");
    if (!in) { perror("fopen input"); return 1; }

    if (fseek(in, 0, SEEK_END) != 0) { perror("fseek"); fclose(in); return 1; }
    long code_size = ftell(in);
    if (code_size < 0) { perror("ftell"); fclose(in); return 1; }
    rewind(in);

    unsigned char *code = malloc((size_t)code_size);
    if (code_size > 0 && !code) { fprintf(stderr, "out of memory\n"); fclose(in); return 1; }

    if (code_size > 0 && fread(code, 1, (size_t)code_size, in) != (size_t)code_size) {
        fprintf(stderr, "short read on %s\n", argv[3]);
        fclose(in);
        free(code);
        return 1;
    }
    fclose(in);

    if (entry_offset >= (uint32_t)code_size) {
        fprintf(stderr, "entry_offset (%u) >= code_size (%ld) -- refusing to write a broken .pes\n",
                entry_offset, code_size);
        free(code);
        return 1;
    }

    FILE *out = fopen(argv[4], "wb");
    if (!out) { perror("fopen output"); free(code); return 1; }

    uint32_t header[4];
    header[0] = PES_MAGIC;
    header[1] = load_addr;
    header[2] = entry_offset;
    header[3] = (uint32_t)code_size;

    fwrite(header, sizeof(header), 1, out);
    if (code_size > 0) {
        fwrite(code, 1, (size_t)code_size, out);
    }
    fclose(out);
    free(code);

    printf("mkpes: wrote %s (%ld bytes of code, entry at +%u, load addr 0x%08x)\n",
           argv[4], code_size, entry_offset, load_addr);
    return 0;
}
