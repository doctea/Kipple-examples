# Shared by desktop/build.sh and web/build.sh: fetches the libraries and says which sources,
# include paths and flags each example needs. Keep the example lists in step with platformio.ini.
# Expects $root to be set. Respects DEPS_DIR, KIPPLE_LIBS and KIPPLE_BRANCH (see desktop/build.sh).
# shellcheck shell=bash

deps="${DEPS_DIR:-$root/.deps}"
libs="${KIPPLE_LIBS:-$deps}"
kipple_branch="${KIPPLE_BRANCH:-develop}"
mkdir -p "$deps"

fetch() {    # fetch <folder> <url> [branch]
	local dir="$1/$2"
	if [ -d "$dir" ]; then
		return
	fi
	echo "fetching $2"
	if [ -n "${4:-}" ]; then
		git clone -q --depth 1 --branch "$4" "$3" "$dir"
	else
		git clone -q --depth 1 "$3" "$dir"
	fi
}

# third-party libraries the Kipple libraries use
fetch "$deps" LinkedList https://github.com/vortigont/LinkedList
fetch "$deps" Functional-Vlpp https://github.com/doctea/Functional-Vlpp
fetch "$deps" ArxTypeTraits https://github.com/hideakitai/ArxTypeTraits
fetch "$deps" arduino_midi_library https://github.com/FortySevenEffects/arduino_midi_library
fetch "$deps" Bounce2 https://github.com/thomasfredericks/Bounce2
fetch "$deps" ADS1X15 https://github.com/RobTillaart/ADS1X15
fetch "$deps" uClock https://github.com/doctea/uClock "${UCLOCK_BRANCH:-feat/software-timer}"

for lib in foundling midihelpers seqlib parameters mymenu saveloadlib; do
	fetch "$libs" "$lib" "https://github.com/doctea/$lib" "$kipple_branch"
done
# the stand-in for the Arduino core and the hardware
fetch "$libs" kipple-replicant https://github.com/doctea/kipple-replicant "${REPLICANT_BRANCH:-main}"
replicant="$libs/kipple-replicant"

includes=(
	-I"$replicant/include"
	-I"$root/include"
	-I"$deps/LinkedList"
	-I"$deps/Functional-Vlpp/src"
	-I"$deps/ArxTypeTraits"
	-I"$deps/arduino_midi_library/src"
	-I"$deps/Bounce2/src"
	-I"$deps/ADS1X15"
	-I"$deps/uClock/src"
)
for lib in foundling midihelpers seqlib parameters mymenu saveloadlib; do
	includes+=(-I"$libs/$lib/include")
done

examples=(01_chords 02_drums 03_modulated_drums 04_menu 05_everything 06_sequencers 07_modulation)

# The shim pretends to be a Teensy 4.1 with a 240x320 ILI9341, an encoder and two buttons.
common_flags=(
	-std=gnu++17 -O1 -g -w
	-DDESKTOP_SIM -DARDUINO_TEENSY41 -DCORE_TEENSY -DARDUINO=10819 -DF_CPU=600000000
)
screen_flags=(
	-DENABLE_SCREEN -DTFT_ILI9341_T3N -DTFT_WIDTH=240 -DTFT_HEIGHT=320 -DSCREEN_ROTATION=0
	-DTFT_CS=9 -DTFT_DC=10 -DTFT_RST=-1 -DTFT_MOSI=11 -DTFT_SCLK=13 -DTFT_MISO=12
	-DENCODER_KNOB_L=2 -DENCODER_KNOB_R=3 -DENCODER_STEP_DIVISOR=4 -DPIN_BUTTON_A=4 -DPIN_BUTTON_B=5 -DPIN_BUTTON_C=6
	-DENABLE_MENU_CONTEXT_HELP=1 -DMOD_SLOT_FANCY_SYMBOLS
)

example_libs() {
	case "$1" in
		01_chords)          echo "foundling midihelpers" ;;
		02_drums)           echo "foundling midihelpers seqlib" ;;
		03_modulated_drums) echo "foundling midihelpers seqlib parameters" ;;
		04_menu)            echo "foundling midihelpers mymenu" ;;
		05_everything)      echo "foundling midihelpers seqlib parameters mymenu saveloadlib" ;;
		06_sequencers)      echo "foundling midihelpers seqlib parameters mymenu saveloadlib uClock" ;;
		07_modulation)      echo "foundling midihelpers parameters mymenu" ;;
		*)                  echo "unknown example: $1" >&2; exit 1 ;;
	esac
}
example_flags() {
	case "$1" in
		01_chords)          echo "-DENABLE_SCALES" ;;
		02_drums)           echo "-DENABLE_EUCLIDIAN" ;;
		03_modulated_drums) echo "-DENABLE_EUCLIDIAN -DENABLE_PARAMETERS -DENABLE_CV_INPUT" ;;
		04_menu)            echo "-DENABLE_SCALES ${screen_flags[*]}" ;;
		05_everything)      echo "-DENABLE_SCALES -DENABLE_EUCLIDIAN -DENABLE_PARAMETERS -DENABLE_CV_INPUT ${screen_flags[*]} -DENABLE_STORAGE -DENABLE_SD" ;;
		06_sequencers)      echo "-DENABLE_ARRANGER -DNUM_SONG_SECTIONS=1 -DNUM_GLOBAL_DENSITY_GROUPS=7 -DENABLE_CV_INPUT -DUSE_UCLOCK -DUSE_UCLOCK_SOFTWARE_TIMER -DENABLE_SHUFFLE -DENABLE_SCALES -DENABLE_TIME_SIGNATURE -DENABLE_EUCLIDIAN -DENABLE_PARAMETERS -DENABLE_PARAMETERS_MIDI_LEARN -DENABLE_TAPTEMPO ${screen_flags[*]} -DENABLE_STORAGE -DENABLE_SD" ;;
		07_modulation)      echo "-DENABLE_SCALES -DENABLE_PARAMETERS -DENABLE_PARAMETERS_MIDI_LEARN -DENABLE_CV_INPUT ${screen_flags[*]}" ;;
	esac
}

# Library sources that only make sense on hardware.
skip_source() {
	case "$1" in
		*/midi_usb/*) return 0 ;;
	esac
	return 1
}

# example_sources <example>: the example, the stand-in (kipple-replicant) and the library sources
# it needs. The desktop build uses kipple-replicant's main(); the browser adds web/web_main.cpp.
example_sources() {
	local name="$1"
	echo "$root/examples/$name/main.cpp"
	local file
	for file in "$replicant"/src/*.cpp; do
		echo "$file"
	done
	echo "$root/desktop/kipple_globals.cpp"
	echo "$deps/Bounce2/src/Bounce2.cpp"
	local lib
	for lib in $(example_libs "$name"); do
		# 06 lists uClock last on purpose: seqlib's shuffle is set up while the program starts,
		# maybe before uClock is, and has to cope (C++ constructs globals in link order)
		if [ "$lib" = uClock ]; then
			echo "$deps/uClock/src/uClock.cpp"
			continue
		fi
		if [ ! -d "$libs/$lib/src" ]; then
			continue
		fi
		while IFS= read -r file; do
			if ! skip_source "$file"; then
				echo "$file"
			fi
		done < <(find "$libs/$lib/src" -name '*.cpp' | sort)
	done
}
