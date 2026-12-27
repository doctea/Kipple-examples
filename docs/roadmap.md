# Kipple roadmap: examples, library moves, and Penfield on a computer

Where the examples go next, which parts of Penfield could become libraries, and how that leads
to Penfield running in a browser or as a desktop program. Questions for you have a **You:** line.

Written 26 Dec 2026. Penfield's own browser plan, [docs/web-version.md](https://github.com/doctea/usb_midi_clocker/blob/docs/web-plan/docs/web-version.md)
(on its `docs/web-plan` branch), has more detail on the port's steps. This page is the wider view.

---

## Where things are

- **Examples 01–06** build on the desktop and run at https://doctea.github.io/Kipple-examples/.
  None has been tried on a Pico 2 yet.
- **07 (modulation)** is being added now. See below.
- **The libraries** (foundling, midihelpers, seqlib, parameters, mymenu, saveloadlib, and the
  uClock fork) have `develop` branches. Everything from this week is there, untested on hardware.
- **Penfield v0.9.0** is waiting for your hardware test on `release/v0.9.0`.

---

## Part 1: examples still to write

Each one is a single `main.cpp` that does one thing well. Each library feature should appear in
at least one of them.

| # | Name | Shows | Libraries | Hardware |
|---|---|---|---|---|
| 07 | modulation | The parameters library on its own: your own parameters, inputs (LFOs, random, knobs), slot modes, sum and multiply, sample and hold, ranges, and the menus for all of it | parameters, mymenu, midihelpers | Optional pot |
| 08 | midi_in | Following MIDI clock and transport from a DAW, and notes coming in, quantised to the key and sent back out | midihelpers | None |
| 09 | songs | The Arranger with several sections: building a song, looping a section, the Arrange pages | midihelpers, mymenu | None |
| 10 | saving | saveloadlib in depth: your own class's settings, projects and scenes (scopes), loading part of a file | saveloadlib, mymenu | None |
| 11 | cv | CV in as clock and modulation, and gates and CV out through a DAC | parameters, midihelpers | CV board |
| 12 | menus | Writing your own menu items and pages, QuickJump, the hint bar, the remote viewer | mymenu | Screen |
| 13 | controller | A MIDI controller (Beatstep or APC40) driving parameters, with MIDI learn | parameters, midihelpers | Controller |

