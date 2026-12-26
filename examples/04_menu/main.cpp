// 04 menu: the chord progression from 01, with a screen to change tempo, key and scale.
// Libraries: midihelpers, mymenu (+ foundling)
// Build flag: -DENABLE_SCALES (and the screen flags in platformio.ini)
//
// Turn the encoder to move between controls, press it (Select) to edit one, Back to stop editing.
// The key and scale control comes from midihelpers; the rest are plain mymenu controls.

#include "example_board.h"
#include "example_screen.h"
#include "mymenu/menu_bpm.h"           // midihelpers: LoopMarkerPanel
#include "scales.h"
#include "chord_player.h"
#include "menuitems.h"
#include "menuitems_numbers.h"
#include "menuitems_lambda.h"
#include "mymenu/menuitems_scale.h"

ExampleMidiOut midi_out;   // not "midi": that is the MIDI library's namespace

const int8_t CHORD_CHANNEL = 1;
const int8_t BASS_CHANNEL  = 2;

uint8_t bpm = 100;
bool chords_on = true;     // not "playing": midihelpers already has a global with that name
int8_t key_root = SCALE_ROOT_C;
scale_index_t key_scale = SCALE_MAJOR;

ChordPlayer player(
	[](int8_t channel, int8_t note, int8_t velocity) { midi_out.sendNoteOn(note, velocity, CHORD_CHANNEL); },
	[](int8_t channel, int8_t note, int8_t velocity) { midi_out.sendNoteOff(note, velocity, CHORD_CHANNEL); },
	[](int8_t channel, int8_t note, int8_t velocity) { midi_out.sendNoteOn(note - 12, velocity, BASS_CHANNEL); },
	[](int8_t channel, int8_t note, int8_t velocity) { midi_out.sendNoteOff(note - 12, velocity, BASS_CHANNEL); }
);

struct Step { int8_t degree; int8_t inversion; };
const Step progression[] = { {1, 2}, {5, 2}, {6, 1}, {4, 1} };

void setup() {
	Serial.begin(115200);
	midi_out.begin();
	player.set_scale_root(key_root);
	player.set_scale(key_scale);

	example_screen_begin();     // display, encoder, buttons and an empty Menu
	menu->add_pinned(new LoopMarkerPanel(LOOP_LENGTH_TICKS, PPQN));    // where in the phrase we are

	menu->add(new DirectNumberControl<uint8_t>("Tempo", &bpm, bpm, 40, 240));
	menu->add(new LambdaScaleMenuItemBar(
		"Key",
		[](scale_index_t s) { key_scale = s; player.set_scale(s); },
		[]() -> scale_index_t { return key_scale; },
		[](int8_t r) { key_root = r; player.set_scale_root(r); },
		[]() -> int8_t { return key_root; }
	));
	menu->add(new LambdaToggleControl(
		"Playing",
		[](bool v) {
			chords_on = v;
			if (!v)
				player.stop_chord();
		},
		[]() -> bool { return chords_on; }
	));
	menu->setup_quickjump();     // QuickJump: hold Back to see recent pages and jump between them
	menu->select_page(0);
	menu->start();
}

void loop() {
	midi_out.poll();
	while (example_clock_tick(bpm)) {
		if (!chords_on || !is_bpm_on_bar(ticks))
			continue;
		const Step &step = progression[BPM_CURRENT_BAR % 4];
		const int8_t root = 48 + quantise_get_root_pitch_for_degree(step.degree, key_root, key_scale);
		player.stop_chord();
		player.play_chord(root, CHORD::TRIAD, step.inversion);
	}
	example_screen_update();
}
