// 06 sequencers: a tour of seqlib, with its own menu pages for everything.
// Libraries: midihelpers, seqlib, parameters, mymenu, saveloadlib (+ foundling, uClock)
// Build flags: -DUSE_UCLOCK -DENABLE_SHUFFLE -DENABLE_SCALES -DENABLE_TIME_SIGNATURE
//              -DENABLE_ARRANGER -DNUM_SONG_SECTIONS=1 -DNUM_GLOBAL_DENSITY_GROUPS=7
//              -DENABLE_EUCLIDIAN -DENABLE_PARAMETERS -DENABLE_CV_INPUT -DENABLE_STORAGE
//              (and ENABLE_SD on the desktop or ENABLE_LITTLEFS on the Pico; and the screen flags)
//
// - Euclidean patterns for a drum kit, a bass line and a chord output, with seqlib's pattern
//   pages: the circle, the grid, locks and mutation settings.
// - Four Turing machines, each playing an output of its own (Melody, TM 2, TM 3, TM 4).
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
// - Save and load (saveloadlib): the Storage page, or the page's buttons in the browser. The
//   patch holds the patterns, outputs, harmony, arrangement, modulation and the knobs.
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
#include "outputs/output_chord_generator.h"
#include "sequencer/shuffle.h"
#include "ParameterManager.h"
#include "voltage_sources/ArduinoPinVoltageSource.h"
#include "parameter_inputs/VoltageParameterInput.h"
#include "parameter_inputs/VirtualParameterInput.h"
#include "parameter_inputs/BarLockParameterInputs.h"
#include "mymenu/menu_bpm.h"           // midihelpers: LoopMarkerPanel
#include "mymenu/menu_taptempo.h"      // midihelpers: TapTempoControl
#include "taptempo.h"
#include "mymenu/menu_arranger.h"       // midihelpers: the Arrange pages
#include "menuitems_lambda.h"
#include "saveloadlib.h"
#include "saveload_settings.h"
#if defined(ENABLE_LITTLEFS)
	#include <LittleFS.h>
#endif

ExampleMidiOut midi_out;   // not "midi": that is the MIDI library's namespace
ParameterManager *parameter_manager = new ParameterManager();   // seqlib and parameters use this global
BaseSequencer *sequencer = nullptr;                              // seqlib's global (sequencing.h)

const float START_BPM = 124.0f;
const scale_index_t SCALE_AEOLIAN = 5;     // natural minor, in midihelpers' list of scales

// A swing for shuffle track 0: every second sixteenth comes 8/24 of a step late (24 is a
// sixteenth here). Every pattern starts on track 0; its page can move it to another.
const int8_t SWING[16] = { 0, 8, 0, 8, 0, 8, 0, 8, 0, 8, 0, 8, 0, 8, 0, 8 };

// The Arranger's one section: 8 chords, a chord a bar, as scale degree / inversion. The
// Arrange pages edit them (and the chord type).
const int8_t PROGRESSION[8][2] = { {1, 2}, {5, 2}, {6, 1}, {4, 1}, {6, 1}, {4, 1}, {2, 1}, {5, 2} };

// Which density group each output's pattern is in. The sequencer would otherwise split the
// outputs into equal runs in list order, which mixes cymbals, bass and arps together.
struct DensityGroupMapping {
	const char *label;
	int8_t group;
};
const DensityGroupMapping DENSITY_GROUPS[] = {
	{ "Kick", 0 }, { "Stick", 0 }, { "Clap", 0 }, { "Snare", 0 },
	{ "HiTom", 1 }, { "LoTom", 1 }, { "Tamb", 1 }, { "Vibra", 1 },
	{ "PHH", 2 }, { "OHH", 2 }, { "CHH", 2 },
	{ "Cymbal 1", 3 }, { "Cymbal 2", 3 }, { "Splash", 3 }, { "Ride Bell", 3 }, { "Ride Cymbal", 3 },
	{ "Bass", 4 }, { "Melody", 4 },     // Melody's Euclidean pattern is silent: the Turing machine plays it
	{ "Chords", 5 },
	{ "FlexiArp 1", 6 }, { "FlexiArp 2", 6 }, { "FlexiArp 3", 6 }, { "FlexiArp 4", 6 },
};
const int8_t TOMS_AND_PERCUSSION_GROUP = 1;

