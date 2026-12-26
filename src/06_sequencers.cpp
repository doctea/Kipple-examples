// 06 sequencers: a tour of seqlib, with its own menu pages for everything.
// Libraries: midihelpers, seqlib, parameters, mymenu (+ foundling)
// Build flags: -DUSE_UCLOCK -DENABLE_SHUFFLE -DENABLE_SCALES -DENABLE_TIME_SIGNATURE
//              -DENABLE_ARRANGER -DNUM_SONG_SECTIONS=1 -DNUM_GLOBAL_DENSITY_GROUPS=5
//              -DENABLE_EUCLIDIAN -DENABLE_PARAMETERS -DENABLE_CV_INPUT (and the screen flags)
//
// - Euclidean patterns for a drum kit, a bass line and a chord output, with seqlib's pattern
//   pages: the circle, the grid, locks and mutation settings.
// - A Turing machine playing the "Melody" output.
// - Four FlexiArp outputs (MIDI channel 5): two step through the current chord, one through
//   the scale, and one starts silent for you to set up. They have a density group of their own.
// - midihelpers' Conductor holding the harmony, and its Arranger playing a chord progression
//   (one section of 8 chords, a chord a bar) that the chords, bass and arps follow. The Arrange
//   pages edit it; turn the Arranger off to set or modulate the chord yourself.
// - Shuffle (swing), with its own page to draw the template and set the amount.
// - Modulation sources from the parameters library: a pot (or CV) input, tempo-synced and free
//   LFOs, random steps at several rates, ramps locked to the bar and phrase, and the Turing
//   machine. A few are connected below so you can hear them; every parameter has three
//   modulation slots in its menu page for more. A new slot starts at 0%: turn its amount up.
// - The loop marker along the top, showing where in the phrase you are.
// - In the desktop and browser builds, two banks of knobs (each a modulation source): Rhythm
//   (densities, swing, mutation) and Harmony (key, scale, walk and the chord), to show off the
//   scale-aware quantising. On the Pico, the pot takes their place.
//
// Unlike 01-05 this uses midihelpers' real clock, which runs uClock: shuffle lives in uClock.
// On the Pico, uClock ticks from a hardware timer interrupt, so on_tick() runs there and the
// MIDI it sends is queued and sent from loop() (see ExampleMidiOut).

#include "example_board.h"
#include "example_screen.h"
#include "conductor.h"
#include "arranger.h"
#include "clock.h"
#include "sequencer/sequencing.h"
#include "sequencer/Multi/MultiSequencer.h"
#include "sequencer/Euclidian/Sequencer.h"
#include "sequencer/TuringMachine/TuringMachinePattern.h"
#include "outputs/output_processor.h"
#include "outputs/output_flexiarp.h"
#include "sequencer/shuffle.h"
#include "ParameterManager.h"
#include "voltage_sources/ArduinoPinVoltageSource.h"
#include "parameter_inputs/VoltageParameterInput.h"
#include "parameter_inputs/VirtualParameterInput.h"
#include "parameter_inputs/BarLockParameterInputs.h"
#include "mymenu/menu_bpm.h"           // midihelpers: LoopMarkerPanel
#include "mymenu/menu_arranger.h"       // midihelpers: the Arrange pages
#include "menuitems_lambda.h"

ExampleMidiOut midi_out;   // not "midi": that is the MIDI library's namespace
ParameterManager *parameter_manager = new ParameterManager();   // seqlib and parameters use this global
BaseSequencer *sequencer = nullptr;                              // seqlib's global (sequencing.h)

const float START_BPM = 110.0f;

// A swing for shuffle track 0: every second sixteenth comes 8/24 of a step late (24 is a
// sixteenth here). Every pattern starts on track 0; its page can move it to another.
const int8_t SWING[16] = { 0, 8, 0, 8, 0, 8, 0, 8, 0, 8, 0, 8, 0, 8, 0, 8 };

// The Arranger's one section: 8 chords, a chord a bar, as scale degree / inversion. The
// Arrange pages edit them (and the chord type).
const int8_t PROGRESSION[8][2] = { {1, 2}, {5, 2}, {6, 1}, {4, 1}, {6, 1}, {4, 1}, {2, 1}, {5, 2} };

