// Browser host: runs an example in a web page, built with Emscripten (see web/build.sh).
//
// The page (web/kipple.js) calls the kipple_* functions below to turn the encoder, press
// buttons and move the pot, reads the screen from kipple_framebuffer(), and gets each MIDI
// message through Module.onMidi(status, data1, data2, due_in_ms).

#include <Arduino.h>
#include <emscripten.h>
#include "desktop_host.h"

void setup();
void loop();
void desktop_sd_set_root(const char *folder);
const char *desktop_sd_root();

#ifndef ENCODER_STEP_DIVISOR
	#define ENCODER_STEP_DIVISOR 4
#endif
#ifndef PIN_BUTTON_A
	#define PIN_BUTTON_A 4
#endif
#ifndef PIN_BUTTON_B
	#define PIN_BUTTON_B 5
#endif
#ifndef PIN_BUTTON_C
	#define PIN_BUTTON_C 6
#endif
#ifndef PIN_POT
	#define PIN_POT 26
#endif

// When the tick that produced this message is due (example_board.h).
extern uint32_t example_tick_due_us;

// The clock runs this far ahead, so each message can be scheduled for exactly when it's due,
// even though loop() only runs between animation frames.
static const uint32_t LOOKAHEAD_US = 30000;
uint32_t desktop_lookahead_us() { return LOOKAHEAD_US; }

EM_JS(void, kipple_js_midi, (int status, int data1, int data2, double due_in_ms), {
	if (Module.onMidi)
		Module.onMidi(status, data1, data2, due_in_ms);
});

// due_in_ms: how long from now the message should sound. Messages that don't come from a tick
// (a menu action, say) have an old due time, which comes out negative: play them now.
void desktop_midi_send(uint8_t status, uint8_t data1, uint8_t data2) {
	const int32_t due_in_us = (int32_t)(example_tick_due_us - micros());
	kipple_js_midi(status, data1, data2, due_in_us / 1000.0);
}

#if defined(ENABLE_SCREEN)
	#include "display_ili9341_t3n.h"
	extern DisplayTranslator_ILI9341_T3N display;
#endif

extern "C" {

EMSCRIPTEN_KEEPALIVE void kipple_turn(int clicks) {
	desktop_encoder_position() += clicks * ENCODER_STEP_DIVISOR;
}

// which: 0 = Push (the encoder's switch), 1 = Back, 2 = Select (the extra button)
EMSCRIPTEN_KEEPALIVE void kipple_button(int which, int down) {
	uint8_t pin = PIN_BUTTON_A;
	if (which == 1)
		pin = PIN_BUTTON_B;
	else if (which == 2)
		pin = PIN_BUTTON_C;
	int level = HIGH;      // buttons pull to GND when pressed
	if (down)
		level = LOW;
	desktop_set_pin(pin, level);
}

// value: 0..1023
EMSCRIPTEN_KEEPALIVE void kipple_pot(int value) {
	desktop_set_analog(PIN_POT, value);
}

// The example's knobs, for the page to draw (see desktop_add_knob()).
EMSCRIPTEN_KEEPALIVE int kipple_knob_count() {
	return desktop_knob_count();
}
EMSCRIPTEN_KEEPALIVE const char *kipple_knob_label(int index) {
	const DesktopKnob *knob = desktop_get_knob(index);
	if (knob == nullptr)
		return "";
	return knob->label;
}
EMSCRIPTEN_KEEPALIVE const char *kipple_knob_bank(int index) {
	const DesktopKnob *knob = desktop_get_knob(index);
	if (knob == nullptr)
		return "";
	return knob->bank;
}
EMSCRIPTEN_KEEPALIVE float kipple_knob_initial(int index) {
	const DesktopKnob *knob = desktop_get_knob(index);
	if (knob == nullptr)
		return 0.0f;
	return knob->initial;
}
// Where the knob is now, 0..1 (it moves when a patch is loaded).
EMSCRIPTEN_KEEPALIVE float kipple_knob_position(int index) {
	const DesktopKnob *knob = desktop_get_knob(index);
	if (knob == nullptr)
		return 0.0f;
	return desktop_get_analog(knob->pin) / 1023.0f;
}
// value: 0..1
EMSCRIPTEN_KEEPALIVE void kipple_knob(int index, float value) {
	desktop_turn_knob(index, value);
}

// The example's actions, as buttons (see desktop_add_action()).
EMSCRIPTEN_KEEPALIVE int kipple_action_count() {
	return desktop_action_count();
}
EMSCRIPTEN_KEEPALIVE const char *kipple_action_label(int index) {
	return desktop_action_label(index);
}
EMSCRIPTEN_KEEPALIVE void kipple_action(int index) {
	desktop_run_action(index);
}

// The example's patch file, for the page's Save / Download / Upload (see desktop_set_patch()).
// The path is where the file is in the browser's in-memory file system.
EMSCRIPTEN_KEEPALIVE const char *kipple_patch_file() {
	static char full_path[160];
	if (desktop_patch_path()[0] == '\0')
		return "";
	snprintf(full_path, sizeof(full_path), "%s%s", desktop_sd_root(), desktop_patch_path());
	return full_path;
}
EMSCRIPTEN_KEEPALIVE int kipple_patch_save() {
	return desktop_patch_save();
}
EMSCRIPTEN_KEEPALIVE int kipple_patch_load() {
	return desktop_patch_load();
}

// The screen as 16-bit RGB565 pixels, or null if this example has none.
EMSCRIPTEN_KEEPALIVE uint16_t *kipple_framebuffer() {
	#if defined(ENABLE_SCREEN)
		return display.tft->getFrameBuffer();
	#else
		return nullptr;
	#endif
}

EMSCRIPTEN_KEEPALIVE int kipple_width() {
	#if defined(ENABLE_SCREEN)
		return display.tft->width();
	#else
		return 0;
	#endif
}

EMSCRIPTEN_KEEPALIVE int kipple_height() {
	#if defined(ENABLE_SCREEN)
		return display.tft->height();
	#else
		return 0;
	#endif
}

}   // extern "C"

// Called once per animation frame: run the example for a few milliseconds, then hand back to
// the browser so the page stays responsive.
static void frame() {
	const uint32_t start = millis();
	do {
		loop();
	} while (millis() - start < 4);
}

int main() {
	desktop_sd_set_root("/sd_card");     // in the browser's memory; lost when the page reloads
	setup();
	frame();     // straight away, so the clock gets ahead before the first animation frame
	emscripten_set_main_loop(frame, 0, false);
	return 0;
}
