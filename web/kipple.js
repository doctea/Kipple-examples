// The page around an example compiled with web/build.sh: screen, controls, sound and MIDI.

'use strict';

const EXAMPLES = {
	'01_chords': {
		title: '01 chords',
		description: 'A chord progression, I–V–vi–IV in C major, with the bass note on its own channel. midihelpers builds the chords and picks the inversions.',
		bass_channel: 2,
	},
	'02_drums': {
		title: '02 drums',
		description: 'Euclidean drum patterns from seqlib, mutating every phrase.',
	},
	'03_modulated_drums': {
		title: '03 modulated drums',
		description: 'The drums again, with a slow LFO and the pot both connected to the overall density through the parameters library. The pot is centred: down to silence, up to busy.',
		pot: true,
		pot_start: 512,
	},
	'04_menu': {
		title: '04 menu',
		description: 'The chords, with a mymenu screen to change tempo, key and scale. Push to edit a control, turn to change it, Back to finish.',
		screen: true,
		bass_channel: 2,
	},
	'05_everything': {
		title: '05 everything',
		description: 'Modulated drums with a menu, and settings you can save and load (in the browser they only last until you reload).',
		screen: true,
		pot: true,
	},
	'06_sequencers': {
		title: '06 sequencers',
		description: 'All of seqlib, with knobs. Rhythm knobs set the drum densities, swing, the arps and mutation; Harmony knobs move the key, scale and chords, and everything follows. The Arrange pages edit the progression. Turn from the page title to look through the pages.',
		screen: true,
		bass_channel: 3,
	},
	'07_modulation': {
		title: '07 modulation',
		description: 'The parameters library on its own: a melody whose pitch, velocity, note length and density are moved by an LFO, a random source and two knobs. Each parameter has a page with its three slots: change the source, amount, mode, sample & hold or multiply there and hear what it does. Knob A thins the notes out; Knob B sets how much the LFO changes the note length. To learn a knob into a slot, select the slot\'s L, push, then turn the knob (and turn the slot\'s amount up).',
		screen: true,
	},
};

const MAX_DELAY_MS = 100;    // never schedule further ahead than this (the clock runs 30 ms ahead)
const DRUM_CHANNEL = 9;      // MIDI channel 10

// Where the examples' source lives (the branch the page is built from).
const SOURCE_URL = 'https://github.com/doctea/Kipple-examples/blob/main/examples/';

const params = new URLSearchParams(location.search);
let name = params.get('example');
if (!EXAMPLES[name])
	name = '04_menu';
const example = EXAMPLES[name];

let kipple = null;           // the Emscripten module, once loaded
let output = null;           // a Web MIDI output, or null for the built-in synth

// ─── page setup ──────────────────────────────────────────────────────────────

const $ = (id) => document.getElementById(id);

for (const [key, info] of Object.entries(EXAMPLES)) {
	const link = document.createElement('a');
	link.href = '?example=' + key;
	link.textContent = info.title;
	if (key === name)
		link.className = 'current';
	$('examples').append(link);
}
$('title').textContent = example.title;
$('description').textContent = example.description;
$('screen').hidden = !example.screen;
$('controls').hidden = !example.screen;
$('keys').hidden = !example.screen;
$('no-screen').hidden = !!example.screen;
$('pot-box').hidden = !example.pot;
$('source-link').href = SOURCE_URL + name + '/main.cpp';

// The build copies each example's main.cpp next to the page, so this shows exactly what's running.
$('source-box').addEventListener('toggle', async () => {
	if (!$('source-box').open || $('source').dataset.loaded)
		return;
	try {
		const response = await fetch('src/' + name + '.cpp');
		if (!response.ok)
			throw new Error(response.status);
		$('source').textContent = await response.text();
		$('source').dataset.loaded = '1';
	}
	catch (error) {
		$('source').textContent = "Couldn't load the source.";
	}
});

// ─── notes log ───────────────────────────────────────────────────────────────

const NOTE_NAMES = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];
const log_lines = [];

