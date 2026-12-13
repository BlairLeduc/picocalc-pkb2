#include "keymap.h"

/*
 * Same physical map as the stock keyboard.ino table, row-major, then the
 * twelve side buttons. A zero symbol is a chord the stock firmware swallowed.
 * Buttons are scanned after the matrix, which is why a Shift that lands in
 * the same scan as a letter does not yet apply to that letter.
 */
static const keymap_cell cells[] = {
    {KEY_F5, KEY_F10, MOD_NONE}, {KEY_F4, KEY_F9, MOD_NONE},
    {KEY_F3, KEY_F8, MOD_NONE},  {KEY_F2, KEY_F7, MOD_NONE},
    {KEY_F1, KEY_F6, MOD_NONE},  {'`', '~', MOD_NONE},
    {'3', '#', MOD_NONE},        {'2', '@', MOD_NONE},

    {KEY_BACKSPACE, 0, MOD_NONE}, {KEY_DEL, KEY_END, MOD_NONE},
    {KEY_CAPS_LOCK, 0, MOD_NONE}, {KEY_TAB, KEY_HOME, MOD_NONE},
    {KEY_ESC, KEY_BREAK, MOD_NONE}, {'4', '$', MOD_NONE},
    {'E', 0, MOD_NONE},           {'W', 0, MOD_NONE},

    {'P', 0, MOD_NONE},   {'=', '+', MOD_NONE},
    {'-', '_', MOD_NONE}, {'\\', '|', MOD_NONE},
    {'/', '?', MOD_NONE}, {'R', 0, MOD_NONE},
    {'S', 0, MOD_NONE},   {'1', '!', MOD_NONE},

    {KEY_ENTER, KEY_INSERT, MOD_NONE}, {'8', '*', MOD_NONE},
    {'7', '&', MOD_NONE},              {'6', '^', MOD_NONE},
    {'5', '%', MOD_NONE},              {'F', 0, MOD_NONE},
    {'X', 0, MOD_NONE},                {'Q', 0, MOD_NONE},

    {'.', '>', MOD_NONE}, { 'I', 0, MOD_NONE},
    {'U', 0, MOD_NONE},   {'Y', 0, MOD_NONE},
    {'T', 0, MOD_NONE},   {'V', 0, MOD_NONE},
    {';', ':', MOD_NONE}, {'A', 0, MOD_NONE},

    {'L', 0, MOD_NONE},   {'K', 0, MOD_NONE},
    {'J', 0, MOD_NONE},   {'H', 0, MOD_NONE},
    {'G', 0, MOD_NONE},   {'C', 0, MOD_NONE},
    {'\'', '"', MOD_NONE}, {'Z', 0, MOD_NONE},

    {'O', 0, MOD_NONE},   {',', '<', MOD_NONE},
    {'M', 0, MOD_NONE},   {'N', 0, MOD_NONE},
    {'B', 0, MOD_NONE},   {'D', 0, MOD_NONE},
    {' ', 0, MOD_NONE},   {0, 0, MOD_NONE},

    {0, 0, MOD_ALT},      {0, 0, MOD_CTRL},
    {0, 0, MOD_SHL},      {0, 0, MOD_SHR},
    {'0', ')', MOD_NONE}, {'9', '(', MOD_NONE},
    {']', '}', MOD_NONE}, {'[', '{', MOD_NONE},
    {KEY_RIGHT, 0, MOD_NONE},
    {KEY_UP, KEY_PAGE_UP, MOD_NONE},
    {KEY_DOWN, KEY_PAGE_DOWN, MOD_NONE},
    {KEY_LEFT, 0, MOD_NONE},
};

_Static_assert(sizeof cells / sizeof cells[0] == KBD_CELLS,
               "keymap must cover the matrix and the side buttons");

const keymap_cell *keymap_get(int index)
{
    if (index < 0 || index >= KBD_CELLS)
        return 0;
    return &cells[index];
}

int keymap_index_code(uint8_t code)
{
    int i;

    if (code == 0)
        return -1;
    for (i = 0; i < KBD_CELLS; i++) {
        if (cells[i].mod == MOD_NONE && cells[i].code == code)
            return i;
    }
    return -1;
}

int keymap_index_mod(uint8_t mod)
{
    int i;

    if (mod == MOD_NONE)
        return -1;
    for (i = 0; i < KBD_CELLS; i++) {
        if (cells[i].mod == mod)
            return i;
    }
    return -1;
}
