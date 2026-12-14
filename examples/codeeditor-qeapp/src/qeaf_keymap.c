/* qeaf_keymap.c - the Linux input-event code table.
 *
 * Both columns are needed: a code editor lives on shifted punctuation, and a
 * phone keyboard that only types unshifted letters cannot write `{`, `"` or
 * `#`. `shift` here means the modifier the runtime reports, not a toggle.
 */
#include "qeaf_keymap.h"

typedef struct {
    uint32_t code;
    char plain;
    char shifted;
} keymap_t;

/* Sorted by nothing in particular; `qk_hw_char` is a linear scan over 48
 * entries, which is cheaper than a sort at startup and small enough that the
 * table stays in .rodata. */
static const keymap_t KEYMAP[] = {
    {30, 'a', 'A'}, {48, 'b', 'B'}, {46, 'c', 'C'}, {32, 'd', 'D'},
    {18, 'e', 'E'}, {33, 'f', 'F'}, {34, 'g', 'G'}, {35, 'h', 'H'},
    {23, 'i', 'I'}, {36, 'j', 'J'}, {37, 'k', 'K'}, {38, 'l', 'L'},
    {50, 'm', 'M'}, {49, 'n', 'N'}, {24, 'o', 'O'}, {25, 'p', 'P'},
    {16, 'q', 'Q'}, {19, 'r', 'R'}, {31, 's', 'S'}, {20, 't', 'T'},
    {22, 'u', 'U'}, {47, 'v', 'V'}, {17, 'w', 'W'}, {45, 'x', 'X'},
    {21, 'y', 'Y'}, {44, 'z', 'Z'},
    {2, '1', '!'}, {3, '2', '@'}, {4, '3', '#'}, {5, '4', '$'},
    {6, '5', '%'}, {7, '6', '^'}, {8, '7', '&'}, {9, '8', '*'},
    {10, '9', '('}, {11, '0', ')'},
    {12, '-', '_'}, {13, '=', '+'}, {26, '[', '{'}, {27, ']', '}'},
    {43, '\\', '|'}, {39, ';', ':'}, {40, '\'', '"'}, {41, '`', '~'},
    {51, ',', '<'}, {52, '.', '>'}, {53, '/', '?'}, {57, ' ', ' '},
    {0, 0, 0}
};

char qk_hw_char(uint32_t code, int shift)
{
    int i;
    if(code == 0u) return 0;
    for(i = 0; KEYMAP[i].code != 0u; i++) {
        if(KEYMAP[i].code == code) return shift ? KEYMAP[i].shifted
                                               : KEYMAP[i].plain;
    }
    return 0;
}