// The arps get a density group of their own, after the four the drums and bass use.
const int8_t ARP_DENSITY_GROUP = 4;

void setup_arranger() {
	arranger = new Arranger();
	arranger->set_chord_sink(
		[](const chord_identity_t &chord, bool requantise) { conductor->set_chord_identity(chord, requantise); }
	);
	arranger->set_playback_mode(Arranger::LOOP_SECTION);
	arranger->set_progression_cadence(Arranger::PROGRESSION_PER_BAR);
	for (int bar = 0 ; bar < CHORDS_PER_SECTION ; bar++) {
		chord_identity_t &chord = arranger->song_sections[0].grid[bar];
		chord.type = CHORD::TRIAD;
		chord.degree = PROGRESSION[bar][0];
		chord.inversion = PROGRESSION[bar][1];
	}
	arranger->on_restart();
}

// seqlib's starting patterns cover the drums and bass; give the other outputs something to play.
// steps and pulses as usual; duration in clock ticks (24 to a beat).
void set_starting_pattern(EuclidianSequencer *euclidian, const char *label, int steps, int pulses, int rotation, int duration) {
	for (unsigned i = 0 ; i < euclidian->get_number_patterns() ; i++) {
		EuclidianPattern *pattern = (EuclidianPattern*)euclidian->get_pattern(i);
		BaseOutput *output = pattern->get_output();
		if (output == nullptr || !output->matches_label(label))
			continue;
		pattern->set_default_arguments(steps, pulses, rotation, duration);
		return;
	}
}

void set_density_group(EuclidianSequencer *euclidian, const char *label, int8_t group) {
	for (unsigned i = 0 ; i < euclidian->get_number_patterns() ; i++) {
		EuclidianPattern *pattern = (EuclidianPattern*)euclidian->get_pattern(i);
		BaseOutput *output = pattern->get_output();
		if (output != nullptr && output->matches_label(label))
			pattern->set_global_density_group(group);
	}
}

void on_tick(uint32_t tick);

// Back to the start of the bar and the progression: the clock, the Arranger and the outputs.
// midihelpers calls it on a MIDI Start too.
void restart() {
	clock_reset();
	arranger->on_restart();
	output_processor->on_restart();
}

// Transport, as on Penfield's USB keyboard. On the desktop and in the browser these are buttons.
void pause_or_continue() {
	if (playing)
		clock_stop();
	else
		clock_continue();
}
void queue_restart() {
	set_restart_on_next_bar(true);     // on_tick() does it at the next bar line
}
void panic() {                         // stop every note, here and on anything listening
	for (BaseOutput *output : *output_processor->nodes)
		output->stop();
	for (uint8_t channel = 1 ; channel <= 16 ; channel++)
		midi_out.sendControlChange(123, 0, channel);     // All Notes Off
}

