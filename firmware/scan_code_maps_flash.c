/*
 * Scan code map for Atari ST.
 * Copyright (C) 2025 Rob Gowin
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <avr/pgmspace.h>

const char st_make_code_map[] PROGMEM = {
    0, //
    67, // F9
    0, //
    63, // F5
    61, // F3
    59, // F1
    60, // F2
    97, // F12
    0, //
    68, // F10
    66, // F8
    64, // F6
    62, // F4
    15, // Tab
    41, // Backtick/Tilde (`~)
    0, //
    0, //
    56, // Left Alt
    42, // Left Shift
    0, //
    29, // Left Ctrl
    16, // Q
    2, // 1
    0, //
    0, //
    0, //
    44, // Z
    31, // S
    30, // A
    17, // W
    3, // 2
    0, //
    0, //
    46, // C
    45, // X
    32, // D
    18, // E
    5, // 4
    4, // 3
    0, //
    0, //
    57, // Space
    47, // V
    33, // F
    20, // T
    19, // R
    6, // 5
    0, //
    0, //
    49, // N
    48, // B
    35, // H
    34, // G
    21, // Y
    7, // 6
    0, //
    0, //
    0, //
    50, // M
    36, // J
    22, // U
    8, // 7
    9, // 8
    0, //
    0, //
    51, // Comma (,<)
    37, // K
    23, // I
    24, // O
    11, // 0
    10, // 9
    0, //
    0, //
    52, // Period (.>)
    53, // Slash (/?)
    38, // L
    39, // Semicolon (;:)
    25, // P
    12, // Minus (-_)
    0, //
    0, //
    0, //
    40, // Apostrophe ('")
    0, //
    26, // Left Bracket ([{)
    13, // Equals (=+)
    0, //
    0, //
    58, // CapsLock
    54, // Right Shift
    28, // Enter
    27, // Right Bracket (]})
    0, //
    43, // Backslash (\|)
    0, //
    0, //
    0, //
    96, // UK \| between left shift and Z
    0, //
    0, //
    0, //
    0, //
    14, // Backspace
    0, //
    0, //
    109, // Keypad 1/End
    0, //
    106, // Keypad 4/Left
    103, // Keypad 7/Home
    0, //
    0, //
    0, //
    112, // Keypad 0/Ins
    113, // Keypad ./Del
    110, // Keypad 2/Down
    107, // Keypad 5
    108, // Keypad 6/Right
    104, // Keypad 8/Up
    1, // Escape
    120, // NumLock
    98, // F11
    78, // Keypad +
    111, // Keypad 3/PgDn
    74, // Keypad -
    102, // Keypad *
    105, // Keypad 9/PgUp
    119, // ScrollLock
    0, //
    0, //
    0, //
    0, //
    65, // F7
};

const char st_extended_make_code_map[] PROGMEM = {
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    56, // Right Alt
    0, //
    0, //
    29, // Right Ctrl
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    115, // Left GUI (Windows)
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    115, // Right GUI (Windows)
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    -1, // Menu
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    101, // Keypad /
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    114, // Keypad Enter
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    0, //
    79, // End
    0, //
    75, // Left Arrow
    71, // Home
    0, //
    0, //
    0, //
    82, // Insert
    83, // Delete
    80, // Down Arrow
    0, //
    77, // Right Arrow
    72, // Up Arrow
    0, //
    0, //
    0, //
    0, //
    81, // Page Down
    0, //
    0, //
    73, // Page Up
    70, // Ctrl-Pause (Break): the PC's Break, $46, as plain Pause sends
    0, //
};