// Four Turing machine tracks, each with an output of its own: a MIDI channel and a range of notes
// (outside it, notes move by octaves to fit). Melody is the drum kit's; the others are added here.
struct TuringTrack {
	const char *input_name;     // as a modulation source
	const char *output;
	int8_t channel;
	int8_t lowest_note;
	int8_t highest_note;
};
const TuringTrack TURING_TRACKS[] = {
	{ "TM 1", "Melody", 1, 60, 84 },
	{ "TM 2", "TM 2",   6, 48, 72 },
	{ "TM 3", "TM 3",   7, 72, 96 },
	{ "TM 4", "TM 4",   8, 36, 55 },
};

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
		{ "Drums",      "Rhythm",  "Global density 0" },    // the density groups are set in DENSITY_GROUPS
		{ "Toms+perc",  "Rhythm",  "Global density 1" },
		{ "Hats",       "Rhythm",  "Global density 2" },
		{ "Cymbals",    "Rhythm",  "Global density 3" },
		{ "Bass",       "Rhythm",  "Global density 4" },
		{ "Chords",     "Rhythm",  "Global density 5" },
		{ "Arps",       "Rhythm",  "Global density 6" },
		{ "Swing",      "Rhythm",  "Shuffle amount 0" },
		{ "Mutation",   "Rhythm",  "Mutation amount" },
		{ "TM 1 mutate","Turing",  "TM 0 probability" },
		{ "TM 2 mutate","Turing",  "TM 1 probability" },
		{ "TM 3 mutate","Turing",  "TM 2 probability" },
		{ "TM 4 mutate","Turing",  "TM 3 probability" },
		{ "Key",        "Harmony", "Root Note" },
		{ "Scale",      "Harmony", "Mode" },
		{ "Walk",       "Harmony", "Harmony walk" },
		{ "Degree",     "Harmony", "Chord Degree" },
		{ "Type",       "Harmony", "Chord Type" },
		{ "Inversion",  "Harmony", "Chord Inversion" },
		// connected to nothing: assign them on a parameter's page, or with MIDI learn (L)
		{ "User 1",     "User",    nullptr },
		{ "User 2",     "User",    nullptr },
		{ "User 3",     "User",    nullptr },
		{ "User 4",     "User",    nullptr },
		{ "User 5",     "User",    nullptr },
		{ "User 6",     "User",    nullptr },
		{ "User 7",     "User",    nullptr },
		{ "User 8",     "User",    nullptr },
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
			const char *group = "Knobs";
			if (KNOBS[i].parameter == nullptr)
				group = "User knobs";
			knob_inputs[i] = parameter_manager->addInput(
				new VoltageParameterInput((char*)KNOBS[i].label, (char*)group, source, 0.002f, UNIPOLAR)
			);
		}
	}

	// The Harmony knobs want the Conductor's parameters: the Chords output has its own "Chord Type"
	// and "Chord Inversion", which the arranged chords don't use, and a search by name finds those first.
	FloatParameter *find_knob_parameter(const KnobMapping &knob) {
		if (knob.parameter == nullptr)
			return nullptr;
		if (strcmp(knob.bank, "Harmony") != 0)
			return parameter_manager->getParameterForName(knob.parameter);
		for (FloatParameter *parameter : *conductor->get_parameters()) {
			if (strcmp(parameter->label, knob.parameter) == 0)
				return parameter;
		}
		return nullptr;
	}

	// After the menus: some parameters (the Turing machine's) only exist once those are built.
	// Every entry gets a knob, in order: the patch saves them by number.
	void connect_knobs() {
		for (unsigned i = 0 ; i < NUM_KNOBS ; i++) {
			FloatParameter *parameter = find_knob_parameter(KNOBS[i]);
			if (parameter == nullptr) {
				if (KNOBS[i].parameter != nullptr)
					Serial_printf("connect_knobs(): no parameter '%s'\n", KNOBS[i].parameter);
				desktop_add_knob(KNOBS[i].label, KNOBS[i].bank, KNOB_PIN_BASE + i, 0.0f);
				continue;
			}
			desktop_add_knob(KNOBS[i].label, KNOBS[i].bank, KNOB_PIN_BASE + i, parameter->getCurrentNormalValue());
			parameter->updateValueFromNormal(0.0f);
			parameter->connect_input(knob_inputs[i], 1.0f);
		}
	}

	// MIDI learn: open a slot's L, then turn a knob, and the knob becomes that slot's source.
	void on_knob_turned(int index) {
		const DesktopKnob *knob = desktop_get_knob(index);
		if (knob == nullptr)
			return;
		const int i = knob->pin - KNOB_PIN_BASE;
		if (
			i < 0
			|| i >= (int)NUM_KNOBS
		)
			return;
		parameter_manager->propose_midi_learn(knob_inputs[i]);
	}

	// The knobs' positions, so a loaded patch turns them back to where they were.
	float get_knob_position(int index) {
		const DesktopKnob *knob = desktop_get_knob(index);
		if (knob == nullptr)
			return 0.0f;
		return desktop_get_analog(knob->pin) / 1023.0f;
	}