// Modulation sources. On the Pico the extra LFOs and randoms are "lightweight" (no display), as
// Microlidian does to save memory; the desktop and browser builds have room for the displays.
void setup_modulation_sources() {
	VoltageSourceBase *pot_source = parameter_manager->addVoltageSource(
		new ArduinoPinVoltageSource(0, PIN_POT, 0.0f, 3.3f)
	);
	parameter_manager->addInput(new VoltageParameterInput((char*)"Pot", "CV", pot_source, 0.005f, UNIPOLAR));

	parameter_manager->addInput(makeVirtualParameterInput((char*)"LFO sync", "LFOs", LFO_LOCKED));
	parameter_manager->addInput(makeVirtualParameterInput((char*)"LFO free", "LFOs", LFO_FREE));
	parameter_manager->addInput(makeVirtualParameterInput((char*)"Random", "Rands", RAND));

	#if defined(DESKTOP_SIM)
		const bool light = false;
	#else
		const bool light = true;
	#endif
	parameter_manager->addInput(makeVirtualParameterInput((char*)"Rand step", "Rands", RAND, 4.0f, 0.0f, TICKS_PER_STEP, light));
	parameter_manager->addInput(makeVirtualParameterInput((char*)"Rand beat", "Rands", RAND, 4.0f, 0.0f, PPQN, light));
	parameter_manager->addInput(makeVirtualParameterInput((char*)"Rand bar", "Rands", RAND, 4.0f, 0.0f, PPQN * BEATS_PER_BAR, light));
	parameter_manager->addInput(makeVirtualParameterInput((char*)"Rand phrase", "Rands", RAND, 4.0f, 0.0f, PPQN * BEATS_PER_PHRASE, light));
	parameter_manager->addInput(makeVirtualParameterInput((char*)"LFO 1bar", "E-LFOs", LFO_LOCKED, 1.0f, 0.0f, 0, light));
	parameter_manager->addInput(makeVirtualParameterInput((char*)"LFO 2bar", "E-LFOs", LFO_LOCKED, 2.0f, 0.0f, 0, light));
	parameter_manager->addInput(makeVirtualParameterInput((char*)"LFO phrase", "E-LFOs", LFO_LOCKED, 4.0f, 0.0f, 0, light));

	parameter_manager->addInput(new BarLockParameterInput((char*)"BarRise", BARLOCK_RISE_LOG));
	parameter_manager->addInput(new BarLockParameterInput((char*)"BarFall", BARLOCK_FALL_EXP));
	parameter_manager->addInput(new BarLockParameterInput((char*)"L-BRise", BARLOCK_LAST_BEAT_RISE));
	parameter_manager->addInput(new BarLockParameterInput((char*)"PhrRise", BARLOCK_PHRASE_RISE));
	parameter_manager->addInput(new BarLockParameterInput((char*)"PhrFall", BARLOCK_PHRASE_FALL));
}

// Connect a source to a parameter at an amount you can hear (0..1).
void connect(const char *parameter_name, const char *input_name, float amount) {
	FloatParameter *parameter = parameter_manager->getParameterForName(parameter_name);
	BaseParameterInput *input = parameter_manager->getInputForName(input_name);
	if (parameter == nullptr || input == nullptr) {
		Serial_printf("connect(): no parameter '%s' or input '%s'\n", parameter_name, input_name);
		return;
	}
	parameter->connect_input(input, amount);
}

#if defined(DESKTOP_SIM)
	// Knobs drawn by the browser page (or set by the desktop runner). Each is an analog pin read
	// as a modulation source, connected at 100% to its parameter, whose own value goes to its
	// minimum: so the knob covers the parameter's whole range. It starts where the parameter was.
	struct KnobMapping {
		const char *label;
		const char *bank;
		const char *parameter;
	};
	const KnobMapping KNOBS[] = {
		{ "Drums",      "Rhythm",  "Global density 0" },    // kick, stick, clap, snare, crash
		{ "Toms",       "Rhythm",  "Global density 1" },    // toms, tambourine, pedal and open hats
		{ "Hats",       "Rhythm",  "Global density 2" },    // closed hat and cymbals
		{ "Bass+chords","Rhythm",  "Global density 3" },
		{ "Swing",      "Rhythm",  "Shuffle amount 0" },
		{ "Arps",       "Rhythm",  "Global density 4" },
		{ "TM mutate",  "Rhythm",  "TM 0 probability" },
		{ "Mutation",   "Rhythm",  "Mutation amount" },
		{ "Key",        "Harmony", "Root Note" },
		{ "Scale",      "Harmony", "Mode" },
		{ "Walk",       "Harmony", "Harmony walk" },
		{ "Degree",     "Harmony", "Chord Degree" },
		{ "Type",       "Harmony", "Chord Type" },
		{ "Inversion",  "Harmony", "Chord Inversion" },
	};
	const unsigned NUM_KNOBS = sizeof(KNOBS) / sizeof(KNOBS[0]);
	const uint8_t KNOB_PIN_BASE = 40;    // pins nothing else uses
	BaseParameterInput *knob_inputs[NUM_KNOBS];

	// Before the menus, so the knobs get input pages like the other sources.
	void setup_knob_inputs() {
		for (unsigned i = 0 ; i < NUM_KNOBS ; i++) {
			VoltageSourceBase *source = parameter_manager->addVoltageSource(
				new ArduinoPinVoltageSource(10 + i, KNOB_PIN_BASE + i, 0.0f, 3.3f)
			);
			knob_inputs[i] = parameter_manager->addInput(
				new VoltageParameterInput((char*)KNOBS[i].label, "Knobs", source, 0.002f, UNIPOLAR)
			);
		}
	}

	// After the menus: some parameters (the Turing machine's) only exist once those are built.
	void connect_knobs() {
		for (unsigned i = 0 ; i < NUM_KNOBS ; i++) {
			FloatParameter *parameter = parameter_manager->getParameterForName(KNOBS[i].parameter);
			if (parameter == nullptr) {
				Serial_printf("connect_knobs(): no parameter '%s'\n", KNOBS[i].parameter);
				continue;
			}
			desktop_add_knob(KNOBS[i].label, KNOBS[i].bank, KNOB_PIN_BASE + i, parameter->getCurrentNormalValue());
			parameter->updateValueFromNormal(0.0f);
			parameter->connect_input(knob_inputs[i], 1.0f);
		}
	}