function log_note(channel, note, velocity) {
	const label = NOTE_NAMES[note % 12] + (Math.floor(note / 12) - 1);
	log_lines.unshift(`ch${String(channel + 1).padEnd(3)} ${label.padEnd(4)} vel ${velocity}`);
	log_lines.length = Math.min(log_lines.length, 14);
}

setInterval(() => { $('log').textContent = log_lines.join('\n'); }, 100);

// ─── built-in synth ──────────────────────────────────────────────────────────

let audio = null;
let master = null;         // everything goes through a compressor, so busy passages don't clip
let noise = null;
const voices = new Map();    // "channel:note" -> { osc, gain }

function start_audio() {
	if (audio)
		return;
	audio = new AudioContext();
	master = audio.createDynamicsCompressor();
	master.connect(audio.destination);
	noise = audio.createBuffer(1, audio.sampleRate, audio.sampleRate);
	const samples = noise.getChannelData(0);
	for (let i = 0; i < samples.length; i++)
		samples[i] = Math.random() * 2 - 1;
}

function envelope(gain, when, level, decay) {
	gain.gain.setValueAtTime(0.0001, when);
	gain.gain.exponentialRampToValueAtTime(level, when + 0.003);
	gain.gain.exponentialRampToValueAtTime(0.0001, when + decay);
}

function play_noise(when, level, decay, filter_type, frequency) {
	const source = audio.createBufferSource();
	source.buffer = noise;
	const filter = audio.createBiquadFilter();
	filter.type = filter_type;
	filter.frequency.value = frequency;
	const gain = audio.createGain();
	envelope(gain, when, level, decay);
	source.connect(filter).connect(gain).connect(master);
	source.start(when);
	source.stop(when + decay + 0.05);
}

function play_tone(when, level, decay, from_hz, to_hz) {
	const osc = audio.createOscillator();
	osc.frequency.setValueAtTime(from_hz, when);
	osc.frequency.exponentialRampToValueAtTime(to_hz, when + decay);
	const gain = audio.createGain();
	envelope(gain, when, level, decay);
	osc.connect(gain).connect(master);
	osc.start(when);
	osc.stop(when + decay + 0.05);
}

// General MIDI drum notes, roughly.
function play_drum(note, velocity, when) {
	const level = 0.15 + 0.5 * velocity / 127;
	if (note === 35 || note === 36)
		play_tone(when, level, 0.25, 150, 40);
	else if (note === 38 || note === 40) {
		play_noise(when, level * 0.6, 0.15, 'bandpass', 1800);
		play_tone(when, level * 0.4, 0.1, 220, 160);
	}
	else if (note === 39)
		play_noise(when, level * 0.7, 0.12, 'bandpass', 1200);
	else if (note === 42 || note === 44)
		play_noise(when, level * 0.35, 0.05, 'highpass', 7000);
	else if (note === 46)
		play_noise(when, level * 0.35, 0.3, 'highpass', 7000);
	else if (note === 49 || note === 57 || note === 51 || note === 59)
		play_noise(when, level * 0.3, 0.8, 'highpass', 5000);
	else if (note >= 41 && note <= 50)
		play_tone(when, level * 0.7, 0.2, 60 + (note - 41) * 18, 50 + (note - 41) * 12);
	else
		play_noise(when, level * 0.3, 0.03, 'bandpass', 300 + note * 40);
}

function synth_note_on(channel, note, velocity, when) {
	if (channel === DRUM_CHANNEL) {
		play_drum(note, velocity, when);
		return;
	}
	synth_note_off(channel, note, when);
	const osc = audio.createOscillator();
	osc.type = 'triangle';
	if (channel + 1 === example.bass_channel)
		osc.type = 'sawtooth';
	osc.frequency.value = 440 * Math.pow(2, (note - 69) / 12);
	const filter = audio.createBiquadFilter();
	filter.type = 'lowpass';
	filter.frequency.value = 2200;
	const gain = audio.createGain();
	const level = 0.04 + 0.08 * velocity / 127;
	gain.gain.setValueAtTime(0.0001, when);
	gain.gain.exponentialRampToValueAtTime(level, when + 0.01);
	gain.gain.exponentialRampToValueAtTime(level * 0.6, when + 0.4);
	osc.connect(filter).connect(gain).connect(master);
	osc.start(when);
	voices.set(channel + ':' + note, { osc, gain });
}

