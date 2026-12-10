// ps2_keyboard.h
// Copyright (c) 2023-2024 Daniel Cliche
// SPDX-License-Identifier: MIT

#ifndef PS2_KEYBOARD_H
#define PS2_KEYBOARD_H

#include <stdint.h>

class PS2Keyboard
{
public:
    PS2Keyboard();

    static void begin(int clk_pin, int data_pin);   // doesn't wait for the keyboard
    static void service();                          // call from the main loop
    static uint8_t read(bool *avail, bool *buffer_overflow);
    static void set_led_state(uint8_t led_state);
};

#endif // PS2_KEYBOARD_H
