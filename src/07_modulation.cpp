// 07 modulation: the parameters library on its own.
// Libraries: parameters, midihelpers, mymenu (+ foundling)
//
// An acid line, one note per step, from four plain variables: pitch, velocity, gate (note length)
// and density (the chance a step plays). Each variable is wrapped in a parameter, and modulation
// sources move them. The default connections each show one thing:
//
//   Pitch     the LFO, both ways from the middle (B+-), plus a random value held for a beat
//             (sample & hold), so the line wanders up and down in steps
//   Velocity  a new random value every step, both ways from the base: accents (100 and up)
//   Gate      the LFO, multiplied by Knob B: the knob sets how far the LFO moves the length. A
//             note that lasts the whole step runs into the next, which a 303 plays as a slide
//   Density   Knob A, across the whole range: turn it down to thin the notes out
//
// The menu has a page per parameter, with its three modulation slots (source, amount, mode,
// sample & hold, sum or multiply), and pages for the sources. Change the connections there.
// On the Pico, Knob A is the pot; in the browser and on the desktop both knobs are on the page.
//
// Build flags: -DENABLE_PARAMETERS -DENABLE_SCREEN (and the screen flags)

#include "example_board.h"
#include "example_screen.h"
#include "mymenu/menu_bpm.h"           // midihelpers: LoopMarkerPanel
#include "menuitems_numbers.h"
#include "scales.h"
#include "ParameterManager.h"
#include "parameters/Parameter.h"
#include "voltage_sources/ArduinoPinVoltageSource.h"
#include "parameter_inputs/VoltageParameterInput.h"
#include "parameter_inputs/VirtualParameterInput.h"
#include "parameter_inputs/BarLockParameterInputs.h"

ExampleMidiOut midi_out;
ParameterManager *parameter_manager = new ParameterManager();

const uint8_t CHANNEL = 1;
const int8_t LOWEST_NOTE = 36;     // C2
const scale_index_t SCALE_PHRYGIAN = 2;     // minor with a flat second, in midihelpers' list of scales

uint8_t bpm = 124;

// The four variables the parameters change. The melody code below only ever reads these.
int8_t pitch = 12;          // semitones above C2, 0 to 24; quantised to C Phrygian when played
uint8_t velocity = 90;      // 1 to 127
float gate = 0.8f;          // note length, as a fraction of a step (1: into the next note, a slide)
float density = 0.75f;      // chance of a note on each step, 0 to 1

FloatParameter *pitch_parameter = nullptr;
FloatParameter *velocity_parameter = nullptr;
FloatParameter *gate_parameter = nullptr;
FloatParameter *density_parameter = nullptr;

// ─── the parameters ─────────────────────────────────────────────────────────
// An LDataParameter calls your setter with the modulated value, and reads your getter for where
// it starts from. Minimum and maximum set the range modulation moves within.

// Makes a parameter for a variable, starting from the variable's value, and adds it to the manager.
template<typename DataType>
FloatParameter *add_parameter(
	const char *label,
	DataType *variable,
	DataType minimum,
	DataType maximum
) {
	LDataParameter<DataType> *parameter = new LDataParameter<DataType>(
		label,
		[variable](DataType value) { *variable = value; },
		[variable]() -> DataType { return *variable; },
		minimum,
		maximum
	);
	parameter->setInitialValueFromData(*variable);     // where it starts from, before modulation
	return parameter_manager->addParameter(parameter);
}

void setup_parameters() {
	pitch_parameter = add_parameter<int8_t>("Pitch", &pitch, 0, 24);
	velocity_parameter = add_parameter<uint8_t>("Velocity", &velocity, 1, 127);
	gate_parameter = add_parameter<float>("Gate", &gate, 0.05f, 1.0f);
	density_parameter = add_parameter<float>("Density", &density, 0.0f, 1.0f);
}

// ─── the modulation sources (inputs) ────────────────────────────────────────

BaseParameterInput *lfo = nullptr;
BaseParameterInput *random_each_step = nullptr;
BaseParameterInput *knob_a = nullptr;
BaseParameterInput *knob_b = nullptr;

#if defined(DESKTOP_SIM)
	const uint8_t PIN_KNOB_B = 41;      // a pin nothing else uses; the page's knob sets it
#endif

void setup_inputs() {
	// A sine LFO locked to the clock, one cycle per bar
	lfo = parameter_manager->addInput(makeVirtualParameterInput((char*)"LFO bar", "LFOs", LFO_LOCKED, 1.0f));
	// A new random value every step (the last argument is how often, in clock ticks)
	random_each_step = parameter_manager->addInput(
		makeVirtualParameterInput((char*)"Random", "Randoms", RAND, 4.0f, 0.0f, TICKS_PER_STEP)
	);
	// A slow rise over the phrase: connect it to something in the menu to try it
	parameter_manager->addInput(new BarLockParameterInput((char*)"Phrase rise", BARLOCK_PHRASE_RISE));

	// Knobs: an analog pin read as a voltage (0 to 3.3 V), then as an input from 0 to 1
	VoltageSourceBase *knob_a_source = parameter_manager->addVoltageSource(
		new ArduinoPinVoltageSource(0, PIN_POT, 0.0f, 3.3f)
	);
	knob_a = parameter_manager->addInput(
		new VoltageParameterInput((char*)"Knob A", "Knobs", knob_a_source, 0.002f, UNIPOLAR)
	);
	#if defined(DESKTOP_SIM)
		VoltageSourceBase *knob_b_source = parameter_manager->addVoltageSource(
			new ArduinoPinVoltageSource(1, PIN_KNOB_B, 0.0f, 3.3f)
		);
		knob_b = parameter_manager->addInput(
			new VoltageParameterInput((char*)"Knob B", "Knobs", knob_b_source, 0.002f, UNIPOLAR)
		);
		desktop_add_knob("Knob A", "Knobs", PIN_POT, 0.5f);
		desktop_add_knob("Knob B", "Knobs", PIN_KNOB_B, 0.5f);
	#else
		knob_b = knob_a;     // one pot on the Pico: it does both jobs
	#endif
}

