# Configurable builds: choosing the parts without writing setup code

A possibility for later, not started. The idea: someone builds a version of the platform with
only the parts they want (sequencers, outputs, behaviours, pages, controls), from a short setup
or a config file instead of editing Penfield-sized setup code. See the
[roadmap](roadmap.md) for where it fits.

Looked at 27 Dec 2026, against Penfield `release/v0.9.0` and the libraries' `develop` branches.

---

## How things are put together now

- **Feature choice is compile-time.** Penfield's source has 126 different `ENABLE_…` flags.
  Leaving something out means rebuilding.
- **Construction is code.** 51 `registerBehaviour()` calls, plus hand-built sequencers, outputs,
  parameters, menu pages and controls.
- **Parts find each other by pointer.** Objects keep pointers to each other, and lambdas tie
  parameters to variables.
- **Nothing is made to be removed.** Destructors don't unregister anything; the menu can't
  remove a page; the ParameterManager can't remove a parameter or an input.

What already helps: most things have names and live in registries. The ParameterManager finds
parameters and inputs by name, the matrix connects sources and targets by name, outputs have
labels, and saveloadlib saves everything by path.

---

## Three levels

### 1. Choose the parts when building (moderate)

A short setup lists the parts, and only those are built in.

- **Form:** a C++ "builder" setup (a `main.cpp` of 30 lines: `add_euclidian("Drums", 16)`,
  `add_output("Bass", ...)`), or a YAML/JSON file that a PlatformIO script turns into that setup.
- **Work:** each part type gets a standard "create me with these settings" function. Most of
  that comes with moving Penfield's systems into libraries (roadmap Part 2).
- **Memory stays tight:** parts not chosen aren't compiled in, which matters on a Pico.
- The examples are already close to this style.

### 2. A config file read at start-up (medium to large)

The same parts list, read from the SD card when it boots.

- **New:**
  - a factory for each part type (its name, its settings, how to create it);
  - links by name ("this output listens to that sequencer"), resolved after everything exists;
  - menus and controls built from the config.
- **Avoided:** to change the setup you save and restart, so nothing is ever torn down.
- **Two layers:** the config says what exists; the patch file still holds the settings and
  loads after it. saveloadlib's format could hold both, so there's no new parser.
- **Costs:**
  - every part type is compiled in: fine for flash on a Teensy 4.1 or Pico 2;
  - RAM depends on the config, so the firmware should check before building, especially on a
    Pico;
  - board details (pins, which screen) stay compile-time, because screen drivers are chosen
    when building.

### 3. Build and change while it plays (large)

Adding and removing parts without restarting, like a software modular.

- Every part needs a lifecycle. Removing one unregisters it from the ParameterManager, the
  matrix, the clock callbacks, the output processor and saving, takes its menu pages away and
  stops its held notes.
- Changes are made in the main loop and swapped in at a safe moment, because the clock runs
  in an interrupt on the Pico.
- Each of Penfield's 45 or so behaviours would need checking.
- On a Pico, memory gets fragmented as parts come and go.

---

## The suggestion

1. **Level 1 first,** as the builder setup, once the library moves give each part a create
   function.
2. **Then level 2,** as a config file that calls the same builder.
3. **Level 3 probably never.** In the browser and the desktop programs, a restart takes a
   fraction of a second: save the patch, rebuild from the edited config, reload the patch,
   carry on. A config editor next to the screen gets most of the fun of level 3 without its
   lifecycle work. On hardware the same config works with a reboot.

**You:** Mainly for people building their own firmware (level 1), or for changing the setup
without rebuilding (level 2)?
