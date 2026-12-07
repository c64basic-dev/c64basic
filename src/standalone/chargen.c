// chargen - build the ROM of the character set from its readable form
//
// Usage: chargen <chargen.txt> <chargen.rom>
//        chargen --help
//
// Reads the font of the C64 as text, as src/runtime/rom/chargen.txt has it,
// and writes the 4 KB of its ROM: upper case and graphics first, lower and
// upper case after, each 128 characters of 8 bytes, followed by the same
// 128 in reverse. In the text, each character is a line with its set,
// "upper" or "lower", its screen code in hexadecimal, 00 to 7F, and
// anything after that, such as the Unicode character it shows, then 8
// rows of 8 dots, "#" for a dot that is set and "." for one that is not.
// Empty lines, and lines that begin with ";", are left out. Every code of
// both sets must be there once.

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


// The two character sets, 128 characters each, and the size of the ROM
#define SETS        2
#define CODES       128
#define ROWS        8
#define ROM_SIZE    (SETS * 2 * CODES * ROWS)


// The file being read, for errors
static const char* path;
static long line_no;


// Write the usage and stop with 'status'
static void usage(int status)
{
    fputs("Usage: chargen <chargen.txt> <chargen.rom>\n"
          "Build the 4 KB ROM of the character set of the C64 from its readable form.\n",
          status == EXIT_SUCCESS ? stdout : stderr);
    exit(status);
}


// Write an error at the line being read and stop
static void fail(const char* message)
{
    fprintf(stderr, "chargen: %s:%ld: %s\n", path, line_no, message);
    exit(EXIT_FAILURE);
}


// Read the next line of 'in' that is not empty or a comment into 'buf' of
// 'size', without its end. Returns false at the end of the file
static bool next_line(FILE* in, char* buf, size_t size)
{
    while (fgets(buf, (int)size, in)) {
        ++line_no;
        size_t len = strlen(buf);
        if (len + 1 == size && buf[len - 1] != '\n') {
            fail("the line is too long");
        }
        while (len > 0 && (buf[len - 1] == '\n' || buf[len - 1] == '\r')) {
            buf[--len] = '\0';
        }
        if (len > 0 && buf[0] != ';') {
            return true;
        }
    }
    return false;
}


int main(int argc, char* argv[])
{
    if (argc == 2 && strcmp(argv[1], "--help") == 0) {
        usage(EXIT_SUCCESS);
    }
    if (argc != 3) {
        usage(EXIT_FAILURE);
    }
    path = argv[1];
    FILE* in = fopen(path, "r");
    if (!in) {
        fprintf(stderr, "chargen: cannot open %s\n", path);
        return EXIT_FAILURE;
    }

    static unsigned char rom[ROM_SIZE];
    bool seen[SETS][CODES];
    memset(seen, 0, sizeof(seen));
    char buf[256];
    while (next_line(in, buf, sizeof(buf))) {
        int set = 0;
        if (strncmp(buf, "upper ", 6) == 0) {
            set = 0;
        } else if (strncmp(buf, "lower ", 6) == 0) {
            set = 1;
        } else {
            fail("a character must begin with \"upper\" or \"lower\"");
        }
        char* end;
        long code = strtol(buf + 6, &end, 16);
        if (end != buf + 8 || code < 0 || code >= CODES || (*end != '\0' && *end != ' ')) {
            fail("the screen code must be two hexadecimal digits, 00 to 7F");
        }
        if (seen[set][code]) {
            fail("the character is there twice");
        }
        seen[set][code] = true;
        for (int row = 0; row < ROWS; ++row) {
            if (!next_line(in, buf, sizeof(buf))) {
                fail("a character must have 8 rows");
            }
            if (strlen(buf) != 8) {
                fail("a row must have 8 dots, \"#\" or \".\"");
            }
            unsigned char byte = 0;
            for (int col = 0; col < 8; ++col) {
                if (buf[col] == '#') {
                    byte |= (unsigned char)(0x80u >> col);
                } else if (buf[col] != '.') {
                    fail("a row must have 8 dots, \"#\" or \".\"");
                }
            }
            size_t at = (size_t)set * 2 * CODES * ROWS + (size_t)code * ROWS + (size_t)row;
            rom[at] = byte;
            rom[at + CODES * ROWS] = (unsigned char)~byte;
        }
    }
    fclose(in);
    for (int set = 0; set < SETS; ++set) {
        for (int code = 0; code < CODES; ++code) {
            if (!seen[set][code]) {
                fprintf(stderr, "chargen: %s: %s %02X is not there\n", path,
                        set == 0 ? "upper" : "lower", code);
                return EXIT_FAILURE;
            }
        }
    }

    FILE* out = fopen(argv[2], "wb");
    if (!out || fwrite(rom, 1, sizeof(rom), out) != sizeof(rom) || fclose(out) != 0) {
        fprintf(stderr, "chargen: cannot write %s\n", argv[2]);
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
