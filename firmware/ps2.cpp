// ps2.cpp
// Copyright (c) 2023 Daniel Cliche
// SPDX-License-Identifier: MIT

// Bit-banged PS/2: one byte to or from a device.
//
// Every wait has a time limit, so a device that's missing, still running its
// self-test, or that drops a byte can't hang the firmware. The lines are
// open-collector: they're pulled low, or let go (pulled up), never driven high.

#include "ps2.h"
#include "Arduino.h"
#include "config.h"

// The device clocks at 10-16.7kHz, so no clock edge is more than about 100us
// after the last one: a few ms is plenty for the edges within a byte.
#define PS2_BIT_TIMEOUT_MS 3

void ps2_pull_low(const int pin)
{
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);
}

void ps2_pull_high(const int pin)
{
    pinMode(pin, INPUT_PULLUP);
}

void ps2_release(const int clk_pin, const int data_pin)
{
    ps2_pull_high(data_pin);
    ps2_pull_high(clk_pin);
}

// Wait for the pin to be at level: 0 if it got there, 1 if timeout_ms passed first
static int wait_for_level(const int pin, const int level, const unsigned long timeout_ms)
{
    const unsigned long start = millis();

    while (digitalRead(pin) != level) {
        if ((millis() - start) > timeout_ms) {
            return 1;
        }
    }

    return 0;
}

// Wait until either pin is high (the device has let go of the lines)
static int wait_for_either_pin_high(const int pin1, const int pin2, const unsigned long timeout_ms)
{
    const unsigned long start = millis();

    while (!digitalRead(pin1) && !digitalRead(pin2)) {
        if ((millis() - start) > timeout_ms) {
            return 1;
        }
    }

    return 0;
}

// One bit from the device: it's valid while the clock is low
static int read_bit(const int clk_pin, const int data_pin, uint8_t *bit)
{
    if (wait_for_level(clk_pin, LOW, PS2_BIT_TIMEOUT_MS)) return 1;
    *bit = digitalRead(data_pin) ? 1 : 0;
#if DEBUG
    pulse_pin(PS2_TEST_PIN);
#endif
    return wait_for_level(clk_pin, HIGH, PS2_BIT_TIMEOUT_MS);
}

/*
 * Read a byte from the device, waiting up to timeout_ms for it to start.
 * Returns PS2_OK and the byte, with the clock held low so the device holds
 * on to anything else it has to send; or PS2_ERR_TIMEOUT or PS2_ERR_PARITY, with the
 * lines let go.
 */
int ps2_read_byte_with_timeout(const int clk_pin, const int data_pin, uint8_t *byte,
                               const unsigned long timeout_ms)
{
    uint8_t data = 0, bit = 0, parity = 1;

    ps2_release(clk_pin, data_pin);
    delayMicroseconds(50);

    // The start bit
    if (wait_for_level(clk_pin, LOW, timeout_ms)) goto timed_out;
    if (wait_for_level(clk_pin, HIGH, PS2_BIT_TIMEOUT_MS)) goto timed_out;

    for (int i = 0; i < 8; i++) {
        if (read_bit(clk_pin, data_pin, &bit)) goto timed_out;
        data |= bit << i;
        parity ^= bit;
    }

    if (read_bit(clk_pin, data_pin, &bit)) goto timed_out;     // parity
    if (bit != parity) {
        ps2_release(clk_pin, data_pin);
        return PS2_ERR_PARITY;
    }

    if (read_bit(clk_pin, data_pin, &bit)) goto timed_out;     // stop

    ps2_pull_low(clk_pin);  // hold the device off until we're ready for more
    *byte = data;
    return PS2_OK;

timed_out:
    ps2_release(clk_pin, data_pin);
    return PS2_ERR_TIMEOUT;
}

/*
 * Send a byte to the device, waiting up to timeout_ms for it to start
 * clocking. Returns PS2_OK with the clock held low (so its reply waits until
 * we read it, or let go of the lines), or PS2_ERR_TIMEOUT with the lines let go.
 */
int ps2_write_byte_with_timeout(const int clk_pin, const int data_pin, uint8_t data,
                                const unsigned long timeout_ms)
{
    uint8_t parity = 1;

    // Request to send: clock low for at least 100us, then data low, then let go of the clock
    ps2_release(clk_pin, data_pin);
    delayMicroseconds(300);
    ps2_pull_low(clk_pin);
    delayMicroseconds(300);
    ps2_pull_low(data_pin);
    delayMicroseconds(10);
    ps2_pull_high(clk_pin);             // the start bit (data is low)

    // The device takes the clock (within 15ms, says the spec; longer if it's busy)
    if (wait_for_level(clk_pin, LOW, timeout_ms)) goto timed_out;

    for (int i = 0; i < 8; i++) {
        if (data & 0x01) {
            ps2_pull_high(data_pin);
        } else {
            ps2_pull_low(data_pin);
        }
        if (wait_for_level(clk_pin, HIGH, PS2_BIT_TIMEOUT_MS)) goto timed_out;
        if (wait_for_level(clk_pin, LOW, PS2_BIT_TIMEOUT_MS)) goto timed_out;
        parity = parity ^ (data & 0x01);
        data >>= 1;
    }

    // Parity
    if (parity) {
        ps2_pull_high(data_pin);
    } else {
        ps2_pull_low(data_pin);
    }
    if (wait_for_level(clk_pin, HIGH, PS2_BIT_TIMEOUT_MS)) goto timed_out;
    if (wait_for_level(clk_pin, LOW, PS2_BIT_TIMEOUT_MS)) goto timed_out;

    // Stop bit: let go of data; the device acknowledges by pulling it low for a clock
    ps2_pull_high(data_pin);
    delayMicroseconds(50);
    if (wait_for_level(clk_pin, LOW, PS2_BIT_TIMEOUT_MS)) goto timed_out;
    if (wait_for_either_pin_high(clk_pin, data_pin, PS2_BIT_TIMEOUT_MS)) goto timed_out;

    ps2_pull_low(clk_pin);              // hold its reply until we're ready
    return PS2_OK;

timed_out:
    ps2_release(clk_pin, data_pin);
    return PS2_ERR_TIMEOUT;
}

#if DEBUG
void ps2_write_debug_byte(int clk_pin, int data_pin, uint8_t data)
{
    digitalWrite(PS2_TEST_CS_PIN, LOW);
    digitalWrite(clk_pin, LOW);
    for (int i = 0; i < 8; i++) {
        digitalWrite(data_pin, data & 0x80 ? HIGH : LOW);
        digitalWrite(clk_pin, HIGH);
        data <<= 1;
        digitalWrite(clk_pin, LOW);
    }
    digitalWrite(PS2_TEST_CS_PIN, HIGH);
}
#endif
