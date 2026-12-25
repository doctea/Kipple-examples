// Desktop and browser builds: pin and encoder state behind desktop_host.h.
#ifdef DESKTOP_SIM

#include "desktop_host.h"

static int pin_levels[256];
static bool pin_levels_ready = false;
static int analog_values[256];
static int32_t encoder_position = 0;

static void ensure_pins() {
	if (pin_levels_ready)
		return;
	for (int i = 0; i < 256; i++)
		pin_levels[i] = 1;
	pin_levels_ready = true;
}

void desktop_set_pin(uint8_t pin, int level) {
	ensure_pins();
	pin_levels[pin] = level;
}

int desktop_get_pin(uint8_t pin) {
	ensure_pins();
	return pin_levels[pin];
}

void desktop_set_analog(uint8_t pin, int value) {
	analog_values[pin] = value;
}

int desktop_get_analog(uint8_t pin) {
	return analog_values[pin];
}

int32_t &desktop_encoder_position() {
	return encoder_position;
}

#endif
