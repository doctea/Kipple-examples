# Kipple examples

Small, complete projects that show the Kipple libraries working together. Each example is a
single `main.cpp` you can read in a few minutes.

They run on a Raspberry Pi Pico 2 as a USB MIDI device. They also build and run on your
computer with no hardware at all: MIDI is printed instead of sent, and the screen is saved as
a picture.

**Play with them in your browser: https://doctea.github.io/Kipple-examples/** — the same code,
compiled to WebAssembly, with the screen, the buttons, knobs, a small synth (an acid bass with
slides and accents, pads, plucks and 909-ish drums, with its own knobs) or Web MIDI out,
and each example's source on the page.

## The examples

| Example | What it does | foundling | midihelpers | seqlib | parameters | mymenu | saveloadlib |
|---|---|:-:|:-:|:-:|:-:|:-:|:-:|
| [01_chords](examples/01_chords/main.cpp) | Plays I–V–vi–IV with a bass note | ✓ | ✓ | | | | |
| [02_drums](examples/02_drums/main.cpp) | Mutating Euclidean drum patterns | ✓ | ✓ | ✓ | | | |
| [03_modulated_drums](examples/03_modulated_drums/main.cpp) | The drums, with an LFO and a pot changing how busy they are | ✓ | ✓ | ✓ | ✓ | | |
| [04_menu](examples/04_menu/main.cpp) | The chords, with a screen to change tempo, key and scale | ✓ | ✓ | | | ✓ | |
| [05_everything](examples/05_everything/main.cpp) | Modulated drums with a menu, saving settings to flash | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ |
| [06_sequencers](examples/06_sequencers/main.cpp) | A tour of seqlib: Euclidean patterns and their pages, a Turing machine, FlexiArps following an arranged chord progression, four Turing machine tracks, shuffle, a dozen modulation sources, knobs for each part's density, the Turing machines, harmony and free assignment, held notes that follow key changes, and saving patches. Uses midihelpers' real clock (uClock) | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ |
| [07_modulation](examples/07_modulation/main.cpp) | The parameters library on its own: an acid line whose pitch, velocity, note length and density are moved by an LFO, random values and knobs. Shows your own parameters, slot modes, sum and multiply, sample & hold, and the menus for all of it | ✓ | ✓ | | ✓ | ✓ | |

What the libraries do:

- **[foundling](https://github.com/doctea/foundling)**: shared basics (lists, debug output, serial helpers).
- **[midihelpers](https://github.com/doctea/midihelpers)**: tempo and clock, scales, chords.
- **[seqlib](https://github.com/doctea/seqlib)**: sequencers (Euclidean, Turing machine) and their outputs.
- **[parameters](https://github.com/doctea/parameters)**: modulation, so LFOs, CV and knobs can change any setting.
- **[mymenu](https://github.com/doctea/mymenu)**: menus on small screens, driven by an encoder and buttons.
- **[saveloadlib](https://github.com/doctea/saveloadlib)**: saving and loading settings.

| 04_menu | 05_everything | 06_sequencers | 07_modulation |
|---|---|---|---|
| ![04_menu screen](docs/04_menu.png) | ![05_everything screen](docs/05_everything.png) | ![06_sequencers screen](docs/06_sequencers.png) | ![07_modulation's Pitch page](docs/07_modulation.png) |

## Try them on your computer

You need `g++` and `git`, on Linux, macOS or WSL.

```sh
desktop/build.sh             # build and run all of them, 4 seconds each
desktop/build.sh 02_drums    # just one
RUN_SECONDS=20 desktop/build.sh 03_modulated_drums
```

The first run downloads the libraries into `.deps/`. Each example prints its MIDI notes:

```
bar  0 beat 0 step  0  ch1  on  G4   vel 127
bar  0 beat 0 step  0  ch1  on  C5   vel 127
bar  0 beat 0 step  0  ch1  on  E5   vel 127
bar  0 beat 0 step  0  ch2  on  C3   vel 127
```

Examples with a screen save the last frame to `build/desktop/<example>.run/screen.png`.

To build against your own checkouts of the libraries, set `KIPPLE_LIBS` to the folder that
holds them: `KIPPLE_LIBS=~/Arduino/my_libraries desktop/build.sh`.

To drive the menus, pass a list of actions: `INPUT="b b f f a" desktop/build.sh 04_menu` turns
and presses, with the remote viewer's letters (`f`/`d` turn, `b` push, `a` Back, `n` Select,
and `pot=512`; `kN=V` turns knob N, `xN` runs action N), and saves the screen after each one as
`step_01.png` and so on.

The desktop and browser builds use [kipple-replicant](https://github.com/doctea/kipple-replicant),
a stand-in for the Arduino core and the hardware.

## Try them in a browser

The examples are at https://doctea.github.io/Kipple-examples/, built and published by CI from
`main` and `develop`.

To build the page yourself, `web/build.sh` builds the examples with Emscripten, and
`web/serve.sh` serves it. See [web/README.md](web/README.md).

## Build them for a Pico 2

Install [PlatformIO](https://platformio.org/), then:

```sh
pio run -e 01_chords -t upload
```

Each example has its own environment, named after its folder. Plug the Pico into a computer
and it shows up as a USB MIDI device called "Kipple example".

### Wiring

01 and 02 need nothing but the USB cable. The others use some of these:

| Part | Pico 2 pins | Used by |
|---|---|---|
| Pot (or CV through a divider), 0–3.3 V | GP26 | 03, 05, 06, 07 |
| ST7789 screen, 240×320, SPI | SCK GP18, MOSI GP19, CS GP17, DC GP16, RST GP20 | 04, 05, 06, 07 |
| Rotary encoder | A GP2, B GP3 | 04, 05, 06, 07 |
| Encoder push switch, to GND | GP4 | 04, 05, 06, 07 |
| Back button, to GND | GP5 | 04, 05, 06, 07 |
| Select button, to GND | GP6 | 04, 05, 06, 07 |

The pins are build flags in [platformio.ini](platformio.ini) and
[include/example_board.h](include/example_board.h), so change them there to suit your board.

To use your own checkouts of the libraries, copy `platformio_local.ini.example` to
`platformio_local.ini` and edit the path.

### Teensy

`include/example_board.h` also supports Teensy 4.x through its built-in `usbMIDI`. There's
no Teensy environment yet; add one with the Teensy platform and the same flags.

## Status

All the examples build and run on the desktop. **None has been tried on a Pico 2 yet**, so
expect to fix small things on the first hardware build.

The examples use the libraries' `develop` branches until their first tagged releases.

Branches here: `main` is what's published and known to build; work happens on `develop`.

## What's next

[docs/roadmap.md](docs/roadmap.md): the examples still to write, which parts of Penfield could
become libraries, and the way to a browser and desktop Penfield.

## How the examples are put together

- **`include/example_board.h`**: USB MIDI output, a simple internal clock and pin defaults.
  Everything board-specific is in here, so the examples themselves stay short.
- **`include/example_screen.h`**: sets up the screen, encoder and buttons for mymenu.
- **`desktop/`**: the desktop build script, the runner and the Arduino stand-in.
- **`web/`**: the browser build, its page and the synth.

01–05 use a deliberately simple clock in `example_board.h`. 06 uses midihelpers' real clock,
which runs uClock (needed for shuffle) and can follow MIDI or CV clock.

## Licence

MIT, see [LICENSE](LICENSE). The examples are meant to be copied into your own projects.

The libraries have their own licences (Mozilla Public License 2.0), kipple-replicant included.
