// Desktop sim: an encoder turned by the host program (desktop_host.h). All Encoders share one position.
#pragma once

#include <Arduino.h>

class Encoder {
	public:
	Encoder(uint8_t, uint8_t) {}
	int32_t read() { return desktop_encoder_position(); }
	void write(int32_t value) { desktop_encoder_position() = value; }
	int32_t readAndReset() {
		int32_t value = desktop_encoder_position();
		desktop_encoder_position() = 0;
		return value;
	}
};
