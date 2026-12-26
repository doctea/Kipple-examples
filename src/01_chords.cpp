// 01 chords: a chord progression over USB MIDI.
// Libraries: midihelpers (+ foundling)
//
// Plays I - V - vi - IV in C major, one chord per bar, with the bass note on its own channel.
// ChordPlayer builds each chord from the scale, picks the inversion, and sends note on/off.
// Build flag: -DENABLE_SCALES

#include "example_board.h"
#include "scales.h"
#include "chord_player.h"

ExampleMidiOut midi_out;   // not "midi": that is the MIDI library's namespace

const int8_t CHORD_CHANNEL = 1;
const int8_t BASS_CHANNEL  = 2;
const float  BPM = 100.0f;

ChordPlayer player(
	[](int8_t channel, int8_t note, int8_t velocity) { midi_out.sendNoteOn(note, velocity, CHORD_CHANNEL); },
	[](int8_t channel, int8_t note, int8_t velocity) { midi_out.sendNoteOff(note, velocity, CHORD_CHANNEL); },
	[](int8_t channel, int8_t note, int8_t velocity) { midi_out.sendNoteOn(note - 12, velocity, BASS_CHANNEL); },
	[](int8_t channel, int8_t note, int8_t velocity) { midi_out.sendNoteOff(note - 12, velocity, BASS_CHANNEL); }
);

// scale degree and inversion for each bar; inversions keep the voices close together
struct Step { int8_t degree; int8_t inversion; };
const Step progression[] = { {1, 2}, {5, 2}, {6, 1}, {4, 1} };

void setup() {
	Serial.begin(115200);
	midi_out.begin();
	player.set_scale_root(SCALE_ROOT_C);
	player.set_scale(SCALE_MAJOR);
}

void loop() {
	midi_out.poll();
	if (!example_clock_tick(BPM))
		return;
	if (!is_bpm_on_bar(ticks))
		return;

	const Step &step = progression[BPM_CURRENT_BAR % 4];
	const int8_t root = 48 + quantise_get_root_pitch_for_degree(step.degree, SCALE_ROOT_C, SCALE_MAJOR);
	player.stop_chord();
	player.play_chord(root, CHORD::TRIAD, step.inversion);
}