#endif

void setup() {
	Serial.begin(115200);
	midi_out.begin();
	parameter_manager->init();

	// The harmony everything follows. setup_output() hooks the outputs up to it.
	conductor = new Conductor();
	setup_arranger();

	// Outputs: drums (channel 10), Bass (3), Melody (1), Chords (2), and four FlexiArps (5).
	setup_output(&midi_out, new FullDrumKitAndBassAndChordsMIDIOutputProcessor(&midi_out));
	setup_flexiarp_outputs(output_processor, &midi_out, 4, 5);
	// Arps 1 and 2 step through the current chord; 3 stays on the scale (the default), for contrast.
	// Each output's menu page can change this.
	for (const char *label : { "FlexiArp 1", "FlexiArp 2" })
		((FlexiArpOutput*)output_processor->get_output_for_label(label))->set_quantise_mode(QUANTISE_MODE_CHORD);

	// Two sequencers side by side: Euclidean patterns, one per output, and a Turing machine.
	MultiSequencer *multi = new MultiSequencer();
	sequencer = multi;

	EuclidianSequencer *euclidian = new EuclidianSequencer(
		output_processor->nodes,
		output_processor->nodes->size()
	);
	output_processor->configure_sequencer(euclidian);
	euclidian->initialise_patterns();
	set_starting_pattern(euclidian, "Chords", 16, 1, 1, 90);         // a chord at the start of each bar
	set_starting_pattern(euclidian, "FlexiArp 1", 16, 8, 1, 4);
	set_starting_pattern(euclidian, "FlexiArp 2", 16, 5, 3, 4);
	set_starting_pattern(euclidian, "FlexiArp 3", 16, 3, 9, 8);
	// FlexiArp 4 starts silent; "Melody" is played by the Turing machine below
	for (const char *label : { "FlexiArp 1", "FlexiArp 2", "FlexiArp 3", "FlexiArp 4" })
		set_density_group(euclidian, label, ARP_DENSITY_GROUP);
	euclidian->reset_patterns();
	output_processor->setup_parameters();
	multi->addSequencer(euclidian);

	SimpleSequencer *turing = new SimpleSequencer(output_processor->nodes);
	TuringMachinePattern *tm_pattern = new TuringMachinePattern(output_processor->nodes);
	tm_pattern->set_steps(16);
	tm_pattern->set_output(output_processor->get_output_for_label("Melody"));
	turing->add_pattern(tm_pattern);
	multi->addSequencer(turing);

	setup_modulation_sources();
	parameter_manager->addParameters(conductor->get_parameters());   // the Harmony page's parameters (walk, root, mode, chord)
	parameter_manager->addInput(tm_pattern);     // the Turing machine is also a modulation source
	parameter_manager->addParameters(shuffle_pattern_wrapper.getParameters());
	sequencer->getParameters();

	#if defined(DESKTOP_SIM)
		setup_knob_inputs();    // the page's knobs; connected to their parameters after the menus
	#else
		// A few connections to start with, so the modulation is audible straight away.
		connect("Global density 0", "LFO 2bar", 0.4f);     // kick, stick, clap, snare and crash breathe
		connect("Global density 2", "Rand beat", 0.5f);    // hats and cymbals vary beat by beat
		connect("Global density 4", "TM", 0.6f);           // the arps follow the Turing machine
		connect("Global density 1", "Pot", 0.8f);          // toms and tambourine: on the pot
	#endif

	setup_uclock(on_tick, uClock.PPQN_24);       // midihelpers' clock: calls on_tick() 24 times a beat
	set_bpm(START_BPM);
	set_global_restart_callback(restart);
	#if defined(DESKTOP_SIM)
		desktop_add_action("Pause / continue", pause_or_continue);
		desktop_add_action("Restart on bar", queue_restart);
		desktop_add_action("Panic", panic);
	#endif

	// after setup_uclock(): uClock only accepts a template once it knows how long a step is
	shuffle_pattern_wrapper[0]->set_steps(SWING, 16);
	shuffle_pattern_wrapper[0]->set_amount(0.75f);   // 0..1 of the template; the Shuffle page changes it

	// Menu: the pages each part makes for itself (the conductor's starts with position and BPM).
	example_screen_begin();
	menu->add_pinned(new LoopMarkerPanel(LOOP_LENGTH_TICKS, PPQN));    // where in the phrase we are
	conductor->make_menu_items(menu);
	arranger_make_menu_items(menu, false, true);  // the Arrange pages: chords, playback, jump
	setup_menu_shuffle();                        // seqlib's shuffle page: template and amount
	// Combined pages suit a 240x320 screen (the same choices as the Megalidian): the locks on the
	// circle page, modulation on the mutation page, and each pattern's modulation on its own page.
	sequencer->make_menu_items(
		menu,
		Euclidian::COMBINE_LOCKS_WITH_CIRCLE
		| Euclidian::COMBINE_MODULATION_WITH_MUTATION
		| Euclidian::COMBINE_PATTERN_MODULATION_WITH_PATTERN
	);
	output_processor->create_menu_items(true);   // outputs on one page: on/off and their settings
	parameter_manager->addAllParameterInputMenuItems(menu, true);   // a page per modulation source
	parameter_manager->addAllParameterInputOverviews(menu);         // and overviews of each group
	menu->setup_quickjump();     // QuickJump: hold Back to see recent pages and jump between them
	menu->select_page(0);
	menu->start();
	#if defined(DESKTOP_SIM)
		connect_knobs();
	#endif
	// Read the inputs and apply the modulation now, so the first tick already has it (the
	// knob readings take a few updates to settle from zero).
	for (int i = 0 ; i < 20 ; i++) {
		parameter_manager->update_voltage_sources();
		parameter_manager->update_inputs();
		parameter_manager->update_mixers();
		parameter_manager->process_pending();
	}

	clock_start();
}

