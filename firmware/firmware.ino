// kemojo_firmware.cpp
// Copyright (c) 2025 Rob Gowin
// Copyright (c) 2023-2024 Daniel Cliche
// SPDX-License-Identifier: MIT

#include <avr/wdt.h>
#include "ps2_keyboard.h"
#include "ps2_mouse.h"

#include "config.h"
#include "ikbd.h"
#include "ps2.h"
#include "util.h"

PS2Keyboard keyboard;
PS2Mouse mouse;
KEYBOARD Keyboard;
KEYBOARD_PROCESSOR KeyboardProcessor;

#include <Arduino.h>
#include <util/atomic.h>

#include "scan_code_maps_flash.c"

#define NUM_MAKE_CODES (sizeof(st_make_code_map) / sizeof(st_make_code_map[0]))
#define NUM_EXTENDED_MAKE_CODES (sizeof(st_extended_make_code_map) / sizeof(st_extended_make_code_map[0]))

#define ST_BREAK 0x46   // Pause/Break: the PC's code for Break (the ST has no such key)

/*
 * A command's bytes come from the host back to back (about 1 ms apart at
 * 9600 baud). If one is left half-received for longer than this, it was
 * line noise (the host's serial port powering up, say) and is dropped, or
 * it would swallow the next real command - the host's reset - as its
 * parameters.
 */
#define COMMAND_GAP_MS  50

// If loop() stops running for this long, the watchdog resets the ATmega
#define WATCHDOG        WDTO_1S

static unsigned long last_command_byte_ms;

static void receive_command_byte(unsigned char c)
{
  const unsigned long now = millis();

  if ((Keyboard.nBytesInInputBuffer > 0) && ((now - last_command_byte_ms) > COMMAND_GAP_MS)) {
    Keyboard.nBytesInInputBuffer = 0;
  }
  last_command_byte_ms = now;

  IKBD_RunKeyboardCommand(c);
}

void setup()
{
  // After a watchdog reset the watchdog is still on: off until we're going
  MCUSR = 0;
  wdt_disable();

  // Configure the debug LED pin as output
  pinMode(PIN7, OUTPUT);
  // Configure the Joystick0 multiplexer bit as an output
  pinMode(PIN6, OUTPUT);
  digitalWrite(PIN7, 1);

  Serial.begin(SERIAL_BAUD_RATE);

  // Set up the joystick ports by setting bits 5:0 of ports B and C to inputs.
  DDRB = DDRB & 0xC0;
  DDRC = DDRC & 0xC0;
  // And pull them up.
  PORTB = PORTB | 0x3F;
  PORTC = PORTC | 0x3F;

#if DEBUG
  setup_debug();
#endif

  // The IKBD first, so it's answering the host straight away ($F1, ~60ms from now)
  IKBD_Reset(true);

  // Neither of these waits for its device: service(), from loop(), does the rest
#if KEYBOARD_ENA
  PS2Keyboard::begin(PS2_KEYBOARD_CLK_PIN, PS2_KEYBOARD_DATA_PIN);
#endif
#if MOUSE_ENA
  PS2Mouse::begin(PS2_MOUSE_CLK_PIN, PS2_MOUSE_DATA_PIN);
#endif

  // From here on, a hang (anything that stops loop() running) resets the ATmega
  wdt_enable(WATCHDOG);
}

void turn_LED_on()
{
  digitalWrite(PIN7, 0);
}

void turn_LED_off()
{
  digitalWrite(PIN7, 1);
}

void check_ikbd_output_buffer()
{
  bool have = false;
  unsigned char ch = 0;

  // The timer interrupt adds to the buffer too (the $F1 after a reset)
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    if ( Keyboard.NbBytesInOutputBuffer > 0 && Keyboard.PauseOutput == false ) {
      ch = Keyboard.Buffer[ Keyboard.BufferHead++ ];
      Keyboard.BufferHead &= KEYBOARD_BUFFER_MASK;
      Keyboard.NbBytesInOutputBuffer--;
      have = true;
    }
  }

  if (have) {
#if DEBUG
    (void) ch;
#else
    send_byte(ch);
#endif
  }
}

