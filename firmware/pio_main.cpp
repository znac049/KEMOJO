// pio_main.cpp
// SPDX-License-Identifier: MIT

// For PlatformIO (../platformio.ini): compile firmware.ino as ordinary C++,
// as CMakeLists.txt does, rather than let PlatformIO convert it. Its
// conversion adds a prototype for every function, which goes wrong for the
// ones in an extern "C" block (Joy_GetStickData). The CMake build doesn't
// use this file.

#include "firmware.ino"