#if defined(DESKTOP_SIM)
	// MIDI learn: open a slot's L on a parameter's page, then turn a knob: it becomes that slot's source
	void on_knob_turned(int index) {
		const DesktopKnob *knob = desktop_get_knob(index);
		if (knob == nullptr)
			return;
		if (knob->pin == PIN_POT)
			parameter_manager->propose_midi_learn(knob_a);
		else if (knob->pin == PIN_KNOB_B)
			parameter_manager->propose_midi_learn(knob_b);
	}
#endif

// ─── connecting them ────────────────────────────────────────────────────────
// Each parameter has three slots. A slot has a source, an amount, and a mode:
//   U+   (MOD_SLOT_UNI_RAW)       the source only ever adds: 0 to +amount
//   U+-  (MOD_SLOT_UNI_CENTERED)  a 0..1 source, moved to be both ways from the middle
//   B+-  (MOD_SLOT_BI_NATIVE)     a source that already goes both ways, like an LFO
// The slots add up (sum), or a slot can multiply what the slots before it made.

void connect_inputs() {
	// Pitch: the LFO both ways, plus a random value held for a beat (sample & hold)
	pitch_parameter->set_slot_0_all(lfo, 0.6f, MOD_SLOT_BI_NATIVE);
	pitch_parameter->set_slot_1_all(random_each_step, 0.5f, MOD_SLOT_UNI_CENTERED);
	pitch_parameter->connections[1].sh_mode = SH_BEAT;     // no setter for this yet: set it directly

	// Velocity: accents, both ways from the base
	velocity_parameter->set_slot_0_all(random_each_step, 0.6f, MOD_SLOT_UNI_CENTERED);

	// Gate: the LFO, multiplied by Knob B (slot 1 multiplies what slot 0 made)
	gate_parameter->set_slot_0_all(lfo, 1.0f, MOD_SLOT_BI_NATIVE);
	gate_parameter->set_slot_1_all(knob_b, 1.0f, MOD_SLOT_UNI_RAW);
	gate_parameter->set_slot_operation_mode(1, MOD_SLOT_MULT);

	// Density: Knob A across the whole range. Both-ways modes swing half the range each way at
	// amount 1.0, so 2.0 reaches from empty to full; the knob's middle leaves density as it is.
	density_parameter->set_slot_0_all(knob_a, 2.0f, MOD_SLOT_UNI_CENTERED);
}

// ─── the menu ───────────────────────────────────────────────────────────────

void setup_menu() {
	example_screen_begin();
	menu->add_pinned(new LoopMarkerPanel(LOOP_LENGTH_TICKS, PPQN));
	menu->add(new DirectNumberControl<uint8_t>("Tempo", &bpm, bpm, 40, 240));

	// A page per parameter: its value, and its slots
	for (FloatParameter *parameter : { pitch_parameter, velocity_parameter, gate_parameter, density_parameter }) {
		menu->add_page(parameter->label);
		menu->add(parameter_manager->makeMenuItemsForParameter(parameter));
	}
	// Pages for the sources, a group per page, and overviews with their graphs
	parameter_manager->addAllParameterInputMenuItems(menu, false);
	parameter_manager->addAllParameterInputOverviews(menu);

	menu->setup_quickjump();
	menu->select_page(0);
	menu->start();
}

// ─── the melody ─────────────────────────────────────────────────────────────

int8_t playing_note = -1;
uint32_t note_off_tick = 0;

void stop_note() {
	if (playing_note < 0)
		return;
	midi_out.sendNoteOff(playing_note, 0, CHANNEL);
	playing_note = -1;
}

void on_step() {
	stop_note();
	if (random(1000) >= density * 1000.0f)
		return;
	harmony_t harmony;
	harmony.scale.scale_number = SCALE_PHRYGIAN;
	harmony.scale.root_note = SCALE_ROOT_C;
	playing_note = snap_pitch(LOWEST_NOTE + pitch, harmony.scale_tones());
	midi_out.sendNoteOn(playing_note, velocity, CHANNEL);

	uint32_t length = (uint32_t)(gate * TICKS_PER_STEP + 0.5f);
	if (length < 1)
		length = 1;
	note_off_tick = ticks + length;
}

void setup() {
	Serial.begin(115200);
	midi_out.begin();
	parameter_manager->init();

	setup_parameters();
	setup_inputs();
	connect_inputs();
	setup_menu();
	#if defined(DESKTOP_SIM)
		desktop_set_knob_turned_callback(on_knob_turned);
	#endif

	// let the knobs and LFO settle before the first note
	for (int i = 0 ; i < 20 ; i++)
		parameter_manager->throttled_update_cv_input__all(0);
}

void loop() {
	midi_out.poll();
	while (example_clock_tick(bpm)) {
		parameter_manager->tick_sh();      // sample & hold slots take their samples on the clock
		if (
			playing_note >= 0
			&& ticks >= note_off_tick
		)
			stop_note();
		if (is_bpm_on_sixteenth(ticks))
			on_step();
	}
	parameter_manager->throttled_update_cv_input__all();
	example_screen_update();
}
