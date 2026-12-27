#!/usr/bin/env bash
# Build the examples for the browser with Emscripten.
#
#   web/build.sh                 build all of them into web/dist/
#   web/build.sh 04_menu         just one
#   web/serve.sh                 then open http://localhost:8000/
#
# Needs Emscripten (em++ on PATH: https://emscripten.org/docs/getting_started/downloads.html)
# and git. The libraries are fetched the same way as for desktop/build.sh.

set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
out="$root/web/dist"
mkdir -p "$out"

if ! command -v em++ >/dev/null; then
	echo "em++ not found: install Emscripten and run its emsdk_env script first" >&2
	exit 1
fi

source "$root/desktop/common.sh"

web_flags=(
	-O2
	-sMODULARIZE=1
	-sEXPORT_NAME=createKipple
	-sALLOW_MEMORY_GROWTH=1
	-sEXPORTED_RUNTIME_METHODS=HEAPU16,UTF8ToString,FS
	-sENVIRONMENT=web
	-DKIPPLE_REPLICANT_NO_MAIN    # web/web_main.cpp is the main
)

# the desktop flags, minus debug info (it makes the download much bigger)
flags=()
for flag in "${common_flags[@]}"; do
	if [ "$flag" != "-g" ]; then
		flags+=("$flag")
	fi
done

build_one() {
	local name="$1"
	local sources
	mapfile -t sources < <(example_sources "$name")

	echo "== building $name for the browser"
	# shellcheck disable=SC2046
	em++ "${flags[@]}" $(example_flags "$name") "${includes[@]}" "${web_flags[@]}" \
		"${sources[@]}" "$root/web/web_main.cpp" -o "$out/$name.js"
	mkdir -p "$out/src"
	cp "$root/examples/$name/main.cpp" "$out/src/$name.cpp"    # shown on the page
}

if [ "$#" -eq 0 ]; then
	set -- "${examples[@]}"
fi
for name in "$@"; do
	build_one "$name"
done
cp "$root/web/index.html" "$root/web/kipple.js" "$out/"
echo "done: web/serve.sh, then open http://localhost:8000/"