#endif

// The patch: everything that registers its own settings, plus (desktop and browser) the knobs.
const char *PATCH_FILE = "/patch_06.txt";

class Patch : public SHStorage<5, 32> {    // children, settings
	public:
	Patch() {
		set_path_segment("Patch");
	}

	void setup_saveable_settings() override {
		ISaveableSettingHost::setup_saveable_settings();
		register_child(sequencer);
		register_child(output_processor);
		register_child(conductor);
		register_child(arranger);
		register_child(parameter_manager);
		#if defined(DESKTOP_SIM)
			static char names[NUM_KNOBS][8];
			for (unsigned i = 0 ; i < NUM_KNOBS ; i++) {
				snprintf(names[i], sizeof(names[i]), "knob_%u", i);
				register_setting(
					new LSaveableSetting<float>(
						names[i],
						"Knobs",
						nullptr,
						[i](float v) { desktop_set_knob(i, v); },
						[i]() -> float { return get_knob_position(i); }
					)
				);
			}
		#endif
	}
};
Patch *patch = nullptr;

// ─── tap tempo ──────────────────────────────────────────────────────────────
// Each tap sets the tempo from the average gap between taps so far, and lines the beat up with the
// tap (as Penfield does). The tracker starts again after a 3 second pause.

TapTempoTracker *tapper = nullptr;

void on_tap(uint32_t observed_at_us, float estimated_bpm) {
	if (estimated_bpm > 0.0f)
		set_bpm(estimated_bpm);      // ignores tempos it can't play
	uClock.syncInternalClockToBeat(observed_at_us);
}

void tap_tempo() {
	tapper->clock_tempo_tap();
}

bool save_patch() {
	const bool ok = sl_save_to_file(patch, PATCH_FILE);
	if (ok)
		menu->set_last_message("Saved");
	else
		menu->set_last_message("Save failed");
	return ok;
}

bool load_patch() {
	const bool ok = sl_load_from_file_into(patch, PATCH_FILE);
	if (ok)
		menu->set_last_message("Loaded");
	else
		menu->set_last_message("No saved patch");
	return ok;
}

