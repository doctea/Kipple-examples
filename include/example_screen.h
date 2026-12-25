// Screen, encoder and buttons for the examples that use mymenu.
//
// Pico 2: an ST7789 driven by TFT_eSPI (TFT_BODMER); pins and panel size come from the build
// flags in platformio.ini. Desktop: the ILI9341_t3n stand-in from desktop/shim, which keeps a
// framebuffer that desktop/run.sh saves as a PNG.

#pragma once

#include <Arduino.h>

#if defined(TFT_ILI9341_T3N)
	#include "display_ili9341_t3n.h"
	#define DisplayTranslator_Configured DisplayTranslator_ILI9341_T3N
#elif defined(TFT_BODMER)
	#include "display_bodmer.h"
	#define DisplayTranslator_Configured DisplayTranslator_Bodmer
#else
	#error "Pick a display: -DTFT_BODMER (with TFT_eSPI settings) or -DTFT_ILI9341_T3N"
#endif

#include "menu.h"
#include "menu_io.h"

// mymenu reads its input from these globals.
#if defined(ENCODER_DURING_SETUP)
	Encoder *knob = nullptr;     // created in setup(): the earlephilhower core resets interrupts after static init
#else
	Encoder knob(ENCODER_KNOB_L, ENCODER_KNOB_R);
#endif
Button pushButtonA;            // Select (the encoder's push switch)
Button pushButtonB;            // Back

DisplayTranslator_Configured display;
Menu *menu = nullptr;

// Buttons are wired between the pin and GND, so pressed reads LOW.
inline void example_screen_begin() {
	#if defined(ENCODER_DURING_SETUP)
		knob = new Encoder(ENCODER_KNOB_L, ENCODER_KNOB_R);
	#endif
	pushButtonA.attach(PIN_BUTTON_A, INPUT_PULLUP);
	pushButtonA.interval(5);
	pushButtonA.setPressedState(LOW);
	pushButtonB.attach(PIN_BUTTON_B, INPUT_PULLUP);
	pushButtonB.interval(5);
	pushButtonB.setPressedState(LOW);

	display.init();
	menu = new Menu(&display, true);
}

// Call from loop(): reads the encoder and buttons, then redraws what changed.
inline void example_screen_update() {
	static uint32_t last_draw = 0;
	menu->update_inputs();
	if (millis() - last_draw < 20)     // ~50 fps is plenty, and leaves time for the sequencer
		return;
	last_draw = millis();
	menu->update_ticks(ticks);
	menu->display();
}
