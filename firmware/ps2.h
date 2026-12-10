// ps2.h
// Copyright (c) 2023 Daniel Cliche
// SPDX-License-Identifier: MIT

#ifndef PS2_H
#define PS2_H

#include <stdint.h>

#define PS2_OK      0
#define PS2_ERR_TIMEOUT 1
#define PS2_ERR_PARITY  2

// How long a device has to answer a command (the spec says 20ms)
#define PS2_REPLY_TIMEOUT_MS 25

// How long a device may take to start clocking in a command (the spec says 15ms)
#define PS2_WRITE_TIMEOUT_MS 20

void ps2_pull_low(int pin);
void ps2_pull_high(int pin);
void ps2_release(int clk_pin, int data_pin);

// These return PS2_OK, PS2_ERR_TIMEOUT or PS2_ERR_PARITY. On PS2_OK the clock is left
// held low (so the device waits); otherwise both lines are let go.
int ps2_read_byte_with_timeout(int clk_pin, int data_pin, uint8_t *byte, unsigned long timeout_ms);
int ps2_write_byte_with_timeout(int clk_pin, int data_pin, uint8_t data, unsigned long timeout_ms);

#endif // PS2_H