// The clock calls this 24 times a beat: from loop() on the desktop and in the browser, from a
// timer interrupt on the Pico.
void on_tick(uint32_t tick) {
	if (is_restart_on_next_bar() && is_bpm_on_bar(tick)) {
		set_restart_on_next_bar(false);
		restart();
		tick = 0;
	}
	ticks = tick;
	example_tick_due_us = uClock.getTickDueMicros();     // the browser schedules notes for this
	if (is_bpm_on_bar(ticks))
		arranger->on_bar(BPM_CURRENT_BAR_OF_PHRASE);
	if (is_bpm_on_phrase(ticks))
		arranger->on_end_phrase(BPM_CURRENT_PHRASE);
	sequencer->on_tick(ticks);
	if (is_bpm_on_phrase(ticks))
		output_processor->on_phrase(BPM_CURRENT_PHRASE);
	if (is_bpm_on_bar(ticks))
		output_processor->on_bar(BPM_CURRENT_BAR);
	output_processor->process();                 // every tick, as Microlidian does, so shuffled steps land on time
}

void loop() {
	midi_out.poll();
	example_uclock_run();
	sequencer->on_loop(ticks);                   // applies pattern changes outside the clock
	parameter_manager->throttled_update_cv_input__all();
	example_screen_update();
}