function synth_note_off(channel, note, when) {
	const key = channel + ':' + note;
	const voice = voices.get(key);
	if (!voice)
		return;
	voices.delete(key);
	voice.gain.gain.cancelScheduledValues(when);
	voice.gain.gain.setTargetAtTime(0.0001, when, 0.06);
	voice.osc.stop(when + 0.4);
}

// ─── MIDI from the example ───────────────────────────────────────────────────

// due_in_ms: how long from now the example wants this to sound (it runs a little ahead).
function on_midi(status, data1, data2, due_in_ms) {
	const delay_ms = Math.min(Math.max(due_in_ms, 0), MAX_DELAY_MS);
	const type = status & 0xF0;
	const channel = status & 0x0F;
	const is_note_on = type === 0x90 && data2 > 0;
	if (is_note_on)
		log_note(channel, data1, data2);

	if (output) {
		output.send([status, data1, data2], performance.now() + delay_ms);
		return;
	}
	if (!audio || audio.state !== 'running')
		return;
	const when = audio.currentTime + delay_ms / 1000;
	if (is_note_on)
		synth_note_on(channel, data1, data2, when);
	else if (type === 0x80 || type === 0x90)
		synth_note_off(channel, data1, when);
	else if (type === 0xB0 && (data1 === 123 || data1 === 120))    // All Notes Off / All Sound Off
		synth_channel_off(channel, when);
}

function synth_channel_off(channel, when) {
	for (const key of [...voices.keys()]) {
		const [voice_channel, note] = key.split(':').map(Number);
		if (voice_channel === channel)
			synth_note_off(voice_channel, note, when);
	}
}

// ─── Web MIDI outputs ────────────────────────────────────────────────────────

$('midi').addEventListener('click', async () => {
	if (!navigator.requestMIDIAccess) {
		alert('This browser has no Web MIDI. Try Chrome, Edge or Firefox.');
		return;
	}
	try {
		const access = await navigator.requestMIDIAccess();
		const select = $('output');
		for (const port of access.outputs.values()) {
			const option = document.createElement('option');
			option.value = port.id;
			option.textContent = port.name;
			option.port = port;
			select.append(option);
		}
		if (access.outputs.size === 0)
			alert('No MIDI outputs found.');
		$('midi').hidden = true;
	}
	catch (error) {
		alert('MIDI access was refused: ' + error.message);
	}
});

$('output').addEventListener('change', (event) => {
	const option = event.target.selectedOptions[0];
	all_notes_off();
	output = option.port || null;
});

function all_notes_off() {
	for (const key of [...voices.keys()]) {
		const [channel, note] = key.split(':').map(Number);
		synth_note_off(channel, note, audio.currentTime);
	}
	if (output) {
		for (let channel = 0; channel < 16; channel++)
			output.send([0xB0 | channel, 123, 0]);
	}
}

// ─── controls ────────────────────────────────────────────────────────────────

function turn(clicks) {
	if (kipple)
		kipple._kipple_turn(clicks);
}

// The example only looks at its buttons between animation frames, so a press shorter than a
// frame could be missed: every press lasts at least this long.
const MIN_PRESS_MS = 60;
const pressed_at = [0, 0, 0];
const release_timers = [null, null, null];

function press(which, down) {
	if (!kipple)
		return;
	clearTimeout(release_timers[which]);
	if (down) {
		pressed_at[which] = performance.now();
		kipple._kipple_button(which, 1);
		return;
	}
	const wait = MIN_PRESS_MS - (performance.now() - pressed_at[which]);
	if (wait <= 0) {
		kipple._kipple_button(which, 0);
		return;
	}
	release_timers[which] = setTimeout(() => kipple._kipple_button(which, 0), wait);
}

