// Desktop runner: calls the example's setup() and loop() for a few seconds of real time.
//
//   runner [seconds] [input]
//
// MIDI note-ons are printed (see ExampleMidiOut). Examples with a screen save the final frame
// as screen.ppm. The optional input is a list of actions, one every 300 ms, starting half a
// second in; examples with a screen also save a frame after each action (step_01.ppm...).
// The letters are the remote viewer's:
//
//   f / d      turn the encoder one click right / left
//   b          push the encoder
//   a          Back (A: hold it, for QuickJump)
//   n          Select (the extra button)
//   pot=N      set the pot to N (0..1023)
//   kN=V       set knob N (from 1, as the page numbers them) to V (0..1023)
//   xN         run the example's action N (from 1): Pause, Restart, Panic...
//   save/load  save or load the example's patch (in ./sd_card)
//
// e.g.  runner 5 "f f b f a"

#include <Arduino.h>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>
#include "desktop_host.h"

void setup();
void loop();
void desktop_sd_set_root(const char *folder);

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

// The runner just prints MIDI (ExampleMidiOut does that), so sends go nowhere else, and it
// plays in real time.
void desktop_midi_send(uint8_t, uint8_t, uint8_t) {}
uint32_t desktop_lookahead_us() { return 0; }

#if defined(ENABLE_SCREEN)
	#include "display_ili9341_t3n.h"
	extern DisplayTranslator_ILI9341_T3N display;

	static void save_screen(const char *path) {
		ILI9341_t3n *tft = display.tft;
		const uint16_t *frame = tft->getFrameBuffer();
		const int width = tft->width();
		const int height = tft->height();
		FILE *file = fopen(path, "wb");
		if (!file)
			return;
		fprintf(file, "P6\n%d %d\n255\n", width, height);
		for (int i = 0; i < width * height; i++) {
			const uint16_t c = frame[i];
			const unsigned char rgb[3] = {
				(unsigned char)(((c >> 11) & 31) * 255 / 31),
				(unsigned char)(((c >> 5) & 63) * 255 / 63),
				(unsigned char)((c & 31) * 255 / 31)
			};
			fwrite(rgb, 1, 3, file);
		}
		fclose(file);
	}
#endif

// Run loop() for this many milliseconds.
static void run_for(uint32_t milliseconds) {
	const uint32_t start = millis();
	while (millis() - start < milliseconds)
		loop();
}

static void press(uint8_t pin) {
	desktop_set_pin(pin, LOW);
	run_for(80);
	desktop_set_pin(pin, HIGH);
}

// Returns false if the action wasn't recognised.
static bool do_action(const std::string &action) {
	if (action == "f") {
		desktop_encoder_position() += ENCODER_STEP_DIVISOR;
		return true;
	}
	if (action == "d") {
		desktop_encoder_position() -= ENCODER_STEP_DIVISOR;
		return true;
	}
	if (action == "b") {
		press(PIN_BUTTON_A);
		return true;
	}
	if (action == "a") {
		press(PIN_BUTTON_B);
		return true;
	}
	if (action == "A") {
		desktop_set_pin(PIN_BUTTON_B, LOW);
		run_for(700);
		desktop_set_pin(PIN_BUTTON_B, HIGH);
		return true;
	}
	if (action == "n") {
		press(PIN_BUTTON_C);
		return true;
	}
	if (action.rfind("pot=", 0) == 0) {
		desktop_set_analog(PIN_POT, atoi(action.c_str() + 4));
		return true;
	}
	if (action == "save")
		return desktop_patch_save();
	if (action == "load")
		return desktop_patch_load();
	if (action[0] == 'x' && action.size() > 1) {
		const int index = atoi(action.c_str() + 1) - 1;
		desktop_run_action(index);
		return index >= 0 && index < desktop_action_count();
	}
	const size_t equals = action.find('=');
	if (action[0] == 'k' && equals != std::string::npos) {
		const int knob = atoi(action.c_str() + 1) - 1;
		desktop_turn_knob(knob, atoi(action.c_str() + equals + 1) / 1023.0f);
		return knob >= 0 && knob < desktop_knob_count();
	}
	return false;
}

int main(int argc, char **argv) {
	const float seconds = argc > 1 ? (float)atof(argv[1]) : 4.0f;
	std::vector<std::string> actions;
	if (argc > 2) {
		std::istringstream words(argv[2]);
		std::string word;
		while (words >> word)
			actions.push_back(word);
	}
	desktop_sd_set_root("sd_card");     // files the example saves end up in ./sd_card

	const uint32_t start = millis();
	setup();
	run_for(500);
	int step = 0;
	for (const std::string &action : actions) {
		step++;
		if (!do_action(action))
			fprintf(stderr, "runner: unknown action '%s'\n", action.c_str());
		run_for(300);
		#if defined(ENABLE_SCREEN)
			char name[32];
			snprintf(name, sizeof(name), "step_%02d.ppm", step);
			save_screen(name);
		#endif
	}
	const uint32_t total = (uint32_t)(seconds * 1000.0f);
	const uint32_t elapsed = millis() - start;
	if (elapsed < total)
		run_for(total - elapsed);

	#if defined(ENABLE_SCREEN)
		save_screen("screen.ppm");
	#endif
	fflush(stdout);
	return 0;
}
