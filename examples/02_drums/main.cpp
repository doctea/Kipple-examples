// 02 drums: mutating Euclidean drums over USB MIDI.
// Libraries: midihelpers, seqlib (+ foundling)
//
// The output processor creates a drum kit (one output per drum, GM note numbers on channel 10),
// the sequencer gives each drum a Euclidean pattern, and the patterns mutate every phrase.

#include "example_board.h"
#include "sequencer/Euclidian/Sequencer.h"
#include "outputs/output_processor.h"

ExampleMidiOut midi_out;   // not "midi": that is the MIDI library's namespace
EuclidianSequencer *sequencer = nullptr;
const float BPM = 120.0f;

void setup() {
	Serial.begin(115200);
	midi_out.begin();

	output_processor = new FullDrumKitMIDIOutputProcessor(&midi_out);   // seqlib's global output_processor
	sequencer = new EuclidianSequencer(output_processor->nodes, output_processor->nodes->size());
	output_processor->configure_sequencer(sequencer);
	sequencer->initialise_patterns();
	sequencer->reset_patterns();
}

void loop() {
	midi_out.poll();
	sequencer->on_loop(ticks);     // applies pattern changes (mutations) outside the clock
	while (example_clock_tick(BPM)) {
		sequencer->on_tick(ticks);
		if (is_bpm_on_sixteenth(ticks))
			output_processor->process();    // send this step's notes
	}
}
