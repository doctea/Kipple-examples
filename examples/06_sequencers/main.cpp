// 06 sequencers: a tour of seqlib, with its own menu pages for everything.
// Libraries: midihelpers, seqlib, parameters, mymenu (+ foundling)
// Build flags: -DUSE_UCLOCK -DENABLE_SHUFFLE -DENABLE_SCALES -DENABLE_TIME_SIGNATURE
//              -DENABLE_EUCLIDIAN -DENABLE_PARAMETERS (and the screen flags)
//
// - Euclidean patterns for a drum kit, a bass line and a chord output, with seqlib's pattern
//   pages: the circle, the grid, locks and mutation settings.
// - A Turing machine playing the "Melody" output.
// - Four FlexiArp outputs (MIDI channel 5): two step through the current chord, one through
//   the scale, and one starts silent for you to set up.
// - midihelpers' Conductor holding the harmony: here it moves through I-V-vi-IV, one chord a
//   bar, and the chords, bass and arps follow it. Its page lets you change key and scale.
// - Shuffle (swing), with its own page to draw the template and set the amount.
//
// Unlike 01-05 this uses midihelpers' real clock, which runs uClock: shuffle lives in uClock.
// On the Pico, uClock ticks from a hardware timer interrupt, so on_tick() runs there and the
// MIDI it sends is queued and sent from loop() (see ExampleMidiOut).

#include "example_board.h"
#include "example_screen.h"
#include "conductor.h"
#include "clock.h"
#include "sequencer/sequencing.h"
#include "sequencer/Multi/MultiSequencer.h"
#include "sequencer/Euclidian/Sequencer.h"
#include "sequencer/TuringMachine/TuringMachinePattern.h"
#include "outputs/output_processor.h"
#include "outputs/output_flexiarp.h"
#include "sequencer/shuffle.h"
#include "ParameterManager.h"
#include "menuitems_numbers.h"
#include "menuitems_lambda.h"

ExampleMidiOut midi_out;   // not "midi": that is the MIDI library's namespace
ParameterManager *parameter_manager = new ParameterManager();   // seqlib and parameters use this global
BaseSequencer *sequencer = nullptr;                              // seqlib's global (sequencing.h)

const float START_BPM = 110.0f;

// A swing for shuffle track 0: every second sixteenth comes 8/24 of a step late (24 is a
// sixteenth here). Every pattern starts on track 0; its page can move it to another.
const int8_t SWING[16] = { 0, 8, 0, 8, 0, 8, 0, 8, 0, 8, 0, 8, 0, 8, 0, 8 };

// one chord a bar: scale degrees, as in 01
const int8_t progression[] = { 1, 5, 6, 4 };

void play_chord_for_bar(int bar) {
	chord_identity_t chord;
	chord.type = CHORD::TRIAD;
	chord.degree = progression[bar % 4];
	conductor->set_chord_identity(chord);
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

void on_tick(uint32_t tick);

void setup() {
	Serial.begin(115200);
	midi_out.begin();
	parameter_manager->init();

	// The harmony everything follows. setup_output() hooks the outputs up to it.
	conductor = new Conductor();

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
	euclidian->reset_patterns();
	output_processor->setup_parameters();
	multi->addSequencer(euclidian);

	SimpleSequencer *turing = new SimpleSequencer(output_processor->nodes);
	TuringMachinePattern *tm_pattern = new TuringMachinePattern(output_processor->nodes);
	tm_pattern->set_steps(16);
	tm_pattern->set_output(output_processor->get_output_for_label("Melody"));
	turing->add_pattern(tm_pattern);
	multi->addSequencer(turing);

	parameter_manager->addInput(tm_pattern);     // the Turing machine is also a modulation source
	parameter_manager->addParameters(shuffle_pattern_wrapper.getParameters());
	sequencer->getParameters();

	setup_uclock(on_tick, uClock.PPQN_24);       // midihelpers' clock: calls on_tick() 24 times a beat
	set_bpm(START_BPM);

	// after setup_uclock(): uClock only accepts a template once it knows how long a step is
	shuffle_pattern_wrapper[0]->set_steps(SWING, 16);
	shuffle_pattern_wrapper[0]->set_amount(0.75f);   // 0..1 of the template; the Shuffle page changes it

	// Menu: a page for tempo, then the pages each part makes for itself.
	example_screen_begin();
	menu->add(new LambdaNumberControl<float>(
		"Tempo",
		[](float v) { set_bpm(v); },
		[]() -> float { return bpm_current; },
		nullptr,
		40.0f,
		240.0f
	));
	conductor->make_menu_items(menu);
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
	menu->select_page(0);
	menu->start();

	play_chord_for_bar(0);
	clock_start();
}

// The clock calls this 24 times a beat: from loop() on the desktop and in the browser, from a
// timer interrupt on the Pico.
void on_tick(uint32_t tick) {
	ticks = tick;
	example_tick_due_us = uClock.getTickDueMicros();     // the browser schedules notes for this
	if (is_bpm_on_bar(ticks))
		play_chord_for_bar(BPM_CURRENT_BAR);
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
