#!/usr/bin/env bash
# Build the examples for the desktop and run each one for a few seconds.
#
#   desktop/build.sh                 build and run all of them
#   desktop/build.sh 02_drums        just one (or several)
#   RUN_SECONDS=10 desktop/build.sh  run for longer
#   INPUT="f f b" desktop/build.sh 04_menu   turn the encoder and press buttons (the actions are
#                                            in kipple-replicant's README)
#
# Needs g++ (C++17) and git. Works on Linux, macOS and WSL.
#
# The Kipple libraries are cloned into .deps/ the first time. To build against your own
# checkouts instead, point KIPPLE_LIBS at the folder that holds them:
#   KIPPLE_LIBS=~/Arduino/my_libraries desktop/build.sh

set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
run_seconds="${RUN_SECONDS:-4}"
input="${INPUT:-}"
out="$root/build/desktop"
mkdir -p "$out"

source "$root/desktop/common.sh"

build_one() {
	local name="$1"
	local exe="$out/$name"
	local sources
	mapfile -t sources < <(example_sources "$name")

	echo "== building $name"
	# shellcheck disable=SC2046
	g++ "${common_flags[@]}" $(example_flags "$name") "${includes[@]}" "${sources[@]}" -o "$exe"

	echo "== running $name for ${run_seconds}s"
	local run_dir="$out/$name.run"
	mkdir -p "$run_dir/sd_card"
	rm -f "$run_dir"/*.ppm "$run_dir"/*.png
	(cd "$run_dir" && "$exe" "$run_seconds" "$input")
	if [ -f "$run_dir/screen.ppm" ]; then
		if python3 -c "import PIL" 2>/dev/null; then
			local ppm
			for ppm in "$run_dir"/*.ppm; do
				python3 -c "from PIL import Image; Image.open('$ppm').save('${ppm%.ppm}.png')"
			done
			echo "   screens saved to ${run_dir#"$root/"}/ as PNGs"
		else
			echo "   screens saved to ${run_dir#"$root/"}/ as PPMs"
		fi
	fi
}

if [ "$#" -eq 0 ]; then
	set -- "${examples[@]}"
fi
for name in "$@"; do
	build_one "$name"
done