void setup() {
	Serial.begin(115200);
	midi_out.begin();
	parameter_manager->init();

	// The harmony everything follows. setup_output() hooks the outputs up to it.
	conductor = new Conductor();
	conductor->set_scale_identity(SCALE_ROOT_A, SCALE_AEOLIAN);     // A minor; the Key and Scale knobs start here
	setup_arranger();

	// Outputs: drums (channel 10), Bass (3), Melody (1), Chords (2), four FlexiArps (5), and the
	// Turing machines' TM 2, 3 and 4 (6, 7, 8).
	setup_output(&midi_out, new FullDrumKitAndBassAndChordsMIDIOutputProcessor(&midi_out));
	output_processor->set_requantise_held_notes(true);    // a key or chord change moves held notes too
	// The Chords output plays the conductor's chord: the progression's type and inversion, and the
	// Type and Inversion knobs. (Its own default is a triad in root position.)
	MIDIChordGeneratorOutput *chords_output = (MIDIChordGeneratorOutput*)output_processor->get_output_for_label("Chords");
	chords_output->chord_player.set_selected_chord(CHORD::GLOBAL);
	chords_output->chord_player.set_inversion(CHORD_GLOBAL_INVERSION);
	// The Bass (a note from how many drums hit) plays any semitone unless quantised: keep it in
	// the key, like the arps. (The Turing machines' outputs are set up the same way below.)
	((MIDINoteOutput*)output_processor->get_output_for_label("Bass"))->set_quantise_mode(QUANTISE_MODE_SCALE);
	setup_flexiarp_outputs(output_processor, &midi_out, 4, 5);
	// The Turing machine tracks' outputs, after the Euclidean patterns' (configure_sequencer() below
	// gives each existing output a pattern; these don't need one).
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
	for (const DensityGroupMapping &mapping : DENSITY_GROUPS)
		set_density_group(euclidian, mapping.label, mapping.group);
	euclidian->reset_patterns();
	euclidian->set_density(TOMS_AND_PERCUSSION_GROUP, 0.3f);    // under the kick and snare, to start with
	for (const TuringTrack &track : TURING_TRACKS) {
		if (output_processor->get_output_for_label(track.output) == nullptr)
			output_processor->addNode(new MIDINoteOutput(track.output, &midi_out, track.channel));
		MIDINoteOutput *output = (MIDINoteOutput*)output_processor->get_output_for_label(track.output);
		output->set_quantise_mode(QUANTISE_MODE_SCALE);      // the machine picks any note: keep it in the key
		output->setLowestNote(track.lowest_note);
		output->setHighestNote(track.highest_note);
		output->setLowestNoteMode(NOTE_LIMIT_MODE::TRANSPOSE);
		output->setHighestNoteMode(NOTE_LIMIT_MODE::TRANSPOSE);
	}
	output_processor->setup_parameters();
	multi->addSequencer(euclidian);

	// Four Turing machines, one per track: each plays its output, and is a modulation source too.
	SimpleSequencer *turing = new SimpleSequencer(output_processor->nodes);
	TuringMachinePattern *tm_patterns[4];
	for (int i = 0 ; i < 4 ; i++) {
		tm_patterns[i] = new TuringMachinePattern(output_processor->nodes, TURING_TRACKS[i].input_name);
		tm_patterns[i]->set_steps(16);
		tm_patterns[i]->set_output(output_processor->get_output_for_label(TURING_TRACKS[i].output));
		turing->add_pattern(tm_patterns[i]);
	}
	multi->addSequencer(turing);

	setup_modulation_sources();
	parameter_manager->addParameters(conductor->get_parameters());   // the Harmony page's parameters (walk, root, mode, chord)
	for (TuringMachinePattern *tm_pattern : tm_patterns)
		parameter_manager->addInput(tm_pattern);     // the Turing machines are modulation sources too
	// how much of the swing template plays (-1..1). Before getParameters(): its parameter, and so
	// the Swing knob, start from this.
	shuffle_pattern_wrapper[0]->set_amount(0.3f);
	parameter_manager->addParameters(shuffle_pattern_wrapper.getParameters());
	sequencer->getParameters();

	#if defined(DESKTOP_SIM)
		setup_knob_inputs();    // the page's knobs; connected to their parameters after the menus
	#else
		// A few connections to start with, so the modulation is audible straight away.
		connect("Global density 0", "LFO 2bar", 0.4f);     // kick, stick, clap and snare breathe
		connect("Global density 2", "Rand beat", 0.5f);    // hats vary beat by beat
		connect("Global density 6", "TM 1", 0.6f);         // the arps follow the first Turing machine
		connect("Global density 1", "Pot", 0.8f);          // toms, tambourine and vibraslap: on the pot
	#endif

	setup_uclock(on_tick, uClock.PPQN_24);       // midihelpers' clock: calls on_tick() 24 times a beat
	set_bpm(START_BPM);
	set_global_restart_callback(restart);
	tapper = new TapTempoTracker(DEFAULT_CLOCK_TEMPO_HISTORY_MAX, false);    // on_tap() sets the tempo
	tapper->set_tap_observation_callback(on_tap);
	#if defined(ENABLE_LITTLEFS)
		LittleFS.begin();
	#endif
	#if defined(DESKTOP_SIM)
		desktop_add_action("Pause / continue", pause_or_continue);
		desktop_add_action("Restart on bar", queue_restart);
		desktop_add_action("Panic", panic);
		desktop_add_action("Tap tempo", tap_tempo);
	#endif

	// after setup_uclock(): uClock only accepts a template once it knows how long a step is
	shuffle_pattern_wrapper[0]->set_steps(SWING, 16);

	// Menu: the pages each part makes for itself (the conductor's starts with position and BPM).
	example_screen_begin();
	menu->add_pinned(new LoopMarkerPanel(LOOP_LENGTH_TICKS, PPQN));    // where in the phrase we are
	conductor->make_menu_items(menu);
	menu->add(new TapTempoControl("Tap tempo", tapper));     // open it, then tap Select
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
	parameter_manager->addAllParameterInputMenuItems(menu, false);  // a page per group of modulation sources
	parameter_manager->addAllParameterInputOverviews(menu);         // and overviews of each group
	menu->add_page("Storage");
	menu->add(new ActionConfirmItem("Save patch", []() { save_patch(); }));
	menu->add(new ActionConfirmItem("Load patch", []() { load_patch(); }));
	menu->setup_quickjump();     // QuickJump: hold Back to see recent pages and jump between them
	menu->select_page(0);
	menu->start();
	#if defined(DESKTOP_SIM)
		connect_knobs();
		desktop_set_knob_turned_callback(on_knob_turned);
	#endif

	// The settings tree, once everything that saves settings exists (connect_knobs() included).
	patch = new Patch();
	sl_register_and_setup_root(patch);
	#if defined(DESKTOP_SIM)
		desktop_set_patch(PATCH_FILE, save_patch, load_patch);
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
	parameter_manager->tick_sh();      // modulation slots with sample & hold take their samples here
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
	tapper->clock_tempo_update();                // stops tracking after a pause
	sequencer->on_loop(ticks);                   // applies pattern changes outside the clock
	parameter_manager->throttled_update_cv_input__all();
	example_screen_update();
}
