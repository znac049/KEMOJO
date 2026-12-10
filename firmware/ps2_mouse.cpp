// ps2_mouse.cpp
// Copyright (c) 2023 Daniel Cliche
// SPDX-License-Identifier: MIT

// Ref.: https://github.com/kristopher/PS2-Mouse-Arduino

// The mouse's bytes arrive by interrupt, a bit per falling clock edge, into a
// buffer. Getting it going (reset, then turn on reporting) is done a step at
// a time by service(), from the main loop, each step with a time limit, so a
// mouse that's missing or slow never holds anything up:
//
//   STARTING        listening for the $AA $00 a mouse sends after its power-on
//                   self-test. If none comes in MOUSE_SELF_TEST_MS, it was
//                   already running (or isn't there): send it a reset ($FF)
//   RESET_ACK       waiting for the reset's $FA
//   SELF_TEST       waiting for $AA, after its self-test
//   ID              waiting for its ID ($00); then send "enable reporting" ($F4)
//   ENABLE_ACK      waiting for the $FA
//   READY           its movement packets are for read()
//   ABSENT          no mouse (or it stopped answering): one being plugged in
//                   sends $AA, which starts things again
//
// read() gives nothing until it's READY.

#include "ps2_mouse.h"
#include "ps2.h"

#include <Arduino.h>

#include "config.h"

#define BUFFER_SIZE 128

#define MOUSE_SELF_TEST_MS 1500

static volatile uint8_t g_buffer[BUFFER_SIZE];
static volatile uint8_t g_head, g_tail;
static volatile bool g_buffer_overflow;
static int g_clk_pin, g_data_pin;
static uint8_t g_int;                       // the clock pin's external interrupt

// The byte the interrupt handler is putting together
static volatile uint8_t g_bitcount, g_incoming;
static volatile uint32_t g_prev_ms;

enum {
    MOUSE_STARTING,
    MOUSE_RESET_ACK,
    MOUSE_SELF_TEST,
    MOUSE_ID,
    MOUSE_ENABLE_ACK,
    MOUSE_READY,
    MOUSE_ABSENT
};

static uint8_t g_state;
static unsigned long g_since;               // when it went into this state
static unsigned long g_limit;               // how long it may stay there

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
        g_incoming |= (val << n);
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
        g_bitcount = 0;
        g_incoming = 0;
    }
}

static void stop_listening()
{
    EIMSK &= ~(1 << g_int);
}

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

// The next byte in the buffer, if there is one
static bool next_byte(uint8_t *c, bool *buffer_overflow)
{
    *buffer_overflow = g_buffer_overflow;
    g_buffer_overflow = false;

    uint8_t i = g_tail;
    if (i == g_head)
        return false;
    i++;
    if (i >= BUFFER_SIZE)
        i = 0;
    *c = g_buffer[i];
    g_tail = i;
    return true;
}

static void set_state(const uint8_t state, const unsigned long limit)
{
    g_state = state;
    g_since = millis();
    g_limit = limit;
}

// Send a command; its reply comes in by interrupt. NO if it didn't take it.
static bool send_command(const uint8_t command)
{
    bool ok;

    stop_listening();
    ok = (ps2_write_byte_with_timeout(g_clk_pin, g_data_pin, command, PS2_WRITE_TIMEOUT_MS) == PS2_OK);
    listen();

    return ok;
}

static void reset_mouse()
{
    if (send_command(0xFF)) {
        set_state(MOUSE_RESET_ACK, PS2_REPLY_TIMEOUT_MS * 4);
    } else {
        set_state(MOUSE_ABSENT, 0);
    }
}

static void enable_reporting()
{
    if (send_command(0xF4)) {
        set_state(MOUSE_ENABLE_ACK, PS2_REPLY_TIMEOUT_MS * 4);
    } else {
        set_state(MOUSE_ABSENT, 0);
    }
}

PS2Mouse::PS2Mouse() = default;

uint8_t PS2Mouse::read(bool *avail, bool *buffer_overflow)
{
    uint8_t c = 0;

    *avail = false;
    *buffer_overflow = false;

    if (g_state != MOUSE_READY)
        return 0;

    *avail = next_byte(&c, buffer_overflow);
    return c;
}

void PS2Mouse::begin(const int clk_pin, const int data_pin)
{
    g_clk_pin = clk_pin;
    g_data_pin = data_pin;
    g_int = digitalPinToInterrupt(clk_pin);

    g_head = 0;
    g_tail = 0;
    g_buffer_overflow = false;

    attachInterrupt(g_int, clk_interrupt, FALLING);
    listen();

    set_state(MOUSE_STARTING, MOUSE_SELF_TEST_MS);
}

// From the main loop: take the mouse a step further, if it's waiting for something
void PS2Mouse::service()
{
    uint8_t c = 0;
    bool overflow;
    const bool got = (g_state != MOUSE_READY) ? next_byte(&c, &overflow) : false;
    const bool timed_out = (g_limit != 0) && ((millis() - g_since) > g_limit);

    switch (g_state) {
        case MOUSE_STARTING:
            if (got && (c == 0xAA)) {
                set_state(MOUSE_ID, PS2_REPLY_TIMEOUT_MS * 4);
            } else if (timed_out) {
                reset_mouse();
            }
            break;

        case MOUSE_RESET_ACK:
            if (got && (c == 0xFA)) {
                set_state(MOUSE_SELF_TEST, MOUSE_SELF_TEST_MS);
            } else if (timed_out) {
                set_state(MOUSE_ABSENT, 0);
            }
            break;

        case MOUSE_SELF_TEST:
            if (got && (c == 0xAA)) {
                set_state(MOUSE_ID, PS2_REPLY_TIMEOUT_MS * 4);
            } else if ((got && (c == 0xFC)) || timed_out) {
                set_state(MOUSE_ABSENT, 0);     // $FC: it failed its self-test
            }
            break;

        case MOUSE_ID:
            // Its ID ($00) - but don't insist on it
            if (got || timed_out) {
                enable_reporting();
            }
            break;

        case MOUSE_ENABLE_ACK:
            if (got && (c == 0xFA)) {
                set_state(MOUSE_READY, 0);
            } else if (got || timed_out) {
                set_state(MOUSE_ABSENT, 0);
            }
            break;

        case MOUSE_ABSENT:
            // A mouse being plugged in
            if (got && (c == 0xAA)) {
                set_state(MOUSE_ID, PS2_REPLY_TIMEOUT_MS * 4);
            }
            break;

        case MOUSE_READY:
        default:
            break;
    }
}
