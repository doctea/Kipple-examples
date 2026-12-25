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

// Output. Each host defines these.
// desktop_midi_send(): the runner ignores it; the browser plays it or sends it to a MIDI port.
void desktop_midi_send(uint8_t status, uint8_t data1, uint8_t data2);
// How far ahead of real time the clock should run, so output can be scheduled for exactly when
// it's due: 0 for the runner, a few tens of milliseconds in the browser.
uint32_t desktop_lookahead_us();
