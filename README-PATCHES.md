# KEMOJO IKBD firmware: issues found and fixes

Dec 17, 2026 · @Bob

## Summary

The firmware could hang, or never answer the host’s reset, when a PS/2 keyboard or mouse was slow, missing or dropped a byte. The cause was PS/2 code that waited forever. Every wait now has a time limit, the keyboard and mouse are started from the main loop instead of before the IKBD runs, and a watchdog resets the ATmega if the main loop ever stops. Along the way, several smaller bugs turned up and are fixed too.

The changes are against upstream commit `a8fe963` (“Change joystick/controller support and update firmware”, 20 Nov 2026). They were found while using KEMOJO as the keyboard controller on a Mega-Micros SBC-3 (68030), where the host’s monitor sends an IKBD reset on SER2 at boot and expects `$F1` back. With all the changes in, the board has been power-cycled more than 20 times without a hang, and Pause/Break reaches the host.

The low-level PS/2 code is Daniel Cliche’s (from rosco\_m68k\_io) and the IKBD protocol code is Hatari’s; the fixes touch both, so some may also be worth offering upstream of KEMOJO.

## Issues and fixes

Issues 1 to 10 are fixed in patch 1, issue 11 in patch 3, and issues 12 and 13 in patch 4 (see Patches below).

### 1. PS/2 waits with no time limit (ps2.cpp)

`wait_for_pin_low()` and `wait_for_pin_high()` spin until the clock line changes, and `ps2_read_byte()` and `ps2_write_byte()` use them for every bit. A missing keyboard or mouse, one still in its self-test, or a single dropped clock edge stalled the firmware for good. Even `ps2_write_byte_with_timeout()` only timed the start: the reset was followed by an untimed `ps2_read_byte()` for the ACK.

**Fix:** every wait has a limit, 3 ms between edges within a byte and a caller-given limit for the first edge. `ps2_read_byte_with_timeout()` and `ps2_write_byte_with_timeout()` return `PS2_OK`, `PS2_ERR_TIMEOUT` or `PS2_ERR_PARITY`, and let go of both lines on any error. The untimed versions are gone.

### 2. The IKBD doesn’t answer until the keyboard and mouse have started (firmware.ino, ps2\_keyboard.cpp, ps2\_mouse.cpp)

`setup()` reset the keyboard and mouse and waited for their replies before calling `IKBD_Reset()`. A device that takes a while after power-on (some take well over a second) held up the `$F1`, so a host that resets the IKBD early saw no keyboard. The mouse’s start-up did five untimed reads and writes in a row.

**Fix:** `IKBD_Reset()` runs first. `begin()` only attaches the interrupt and returns, and a new `service()`, called from `loop()`, does the rest a step at a time:

- The keyboard listens for the `$AA` it sends after power-on. If none arrives within 1.5 s, it was already running (the ATmega was reset on its own), so it’s sent a reset.
- The mouse is a small state machine: `$AA`, reset, ACK, self-test, ID, enable reporting, ACK. Each step has a limit. A missing mouse is marked absent, and one plugged in later (its `$AA`) starts again.

### 3. Lines driven high (ps2.cpp)

`ps2_set_high()` made the pin an output and drove it high. PS/2 lines are open-collector, so this fights a device pulling the line low at the same moment.

**Fix:** lines are only pulled low or released to the pull-up (`ps2_release()`).

### 4. The LED command ran with interrupts off (ps2\_keyboard.cpp)

`set_led_state()` disabled all interrupts while it sent `$ED` and the LED byte. That stops `millis()`, so no timeout could work, and it stalled the IKBD’s serial and timer handling. It also didn’t check the keyboard’s ACK before sending the second byte.

**Fix:** only the keyboard clock’s external interrupt is turned off (`EIMSK`), pending edges are cleared (`EIFR`) before listening again, and the LED byte is sent only after an `$FA`.

### 5. Parity not checked (ps2.cpp)

`ps2_read_byte()` read the parity bit and threw it away.

**Fix:** parity is checked, and a bad byte is reported as `PS2_ERR_PARITY`.

### 6. Output buffer race (firmware.ino, ikbd.c)

The main loop takes bytes from the IKBD output buffer while the timer interrupt can add them (the `$F1` after a reset). The head, tail and count updates weren’t atomic, so the buffer could be corrupted.

**Fix:** the updates in `check_ikbd_output_buffer()`, `IKBD_Send_Byte_Delay()` and `IKBD_Boot_ROM()` are in `ATOMIC_BLOCK`s.

### 7. Keyboard replies sent to the host as keys (firmware.ino)

Only `$AA` was filtered out. The `$FA` ACKs from every LED change, and `$FE`, `$EE`, `$FC`, `$00` and `$FF`, were looked up as scan codes.