function hold(button_id, which) {
	const button = $(button_id);
	const set = (down) => {
		button.classList.toggle('down', down);
		press(which, down);
	};
	button.addEventListener('pointerdown', (event) => {
		event.preventDefault();     // don't take keyboard focus, or Enter would press this button too
		button.setPointerCapture(event.pointerId);
		set(true);
	});
	button.addEventListener('pointerup', () => set(false));
	button.addEventListener('pointercancel', () => set(false));
}

// The turn buttons repeat while held, like holding a key (and like the remote viewer).
const REPEAT_DELAY_MS = 350;
const REPEAT_EVERY_MS = 90;
for (const [button_id, clicks] of [['left', -1], ['right', 1]]) {
	const button = $(button_id);
	let delay_timer = null;
	let repeat_timer = null;
	const stop = () => {
		clearTimeout(delay_timer);
		clearInterval(repeat_timer);
		button.classList.remove('down');
	};
	button.addEventListener('pointerdown', (event) => {
		event.preventDefault();     // no focus, as above
		button.setPointerCapture(event.pointerId);
		button.classList.add('down');
		turn(clicks);
		delay_timer = setTimeout(() => { repeat_timer = setInterval(() => turn(clicks), REPEAT_EVERY_MS); }, REPEAT_DELAY_MS);
	});
	button.addEventListener('pointerup', stop);
	button.addEventListener('pointercancel', stop);
}
hold('push', 0);
hold('back', 1);
hold('select', 2);

// the remote viewer's keys: Enter or b push, Backspace or a back, n select
const KEY_BUTTONS = { Enter: 0, b: 0, Backspace: 1, Escape: 1, a: 1, n: 2 };
const held_keys = new Set();

document.addEventListener('keydown', (event) => {
	if (!example.screen || event.target.tagName === 'SELECT' || event.target.tagName === 'INPUT')
		return;
	if (event.key === 'ArrowRight' || event.key === 'ArrowUp' || event.key === 'f')
		turn(1);
	else if (event.key === 'ArrowLeft' || event.key === 'ArrowDown' || event.key === 'd')
		turn(-1);
	else if (event.key in KEY_BUTTONS && !held_keys.has(event.key)) {
		held_keys.add(event.key);
		press(KEY_BUTTONS[event.key], true);
	}
	else if (!event.repeat && run_action_for_key(event.key)) {
		// done
	}
	else
		return;
	event.preventDefault();
});

function run_action_for_key(key) {
	for (const [label, action_key] of Object.entries(ACTION_KEYS)) {
		if (action_key === key && action_index_by_label.has(label)) {
			kipple._kipple_action(action_index_by_label.get(label));
			return true;
		}
	}
	return false;
}

document.addEventListener('keyup', (event) => {
	if (!held_keys.delete(event.key))
		return;
	press(KEY_BUTTONS[event.key], false);
});

let wheel_total = 0;
$('screen').addEventListener('wheel', (event) => {
	event.preventDefault();
	wheel_total += event.deltaY;
	while (Math.abs(wheel_total) >= 60) {
		const clicks = Math.sign(wheel_total);
		turn(clicks);
		wheel_total -= clicks * 60;
	}
}, { passive: false });

$('pot').addEventListener('input', (event) => {
	$('pot-value').textContent = event.target.value;
	if (kipple)
		kipple._kipple_pot(Number(event.target.value));
});

$('start').addEventListener('click', () => {
	$('start').hidden = true;
	try {
		start_audio();
		audio.resume();
	}
	catch (error) {
		$('description').textContent += ' (No sound: this browser has no Web Audio.)';
	}
	if (example.screen)
		$('screen').focus();
});

// ─── screen ──────────────────────────────────────────────────────────────────

const canvas = $('screen');
const context = canvas.getContext('2d');
let image = null;