#define Y_OVERFLOW (1 << 7)
#define X_OVERFLOW (1 << 6)
#define Y_SIGN (1 << 5)
#define X_SIGN (1 << 4)
#define MIDDLE_BUTTON (1 << 2)
#define RIGHT_BUTTON (1 << 1)
#define LEFT_BUTTON (1 << 0)

extern "C" {
  uint8_t Joy_GetStickData(const int nStJoyId)
  {
    // FIXME: Deal with joystick emulation and autofire. See full function in Hatari src/joy.c.
    uint8_t result = 0;
    // Get the value of the GPIO port
    uint8_t gpio_value = (nStJoyId == 0 ? PINB : PINC) & 0x3F;

    // Arrange the bits in the order expected by the IKBD protocol.
    if (!(gpio_value & GPIO_MASK_UP))    result |= ATARIJOY_BITMASK_UP;
    if (!(gpio_value & GPIO_MASK_DOWN))  result |= ATARIJOY_BITMASK_DOWN;
    if (!(gpio_value & GPIO_MASK_LEFT))  result |= ATARIJOY_BITMASK_LEFT;
    if (!(gpio_value & GPIO_MASK_RIGHT)) result |= ATARIJOY_BITMASK_RIGHT;
    if (!(gpio_value & GPIO_MASK_FIRE))  result |= ATARIJOY_BITMASK_FIREB;
    if (!(gpio_value & GPIO_MASK_FIRE2)) result |= ATARIJOY_BITMASK_FIREC;

    if (nStJoyId == 0) {
      digitalWrite(PIN6, 0); /* Toggle the multiplexer line */
      gpio_value = PINB & 0x3F;
      if (!(gpio_value & GPIO_MASK_FIRE))  result |= ATARIJOY_BITMASK_FIREA;
      if (!(gpio_value & GPIO_MASK_FIRE2)) result |= ATARIJOY_BITMASK_SELECT;
      digitalWrite(PIN6, 1); /* Toggle the multiplexer line */
    }

    return result;
  }
}

#if KEYBOARD_ENA

// Bytes from the keyboard that aren't keys: replies to commands, and errors
static bool is_keyboard_reply(const uint8_t code)
{
  switch (code) {
    case 0x00:  // error, or buffer overrun
    case 0xAA:  // self-test passed
    case 0xEE:  // echo
    case 0xFA:  // acknowledge
    case 0xFC:  // self-test failed
    case 0xFD:
    case 0xFE:  // resend
    case 0xFF:  // error, or buffer overrun
      return true;
    default:
      return false;
  }
}

