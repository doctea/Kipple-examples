// Desktop runner: calls the example's setup() and loop() for a few seconds of real time.
// MIDI goes to stdout (see ExampleMidiOut). Examples with a screen also save the final frame
// as screen.ppm (run.sh turns it into a PNG if Python with Pillow is available).

#include <Arduino.h>
#include <cstdio>
#include <cstdlib>

void setup();
void loop();
void desktop_sd_set_root(const char *folder);

#if defined(ENABLE_SCREEN)
	#include "display_ili9341_t3n.h"
	extern DisplayTranslator_ILI9341_T3N display;

	static void save_screen(const char *path) {
		ILI9341_t3n *tft = display.tft;
		const uint16_t *frame = tft->getFrameBuffer();
		const int width = tft->width();
		const int height = tft->height();
		FILE *file = fopen(path, "wb");
		if (!file)
			return;
		fprintf(file, "P6\n%d %d\n255\n", width, height);
		for (int i = 0; i < width * height; i++) {
			const uint16_t c = frame[i];
			const unsigned char rgb[3] = {
				(unsigned char)(((c >> 11) & 31) * 255 / 31),
				(unsigned char)(((c >> 5) & 63) * 255 / 63),
				(unsigned char)((c & 31) * 255 / 31)
			};
			fwrite(rgb, 1, 3, file);
		}
		fclose(file);
	}
#endif

int main(int argc, char **argv) {
	const float seconds = argc > 1 ? (float)atof(argv[1]) : 4.0f;
	desktop_sd_set_root("sd_card");     // files the example saves end up in ./sd_card

	setup();
	const uint32_t start = millis();
	while (millis() - start < (uint32_t)(seconds * 1000.0f))
		loop();

	#if defined(ENABLE_SCREEN)
		save_screen("screen.ppm");
	#endif
	fflush(stdout);
	return 0;
}