function draw() {
	requestAnimationFrame(draw);
	if (!kipple || !example.screen)
		return;
	const pointer = kipple._kipple_framebuffer();
	if (!pointer)
		return;
	const width = kipple._kipple_width();
	const height = kipple._kipple_height();
	if (canvas.width !== width || canvas.height !== height || !image) {
		canvas.width = width;
		canvas.height = height;
		canvas.style.aspectRatio = width + ' / ' + height;
		image = context.createImageData(width, height);
	}
	const pixels = kipple.HEAPU16.subarray(pointer >> 1, (pointer >> 1) + width * height);
	const rgba = image.data;
	for (let i = 0, j = 0; i < pixels.length; i++, j += 4) {
		const c = pixels[i];
		rgba[j] = ((c >> 11) & 31) * 255 / 31;
		rgba[j + 1] = ((c >> 5) & 63) * 255 / 63;
		rgba[j + 2] = (c & 31) * 255 / 31;
		rgba[j + 3] = 255;
	}
	context.putImageData(image, 0, 0);
}

// ─── the example's knobs and buttons ────────────────────────────────────────
// The example declares these (desktop_add_knob(), desktop_add_action()); the page just draws them.

const KNOB_SWEEP = 270;          // degrees from fully left to fully right
const DRAG_FULL_RANGE_PX = 180;  // dragging this far covers the whole range

function arc_point(angle_degrees, radius) {
	const radians = (angle_degrees - 90) * Math.PI / 180;
	return [32 + radius * Math.cos(radians), 32 + radius * Math.sin(radians)];
}

function arc_path(from_degrees, to_degrees, radius) {
	const [x1, y1] = arc_point(from_degrees, radius);
	const [x2, y2] = arc_point(to_degrees, radius);
	const large = to_degrees - from_degrees > 180 ? 1 : 0;
	return `M ${x1} ${y1} A ${radius} ${radius} 0 ${large} 1 ${x2} ${y2}`;
}

function make_knob(index, label, initial) {
	const element = document.createElement('div');
	element.className = 'knob';
	element.innerHTML = `
		<svg viewBox="0 0 64 64" aria-hidden="true">
			<path class="track" fill="none" stroke="#3a3e45" stroke-width="6" stroke-linecap="round"/>
			<path class="level" fill="none" stroke="var(--accent)" stroke-width="6" stroke-linecap="round"/>
			<circle cx="32" cy="32" r="19" fill="#2f3339"/>
			<line class="pointer" x1="32" y1="32" x2="32" y2="16" stroke="var(--text)" stroke-width="3" stroke-linecap="round"/>
		</svg>
		<div class="name"></div>
		<div class="value"></div>`;
	element.querySelector('.name').textContent = label;
	element.querySelector('.track').setAttribute('d', arc_path(-KNOB_SWEEP / 2, KNOB_SWEEP / 2, 26));
	element.title = label + ' (drag up/down, scroll, double-click to reset)';

	let value = initial;
	const show = () => {
		const angle = -KNOB_SWEEP / 2 + value * KNOB_SWEEP;
		const level = element.querySelector('.level');
		if (value > 0.001)
			level.setAttribute('d', arc_path(-KNOB_SWEEP / 2, angle, 26));
		else
			level.setAttribute('d', '');
		element.querySelector('.pointer').setAttribute('transform', `rotate(${angle} 32 32)`);
		element.querySelector('.value').textContent = Math.round(value * 100) + '%';
	};
	const set = (new_value) => {
		value = Math.min(Math.max(new_value, 0), 1);
		show();
		kipple._kipple_knob(index, value);
	};

	let drag_start_y = 0;
	let drag_start_value = 0;
	let dragging = false;
	element.addEventListener('pointerup', () => { dragging = false; });
	element.addEventListener('pointercancel', () => { dragging = false; });
	element.addEventListener('pointerdown', (event) => {
		event.preventDefault();
		dragging = true;
		element.setPointerCapture(event.pointerId);
		drag_start_y = event.clientY;
		drag_start_value = value;
	});
	element.addEventListener('pointermove', (event) => {
		if (!element.hasPointerCapture(event.pointerId))
			return;
		set(drag_start_value + (drag_start_y - event.clientY) / DRAG_FULL_RANGE_PX);
	});
	element.addEventListener('wheel', (event) => {
		event.preventDefault();
		set(value - Math.sign(event.deltaY) * 0.02);
	}, { passive: false });
	element.addEventListener('dblclick', () => set(initial));
	// Follow the example's knob position: a loaded patch moves it.
	element.refresh = () => {
		if (dragging)
			return;
		value = kipple._kipple_knob_position(index);
		show();
	};
	show();
	return element;
}

