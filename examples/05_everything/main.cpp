// 05 everything: drums, modulation, a menu, and settings saved to flash.
// Libraries: midihelpers, seqlib, parameters, mymenu, saveloadlib (+ foundling)
//
// Builds on 03 and 04:
//   - an LFO and a pot modulate the drums' density (parameters)
//   - the menu sets tempo, the density the modulation starts from, and play/stop (mymenu)
//   - Save writes tempo and the whole sequencer state to a file; it loads again at power-up
//     (saveloadlib; LittleFS on the Pico, a folder on the desktop)

#include "example_board.h"
#include "example_screen.h"
#include "mymenu/menu_bpm.h"           // midihelpers: LoopMarkerPanel
#include "menuitems.h"
#include "menuitems_numbers.h"
#include "menuitems_lambda.h"
#include "menuitems_action.h"
#include "sequencer/Euclidian/Sequencer.h"
#include "outputs/output_processor.h"
#include "ParameterManager.h"
#include "voltage_sources/ArduinoPinVoltageSource.h"
#include "parameter_inputs/VoltageParameterInput.h"
#include "parameter_inputs/VirtualParameterInput.h"
#include "saveloadlib.h"
#include "saveload_settings.h"
#if defined(ENABLE_LITTLEFS)
	#include <LittleFS.h>
#endif

ExampleMidiOut midi_out;   // not "midi": that is the MIDI library's namespace
EuclidianSequencer *sequencer = nullptr;
ParameterManager *parameter_manager = new ParameterManager();
FloatParameter *density = nullptr;

uint8_t bpm = 120;
bool drums_on = true;    // not "playing": midihelpers already has a global with that name
const char *SETTINGS_FILE = "/settings.txt";

// The root of the settings tree: tempo, plus the sequencer, which registers its own settings
// (densities, mutation, every pattern's steps/pulses/rotation...) when ENABLE_STORAGE is on.
class Settings : public SHStorage<1, 1> {
	public:
	Settings() { set_path_segment("Example"); }
	void setup_saveable_settings() override {
		ISaveableSettingHost::setup_saveable_settings();
		register_setting(new VarSetting<uint8_t>("bpm", "Example", &bpm));
		register_child(sequencer);
	}
};
Settings *settings = nullptr;

void save_settings() {
	const bool ok = sl_save_to_file(settings, SETTINGS_FILE);
	menu->set_last_message(ok ? "Saved" : "Save failed");
}
void load_settings() {
	const bool ok = sl_load_from_file_into(settings, SETTINGS_FILE);
	menu->set_last_message(ok ? "Loaded" : "No saved settings");
}

void setup() {
	Serial.begin(115200);
	midi_out.begin();
	#if defined(ENABLE_LITTLEFS)
		LittleFS.begin();
	#endif
	parameter_manager->init();

	// drums (as 02)
	output_processor = new FullDrumKitMIDIOutputProcessor(&midi_out);
	sequencer = new EuclidianSequencer(output_processor->nodes, output_processor->nodes->size());
	output_processor->configure_sequencer(sequencer);
	sequencer->initialise_patterns();
	sequencer->reset_patterns();
	sequencer->getParameters();

	// modulation (as 03)
	VoltageSourceBase *pot_source = parameter_manager->addVoltageSource(
		new ArduinoPinVoltageSource(0, PIN_POT, 0.0f, 3.3f)
	);
	BaseParameterInput *pot = parameter_manager->addInput(
		new VoltageParameterInput((char*)"Pot", "CV", pot_source, 0.005f, UNIPOLAR)
	);
	BaseParameterInput *lfo = parameter_manager->addInput(
		new FreeVirtualParameterInput((char*)"LFO", "Virtual", 400.0f, VIRTUAL_LFO_WAVE_SINE)
	);
	density = parameter_manager->getParameterForName("Master density");
	density->connect_input(lfo, 0.5f);
	density->connect_input(pot, 0.5f);

	// settings tree, then load what was saved last time
	settings = new Settings();
	sl_register_and_setup_root(settings);

	// menu (as 04)
	example_screen_begin();
	menu->add_pinned(new LoopMarkerPanel(LOOP_LENGTH_TICKS, PPQN));    // where in the phrase we are
	menu->add(new DirectNumberControl<uint8_t>("Tempo", &bpm, bpm, 40, 240));
	menu->add(new LambdaNumberControl<float>("Density",
		[](float v) { density->updateValueFromNormal(v); },    // where the modulation starts from
		[]() -> float { return density->getCurrentNormalValue(); },
		nullptr,
		0.0f,
		1.0f
	));
	menu->add(new LambdaToggleControl("Playing",
		[](bool v) { drums_on = v; },
		[]() -> bool { return drums_on; }
	));
	menu->add_page("Storage");
	menu->add(new ActionConfirmItem("Save", save_settings));
	menu->add(new ActionItem("Load", load_settings));
	menu->setup_quickjump();     // QuickJump: hold Back to see recent pages and jump between them
	menu->select_page(0);
	menu->start();

	load_settings();
}

void loop() {
	midi_out.poll();
	sequencer->on_loop(ticks);     // applies pattern changes (mutations) outside the clock
	while (example_clock_tick(bpm)) {
		if (!drums_on)
			continue;
		parameter_manager->tick_sh();      // modulation slots with sample & hold sample here
		sequencer->on_tick(ticks);
		if (is_bpm_on_sixteenth(ticks))
			output_processor->process();
	}
	parameter_manager->throttled_update_cv_input__all();
	example_screen_update();
}