Not yet covered by any of these: the uClock software timer (only behind the scenes in 06), and
the chord maths on its own (there's a midihelpers example for that, `conductor_progression`).

**You:** Is this the right list and order? 08 and 09 need no hardware, so they're quickest to
check. 11 could wait for your CV boards, so it shows them off.

---

## Part 2: what could move from Penfield into libraries

A browser or desktop Penfield is much easier if the parts that aren't about the Teensy live in
libraries: then the port is mostly a new "board" file. Megalidian, Microlidian and Compulidian
could use them too, instead of each having its own version.

Already moved: the clock and Conductor, chords and scales, the chord player, note tracking,
quantising, sequencers and their outputs, parameters and CV outputs, the menus, saving, and the
remote viewer.

Still in Penfield, roughly from easiest to hardest:

### The Arduino stand-in (desktop sim shim)
- **What:** the fake Arduino core that lets the firmware run as a program. Penfield and
  kipple-examples each have a copy, and they've drifted apart.
- **Becomes:** **kipple-replicant**, as you named it. One copy, for Windows, Linux, macOS and
  the browser, with the input hooks from kipple-examples and the `stdint.h` trick and Windows
  MIDI from Penfield.
- **Effort:** small. **This comes first:** everything else in this part is tested with it.

### The debug console
- **What:** `debug_console.h`, the serial commands (`help`, `tempo 133`, the per-behaviour
  commands).
- **Becomes:** a small command registry in foundling or mymenu. Each library could then add
  its own commands, and the browser page can have a console box.
- **Effort:** small. The command table and parser move; Penfield's commands stay in Penfield.

### MIDI outputs
- **What:** `midi_out_wrapper.h`: the outputs that notes are sent to (PC USB, DIN serial ports,
  USB host devices, loop tracks, behaviours).
- **Becomes:** the general part (an output with a name, held notes and history) in midihelpers;
  the Teensy ones (`USBHost_t36`, `Serial1`–`8`) stay in Penfield as small adapters. The browser
  gets Web MIDI adapters.
- **Effort:** medium. The base class includes `USBHost_t36.h` and `SdFat.h`, which have to come
  out of it first.

### The MIDI matrix
- **What:** `midi_mapper_matrix_manager.h` and its friends, about 3,600 lines: which sources go to
  which outputs, each connection's channel, transpose and quantise, and moving held notes when
  the key changes.
- **Becomes:** a routing library. Sources and outputs register by name; the matrix doesn't need
  to know what's behind them. seqlib's outputs, Microlidian and the browser could all use it.
  The held-note moving would replace this week's simpler version in seqlib.
- **Effort:** large. It's tied to device behaviours and `Drums.h`, and needs the MIDI outputs
  moved first.

### Device behaviours
- **What:** `behaviour_base.h` and `behaviour_manager.h`: the common shape of everything
  Penfield talks to (clock hooks, notes in and out, parameters, settings, menus), and about 45
  behaviours built on it.
- **Becomes:** three pieces:
  - **The base and the manager**, in a library, with the USB and serial details as adapters.
  - **Virtual behaviours** (Euclidean, Turing machine, FlexiArp, Progression, arpeggiator,
    looper) in the same library: they need no hardware, so they work in the browser as they are.
  - **Device behaviours** (Beatstep, Neutron, Bitbox, TD-3 and so on) in a separate
    device library, so anyone with one of those devices can use them.
- **Effort:** largest. One behaviour at a time, after the matrix.

### CV and gates
- **What:** CV outputs are already in parameters. Gate outputs and the gate behaviours are in
  Penfield, with the MCP23S17 port expander.
- **Becomes:** a gates library next to the CV code, with your boards as ready-made setups.
- **Effort:** medium. Worth doing alongside your CV and gate boards, so they come with code.

### Staying in Penfield for now
- **The session layer** (lanes, clips, scenes, locks, mutes): still being designed in
  `docs/rescue/`. Once it settles, it could become a library with the APC40 as one controller
  adapter.
- **Projects and the file browser** (`storage.cpp`, `project_index`, `file_manager`): could
  join saveloadlib later.

### Rules for every move
- Existing APIs keep working for Microlidian and Compulidian; anything new is opt-in.
- One move at a time, with Penfield tried on the hardware after each.
- Penfield keeps a thin wrapper where its code expects the old names, until it's updated.

**You:**
- Several small libraries, or one bigger "kipple-core" for the console, MIDI outputs, matrix
  and behaviours?
- Which device behaviours are worth making public?

---

## Part 3: Penfield in a browser and on desktops

Two ways to get there:

- **A. Port Penfield whole.** Build the existing desktop sim for the browser, then add Web MIDI,
  saving and steady timing. That's steps 1–4 of `web-version.md`. Quick to start, but every
  Teensy-only part needs its own stand-in.
- **B. Build up from libraries.** As Part 2 moves pieces out, Penfield becomes a board file plus
  a list of behaviours. The browser, desktop and Megalidian builds are other board files.

**The suggestion:** both, in this order. A's first steps give a working browser Penfield soon,
and show which stand-ins hurt most. Those are the parts to move first in B.

1. **kipple-replicant**: one stand-in for both projects.
2. **Penfield's desktop env in the browser** (web-version step 1): screen, buttons and keys, no
   MIDI.
3. **Web MIDI in and out, and the console** (step 2), using the debug console move from Part 2.
4. **Saving that lasts** (step 3): browser storage, and download or upload the SD card as a zip.
5. **Steady timing** (step 4): the firmware in a Web Worker, notes sent with Web MIDI timestamps.
6. **Desktop programs**: kipple-replicant with a MIDI library (RtMidi) for Windows, Linux and
   macOS, so the same build runs natively with better timing than a browser.
7. **MIDI outputs and the matrix into libraries**: the browser stops needing fake USB host and
   serial ports, and routes straight to Web MIDI ports.
8. **Devices through Web MIDI ports** (step 5): the APC40 first, matched by port name.
9. **Behaviours into libraries**, one at a time; Megalidian starts using them.

Steps 2–5 can happen while Penfield's session work carries on, because they don't change
Penfield's own code much.

**You:**
- A and B as above, or one of them only?
- After the browser, is a desktop program (step 6) worth it for you, or is the browser enough?

---

## Possibility: developing uLink and uMODULAR modules here

Not started; noted for later. [uLink](https://github.com/doctea/uLink) is the I²C protocol
between a uMODULAR brain and its modules (midilab's project; your fork has the CV and gate work).

- **Everything simulated, in the browser.** uLink's core is plain C99 and already has a
  simulated bus (`hal/posix_sim`: collisions, flash, reboots, stalls, the SYNC wire, faults). It
  should build with Emscripten almost as it is. One page could run a brain and several modules,
  with their buttons, LEDs and CV drawn on it, fault switches, and a log of the bus. A `Wire`
  stand-in in kipple-replicant would let the Arduino and uCtrl sketches run unchanged.
- **A real bus, through a Pico bridge.** A small Pico firmware does bus transfers for the page
  (Web Serial, so Chrome and Edge). The page as the brain fits well: uLink's brain needs only
  one `xfer()`. The Pico handles the third wire itself: it reads events when IRQ goes low, and
  makes the SYNC pulses (2 µs or longer, too tight for a browser) from ticks the page sends
  ahead. Flashing modules from a web page would come with it.
- **The page as a module on a real brain:** not worth planning. A module must answer within
  the brain's timeout, and a USB round trip per request is too close to it.

If it goes ahead: the simulation first, then a brain (Penfield or Megalidian) driving simulated
modules, then the bridge. Fixes for Emscripten could go upstream, as with uClock.

---

## Possibility: choosing the parts from a setup or config file

Not started; the details are in [configurable-builds.md](configurable-builds.md). Someone builds
a version with only the parts they want, without editing Penfield-sized setup code.

- **Level 1, choose when building:** a short builder setup (or a YAML file turned into one).
  Comes mostly free with the library moves in Part 2.
- **Level 2, a config file read at start-up:** factories for each part, links by name, menus
  built from the config. Changing it means a restart, which is near-instant in the browser and
  on desktops.
- **Level 3, changing parts while it plays:** a lifecycle for everything; probably never needed.

---

## Not planned yet

- A clickable APC40 on the page.
- Penfield's sounds in the browser, beyond the small demo synth.
- Phone layouts for the full Penfield menus.