const knob_elements = [];

const OPEN_BANK_KEY = 'kipple-open-bank-' + name;

// Show one bank (or none, folded away) and remember which.
function open_bank(bank_name) {
	for (const tab of $('bank-tabs').children)
		tab.classList.toggle('open', tab.dataset.bank === bank_name);
	for (const bank of $('banks').children)
		bank.hidden = bank.dataset.bank !== bank_name;
	try {
		localStorage.setItem(OPEN_BANK_KEY, bank_name);
	} catch (error) {
		// no storage here: it just won't be remembered
	}
	update_drawer_space();
}

// On a phone the knobs are a drawer over the bottom of the page: leave room for it.
function update_drawer_space() {
	const height = $('knob-section').getBoundingClientRect().height;
	document.body.style.setProperty('--drawer-height', Math.ceil(height) + 'px');
}

function build_knobs() {
	if (!kipple._kipple_knob_count)
		return;
	const count = kipple._kipple_knob_count();
	if (count === 0)
		return;
	const banks = new Map();
	for (let i = 0; i < count; i++) {
		const bank_name = kipple.UTF8ToString(kipple._kipple_knob_bank(i));
		if (!banks.has(bank_name)) {
			const bank = document.createElement('div');
			bank.className = 'knobs';
			bank.dataset.bank = bank_name;
			$('banks').append(bank);
			banks.set(bank_name, bank);

			const tab = document.createElement('button');
			tab.textContent = bank_name;
			tab.dataset.bank = bank_name;
			tab.addEventListener('pointerdown', (event) => event.preventDefault());    // no focus
			tab.addEventListener('click', () => {
				// the open tab folds the knobs away; another tab opens its bank
				if (tab.classList.contains('open'))
					open_bank('');
				else
					open_bank(bank_name);
			});
			$('bank-tabs').append(tab);
		}
		const label = kipple.UTF8ToString(kipple._kipple_knob_label(i));
		const knob = make_knob(i, label, kipple._kipple_knob_initial(i));
		knob_elements.push(knob);
		banks.get(bank_name).append(knob);
	}
	$('knob-section').hidden = false;
	document.body.classList.add('has-drawer');

	let start_bank = banks.keys().next().value;
	try {
		const saved = localStorage.getItem(OPEN_BANK_KEY);
		if (saved !== null && (saved === '' || banks.has(saved)))
			start_bank = saved;
	} catch (error) {
		// no storage: open the first bank
	}
	open_bank(start_bank);
	window.addEventListener('resize', update_drawer_space);
}

// keys for actions, by the label the example gives them
const ACTION_KEYS = { 'Tap tempo': 't' };
const action_index_by_label = new Map();

function build_transport() {
	if (!kipple._kipple_action_count)
		return;
	const count = kipple._kipple_action_count();
	for (let i = 0; i < count; i++) {
		const label = kipple.UTF8ToString(kipple._kipple_action_label(i));
		const button = document.createElement('button');
		button.textContent = label;
		if (label in ACTION_KEYS)
			button.title = 'Key: ' + ACTION_KEYS[label];
		// on press, not release, so a tap lands when the finger does
		button.addEventListener('pointerdown', (event) => {
			event.preventDefault();      // no focus
			kipple._kipple_action(i);
		});
		button.addEventListener('click', (event) => {
			if (event.detail === 0)      // from the keyboard (Enter or Space)
				kipple._kipple_action(i);
		});
		$('transport').append(button);
		action_index_by_label.set(label, i);
	}
	$('transport').hidden = count === 0;
}

