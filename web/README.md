# The examples in a browser

The same `main.cpp` files, compiled to WebAssembly with Emscripten. The page shows the screen,
has buttons for the encoder, Select and Back, and plays the MIDI through a small built-in synth
or out to a MIDI device.

## Build and run

You need [Emscripten](https://emscripten.org/docs/getting_started/downloads.html) (`em++` on
your PATH) and Python, on Linux, macOS or WSL.

```sh
web/build.sh       # all of them, into web/dist/
web/serve.sh       # then open http://localhost:8000/
```

Pick an example with the links at the top of the page, or `?example=02_drums` in the address.

## Controls

| Board | Page | Keyboard |
|---|---|---|
| Encoder | ◀ ▶ buttons, or scroll on the screen | ← → |
| Select (encoder push) | Select | Enter |
| Back | Back | Esc |
| Pot / CV input | slider | |

## Sound

- **Built-in synth:** chords as triangle waves, bass as a sawtooth, and simple drum sounds on
  channel 10. Click the page once to start it (browsers only allow sound after a click).
- **A MIDI device:** press "Use a MIDI device…" and pick an output. This needs a browser with
  Web MIDI: Chrome, Edge or Firefox, not Safari.

The browser only runs the example between screen refreshes, so every note is played 30 ms
late on purpose. That gives room to put each one back exactly where it was due.

## How it works

- `web_main.cpp` replaces the desktop runner. It runs the example's `loop()` for a few
  milliseconds per animation frame, and has small functions the page calls to turn the encoder,
  press buttons and read the screen.
- `kipple.js` is the page: drawing, controls, the synth and Web MIDI.
- The Arduino stand-in is the same one the desktop build uses (`desktop/shim`).

## Status

Built on GitHub Actions with Emscripten. Not yet tried by a person in a real browser.

Settings saved in 05_everything are kept in memory, so they're lost when the page reloads.
