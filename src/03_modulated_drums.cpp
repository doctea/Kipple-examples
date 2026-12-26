// 03 modulated drums: an LFO and a pot change how busy the drums are.
// Libraries: midihelpers, seqlib, parameters (+ foundling)
//
// With ENABLE_PARAMETERS, seqlib exposes its settings as parameters ("Master density",
// "Mutation amount", per-pattern steps/pulses/rotation...). Here a slow LFO and a pot on A0
// are both connected to "Master density", so the patterns thin out and fill up on their own;
// the pot is centred, so turning it right down silences them.

#include "example_board.h"
#include "sequencer/Euclidian/Sequencer.h"
#include "outputs/output_processor.h"
#include "ParameterManager.h"
#include "voltage_sources/ArduinoPinVoltageSource.h"
#include "parameter_inputs/VoltageParameterInput.h"
#include "parameter_inputs/VirtualParameterInput.h"

ExampleMidiOut midi_out;   // not "midi": that is the MIDI library's namespace
EuclidianSequencer *sequencer = nullptr;
ParameterManager *parameter_manager = new ParameterManager();   // seqlib and parameters use this global
const float BPM = 120.0f;

void setup() {
	Serial.begin(115200);
	midi_out.begin();
	parameter_manager->init();

	output_processor = new FullDrumKitMIDIOutputProcessor(&midi_out);
	sequencer = new EuclidianSequencer(output_processor->nodes, output_processor->nodes->size());
	output_processor->configure_sequencer(sequencer);
	sequencer->initialise_patterns();
	sequencer->reset_patterns();
	sequencer->getParameters();     // creates the sequencer's parameters and adds them to parameter_manager

	// modulation sources: a pot (0-3.3V on A0) and a free-running sine LFO
	VoltageSourceBase *pot_source = parameter_manager->addVoltageSource(
		new ArduinoPinVoltageSource(0, PIN_POT, 0.0f, 3.3f)
	);
	BaseParameterInput *pot = parameter_manager->addInput(
		new VoltageParameterInput((char*)"Pot", "CV", pot_source, 0.005f, UNIPOLAR)
	);
	BaseParameterInput *lfo = parameter_manager->addInput(
		new FreeVirtualParameterInput((char*)"LFO", "Virtual", 400.0f, VIRTUAL_LFO_WAVE_SINE)
	);

	FloatParameter *density = parameter_manager->getParameterForName("Master density");
	density->updateValueFromNormal(0.3f);    // base value; modulation is added on top
	density->connect_input(lfo, 0.5f);
	// The pot is centred (U+- in the menu): in the middle it changes nothing, turned down it takes
	// density away, turned up it adds. Centred slots sweep +-50% of the range at 100%, so 200%
	// lets it reach silence even at the LFO's peak. Slot 1, as the LFO took slot 0.
	density->set_slot_1_all(pot, 2.0f, MOD_SLOT_UNI_CENTERED);

	#if defined(DESKTOP_SIM)
		desktop_set_analog(PIN_POT, 512);    // start the stand-in pot in the middle, like the page's slider
	#endif
}

void loop() {
	midi_out.poll();
	sequencer->on_loop(ticks);     // applies pattern changes (mutations) outside the clock
	while (example_clock_tick(BPM)) {
		parameter_manager->tick_sh();      // modulation slots with sample & hold sample here
		sequencer->on_tick(ticks);
		if (is_bpm_on_sixteenth(ticks))
			output_processor->process();
	}
	// reads the pot, steps the LFO and applies modulation (rate-limited internally)
	parameter_manager->throttled_update_cv_input__all();
}