function refresh_knobs() {
	for (const knob of knob_elements)
		knob.refresh();
}

// ─── patches: save, load, download, upload ───────────────────────────────────
// The example saves its patch to a file in the browser's memory (lost on reload). Save also
// keeps a copy in this browser's storage, for Load next time; Download and Upload move it as
// a .txt file.

const PATCH_STORAGE_KEY = 'kipple-patch-' + name;

function patch_status(text) {
	$('patch-status').textContent = text;
}

function read_patch_file() {
	const path = kipple.UTF8ToString(kipple._kipple_patch_file());
	try {
		return kipple.FS.readFile(path, { encoding: 'utf8' });
	} catch (error) {
		return null;
	}
}

function load_patch_text(text) {
	const path = kipple.UTF8ToString(kipple._kipple_patch_file());
	kipple.FS.writeFile(path, text);
	const ok = kipple._kipple_patch_load();
	refresh_knobs();
	return ok;
}

function save_patch() {
	if (!kipple._kipple_patch_save()) {
		patch_status('Save failed');
		return null;
	}
	const text = read_patch_file();
	try {
		localStorage.setItem(PATCH_STORAGE_KEY, text);
		patch_status('Saved in this browser');
	} catch (error) {
		patch_status('Saved (this browser won\'t keep it: use Download)');
	}
	return text;
}

function load_saved_patch() {
	let text = null;
	try {
		text = localStorage.getItem(PATCH_STORAGE_KEY);
	} catch (error) {
		text = null;
	}
	if (!text) {
		patch_status('Nothing saved yet');
		return;
	}
	if (load_patch_text(text))
		patch_status('Loaded');
	else
		patch_status('Load failed');
}

function download_patch() {
	const text = save_patch();
	if (text === null)
		return;
	const link = document.createElement('a');
	link.href = URL.createObjectURL(new Blob([text], { type: 'text/plain' }));
	link.download = 'kipple-' + name + '-patch.txt';
	link.click();
	setTimeout(() => URL.revokeObjectURL(link.href), 1000);
}

async function upload_patch(file) {
	const text = await file.text();
	if (load_patch_text(text))
		patch_status('Loaded ' + file.name);
	else
		patch_status('Couldn\'t load ' + file.name);
}

function build_patch() {
	if (!kipple._kipple_patch_file)
		return;
	if (kipple.UTF8ToString(kipple._kipple_patch_file()) === '')
		return;
	const buttons = [
		['Save', save_patch],
		['Load', load_saved_patch],
		['Download', download_patch],
		['Upload', () => $('patch-upload').click()],
	];
	for (const [label, action] of buttons) {
		const button = document.createElement('button');
		button.textContent = label;
		button.addEventListener('pointerdown', (event) => event.preventDefault());    // no focus
		button.addEventListener('click', action);
		$('patch-buttons').append(button);
	}
	$('patch-upload').addEventListener('change', (event) => {
		const file = event.target.files[0];
		event.target.value = '';
		if (file)
			upload_patch(file);
	});
	$('patch-box').hidden = false;
	setInterval(refresh_knobs, 500);    // the screen's Storage page can load a patch too
}

// ─── load the example ────────────────────────────────────────────────────────

const script = document.createElement('script');
script.src = name + '.js';
script.onload = async () => {
	kipple = await createKipple({
		onMidi: on_midi,
		print: (text) => console.log(text),
		printErr: (text) => console.warn(text),
	});
	build_knobs();
	build_transport();
	build_patch();
	if (example.pot) {
		const start = example.pot_start || 0;
		$('pot').value = start;
		$('pot-value').textContent = start;
		kipple._kipple_pot(start);
	}
	requestAnimationFrame(draw);
};
script.onerror = () => {
	$('description').textContent = `Couldn't load ${name}.js. Build it with web/build.sh first.`;
};
document.head.append(script);
