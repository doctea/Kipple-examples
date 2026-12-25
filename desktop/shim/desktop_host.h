// Desktop and browser builds: the hooks a host program uses to drive the "board".
//
// The runner (desktop/runner.cpp) and the browser page (web/) call these to turn the encoder,
// press buttons and move the pot, and they decide what happens to MIDI the example sends.
#pragma once

#include <cstdint>

// Input. Pins read HIGH until set (as if pulled up); analog pins read 0 (0..1023).
void desktop_set_pin(uint8_t pin, int level);
int desktop_get_pin(uint8_t pin);
void desktop_set_analog(uint8_t pin, int value);
int desktop_get_analog(uint8_t pin);

// All Encoder objects share this position, in encoder counts (several counts per detent).
int32_t &desktop_encoder_position();

// Output. Each host defines this: the runner ignores it, the browser plays or forwards it.
void desktop_midi_send(uint8_t status, uint8_t data1, uint8_t data2);
