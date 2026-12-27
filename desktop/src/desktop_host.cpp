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

static DesktopKnob knobs[DESKTOP_MAX_KNOBS];
static int knob_count = 0;

void desktop_add_knob(const char *label, const char *bank, uint8_t pin, float initial) {
	if (knob_count >= DESKTOP_MAX_KNOBS)
		return;
	knobs[knob_count] = { label, bank, pin, initial };
	knob_count++;
	desktop_set_analog(pin, (int)(initial * 1023.0f + 0.5f));
}

int desktop_knob_count() {
	return knob_count;
}

const DesktopKnob *desktop_get_knob(int index) {
	if (index < 0 || index >= knob_count)
		return nullptr;
	return &knobs[index];
}

struct DesktopAction {
	const char *label;
	void (*run)();
};
static DesktopAction actions[DESKTOP_MAX_ACTIONS];
static int action_count = 0;

void desktop_add_action(const char *label, void (*run)()) {
	if (action_count >= DESKTOP_MAX_ACTIONS)
		return;
	actions[action_count] = { label, run };
	action_count++;
}

int desktop_action_count() {
	return action_count;
}

const char *desktop_action_label(int index) {
	if (index < 0 || index >= action_count)
		return "";
	return actions[index].label;
}

void desktop_run_action(int index) {
	if (index < 0 || index >= action_count)
		return;
	actions[index].run();
}

static const char *patch_path = "";
static bool (*patch_save)() = nullptr;
static bool (*patch_load)() = nullptr;

void desktop_set_patch(const char *path, bool (*save)(), bool (*load)()) {
	patch_path = path;
	patch_save = save;
	patch_load = load;
}

const char *desktop_patch_path() {
	return patch_path;
}

bool desktop_patch_save() {
	if (patch_save == nullptr)
		return false;
	return patch_save();
}

bool desktop_patch_load() {
	if (patch_load == nullptr)
		return false;
	return patch_load();
}

static void (*knob_turned_callback)(int index) = nullptr;

void desktop_set_knob_turned_callback(void (*callback)(int index)) {
	knob_turned_callback = callback;
}

void desktop_turn_knob(int index, float value) {
	desktop_set_knob(index, value);
	if (knob_turned_callback != nullptr)
		knob_turned_callback(index);
}

void desktop_set_knob(int index, float value) {
	const DesktopKnob *knob = desktop_get_knob(index);
	if (knob == nullptr)
		return;
	if (value < 0.0f)
		value = 0.0f;
	if (value > 1.0f)
		value = 1.0f;
	desktop_set_analog(knob->pin, (int)(value * 1023.0f + 0.5f));
}

#endif