**Fix:** `is_keyboard_reply()` recognises them, they’re dropped, and any half-seen `$F0` or `$E0` prefix is cleared.

### 8. Scan code tables read out of bounds (firmware.ino)

Codes were used as indices into `st_make_code_map` and `st_extended_make_code_map` with no check against their size.

**Fix:** codes past the end of a table are no key, and a table entry of 0 (a key the ST doesn’t have) is no longer sent as scan code `$00`.

### 9. Debug text sent to the host (firmware.ino)

`#ifdef DEBUG` guarded `Serial.print("Warning: buffer overflow.\n")`, but `config.h` always defines `DEBUG` (as 0). In a normal build, a keyboard buffer overflow sent that text down the IKBD line, where the host took it as data.

**Fix:** `#if DEBUG`.

### 10. Blocking reads for Pause/Break and mouse packets (firmware.ino)

`eat_bytes(7)` spun for the rest of Pause’s eight-byte sequence, and `poll_mouse()` spun for the second and third bytes of each packet. Neither had a limit, and the mouse had no way to get back in step after a lost byte.

**Fix:** a counter skips Pause’s remaining bytes as they arrive. Mouse packets are collected a byte at a time, a first byte must have bit 3 set (always true of a real first byte), and a buffer overflow starts a new packet.

### 11. Pause/Break sends nothing, and Ctrl-Pause toggles Scroll Lock (firmware.ino, scan\_code\_maps\_flash.c)

Pause/Break produced no key at all, so there was no way to send a break from a PS/2 keyboard. Ctrl-Pause sends `E0 7E`, and its release was taken for Scroll Lock (`7E`), toggling that LED.

**Fix:** Pause sends `$46` down then up (`$46` is the PC’s Break code, which the ST doesn’t use), and Ctrl-Pause maps to `$46` in the extended table. The LED toggles now ignore extended codes. This is a behaviour change, so it’s a separate patch, in case `$46` clashes with anything on an ST.

### 12. A half-received command swallows the host’s reset (firmware.ino)

Noise on the serial line while the host powers up can arrive as a command byte that expects parameters. The firmware then waited for those parameters indefinitely, and took the host’s real reset (`$80 $01`) as them, so the host never got `$F1`. This was the remaining cause of occasional hangs at power-on.

**Fix:** a command left half-received for more than 50 ms is dropped. A real command’s bytes arrive about 1 ms apart at 9600 baud.

### 13. No recovery from a hang (firmware.ino)

If anything did stop the main loop, only a power cycle brought the keyboard back.

**Fix:** the watchdog is enabled at the end of `setup()` with a 1 s timeout and reset on every pass of `loop()`. `setup()` clears `MCUSR` and disables the watchdog first, since it stays on after a watchdog reset.

## Building with PlatformIO

Patch 2 adds a PlatformIO build, so the firmware can be built and programmed from VS Code or the command line. It doesn’t change the firmware, and the CMake build still works as before.

- `platformio.ini` targets a bare ATmega328P at 7.3728 MHz (MiniCore’s board, no bootloader), with the same fuses as `CMakeLists.txt`: low `$F7`, high `$D7`, extended `$FC`.
- `pio run -t fuses` sets the fuses on a new chip, and `pio run -t upload` programs it with a USBtinyISP. A new chip with its factory fuses runs from the internal oscillator, so the serial baud rate is wrong and the keyboard seems dead.
- `config.h` only defines `DEBUG` as 0 if the build hasn’t set it, so the `kemojo_debug` environment can build with `-DDEBUG=1`.
- The README has a short section on both builds, and `.gitignore` covers PlatformIO’s files.

## Patches

Four patches, made with `git format-patch` against upstream `a8fe963`. Apply them in order with `git am`. Each one builds with the CMake build once the patches before it are applied. Patch 2 can be left out. Patch 4 needs patch 3 in place to apply cleanly, because both change the same lines of `firmware.ino`.

| Patch | Change | Files |
| --- | --- | --- |
| `0001` | Never wait indefinitely for the PS/2 keyboard or mouse (issues 1-10) | `ps2.cpp`, `ps2.h`, `ps2_keyboard.*`, `ps2_mouse.*`, `firmware.ino`, `ikbd.c`, `config.h` |
| `0002` | Build with PlatformIO | `platformio.ini`, `.vscode/extensions.json`, `README.md`, `.gitignore`, `config.h` |
| `0003` | Send Pause/Break to the host as `$46` (issue 11) | `firmware.ino`, `scan_code_maps_flash.c` |
| `0004` | Drop half-received commands, and reset by watchdog if `loop()` stops (issues 12-13) | `firmware.ino` |

They were tested on a Mega-Micros SBC-3 with a PS/2 keyboard: power-on and reset, typing, the lock LEDs, Pause/Break, and more than 20 power cycles without a hang. The mouse changes build, but haven’t been tried with a mouse.