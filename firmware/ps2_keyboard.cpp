// ps2_keyboard.cpp
// Copyright (c) 2023-2024 Daniel Cliche
// SPDX-License-Identifier: MIT

// Ref.:
//  - https://github.com/kristopher/PS2-Mouse-Arduino
//  - https://gist.github.com/mifritscher/fe8058a9ec294522a88d3d62fb9f6498

// The keyboard's bytes arrive by interrupt, a bit per falling clock edge, into
// a buffer that read() empties.
//
// Starting up never waits: a keyboard that's just been powered runs a
// self-test (0.5-0.75s, longer for some) and then sends $AA, and it may not
// listen to commands until it has. So begin() just starts listening, and
// service() (from the main loop) resets the keyboard only if no $AA has come
// after KBD_SELF_TEST_MS: it was already running, from before the ATmega was
// reset. If it isn't there at all, that's fine too: when one is plugged in,
// its keys arrive as usual.

#include "ps2_keyboard.h"
#include "ps2.h"

#include <Arduino.h>

#include "config.h"

#define BUFFER_SIZE 128

#define KBD_SELF_TEST_MS 1500

static volatile uint8_t g_buffer[BUFFER_SIZE];
static volatile uint8_t g_head, g_tail;
static volatile bool g_buffer_overflow;
static uint8_t g_clk_pin, g_data_pin;
static uint8_t g_int;                       // the clock pin's external interrupt

// The byte the interrupt handler is putting together
static volatile uint8_t g_bitcount, g_incoming;
static volatile uint32_t g_prev_ms;

enum { KBD_STARTING, KBD_READY };
static uint8_t g_state;
static unsigned long g_started;

static void clk_interrupt()
{
    const uint8_t val = digitalRead(g_data_pin);
    const uint32_t now_ms = millis();
    if (now_ms - g_prev_ms > 250) {
        g_bitcount = 0;
        g_incoming = 0;
    }
    g_prev_ms = now_ms;
    const uint8_t n = g_bitcount - 1;
    if (n <= 7) {
        g_incoming |= val << n;
    }
    g_bitcount++;
    if (g_bitcount == 11) {
        uint8_t i = g_head + 1;
        if (i >= BUFFER_SIZE)
            i = 0;
        if (i != g_tail) {
            g_buffer[i] = g_incoming;
            g_head = i;
        } else {
            g_buffer_overflow = true;
        }
#if DEBUG
        ps2_write_debug_byte(PS2_TEST_CLK_PIN, PS2_TEST_DATA_PIN, g_incoming);
#endif
        g_bitcount = 0;
        g_incoming = 0;
    }
}

// Stop taking bytes by interrupt (while we talk to the keyboard ourselves)
static void stop_listening()
{
    EIMSK &= ~(1 << g_int);
}

// Take bytes by interrupt again, from a clean start, and let the keyboard send
static void listen()
{
    noInterrupts();
    g_bitcount = 0;
    g_incoming = 0;
    EIFR = 1 << g_int;          // forget edges from while we weren't listening
    EIMSK |= 1 << g_int;
    interrupts();

    ps2_release(g_clk_pin, g_data_pin);
}

PS2Keyboard::PS2Keyboard() = default;

uint8_t PS2Keyboard::read(bool *avail, bool *buffer_overflow)
{
    *avail = false;
    *buffer_overflow = g_buffer_overflow;
    g_buffer_overflow = false;

    uint8_t i = g_tail;
    if (i == g_head)
        return 0;
    i++;
    if (i >= BUFFER_SIZE)
        i = 0;
    const uint8_t c = g_buffer[i];
    g_tail = i;
    *avail = true;

    // Anything from it ($AA, normally) means it has finished its self-test
    g_state = KBD_READY;

    return c;
}

void PS2Keyboard::begin(const int clk_pin, const int data_pin)
{
    g_clk_pin = clk_pin;
    g_data_pin = data_pin;
    g_int = digitalPinToInterrupt(clk_pin);

    g_head = 0;
    g_tail = 0;
    g_buffer_overflow = false;

    attachInterrupt(g_int, clk_interrupt, FALLING);
    listen();

    g_state = KBD_STARTING;
    g_started = millis();
}

// From the main loop
void PS2Keyboard::service()
{
    if ((g_state == KBD_STARTING) && ((millis() - g_started) > KBD_SELF_TEST_MS)) {
        // No $AA: it was already running (or isn't there). Reset it, to know what state it's in.
        g_state = KBD_READY;

        stop_listening();
        (void)ps2_write_byte_with_timeout(g_clk_pin, g_data_pin, 0xFF, PS2_WRITE_TIMEOUT_MS);
        listen();   // its $FA, and $AA after its self-test, come in as usual (and are ignored)
    }
}

void PS2Keyboard::set_led_state(uint8_t led_state)
{
    uint8_t reply;

    // Not with interrupts off (as before): millis() would stop, and with it the time limits
    stop_listening();

    if ((ps2_write_byte_with_timeout(g_clk_pin, g_data_pin, 0xED, PS2_WRITE_TIMEOUT_MS) == PS2_OK) &&
        (ps2_read_byte_with_timeout(g_clk_pin, g_data_pin, &reply, PS2_REPLY_TIMEOUT_MS) == PS2_OK) &&
        (reply == 0xFA) &&
        (ps2_write_byte_with_timeout(g_clk_pin, g_data_pin, led_state, PS2_WRITE_TIMEOUT_MS) == PS2_OK)) {
        (void)ps2_read_byte_with_timeout(g_clk_pin, g_data_pin, &reply, PS2_REPLY_TIMEOUT_MS);
    }

    listen();
}
