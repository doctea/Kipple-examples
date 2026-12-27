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

// Knobs the host can show (the browser page draws them). An example declares each one; the host
// sets the knob's analog pin (0..1023) when it's turned. bank groups knobs on the page.
#define DESKTOP_MAX_KNOBS 16
struct DesktopKnob {
	const char *label;
	const char *bank;
	uint8_t pin;
	float initial;      // 0..1
};
void desktop_add_knob(const char *label, const char *bank, uint8_t pin, float initial);
int desktop_knob_count();
const DesktopKnob *desktop_get_knob(int index);
void desktop_set_knob(int index, float value);    // 0..1
// A knob turned by hand (the page, the runner), as opposed to set by the example (eg loading a
// patch): sets it, then tells the example, eg for MIDI learn.
void desktop_turn_knob(int index, float value);    // 0..1
void desktop_set_knob_turned_callback(void (*callback)(int index));

// Buttons the host can show for an example's actions (transport, panic...).
#define DESKTOP_MAX_ACTIONS 8
void desktop_add_action(const char *label, void (*run)());
int desktop_action_count();
const char *desktop_action_label(int index);
void desktop_run_action(int index);

// A patch file the host can offer to save, load, download and upload. path is on the example's
// SD card (or LittleFS on hardware); save and load return whether they worked.
void desktop_set_patch(const char *path, bool (*save)(), bool (*load)());
const char *desktop_patch_path();       // "" if the example has no patch
bool desktop_patch_save();
bool desktop_patch_load();

// Output. Each host defines these.
// desktop_midi_send(): the runner ignores it; the browser plays it or sends it to a MIDI port.
void desktop_midi_send(uint8_t status, uint8_t data1, uint8_t data2);
// How far ahead of real time the clock should run, so output can be scheduled for exactly when
// it's due: 0 for the runner, a few tens of milliseconds in the browser.
uint32_t desktop_lookahead_us();
