// Board glue shared by all the examples: USB MIDI output, a simple internal clock, and pins.
//
// Three targets:
//   - Raspberry Pi Pico 2 (RP2350) with the earlephilhower core and TinyUSB (the PlatformIO envs)
//   - Teensy 4.x, with its built-in usbMIDI (add an env if you want one; the code is here)
//   - the desktop, via desktop/build.sh, which prints MIDI instead of sending it

#pragma once

#include <Arduino.h>
#include "bpm.h"            // midihelpers: ticks, PPQN, is_bpm_on_beat() and friends
#include "midi_helpers.h"   // midihelpers: IMIDINoteAndCCTarget, get_note_name_c()

#if defined(DESKTOP_SIM)
	#include <cstdio>
	#include "desktop_host.h"    // desktop_midi_send(): the desktop program ignores it, the browser plays it
#elif defined(ARDUINO_ARCH_RP2040) || defined(ARDUINO_ARCH_RP2350)
	#include "midi_usb/midi_usb_rp2040.h"   // midihelpers: USBMIDI over TinyUSB, setup_usb(), setup_midi()
	#include "midi_usb/midi_ring_buffer.h"  // midihelpers: a queue that's safe to fill from the clock interrupt
#endif

// ─── Pins (Pico 2 defaults; change to suit your wiring) ─────────────────────
#if defined(DESKTOP_SIM) && !defined(A0)
	#define A0 26                   // the desktop stand-in has no analog pin names; analogRead() returns 0
#endif
#ifndef PIN_POT
	#define PIN_POT A0              // GP26: a pot between 3V3 and GND, or a CV input via a divider
#endif

// ─── Free memory ─────────────────────────────────────────────────────────────
// Several libraries (mymenu, parameters, seqlib) print free memory and expect the project to
// provide these. (The desktop build has its own in desktop/kipple_globals.cpp.)
#if !defined(DESKTOP_SIM)
	#if defined(ARDUINO_ARCH_RP2040) || defined(ARDUINO_ARCH_RP2350)
		int freeRam() { return rp2040.getFreeHeap(); }
	#else
		int freeRam() { return 0; }
	#endif
	int freeExtRam(bool) { return 0; }
#endif

// ─── USB MIDI output ─────────────────────────────────────────────────────────
// Anything that implements IMIDINoteAndCCTarget can receive notes from midihelpers and seqlib.
class ExampleMidiOut : public IMIDINoteAndCCTarget {
	public:
	void begin() {
		#if defined(DESKTOP_SIM)
			// nothing to set up
		#elif defined(ARDUINO_ARCH_RP2040) || defined(ARDUINO_ARCH_RP2350)
			setup_usb();
			setup_midi();
		#endif
	}

	// Call often from loop(): services incoming USB MIDI so the host doesn't stall, and on the
	// Pico sends what the clock queued.
	void poll() {
		#if defined(DESKTOP_SIM)
			// nothing incoming
		#elif defined(ARDUINO_ARCH_RP2040) || defined(ARDUINO_ARCH_RP2350)
			while (USBMIDI.read()) {}
			MidiMessage message;
			while (queue.dequeue(message))
				send_now(message);
		#elif defined(CORE_TEENSY)
			while (usbMIDI.read()) {}
		#endif
	}

	void sendNoteOn(uint8_t pitch, uint8_t velocity, uint8_t channel) override {
		#if defined(DESKTOP_SIM)
			printf(
				"bar %2u beat %u step %2u  ch%-2u on  %-4s vel %u\n",
				(unsigned)BPM_CURRENT_BAR,
				(unsigned)BPM_CURRENT_BEAT_OF_BAR,
				(unsigned)BPM_CURRENT_STEP_OF_BAR,
				channel,
				get_note_name_c(pitch),
				velocity
			);
			desktop_midi_send(0x90 | ((channel - 1) & 0x0F), pitch, velocity);
		#elif defined(ARDUINO_ARCH_RP2040) || defined(ARDUINO_ARCH_RP2350)
			enqueue(MIDI_MSG_NOTE_ON, pitch, velocity, channel);
		#elif defined(CORE_TEENSY)
			usbMIDI.sendNoteOn(pitch, velocity, channel);
		#endif
	}

