#!/usr/bin/env bash
# Build the examples for the desktop and run each one for a few seconds.
#
#   desktop/build.sh                 build and run all of them
#   desktop/build.sh 02_drums        just one (or several)
#   RUN_SECONDS=10 desktop/build.sh  run for longer
#
# Needs g++ (C++17) and git. Works on Linux, macOS and WSL.
#
# The Kipple libraries are cloned into .deps/ the first time. To build against your own
# checkouts instead, point KIPPLE_LIBS at the folder that holds them:
#   KIPPLE_LIBS=~/Arduino/my_libraries desktop/build.sh

set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
deps="${DEPS_DIR:-$root/.deps}"
libs="${KIPPLE_LIBS:-$deps}"
kipple_branch="${KIPPLE_BRANCH:-develop}"
run_seconds="${RUN_SECONDS:-4}"
out="$root/build/desktop"
mkdir -p "$deps" "$out"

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

for lib in foundling midihelpers seqlib parameters mymenu saveloadlib; do
	fetch "$libs" "$lib" "https://github.com/doctea/$lib" "$kipple_branch"
done

includes=(
	-I"$root/desktop/shim"
	-I"$root/include"
	-I"$deps/LinkedList"
	-I"$deps/Functional-Vlpp/src"
	-I"$deps/ArxTypeTraits"
	-I"$deps/arduino_midi_library/src"
	-I"$deps/Bounce2/src"
	-I"$deps/ADS1X15"
)
for lib in foundling midihelpers seqlib parameters mymenu saveloadlib; do
	includes+=(-I"$libs/$lib/include")
done

# The shim pretends to be a Teensy 4.1 with a 240x320 ILI9341, an encoder and two buttons.
common_flags=(
	-std=gnu++17 -O1 -g -w
	-DDESKTOP_SIM -DARDUINO_TEENSY41 -DCORE_TEENSY -DARDUINO=10819 -DF_CPU=600000000
)
screen_flags=(
	-DENABLE_SCREEN -DTFT_ILI9341_T3N -DTFT_WIDTH=240 -DTFT_HEIGHT=320 -DSCREEN_ROTATION=0
	-DTFT_CS=9 -DTFT_DC=10 -DTFT_RST=-1 -DTFT_MOSI=11 -DTFT_SCLK=13 -DTFT_MISO=12
	-DENCODER_KNOB_L=2 -DENCODER_KNOB_R=3 -DENCODER_STEP_DIVISOR=4 -DPIN_BUTTON_A=4 -DPIN_BUTTON_B=5
)

# Which libraries and flags each example needs. Keep in step with platformio.ini.
example_libs() {
	case "$1" in
		01_chords)          echo "foundling midihelpers" ;;
		02_drums)           echo "foundling midihelpers seqlib" ;;
		03_modulated_drums) echo "foundling midihelpers seqlib parameters" ;;
		04_menu)            echo "foundling midihelpers mymenu" ;;
		05_everything)      echo "foundling midihelpers seqlib parameters mymenu saveloadlib" ;;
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
	esac
}

# Library sources that only make sense on hardware.
skip_source() {
	case "$1" in
		*/midi_usb/*) return 0 ;;
	esac
	return 1
}

build_one() {
	local name="$1"
	local exe="$out/$name"
	local sources=(
		"$root/examples/$name/main.cpp"
		"$root/desktop/runner.cpp"
		"$root"/desktop/src/*.cpp
		"$deps/Bounce2/src/Bounce2.cpp"
	)
	local lib
	for lib in $(example_libs "$name"); do
		if [ ! -d "$libs/$lib/src" ]; then
			continue
		fi
		while IFS= read -r file; do
			if ! skip_source "$file"; then
				sources+=("$file")
			fi
		done < <(find "$libs/$lib/src" -name '*.cpp' | sort)
	done

	echo "== building $name"
	# shellcheck disable=SC2046
	g++ "${common_flags[@]}" $(example_flags "$name") "${includes[@]}" "${sources[@]}" -o "$exe"

	echo "== running $name for ${run_seconds}s"
	local run_dir="$out/$name.run"
	mkdir -p "$run_dir/sd_card"
	(cd "$run_dir" && "$exe" "$run_seconds")
	if [ -f "$run_dir/screen.ppm" ]; then
		if python3 -c "import PIL" 2>/dev/null; then
			python3 -c "from PIL import Image; Image.open('$run_dir/screen.ppm').save('$run_dir/screen.png')"
			echo "   screen saved to ${run_dir#"$root/"}/screen.png"
		else
			echo "   screen saved to ${run_dir#"$root/"}/screen.ppm"
		fi
	fi
}

if [ "$#" -eq 0 ]; then
	set -- 01_chords 02_drums 03_modulated_drums 04_menu 05_everything
fi
for name in "$@"; do
	build_one "$name"
done