void poll_keyboard()
{
  bool avail = false, buffer_overflow = false, leave_led_on = false;
  static bool brk = false, extended = false;
  static uint8_t led_state = 0;
  static uint8_t pause_bytes = 0;   // left of Pause/Break's eight
  const uint8_t code = PS2Keyboard::read(&avail, &buffer_overflow);
  if (buffer_overflow) {
    leave_led_on = true;
#if DEBUG
    // (#if, not #ifdef: DEBUG is always defined, and this would go to the host as keys)
    Serial.print("Warning: buffer overflow.\n");
#endif
  }
  if (avail) {
#if DEBUG
    show_scan_code(code);
#endif
    turn_LED_on();
    if (pause_bytes > 0) {
      // Pause/Break: E1 14 77 E1 F0 14 F0 77. Ignore the seven after the E1.
      pause_bytes--;
    }
    else if (code == 0xF0) brk = true;
    else if (code == 0xE0) extended = true;
    else if (code == 0xE1) {
      // Pause sends no key-up of its own: down and up now, as the PC's Break ($46,
      // which the ST doesn't use), as Ctrl-Pause sends through the extended map
      pause_bytes = 7;
      IKBD_PressSTKey(ST_BREAK, true);
      IKBD_PressSTKey(ST_BREAK, false);
    }
    else if (is_keyboard_reply(code)) {
      brk = false;
      extended = false;
    } else {
      uint8_t st_scan_code = 0;
      // (Codes past the end of the tables are no key)
      if (extended) {
        if (code < NUM_EXTENDED_MAKE_CODES) st_scan_code = pgm_read_byte(&st_extended_make_code_map[code]);
      } else {
        if (code < NUM_MAKE_CODES) st_scan_code = pgm_read_byte(&st_make_code_map[code]);
      }
#if DEBUG
      show_key(code, extended, brk);
      show_st_scan_code(st_scan_code);
#endif
      // (0: a key the ST doesn't have)
      if (st_scan_code != 0) IKBD_PressSTKey(st_scan_code, !brk);
      // (Not extended: Ctrl-Pause is E0 7E, which isn't Scroll Lock)
      if (brk && !extended) {
        uint8_t prev_led = led_state;
        if (code == 0x58) led_state = led_state ^ 0x4; /* toggle caps lock */
        if (code == 0x77) led_state = led_state ^ 0x2; /* toggle num lock */
        if (code == 0x7E) led_state = led_state ^ 0x1; /* toggle scroll lock */
        if (led_state != prev_led) PS2Keyboard::set_led_state(led_state);
      }
      brk = false;
      extended = false;
    }
    if (!leave_led_on) turn_LED_off();
  }
}
#endif

#define ALWAYS_ONE (1 << 3)   // in the first byte of every packet

// A mouse packet is three bytes; they're collected here as they come, without waiting
void poll_mouse()
{
  static uint8_t packet[3];
  static uint8_t got = 0;
  bool avail = false, buffer_overflow = false, leave_led_on = false;

  const uint8_t b = PS2Mouse::read(&avail, &buffer_overflow);
  if (buffer_overflow) {
    leave_led_on = true;
    got = 0;    // a byte was lost: start again with the next packet
  }
  if (!avail) return;

  // A packet's first byte always has bit 3 set: anything else isn't one, so skip it
  if ((got == 0) && !(b & ALWAYS_ONE)) return;

  packet[got++] = b;
  if (got < 3) return;
  got = 0;

  {
    turn_LED_on();
    const uint8_t mstat = packet[0];
    const uint8_t dx8 = packet[1], dy8 = packet[2];
    unsigned int dx = dx8, dy = dy8;
    if (mstat & X_SIGN) dx = 0xFF00 | dx8; /* sign extend */
    if (mstat & Y_SIGN) dy = 0xFF00 | dy8;
    KeyboardProcessor.Mouse.dx += (int) dx;
    KeyboardProcessor.Mouse.dy += (int) dy;

    if (mstat & RIGHT_BUTTON) Keyboard.bRButtonDown |= BUTTON_MOUSE;
    else Keyboard.bRButtonDown &= ~BUTTON_MOUSE;

    if (mstat & LEFT_BUTTON) Keyboard.bLButtonDown |= BUTTON_MOUSE;
    else Keyboard.bLButtonDown &= ~BUTTON_MOUSE;

    /* FIXME: Deal with mouse overflow bits. */
    if (!leave_led_on) turn_LED_off();
  }
}

void loop() {
  bool avail = false;

  wdt_reset();

  // See if there is an incoming command byte.
  const unsigned char c = recv_byte(&avail);
  if (avail) receive_command_byte(c);
  // Get the keyboard and mouse going, if they're not yet
#if MOUSE_ENA
  PS2Mouse::service();
#endif
#if KEYBOARD_ENA
  PS2Keyboard::service();
#endif
  // Next, we will check if there is keyboard or mouse activity.
  poll_mouse();
#if KEYBOARD_ENA
  poll_keyboard();
#endif
  // See if the IKBD has any response.
  IKBD_SendAutoKeyboardCommands();
  check_ikbd_output_buffer();
}