	void sendNoteOff(uint8_t pitch, uint8_t velocity, uint8_t channel) override {
		#if defined(DESKTOP_SIM)
			desktop_midi_send(0x80 | ((channel - 1) & 0x0F), pitch, velocity);     // not printed
		#elif defined(ARDUINO_ARCH_RP2040) || defined(ARDUINO_ARCH_RP2350)
			enqueue(MIDI_MSG_NOTE_OFF, pitch, velocity, channel);
		#elif defined(CORE_TEENSY)
			usbMIDI.sendNoteOff(pitch, velocity, channel);
		#endif
	}

	void sendControlChange(uint8_t number, uint8_t value, uint8_t channel) override {
		#if defined(DESKTOP_SIM)
			desktop_midi_send(0xB0 | ((channel - 1) & 0x0F), number, value);      // not printed
		#elif defined(ARDUINO_ARCH_RP2040) || defined(ARDUINO_ARCH_RP2350)
			enqueue(MIDI_MSG_CONTROL_CHANGE, number, value, channel);
		#elif defined(CORE_TEENSY)
			usbMIDI.sendControlChange(number, value, channel);
		#endif
	}

	#if defined(ARDUINO_ARCH_RP2040) || defined(ARDUINO_ARCH_RP2350)
		private:
		// With uClock the sequencer runs in the clock interrupt, where TinyUSB mustn't be called,
		// so sends are queued and poll() sends them from loop().
		MidiRingBuffer queue;

		void enqueue(MidiMsgType type, uint8_t data1, uint8_t data2, uint8_t channel) {
			MidiMessage message = {};
			message.type = type;
			message.destinations = MIDI_DEST_USB;
			message.channel = channel;
			message.data1 = data1;
			message.data2 = data2;
			queue.enqueue(message);
		}

		void send_now(const MidiMessage &message) {
			if (message.type == MIDI_MSG_NOTE_ON)
				USBMIDI.sendNoteOn(message.data1, message.data2, message.channel);
			else if (message.type == MIDI_MSG_NOTE_OFF)
				USBMIDI.sendNoteOff(message.data1, message.data2, message.channel);
			else if (message.type == MIDI_MSG_CONTROL_CHANGE)
				USBMIDI.sendControlChange(message.data1, message.data2, message.channel);
		}
	#endif
};

// ─── A minimal internal clock ────────────────────────────────────────────────
// Advances midihelpers' global `ticks` at PPQN per beat. Call it from loop(); it returns true
// once per tick (catching up if loop() was late). Real projects would use midihelpers' clock.h
// (uClock, external MIDI or CV clock); this keeps the examples self-contained.
uint32_t example_tick_due_us = 0;     // when the current tick was due (the browser build uses this to even out timing)

inline bool example_clock_tick(float bpm) {
	static uint32_t last_tick_us = 0;
	static bool started = false;
	#if defined(DESKTOP_SIM)
		const uint32_t now = micros() + desktop_lookahead_us();     // the browser runs a little ahead
	#else
		const uint32_t now = micros();
	#endif
	if (!started) {      // tick 0 happens straight away, so the first bar isn't missed
		started = true;
		last_tick_us = now;
		example_tick_due_us = now;
		return true;
	}
	const uint32_t us_per_tick = (uint32_t)(60000000.0f / (bpm * PPQN));
	if (now - last_tick_us < us_per_tick)
		return false;
	last_tick_us += us_per_tick;
	example_tick_due_us = last_tick_us;
	ticks++;
	return true;
}

// ─── uClock (06) ────────────────────────────────────────────────────────────
// The examples that use midihelpers' real clock (uClock, with shuffle) call this from loop().
// On boards uClock runs from a hardware timer and this does nothing; the desktop and browser
// builds use uClock's software timer, run a little ahead of time in the browser.
#if defined(USE_UCLOCK)
	#include "uClock.h"
	inline void example_uclock_run() {
		#if defined(DESKTOP_SIM)
			uClock.run(micros() + desktop_lookahead_us());
		#endif
	}
#endif
