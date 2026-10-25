/**
 * SCOUT SYNTH STUDIO - CORE APPLICATION LOGIC
 * Manages Web Serial (ESP32 USB), Web MIDI (Logic Pro), Web Audio (Preview),
 * Preset Management (NVS Flash Sync), ADSR Visualizer & 17-Key Keyboard.
 */

// ==========================================================================
// 1. DEFAULT FACTORY PRESETS & DATA STRUCTURE
// ==========================================================================
const NUM_PRESETS = 8;

const FACTORY_PRESETS = [
  // Exact original Scout Synth sounds (Filter Bypassed):
  { slot: 0, name: "Oskitone",       voices: 1, wave: 0, glide: 3, attack: 0, decay: 0, sustain: 100, release: 0, filterEnabled: false, cutoff: 100, resonance: 0, contour: 0, modType: "vibrato", vibDepth: 0, vibSpeed: 30, tremDepth: 0, tremSpeed: 20, glideMode: 0, volume: 50 },
  { slot: 1, name: "Modular Canvas", voices: 4, wave: 0, glide: 0, attack: 2, decay: 0, sustain: 100, release: 1, filterEnabled: false, cutoff: 100, resonance: 0, contour: 0, modType: "vibrato", vibDepth: 50, vibSpeed: 30, tremDepth: 0, tremSpeed: 20, glideMode: 0, volume: 31 },
  { slot: 2, name: "Lead Synth",     voices: 1, wave: 1, glide: 8, attack: 5, decay: 0, sustain: 100, release: 10, filterEnabled: false, cutoff: 100, resonance: 0, contour: 0, modType: "vibrato", vibDepth: 20, vibSpeed: 20, tremDepth: 0, tremSpeed: 0, glideMode: 0, volume: 63 },
  { slot: 3, name: "Oskitone Poly",  voices: 4, wave: 0, glide: 3, attack: 0, decay: 0, sustain: 100, release: 0, filterEnabled: false, cutoff: 100, resonance: 0, contour: 0, modType: "vibrato", vibDepth: 0, vibSpeed: 30, tremDepth: 0, tremSpeed: 20, glideMode: 0, volume: 31 },
  // Additional sound patches (with MG-1 Filter / Chorus):
  { slot: 4, name: "Warm Pad",       voices: 4, wave: 1, glide: 0, attack: 25, decay: 0, sustain: 100, release: 30, filterEnabled: true, cutoff: 65, resonance: 10, contour: 15, modType: "chorus", vibDepth: 35, vibSpeed: 25, tremDepth: 0, tremSpeed: 0, glideMode: 0, volume: 30 },
  { slot: 5, name: "Sine Bass",      voices: 1, wave: 2, glide: 1, attack: 0, decay: 0, sustain: 100, release: 5, filterEnabled: true, cutoff: 80, resonance: 25, contour: 0, modType: "vibrato", vibDepth: 0, vibSpeed: 0, tremDepth: 0, tremSpeed: 0, glideMode: 0, volume: 75 },
  { slot: 6, name: "Theremin",       voices: 1, wave: 2, glide: 18, attack: 10, decay: 0, sustain: 100, release: 8, filterEnabled: true, cutoff: 100, resonance: 30, contour: 0, modType: "vibrato", vibDepth: 45, vibSpeed: 30, tremDepth: 0, tremSpeed: 0, glideMode: 0, volume: 65 },
  { slot: 7, name: "Chiptune FX",    voices: 4, wave: 0, glide: 0, attack: 0, decay: 0, sustain: 100, release: 2, filterEnabled: true, cutoff: 85, resonance: 50, contour: 75, modType: "tremolo", vibDepth: 0, vibSpeed: 0, tremDepth: 60, tremSpeed: 70, glideMode: 0, volume: 35 }
];

let presetBank = JSON.parse(JSON.stringify(FACTORY_PRESETS));
let activeSlotIndex = 0;
let currentOctave = 3;
let bleMidiMode = false;
let isDirty = false;
let activeModType = "vibrato"; // "vibrato" (pitch) or "tremolo" (volume)

// Active Keys tracking
const pressedKeys = new Set();

// ==========================================================================
// 2. SERIAL COMMUNICATION MANAGER (WEB SERIAL API)
// ==========================================================================
class SerialManager {
  constructor() {
    this.port = null;
    this.reader = null;
    this.writer = null;
    this.isConnected = false;
    this.rxBuffer = "";
  }

  async connect() {
    if (!("serial" in navigator)) {
      alert("Web Serial API is not supported in this browser. Please use Google Chrome, Microsoft Edge, or Opera.");
      return;
    }

    try {
      this.port = await navigator.serial.requestPort();
      await this.port.open({ baudRate: 115200 });

      const textEncoder = new TextEncoderStream();
      this.writableStreamClosed = textEncoder.readable.pipeTo(this.port.writable);
      this.writer = textEncoder.writable.getWriter();

      this.isConnected = true;
      updateConnectionUI(true);
      logMessage("Connected to Scout Synth on USB Serial (115200 baud)", "rx");

      // Query state and preset bank
      await this.sendCommand("PING");
      await this.sendCommand("GET_STATE");
      await this.sendCommand("GET_ALL");

      this.readLoop();
    } catch (err) {
      logMessage("Serial connection error: " + err.message, "error");
      updateConnectionUI(false);
    }
  }

  async disconnect() {
    if (this.reader) {
      await this.reader.cancel();
    }
    if (this.writer) {
      await this.writer.close();
    }
    if (this.port) {
      await this.port.close();
    }
    this.isConnected = false;
    updateConnectionUI(false);
    logMessage("Disconnected from Scout Synth", "system");
  }

  async sendCommand(cmd) {
    if (!this.isConnected || !this.writer) return;
    try {
      await this.writer.write(cmd + "\n");
      logMessage("TX: " + cmd, "tx");
    } catch (err) {
      logMessage("Error sending command: " + err.message, "error");
    }
  }

  async readLoop() {
    const textDecoder = new TextDecoderStream();
    this.readableStreamClosed = this.port.readable.pipeTo(textDecoder.writable);
    this.reader = textDecoder.readable.getReader();

    try {
      while (true) {
        const { value, done } = await this.reader.read();
        if (done) break;
        if (value) {
          this.rxBuffer += value;
          let newlineIndex;
          while ((newlineIndex = this.rxBuffer.indexOf("\n")) >= 0) {
            const line = this.rxBuffer.slice(0, newlineIndex).trim();
            this.rxBuffer = this.rxBuffer.slice(newlineIndex + 1);
            if (line.length > 0) {
              this.handleLine(line);
            }
          }
        }
      }
    } catch (err) {
      logMessage("Serial read error / device disconnected: " + err.message, "error");
    } finally {
      this.isConnected = false;
      updateConnectionUI(false);
    }
  }

  handleLine(line) {
    logMessage("RX: " + line, "rx");

    // Events from ESP32
    if (line.startsWith("EV_NOTE_ON ")) {
      const parts = line.split(" ");
      const keyIndex = parseInt(parts[1]);
      const midiNote = parseInt(parts[2]);
      onHardwareNoteOn(keyIndex, midiNote);
    } else if (line.startsWith("EV_NOTE_OFF ")) {
      const parts = line.split(" ");
      const keyIndex = parseInt(parts[1]);
      const midiNote = parseInt(parts[2]);
      onHardwareNoteOff(keyIndex, midiNote);
    } else if (line.startsWith("EV_PRESET ")) {
      const parts = line.split(" ");
      const slot = parseInt(parts[1]);
      if (!isNaN(slot) && slot >= 0 && slot < NUM_PRESETS) {
        selectPresetSlot(slot, false);
      }
    } else if (line.startsWith("EV_OCTAVE ")) {
      const parts = line.split(" ");
      const oct = parseInt(parts[1]);
      if (!isNaN(oct)) {
        setOctave(oct, false);
      }
    } else if (line.startsWith("EV_MIDI_MODE ")) {
      const parts = line.split(" ");
      const mode = (parts[1] === "1");
      setBleMidiMode(mode, false);
    } else if (line.startsWith("STATE:")) {
      try {
        const jsonStr = line.substring(6);
        const state = JSON.parse(jsonStr);
        if (state.active !== undefined) selectPresetSlot(state.active, false);
        if (state.octave !== undefined) setOctave(state.octave, false);
        if (state.midiMode !== undefined) setBleMidiMode(state.midiMode === 1, false);
      } catch (e) {
        console.error("Failed to parse STATE", e);
      }
    } else if (line.startsWith("PRESET:")) {
      // PRESET:<slot>:<json>
      const firstColon = line.indexOf(":");
      const secondColon = line.indexOf(":", firstColon + 1);
      if (secondColon !== -1) {
        const slot = parseInt(line.substring(firstColon + 1, secondColon));
        const jsonStr = line.substring(secondColon + 1);
        try {
          const presetObj = JSON.parse(jsonStr);
          presetBank[slot] = presetObj;
          renderPresetSlots();
          if (slot === activeSlotIndex) {
            loadPresetIntoUI(presetObj);
          }
        } catch (e) {
          console.error("Failed to parse PRESET JSON", e);
        }
      }
    } else if (line.startsWith("OK:SAVE")) {
      markClean();
    }
  }
}

const serial = new SerialManager();

// ==========================================================================
// 3. MIDI MANAGER (WEB MIDI API FOR LOGIC PRO)
// ==========================================================================
class MidiManager {
  constructor() {
    this.midiAccess = null;
    this.selectedOutput = null;
  }

  async init() {
    if (!("requestMIDIAccess" in navigator)) {
      logMessage("Web MIDI API not supported in this browser.", "system");
      return;
    }

    try {
      this.midiAccess = await navigator.requestMIDIAccess({ sysex: false });
      this.updatePorts();
      this.midiAccess.onstatechange = () => this.updatePorts();
      logMessage("Web MIDI initialized. Ready to route notes to Logic Pro.", "system");
    } catch (err) {
      logMessage("Web MIDI access denied: " + err.message, "system");
    }
  }

  updatePorts() {
    const select = document.getElementById("midiOutSelect");
    select.innerHTML = '<option value="">No MIDI Port</option>';

    if (!this.midiAccess) return;

    let hasSelection = false;
    for (const output of this.midiAccess.outputs.values()) {
      const option = document.createElement("option");
      option.value = output.id;
      option.textContent = output.name || `MIDI Port ${output.id}`;
      select.appendChild(option);

      // Auto-select IAC Driver or Mini Synth if found
      if (output.name && (output.name.includes("IAC") || output.name.includes("Logic") || output.name.includes("Mini Synth"))) {
        select.value = output.id;
        this.selectedOutput = output;
        hasSelection = true;
      }
    }

    if (!hasSelection && this.midiAccess.outputs.size > 0) {
      // Pick first port
      const first = this.midiAccess.outputs.values().next().value;
      select.value = first.id;
      this.selectedOutput = first;
    }
  }

  selectPort(portId) {
    if (!this.midiAccess) return;
    this.selectedOutput = this.midiAccess.outputs.get(portId) || null;
    if (this.selectedOutput) {
      logMessage(`MIDI Output set to: ${this.selectedOutput.name}`, "system");
    }
  }

  sendNoteOn(midiNote, velocity = 100) {
    if (!this.selectedOutput) return;
    try {
      // Note On, channel 1 (0x90)
      this.selectedOutput.send([0x90, midiNote, velocity]);
    } catch (e) {
      console.error("MIDI send error", e);
    }
  }

  sendNoteOff(midiNote) {
    if (!this.selectedOutput) return;
    try {
      // Note Off, channel 1 (0x80)
      this.selectedOutput.send([0x80, midiNote, 0]);
    } catch (e) {
      console.error("MIDI send error", e);
    }
  }
}

const midi = new MidiManager();

// ==========================================================================
// 4. WEB AUDIO PREVIEW SYNTH ENGINE (PLAY THROUGH COMPUTER SPEAKERS)
// ==========================================================================
class WebAudioSynth {
  constructor() {
    this.ctx = null;
    this.masterGain = null;
    this.limiter = null;
    this.isEnabled = true;

    // Monophonic state
    this.monoKeyStack = []; // [{ keyIndex, freq }]
    this.monoVoice = null;
    this.monoReleasingVoices = [];
    this.lastMonoFreq = 0;
    this.lastMonoReleaseTime = 0;

    // Polyphonic state (Max 4 voices)
    this.polyVoices = new Map(); // keyIndex -> voice
    this.polyOrder = [];         // [keyIndex] for voice stealing
    this.polyReleasingVoices = [];
  }

  init() {
    if (!this.ctx) {
      const AudioCtx = window.AudioContext || window.webkitAudioContext;
      this.ctx = new AudioCtx();

      // Filter input bus (voices connect here after oscillator, envelope, and modulation)
      this.filterInput = this.ctx.createGain();

      // Realistic MG-1 Resonant Low-Pass Filter (Filtre à la fin)
      this.filterNode = this.ctx.createBiquadFilter();
      this.filterNode.type = "lowpass";

      // Separate paths for Filtered vs Bypassed
      this.filterGain = this.ctx.createGain();
      this.bypassGain = this.ctx.createGain();

      // Signal Chain:
      // filterInput -> filterNode -> filterGain -> masterGain
      // filterInput -> bypassGain -> masterGain
      this.filterInput.connect(this.filterNode);
      this.filterNode.connect(this.filterGain);
      this.filterInput.connect(this.bypassGain);

      // Master Volume (Et après, Master Volume)
      this.masterGain = this.ctx.createGain();
      this.masterGain.gain.setValueAtTime(0.5, this.ctx.currentTime);
      this.filterGain.connect(this.masterGain);
      this.bypassGain.connect(this.masterGain);

      // Fast brickwall peak limiter / compressor to prevent digital clipping
      this.limiter = this.ctx.createDynamicsCompressor();
      this.limiter.threshold.setValueAtTime(-0.5, this.ctx.currentTime); // -0.5 dB
      this.limiter.knee.setValueAtTime(0.0, this.ctx.currentTime);       // Hard knee
      this.limiter.ratio.setValueAtTime(20.0, this.ctx.currentTime);     // 20:1 brickwall limiting
      this.limiter.attack.setValueAtTime(0.001, this.ctx.currentTime);   // 1ms instantaneous attack
      this.limiter.release.setValueAtTime(0.04, this.ctx.currentTime);   // 40ms fast recovery

      this.masterGain.connect(this.limiter);
      this.limiter.connect(this.ctx.destination);

      this.baseCutoffHz = 20000;
      this.contourPct = 0;

      if (typeof presetBank !== "undefined" && presetBank[activeSlotIndex]) {
        this.applyPreset(presetBank[activeSlotIndex]);
      }
    }
    if (this.ctx.state === "suspended") {
      this.ctx.resume();
    }
  }

  applyPreset(p) {
    if (!this.ctx) return;
    const now = this.ctx.currentTime;
    
    // 1. Filter Bypass / On
    const isFilterOn = (p.filterEnabled === true || p.filterEnabled === 1);
    this.filterGain.gain.setTargetAtTime(isFilterOn ? 1.0 : 0.0, now, 0.005);
    this.bypassGain.gain.setTargetAtTime(isFilterOn ? 0.0 : 1.0, now, 0.005);

    // 2. Cutoff frequency (20Hz to 20,000Hz exponential)
    const cutoffPct = p.cutoff !== undefined ? p.cutoff : 100;
    this.baseCutoffHz = 20 * Math.pow(1000, cutoffPct / 100);
    this.filterNode.frequency.cancelScheduledValues(now);
    this.filterNode.frequency.setTargetAtTime(this.baseCutoffHz, now, 0.005);

    // 3. Peak Emphasis (Resonance Q 0.5 to 18.0)
    const resoPct = p.resonance !== undefined ? p.resonance : 0;
    const resoQ = 0.5 + (resoPct / 100) * 17.5;
    this.filterNode.Q.cancelScheduledValues(now);
    this.filterNode.Q.setTargetAtTime(resoQ, now, 0.005);

    // 4. Contour
    this.contourPct = (p.contour !== undefined ? p.contour : 0) / 100;

    // 5. Master volume
    if (p.volume !== undefined) {
      this.masterGain.gain.setTargetAtTime((p.volume / 100) * 0.8, now, 0.005);
    }
  }

  triggerFilterEnvelope(attackTime) {
    const p = presetBank[activeSlotIndex];
    const isFilterOn = (p.filterEnabled === true || p.filterEnabled === 1);
    if (!isFilterOn || !this.filterNode || this.contourPct <= 0.01) return;
    const now = this.ctx.currentTime;
    const sweepPeak = Math.min(20000, this.baseCutoffHz + (20000 - this.baseCutoffHz) * this.contourPct);
    this.filterNode.frequency.cancelScheduledValues(now);
    this.filterNode.frequency.setValueAtTime(this.baseCutoffHz, now);
    this.filterNode.frequency.exponentialRampToValueAtTime(Math.max(20, sweepPeak), now + attackTime);
  }

  releaseFilterEnvelope(releaseTime) {
    const p = presetBank[activeSlotIndex];
    const isFilterOn = (p.filterEnabled === true || p.filterEnabled === 1);
    if (!isFilterOn || !this.filterNode || this.contourPct <= 0.01) return;
    const now = this.ctx.currentTime;
    const curCutoff = Math.max(20, this.filterNode.frequency.value);
    this.filterNode.frequency.cancelScheduledValues(now);
    this.filterNode.frequency.setValueAtTime(curCutoff, now);
    this.filterNode.frequency.exponentialRampToValueAtTime(this.baseCutoffHz, now + Math.max(0.008, releaseTime));
  }

  getWaveformType(waveId) {
    switch (waveId) {
      case 1: return "sawtooth";
      case 2: return "sine";
      case 3: return "triangle";
      case 0:
      default: return "square";
    }
  }

  createVoiceNodes(initialFreq, targetFreq = initialFreq, glideSec = 0) {
    const p = presetBank[activeSlotIndex];
    const now = this.ctx.currentTime;
    const waveType = this.getWaveformType(p.wave);

    const envGain = this.ctx.createGain();
    envGain.gain.setValueAtTime(0.0001, now);

    // Tight musical Attack (2ms to 500ms max)
    const attackTime = (p.attack / 100) * 0.498 + 0.002;
    // Scale peak envelope gain: Mono = 0.60, Poly = 0.32 per voice to guarantee 0 clipping with overlapping release tails
    const peakGain = (p.voices === 1) ? 0.60 : 0.32;
    envGain.gain.exponentialRampToValueAtTime(peakGain, now + attackTime);

    // LFO Modulations setup
    const vibLfo = this.ctx.createOscillator();
    const vibGain = this.ctx.createGain();
    const vibSpeed = (p.vibSpeed / 100) * 7.5 + 0.5;

    // Quadratic / Logarithmic depth feel
    const effVibPct = Math.pow(p.vibDepth / 100, 2);
    const vibDepthHz = effVibPct * (targetFreq * 0.08);

    vibLfo.frequency.setValueAtTime(vibSpeed, now);
    vibGain.gain.setValueAtTime(vibDepthHz, now);
    vibLfo.connect(vibGain);

    let osc = null;
    let oscDry = null;
    let dryGain = null;
    let wetGain = null;

    const isChorus = (p.modType === "chorus");

    if (isChorus) {
      // CHORUS: Clean signal (oscDry) + Vibrato signal (osc) superimposed!
      oscDry = this.ctx.createOscillator();
      oscDry.type = waveType;
      oscDry.frequency.setValueAtTime(initialFreq, now);

      osc = this.ctx.createOscillator();
      osc.type = waveType;
      osc.frequency.setValueAtTime(initialFreq, now);
      vibGain.connect(osc.frequency); // pitch modulate the wet oscillator

      if (glideSec > 0.005 && initialFreq !== targetFreq) {
        oscDry.frequency.linearRampToValueAtTime(targetFreq, now + glideSec);
        osc.frequency.linearRampToValueAtTime(targetFreq, now + glideSec);
      }

      dryGain = this.ctx.createGain();
      wetGain = this.ctx.createGain();
      dryGain.gain.setValueAtTime(0.5, now);
      wetGain.gain.setValueAtTime(0.5, now);

      oscDry.connect(dryGain);
      osc.connect(wetGain);
      dryGain.connect(envGain);
      wetGain.connect(envGain);

      oscDry.start(now);
      osc.start(now);
    } else {
      // Standard single oscillator (Vibrato or Tremolo)
      osc = this.ctx.createOscillator();
      osc.type = waveType;
      osc.frequency.setValueAtTime(initialFreq, now);
      if (glideSec > 0.005 && initialFreq !== targetFreq) {
        osc.frequency.linearRampToValueAtTime(targetFreq, now + glideSec);
      }

      if (p.modType === "vibrato") {
        vibGain.connect(osc.frequency);
      }
      osc.connect(envGain);
      osc.start(now);
    }
    vibLfo.start(now);

    // Tremolo LFO (Amplitude modulation)
    const tremGain = this.ctx.createGain();
    const tremLfo = this.ctx.createOscillator();
    const tremLfoGain = this.ctx.createGain();
    const tremSpeed = (p.tremSpeed / 100) * 7.5 + 0.5;
    const effTremPct = Math.pow(p.tremDepth / 100, 2);
    const tremDepthVal = (p.modType === "tremolo") ? (effTremPct * 0.95) : 0;

    tremGain.gain.setValueAtTime(1.0 - (tremDepthVal * 0.5), now);
    tremLfo.frequency.setValueAtTime(tremSpeed, now);
    tremLfoGain.gain.setValueAtTime(tremDepthVal * 0.5, now);
    tremLfo.connect(tremLfoGain);
    tremLfoGain.connect(tremGain.gain);
    tremLfo.start(now);

    // EXACT AUDIO SIGNAL CHAIN:
    // 1. Oscillateur -> 2. Attaque/Release (envGain) -> 3. Modulation (tremGain) -> 4. Filtre à la fin (this.filterInput)
    envGain.connect(tremGain);
    tremGain.connect(this.filterInput);

    return {
      osc,
      oscDry,
      dryGain,
      wetGain,
      envGain,
      tremGain,
      vibLfo,
      vibGain,
      tremLfo,
      tremLfoGain,
      currentFreq: targetFreq,
      isReleasing: false
    };
  }

  chokeVoice(voice) {
    if (!voice) return;
    voice.isReleasing = true;
    try {
      const now = this.ctx.currentTime;
      voice.envGain.gain.cancelScheduledValues(now);
      const cur = Math.max(0.0001, Math.min(1.0, voice.envGain.gain.value));
      voice.envGain.gain.setValueAtTime(cur, now);
      voice.envGain.gain.linearRampToValueAtTime(0.0001, now + 0.015);
      setTimeout(() => {
        try {
          if (voice.osc) voice.osc.stop();
          if (voice.oscDry) voice.oscDry.stop();
          if (voice.vibLfo) voice.vibLfo.stop();
          if (voice.tremLfo) voice.tremLfo.stop();
          if (voice.osc) voice.osc.disconnect();
          if (voice.oscDry) voice.oscDry.disconnect();
          if (voice.dryGain) voice.dryGain.disconnect();
          if (voice.wetGain) voice.wetGain.disconnect();
          voice.envGain.disconnect();
          voice.tremGain.disconnect();
        } catch(e) {}
      }, 25);
    } catch(e) {}
  }

  stopVoice(voice, releaseTime) {
    if (!voice || voice.isReleasing) return;
    const now = this.ctx.currentTime;
    voice.isReleasing = true;
    const safeRelease = Math.max(0.008, releaseTime);
    try {
      voice.envGain.gain.cancelScheduledValues(now);
      const curGain = Math.max(0.0001, Math.min(1.0, voice.envGain.gain.value));
      voice.envGain.gain.setValueAtTime(curGain, now);
      voice.envGain.gain.exponentialRampToValueAtTime(0.0001, now + safeRelease);
    } catch (e) {}

    setTimeout(() => {
      this.monoReleasingVoices = this.monoReleasingVoices.filter(v => v !== voice);
      this.polyReleasingVoices = this.polyReleasingVoices.filter(v => v !== voice);
      try {
        if (voice.osc) voice.osc.stop();
        if (voice.oscDry) voice.oscDry.stop();
        if (voice.vibLfo) voice.vibLfo.stop();
        if (voice.tremLfo) voice.tremLfo.stop();
        if (voice.osc) voice.osc.disconnect();
        if (voice.oscDry) voice.oscDry.disconnect();
        if (voice.dryGain) voice.dryGain.disconnect();
        if (voice.wetGain) voice.wetGain.disconnect();
        voice.envGain.disconnect();
        voice.tremGain.disconnect();
      } catch (e) {}
    }, safeRelease * 1000 + 40);
  }

  noteOn(keyIndex, freq) {
    if (!this.isEnabled) return;
    this.init();

    const p = presetBank[activeSlotIndex];
    const now = this.ctx.currentTime;
    const attackTime = (p.attack / 100) * 0.498 + 0.002;
    this.triggerFilterEnvelope(attackTime);

    if (p.voices === 1) {
      // ------------------------------------------------------------------
      // MONOPHONIC MODE: 1 voice with Legato Glide & Portamento Memory
      // ------------------------------------------------------------------
      this.monoKeyStack = this.monoKeyStack.filter(k => k.keyIndex !== keyIndex);
      this.monoKeyStack.push({ keyIndex, freq });

      const glideSec = (p.glide / 100) * 0.3;

      if (!this.monoVoice || this.monoVoice.isReleasing) {
        // Cleanly choke any previously releasing voices so mono notes never stack up and clip
        while (this.monoReleasingVoices.length > 0) {
          const oldV = this.monoReleasingVoices.shift();
          this.chokeVoice(oldV);
        }
        if (this.monoVoice) {
          this.chokeVoice(this.monoVoice);
          this.monoVoice = null;
        }

        let initialFreq = freq;
        if (glideSec > 0.005 && this.lastMonoFreq > 20 && (now - this.lastMonoReleaseTime) < 1.25) {
          initialFreq = this.lastMonoFreq;
        }

        this.monoVoice = this.createVoiceNodes(initialFreq, freq, glideSec);
        this.lastMonoFreq = freq;
      } else {
        // Legato Glide while note is currently held
        const startFreq = this.monoVoice.currentFreq;
        this.monoVoice.osc.frequency.cancelScheduledValues(now);
        this.monoVoice.osc.frequency.setValueAtTime(startFreq, now);

        if (this.monoVoice.oscDry) {
          this.monoVoice.oscDry.frequency.cancelScheduledValues(now);
          this.monoVoice.oscDry.frequency.setValueAtTime(startFreq, now);
        }

        if (glideSec > 0.005) {
          this.monoVoice.osc.frequency.linearRampToValueAtTime(freq, now + glideSec);
          if (this.monoVoice.oscDry) {
            this.monoVoice.oscDry.frequency.linearRampToValueAtTime(freq, now + glideSec);
          }
        } else {
          this.monoVoice.osc.frequency.setValueAtTime(freq, now);
          if (this.monoVoice.oscDry) {
            this.monoVoice.oscDry.frequency.setValueAtTime(freq, now);
          }
        }

        // Update vibrato depth for new pitch with quadratic feel
        const effVibPct = Math.pow(p.vibDepth / 100, 2);
        this.monoVoice.vibGain.gain.setValueAtTime(effVibPct * (freq * 0.08), now);
        this.monoVoice.currentFreq = freq;
        this.lastMonoFreq = freq;
      }

    } else {
      // ------------------------------------------------------------------
      // POLYPHONIC MODE: Max 4 Voices with Voice Stealing & Headroom
      // ------------------------------------------------------------------
      if (this.polyVoices.has(keyIndex)) {
        this.noteOff(keyIndex);
      }

      // If total sounding voices (held + releasing) >= 4, choke oldest releasing voice first
      while ((this.polyVoices.size + this.polyReleasingVoices.length) >= 4) {
        if (this.polyReleasingVoices.length > 0) {
          const oldestReleasing = this.polyReleasingVoices.shift();
          this.chokeVoice(oldestReleasing);
        } else if (this.polyOrder.length > 0) {
          const oldestKey = this.polyOrder.shift();
          const oldVoice = this.polyVoices.get(oldestKey);
          this.polyVoices.delete(oldestKey);
          if (oldVoice) this.chokeVoice(oldVoice);
          break;
        } else {
          break;
        }
      }

      const voice = this.createVoiceNodes(freq);
      this.polyVoices.set(keyIndex, voice);
      this.polyOrder.push(keyIndex);
    }
  }

  noteOff(keyIndex) {
    const p = presetBank[activeSlotIndex];
    const releaseTime = (p.release / 100) * 4.998 + 0.002;

    if (p.voices === 1) {
      // Monophonic: Remove from stack
      this.monoKeyStack = this.monoKeyStack.filter(k => k.keyIndex !== keyIndex);

      if (this.monoKeyStack.length > 0) {
        // Glide back to the previously held key!
        const prev = this.monoKeyStack[this.monoKeyStack.length - 1];
        const now = this.ctx.currentTime;
        const glideSec = (p.glide / 100) * 0.3;
        this.monoVoice.osc.frequency.cancelScheduledValues(now);
        this.monoVoice.osc.frequency.setValueAtTime(this.monoVoice.currentFreq, now);
        if (this.monoVoice.oscDry) {
          this.monoVoice.oscDry.frequency.cancelScheduledValues(now);
          this.monoVoice.oscDry.frequency.setValueAtTime(this.monoVoice.currentFreq, now);
        }

        if (glideSec > 0.005) {
          this.monoVoice.osc.frequency.linearRampToValueAtTime(prev.freq, now + glideSec);
          if (this.monoVoice.oscDry) {
            this.monoVoice.oscDry.frequency.linearRampToValueAtTime(prev.freq, now + glideSec);
          }
        } else {
          this.monoVoice.osc.frequency.setValueAtTime(prev.freq, now);
          if (this.monoVoice.oscDry) {
            this.monoVoice.oscDry.frequency.setValueAtTime(prev.freq, now);
          }
        }
        const effVibPct = Math.pow(p.vibDepth / 100, 2);
        this.monoVoice.vibGain.gain.setValueAtTime(effVibPct * (prev.freq * 0.08), now);
        this.monoVoice.currentFreq = prev.freq;
        this.lastMonoFreq = prev.freq;

      } else {
        // All keys released: trigger envelope release & record time for portamento memory
        this.releaseFilterEnvelope(releaseTime);
        if (this.monoVoice) {
          this.lastMonoFreq = this.monoVoice.currentFreq;
          this.lastMonoReleaseTime = this.ctx.currentTime;
          const v = this.monoVoice;
          this.monoVoice = null;
          this.monoReleasingVoices.push(v);
          this.stopVoice(v, releaseTime);
        }
      }

    } else {
      // Polyphonic release
      if (this.polyVoices.has(keyIndex)) {
        const voice = this.polyVoices.get(keyIndex);
        this.polyVoices.delete(keyIndex);
        this.polyOrder = this.polyOrder.filter(k => k !== keyIndex);
        this.polyReleasingVoices.push(voice);
        this.stopVoice(voice, releaseTime);
        if (this.polyVoices.size === 0) {
          this.releaseFilterEnvelope(releaseTime);
        }
      }
    }
  }

  // Live real-time modulation & filter adjustment
  updateLiveParam(param, value) {
    if (!this.ctx) return;
    const now = this.ctx.currentTime;
    const p = presetBank[activeSlotIndex];

    if (param === "filter") {
      const isFilterOn = (value === true || value === 1);
      this.filterGain.gain.setTargetAtTime(isFilterOn ? 1.0 : 0.0, now, 0.005);
      this.bypassGain.gain.setTargetAtTime(isFilterOn ? 0.0 : 1.0, now, 0.005);
      return;
    }

    if (param === "cutoff") {
      this.baseCutoffHz = 20 * Math.pow(1000, value / 100);
      const isNoteActive = (this.monoVoice && !this.monoVoice.isReleasing) || (this.polyVoices.size > 0);
      if (!isNoteActive || this.contourPct <= 0.01) {
        this.filterNode.frequency.setTargetAtTime(this.baseCutoffHz, now, 0.005);
      } else {
        const sweepPeak = Math.min(20000, this.baseCutoffHz + (20000 - this.baseCutoffHz) * this.contourPct);
        this.filterNode.frequency.setTargetAtTime(sweepPeak, now, 0.005);
      }
      return;
    }

    if (param === "resonance") {
      const resoQ = 0.5 + (value / 100) * 17.5;
      this.filterNode.Q.setTargetAtTime(resoQ, now, 0.005);
      return;
    }

    if (param === "contour") {
      this.contourPct = value / 100;
      const isNoteActive = (this.monoVoice && !this.monoVoice.isReleasing) || (this.polyVoices.size > 0);
      if (isNoteActive && this.contourPct > 0.01) {
        const sweepPeak = Math.min(20000, this.baseCutoffHz + (20000 - this.baseCutoffHz) * this.contourPct);
        this.filterNode.frequency.setTargetAtTime(sweepPeak, now, 0.005);
      } else if (!isNoteActive) {
        this.filterNode.frequency.setTargetAtTime(this.baseCutoffHz, now, 0.005);
      }
      return;
    }

    if (param === "volume" && this.masterGain) {
      this.masterGain.gain.setTargetAtTime((value / 100) * 0.8, now, 0.005);
      return;
    }

    const allVoices = [];
    if (this.monoVoice && !this.monoVoice.isReleasing) allVoices.push(this.monoVoice);
    this.polyVoices.forEach(v => { if (!v.isReleasing) allVoices.push(v); });

    allVoices.forEach(v => {
      if (param === "wave") {
        const wt = this.getWaveformType(value);
        if (v.osc) v.osc.type = wt;
        if (v.oscDry) v.oscDry.type = wt;
      } else if (param === "modspeed") {
        const speed = (value / 100) * 7.5 + 0.5;
        if (v.vibLfo) v.vibLfo.frequency.setValueAtTime(speed, now);
        if (v.tremLfo) v.tremLfo.frequency.setValueAtTime(speed, now);
      } else if (param === "moddepth" || param === "modtype") {
        const effVib = Math.pow(p.vibDepth / 100, 2);
        const vibDepth = effVib * (v.currentFreq * 0.08);
        if (v.vibGain) v.vibGain.gain.setValueAtTime(vibDepth, now);

        const effTrem = Math.pow(p.tremDepth / 100, 2);
        const tremD = (p.modType === "tremolo") ? (effTrem * 0.95) : 0;
        if (v.tremGain) v.tremGain.gain.setValueAtTime(1.0 - (tremD * 0.5), now);
        if (v.tremLfoGain) v.tremLfoGain.gain.setValueAtTime(tremD * 0.5, now);
      }
    });
  }

  stopAllVoices() {
    if (this.monoVoice) {
      this.chokeVoice(this.monoVoice);
      this.monoVoice = null;
    }
    while (this.monoReleasingVoices.length > 0) {
      const v = this.monoReleasingVoices.shift();
      this.chokeVoice(v);
    }
    this.monoKeyStack = [];

    this.polyVoices.forEach(v => this.chokeVoice(v));
    this.polyVoices.clear();
    this.polyOrder = [];
    while (this.polyReleasingVoices.length > 0) {
      const v = this.polyReleasingVoices.shift();
      this.chokeVoice(v);
    }

    if (this.filterNode && this.baseCutoffHz && this.ctx) {
      const now = this.ctx.currentTime;
      this.filterNode.frequency.cancelScheduledValues(now);
      this.filterNode.frequency.setValueAtTime(this.baseCutoffHz, now);
    }
  }
}

const audioPreview = new WebAudioSynth();

// ==========================================================================
// 5. 17-KEY INTERACTIVE KEYBOARD
// ==========================================================================
const KEYBOARD_MAP = [
  { index: 0,  note: "C",  isBlack: false, midiOffset: 0,  key: "a" },
  { index: 1,  note: "C#", isBlack: true,  midiOffset: 1,  key: "w" },
  { index: 2,  note: "D",  isBlack: false, midiOffset: 2,  key: "s" },
  { index: 3,  note: "D#", isBlack: true,  midiOffset: 3,  key: "e" },
  { index: 4,  note: "E",  isBlack: false, midiOffset: 4,  key: "d" },
  { index: 5,  note: "F",  isBlack: false, midiOffset: 5,  key: "f" },
  { index: 6,  note: "F#", isBlack: true,  midiOffset: 6,  key: "t" },
  { index: 7,  note: "G",  isBlack: false, midiOffset: 7,  key: "g" },
  { index: 8,  note: "G#", isBlack: true,  midiOffset: 8,  key: "y" },
  { index: 9,  note: "A",  isBlack: false, midiOffset: 9,  key: "h" },
  { index: 10, note: "A#", isBlack: true,  midiOffset: 10, key: "u" },
  { index: 11, note: "B",  isBlack: false, midiOffset: 11, key: "j" },
  { index: 12, note: "C",  isBlack: false, midiOffset: 12, key: "k" },
  { index: 13, note: "C#", isBlack: true,  midiOffset: 13, key: "o" },
  { index: 14, note: "D",  isBlack: false, midiOffset: 14, key: "l" },
  { index: 15, note: "D#", isBlack: true,  midiOffset: 15, key: "p" },
  { index: 16, note: "E",  isBlack: false, midiOffset: 16, key: ";" }
];

function calculateFrequency(keyIndex, oct) {
  // Distance from middle A (440Hz):
  // Oskitone starts at -9 semitones from A4 when oct=3 (which is C4)
  const distance = -9 + keyIndex + (oct - 3) * 12;
  return 440 * Math.pow(2, distance / 12);
}

function getMidiNoteNumber(keyIndex, oct) {
  return 60 + keyIndex + (oct - 2) * 12;
}

function buildKeyboardUI() {
  const container = document.getElementById("keyboardContainer");
  container.innerHTML = "";

  // Filter whites and blacks
  const whiteKeys = KEYBOARD_MAP.filter(k => !k.isBlack);
  const totalWhite = whiteKeys.length; // 10

  // Create White Keys first
  let whiteIndex = 0;
  KEYBOARD_MAP.forEach((item) => {
    if (!item.isBlack) {
      const el = document.createElement("div");
      el.className = "key-white";
      el.id = `key-${item.index}`;
      el.dataset.keyIndex = item.index;
      el.innerHTML = `
        <span class="key-note-name">${item.note}</span>
        <span class="key-shortcut-hint">${item.key.toUpperCase()}</span>
      `;
      setupKeyEvents(el, item.index);
      container.appendChild(el);
      item.whitePos = whiteIndex++;
    }
  });

  // Position Black Keys over White Keys
  KEYBOARD_MAP.forEach((item) => {
    if (item.isBlack) {
      // Find preceding white key pos
      const prevWhite = KEYBOARD_MAP.slice(0, item.index).filter(k => !k.isBlack).pop();
      const whitePos = prevWhite ? prevWhite.whitePos : 0;

      const el = document.createElement("div");
      el.className = "key-black";
      el.id = `key-${item.index}`;
      el.dataset.keyIndex = item.index;

      // Position between whitePos and whitePos + 1
      const leftPct = ((whitePos + 1) / totalWhite) * 100 - 2.8;
      el.style.left = `${leftPct}%`;

      el.innerHTML = `
        <span class="key-note-name">${item.note}</span>
        <span class="key-shortcut-hint">${item.key.toUpperCase()}</span>
      `;
      setupKeyEvents(el, item.index);
      container.appendChild(el);
    }
  });
}

function setupKeyEvents(element, keyIndex) {
  const startAction = (e) => {
    e.preventDefault();
    triggerNoteOn(keyIndex);
  };
  const endAction = (e) => {
    e.preventDefault();
    triggerNoteOff(keyIndex);
  };

  element.addEventListener("mousedown", startAction);
  element.addEventListener("mouseup", endAction);
  element.addEventListener("mouseleave", () => {
    if (pressedKeys.has(keyIndex)) triggerNoteOff(keyIndex);
  });

  element.addEventListener("touchstart", startAction, { passive: false });
  element.addEventListener("touchend", endAction, { passive: false });
  element.addEventListener("touchcancel", endAction, { passive: false });
}

function triggerNoteOn(keyIndex) {
  if (pressedKeys.has(keyIndex)) return;
  pressedKeys.add(keyIndex);

  // Visual highlight
  const el = document.getElementById(`key-${keyIndex}`);
  if (el) el.classList.add("active");

  const midiNote = getMidiNoteNumber(keyIndex, currentOctave);
  const freq = calculateFrequency(keyIndex, currentOctave);

  // Update active note badge
  updateActiveNotesDisplay();

  // 1. Send to Logic Pro (Web MIDI)
  midi.sendNoteOn(midiNote);

  // 2. Play in Computer Audio Preview
  audioPreview.noteOn(keyIndex, freq);

  // 3. Send to ESP32 Hardware
  serial.sendCommand(`PLAY_NOTE ${keyIndex}`);
}

function triggerNoteOff(keyIndex) {
  if (!pressedKeys.has(keyIndex)) return;
  pressedKeys.delete(keyIndex);

  // Visual remove highlight
  const el = document.getElementById(`key-${keyIndex}`);
  if (el) el.classList.remove("active");

  const midiNote = getMidiNoteNumber(keyIndex, currentOctave);

  updateActiveNotesDisplay();

  // 1. Send Note Off to Logic Pro
  midi.sendNoteOff(midiNote);

  // 2. Stop Computer Audio Preview
  audioPreview.noteOff(keyIndex);

  // 3. Stop on ESP32 Hardware
  serial.sendCommand(`STOP_NOTE ${keyIndex}`);
}

function onHardwareNoteOn(keyIndex, midiNote) {
  // Triggered by ESP32 physical keys
  pressedKeys.add(keyIndex);
  const el = document.getElementById(`key-${keyIndex}`);
  if (el) el.classList.add("active");

  updateActiveNotesDisplay();

  // Route to Logic Pro via Web MIDI
  midi.sendNoteOn(midiNote);

  // Play preview if enabled
  const freq = calculateFrequency(keyIndex, currentOctave);
  audioPreview.noteOn(keyIndex, freq);
}

function onHardwareNoteOff(keyIndex, midiNote) {
  pressedKeys.delete(keyIndex);
  const el = document.getElementById(`key-${keyIndex}`);
  if (el) el.classList.remove("active");

  updateActiveNotesDisplay();

  // Route to Logic Pro
  midi.sendNoteOff(midiNote);
  audioPreview.noteOff(keyIndex);
}

function updateActiveNotesDisplay() {
  const display = document.getElementById("activeNotesDisplay");
  if (pressedKeys.size === 0) {
    display.textContent = "No notes pressed";
    return;
  }
  const noteNames = Array.from(pressedKeys)
    .sort((a,b) => a - b)
    .map(idx => KEYBOARD_MAP[idx].note)
    .join(", ");
  display.textContent = `Notes: ${noteNames}`;
}

// Computer Keyboard Hotkeys
window.addEventListener("keydown", (e) => {
  if (e.target.tagName === "INPUT") return;
  const match = KEYBOARD_MAP.find(k => k.key.toLowerCase() === e.key.toLowerCase());
  if (match) {
    triggerNoteOn(match.index);
  }
});

window.addEventListener("keyup", (e) => {
  if (e.target.tagName === "INPUT") return;
  const match = KEYBOARD_MAP.find(k => k.key.toLowerCase() === e.key.toLowerCase());
  if (match) {
    triggerNoteOff(match.index);
  }
});

// ==========================================================================
// 6. AR ENVELOPE & MG-1 FILTER CANVAS GRAPHICS
// ==========================================================================
function drawEnvelope() {
  const canvas = document.getElementById("envelopeCanvas");
  if (!canvas) return;
  const ctx = canvas.getContext("2d");
  const w = canvas.width;
  const h = canvas.height;

  ctx.clearRect(0, 0, w, h);

  // Subtle grid
  ctx.strokeStyle = "#243042";
  ctx.lineWidth = 1;
  ctx.beginPath();
  for (let x = 40; x < w; x += 40) {
    ctx.moveTo(x, 0); ctx.lineTo(x, h);
  }
  for (let y = 20; y < h; y += 20) {
    ctx.moveTo(0, y); ctx.lineTo(w, y);
  }
  ctx.stroke();

  const p = presetBank[activeSlotIndex] || {};
  const padX = 14;
  const padY = 12;
  const usableW = w - padX * 2;
  const usableH = h - padY * 2;

  // AR Envelope: Attack ramps up, holds at 100% sustain, Release ramps down
  const attackW = ((p.attack !== undefined ? p.attack : 0) / 100) * (usableW * 0.42) + 10;
  const releaseW = ((p.release !== undefined ? p.release : 0) / 100) * (usableW * 0.42) + 10;

  const p0 = { x: padX, y: h - padY };
  const p1 = { x: padX + attackW, y: padY };
  const p2 = { x: padX + usableW - releaseW, y: padY };
  const p3 = { x: padX + usableW, y: h - padY };

  // Fill gradient
  const grad = ctx.createLinearGradient(0, padY, 0, h - padY);
  grad.addColorStop(0, "rgba(0, 229, 255, 0.35)");
  grad.addColorStop(1, "rgba(0, 229, 255, 0.0)");

  ctx.fillStyle = grad;
  ctx.beginPath();
  ctx.moveTo(p0.x, p0.y);
  ctx.lineTo(p1.x, p1.y);
  ctx.lineTo(p2.x, p2.y);
  ctx.lineTo(p3.x, p3.y);
  ctx.lineTo(p0.x, p0.y);
  ctx.closePath();
  ctx.fill();

  // Glow line
  ctx.strokeStyle = "#00e5ff";
  ctx.shadowColor = "#00e5ff";
  ctx.shadowBlur = 8;
  ctx.lineWidth = 2.5;
  ctx.beginPath();
  ctx.moveTo(p0.x, p0.y);
  ctx.lineTo(p1.x, p1.y);
  ctx.lineTo(p2.x, p2.y);
  ctx.lineTo(p3.x, p3.y);
  ctx.stroke();
  ctx.shadowBlur = 0;

  // Handles
  [p0, p1, p2, p3].forEach((pt, i) => {
    ctx.fillStyle = (i === 1 || i === 2) ? "#ffffff" : "#00e5ff";
    ctx.beginPath();
    ctx.arc(pt.x, pt.y, 4, 0, Math.PI * 2);
    ctx.fill();
  });
}

function drawFilter() {
  const canvas = document.getElementById("filterCanvas");
  if (!canvas) return;
  const ctx = canvas.getContext("2d");
  const w = canvas.width;
  const h = canvas.height;

  ctx.clearRect(0, 0, w, h);

  // Subtle grid
  ctx.strokeStyle = "#243042";
  ctx.lineWidth = 1;
  ctx.beginPath();
  [0.25, 0.5, 0.75].forEach(pct => {
    const x = pct * w;
    ctx.moveTo(x, 0); ctx.lineTo(x, h);
  });
  [0.33, 0.66].forEach(pct => {
    const y = pct * h;
    ctx.moveTo(0, y); ctx.lineTo(w, y);
  });
  ctx.stroke();

  const p = presetBank[activeSlotIndex] || {};
  const isFilterOn = (p.filterEnabled === true || p.filterEnabled === 1);
  const cutoffPct = (p.cutoff !== undefined ? p.cutoff : 100) / 100;
  const resoPct = (p.resonance !== undefined ? p.resonance : 0) / 100;
  const contourPct = (p.contour !== undefined ? p.contour : 0) / 100;

  const padX = 14;
  const padY = 14;
  const usableW = w - padX * 2;
  const usableH = h - padY * 2;

  if (!isFilterOn) {
    // Flat dotted line across middle representing bypass
    const baselineY = padY + usableH * 0.50;
    ctx.strokeStyle = "rgba(138, 153, 173, 0.45)";
    ctx.lineWidth = 2;
    ctx.setLineDash([5, 5]);
    ctx.beginPath();
    ctx.moveTo(padX, baselineY);
    ctx.lineTo(w - padX, baselineY);
    ctx.stroke();
    ctx.setLineDash([]);

    ctx.font = "10px JetBrains Mono, monospace";
    ctx.fillStyle = "#8a99ad";
    ctx.textAlign = "center";
    ctx.fillText("BYPASS — PURE UNFILTERED OSCILLATOR", w / 2, baselineY - 10);
    ctx.textAlign = "start";
    return;
  }

  // Cutoff frequency X position across width
  const cutoffX = padX + usableW * (0.08 + 0.88 * cutoffPct);
  const baselineY = padY + usableH * 0.40; // 0 dB passband level

  // Generate filter curve points
  const points = [];
  const numSteps = 70;
  for (let i = 0; i <= numSteps; i++) {
    const x = padX + (usableW * i) / numSteps;
    let y = baselineY;

    if (x <= cutoffX) {
      // Passband with peak emphasis bump approaching cutoff
      const dist = (cutoffX - x) / (usableW * 0.22);
      const peakBoost = resoPct * (usableH * 0.38) * Math.exp(-dist * dist * 3.5);
      y = baselineY - peakBoost;
    } else {
      // Steep 24dB/oct roll-off after cutoff
      const dist = (x - cutoffX) / (usableW * 0.16);
      const rollOff = Math.min(usableH * 0.65, dist * dist * 26);
      const peakBoost = resoPct * (usableH * 0.38) * Math.exp(-dist * dist * 4.5);
      y = baselineY - peakBoost + rollOff;
      if (y > h - padY) y = h - padY;
    }
    points.push({ x, y });
  }

  // Gradient fill under curve
  const grad = ctx.createLinearGradient(0, padY, 0, h - padY);
  grad.addColorStop(0, "rgba(0, 229, 255, 0.35)");
  grad.addColorStop(1, "rgba(0, 229, 255, 0.0)");

  ctx.fillStyle = grad;
  ctx.beginPath();
  ctx.moveTo(padX, h - padY);
  points.forEach(pt => ctx.lineTo(pt.x, pt.y));
  ctx.lineTo(padX + usableW, h - padY);
  ctx.closePath();
  ctx.fill();

  // Glow line
  ctx.strokeStyle = "#00e5ff";
  ctx.shadowColor = "#00e5ff";
  ctx.shadowBlur = 8;
  ctx.lineWidth = 2.5;
  ctx.beginPath();
  points.forEach((pt, idx) => {
    if (idx === 0) ctx.moveTo(pt.x, pt.y);
    else ctx.lineTo(pt.x, pt.y);
  });
  ctx.stroke();
  ctx.shadowBlur = 0;

  // Dotted vertical line at cutoff
  ctx.strokeStyle = "rgba(0, 229, 255, 0.4)";
  ctx.setLineDash([3, 3]);
  ctx.lineWidth = 1.5;
  ctx.beginPath();
  ctx.moveTo(cutoffX, padY);
  ctx.lineTo(cutoffX, h - padY);
  ctx.stroke();
  ctx.setLineDash([]);

  // Frequency text tag
  const hz = Math.round(20 * Math.pow(1000, cutoffPct));
  const hzText = hz >= 1000 ? `${(hz / 1000).toFixed(1)}kHz` : `${hz}Hz`;
  ctx.font = "9px JetBrains Mono, monospace";
  ctx.fillStyle = "#8a99ad";
  const tagX = Math.max(padX, Math.min(w - padX - 35, cutoffX - 14));
  ctx.fillText(hzText, tagX, padY + 10);

  // Contour Ghost sweep marker if contour > 0
  if (contourPct > 0.04) {
    const sweepCutoffX = Math.min(padX + usableW, cutoffX + usableW * (1.0 - cutoffPct) * contourPct * 0.9);
    ctx.strokeStyle = "rgba(255, 179, 0, 0.65)";
    ctx.setLineDash([2, 4]);
    ctx.lineWidth = 1.5;
    ctx.beginPath();
    ctx.moveTo(sweepCutoffX, padY + 12);
    ctx.lineTo(sweepCutoffX, h - padY);
    ctx.stroke();
    ctx.setLineDash([]);
    ctx.fillStyle = "#ffb300";
    ctx.fillText("ENV", Math.min(w - padX - 22, sweepCutoffX - 8), padY + 22);
  }
}

// ==========================================================================
// 7. ROTARY KNOB CONTROLLER
// ==========================================================================
function getKnobParamValue(param) {
  const p = presetBank[activeSlotIndex];
  if (!p) return 0;
  if (param === "moddepth") {
    return activeModType === "tremolo" ? (p.tremDepth || 0) : (p.vibDepth || 0);
  }
  if (param === "modspeed") {
    return activeModType === "tremolo" ? (p.tremSpeed || 30) : (p.vibSpeed || 30);
  }
  if (param === "cutoff") {
    return p.cutoff !== undefined ? p.cutoff : 100;
  }
  if (param === "resonance") {
    return p.resonance !== undefined ? p.resonance : 0;
  }
  if (param === "contour") {
    return p.contour !== undefined ? p.contour : 0;
  }
  return p[param] !== undefined ? p[param] : 0;
}

function sendParamToHardware(param, value) {
  if (!serial.isConnected) return;
  if (param === "attack" || param === "release" || param === "cutoff" || param === "resonance" || param === "contour" || param === "glide" || param === "volume") {
    serial.sendCommand(`SET ${param} ${value}`);
  } else if (param === "moddepth") {
    if (activeModType === "tremolo") {
      serial.sendCommand(`SET tremdepth ${value}`);
      serial.sendCommand(`SET vibdepth 0`);
    } else {
      serial.sendCommand(`SET vibdepth ${value}`);
      serial.sendCommand(`SET tremdepth 0`);
    }
  } else if (param === "modspeed") {
    serial.sendCommand(`SET vibspeed ${value}`);
    serial.sendCommand(`SET tremspeed ${value}`);
  }
}

let knobThrottleTimer = null;
let pendingKnobParam = null;
let pendingKnobVal = null;

function sendKnobThrottled(param, val) {
  pendingKnobParam = param;
  pendingKnobVal = val;
  if (!knobThrottleTimer) {
    knobThrottleTimer = setTimeout(() => {
      knobThrottleTimer = null;
      if (pendingKnobParam !== null) {
        sendParamToHardware(pendingKnobParam, pendingKnobVal);
      }
    }, 40); // 40ms interval (~25 updates/sec max) to prevent USB flooding
  }
}

function flushKnobThrottled() {
  if (knobThrottleTimer) {
    clearTimeout(knobThrottleTimer);
    knobThrottleTimer = null;
  }
  if (pendingKnobParam !== null) {
    sendParamToHardware(pendingKnobParam, pendingKnobVal);
    pendingKnobParam = null;
    pendingKnobVal = null;
  }
}

function setupKnobs() {
  document.querySelectorAll(".knob-container").forEach((container) => {
    const param = container.dataset.param;
    const min = parseFloat(container.dataset.min);
    const max = parseFloat(container.dataset.max);
    const unit = container.dataset.unit || "";
    let isDragging = false;
    let startY = 0;
    let startVal = 0;

    const onPointerDown = (e) => {
      e.preventDefault();
      // If knob is disabled (e.g. Glide in Poly mode), ignore
      if (container.classList.contains("disabled")) return;

      isDragging = true;
      startY = e.clientY || (e.touches && e.touches[0].clientY);
      startVal = getKnobParamValue(param);
      document.body.style.cursor = "ns-resize";

      window.addEventListener("mousemove", onPointerMove);
      window.addEventListener("mouseup", onPointerUp);
      window.addEventListener("touchmove", onPointerMove, { passive: false });
      window.addEventListener("touchend", onPointerUp);
    };

    const onPointerMove = (e) => {
      if (!isDragging) return;
      e.preventDefault();
      const currentY = e.clientY || (e.touches && e.touches[0].clientY);
      const deltaY = startY - currentY;
      const step = (max - min) / 120; // 120px drag range
      let newVal = Math.round(startVal + deltaY * step);
      newVal = Math.max(min, Math.min(max, newVal));

      setParamValue(param, newVal, false);
      sendKnobThrottled(param, newVal);
    };

    const onPointerUp = () => {
      isDragging = false;
      document.body.style.cursor = "default";
      window.removeEventListener("mousemove", onPointerMove);
      window.removeEventListener("mouseup", onPointerUp);
      window.removeEventListener("touchmove", onPointerMove);
      window.removeEventListener("touchend", onPointerUp);
      flushKnobThrottled();
    };

    // Mouse wheel support
    container.addEventListener("wheel", (e) => {
      if (container.classList.contains("disabled")) return;
      e.preventDefault();
      const cur = getKnobParamValue(param);
      const delta = e.deltaY < 0 ? 2 : -2;
      const newVal = Math.max(min, Math.min(max, cur + delta));
      setParamValue(param, newVal, false);
      sendKnobThrottled(param, newVal);
    });

    // Double click to reset to default
    container.addEventListener("dblclick", () => {
      if (container.classList.contains("disabled")) return;
      const def = parseFloat(container.dataset.default) || 0;
      setParamValue(param, def, true);
    });

    container.addEventListener("mousedown", onPointerDown);
    container.addEventListener("touchstart", onPointerDown, { passive: false });
  });
}

function updateKnobDisplay(param, value) {
  const container = document.querySelector(`.knob-container[data-param="${param}"]`);
  if (!container) return;

  const min = parseFloat(container.dataset.min);
  const max = parseFloat(container.dataset.max);
  const unit = container.dataset.unit || "";
  const pct = (value - min) / (max - min);

  // SVG Arc: 270 deg sweep (from -135deg to +135deg)
  const maxArc = 188.5;
  const offset = maxArc * (1 - pct);

  const arc = container.querySelector(".knob-value-arc");
  if (arc) {
    arc.style.strokeDashoffset = offset;
  }

  // Rotate Cap Indicator (-135deg to +135deg)
  const cap = container.querySelector(".knob-cap");
  if (cap) {
    const rotation = -135 + (270 * pct);
    cap.style.transform = `rotate(${rotation}deg)`;
  }

  // Value Readout
  const readout = container.querySelector(".knob-value-readout");
  if (readout) {
    let displayVal = `${value}%`;
    const p = presetBank[activeSlotIndex] || {};
    if (param === "glide") {
      if (p.voices === 4) {
        displayVal = "Mono only";
      } else {
        const ms = Math.round((value / 100) * 300);
        displayVal = `${value}% (${ms}ms)`;
      }
    } else if (param === "attack") {
      const ms = Math.round((value / 100) * 498 + 2);
      displayVal = `${value}% (${ms}ms)`;
    } else if (param === "release") {
      const ms = Math.round((value / 100) * 4998 + 2);
      displayVal = `${value}% (${ms}ms)`;
    } else if (param === "cutoff") {
      const hz = Math.round(20 * Math.pow(1000, value / 100));
      const hzStr = hz >= 1000 ? `${(hz / 1000).toFixed(1)}kHz` : `${hz}Hz`;
      displayVal = `${value}% (${hzStr})`;
    } else if (param === "resonance") {
      const q = (0.5 + (value / 100) * 15.0).toFixed(1);
      displayVal = `${value}% (Q ${q})`;
    } else if (param === "contour") {
      displayVal = `${value}%`;
    } else if (param === "modspeed") {
      const hz = ((value / 100) * 7.5 + 0.5).toFixed(1);
      displayVal = `${hz} Hz`;
    }
    readout.textContent = displayVal;
  }
}

function setParamValue(param, value, sendToHardware = true) {
  const p = presetBank[activeSlotIndex];
  updateKnobDisplay(param, value);
  markDirty();

  if (param === "attack" || param === "release") {
    p[param] = value;
    drawEnvelope();
    if (sendToHardware) serial.sendCommand(`SET ${param} ${value}`);
  } else if (param === "cutoff" || param === "resonance" || param === "contour") {
    p[param] = value;
    drawFilter();
    if (sendToHardware) serial.sendCommand(`SET ${param} ${value}`);
  } else if (param === "glide" || param === "volume") {
    p[param] = value;
    if (sendToHardware) serial.sendCommand(`SET ${param} ${value}`);
  } else if (param === "moddepth") {
    if (activeModType === "tremolo") {
      p.tremDepth = value;
      p.vibDepth = 0;
      if (sendToHardware) {
        serial.sendCommand(`SET tremdepth ${value}`);
        serial.sendCommand(`SET vibdepth 0`);
      }
    } else {
      p.vibDepth = value;
      p.tremDepth = 0;
      if (sendToHardware) {
        serial.sendCommand(`SET vibdepth ${value}`);
        serial.sendCommand(`SET tremdepth 0`);
      }
    }
  } else if (param === "modspeed") {
    p.vibSpeed = value;
    p.tremSpeed = value;
    if (sendToHardware) {
      serial.sendCommand(`SET vibspeed ${value}`);
      serial.sendCommand(`SET tremspeed ${value}`);
    }
  }

  // Update computer audio preview in real time while notes are held!
  audioPreview.updateLiveParam(param, value);
}

// ==========================================================================
// 8. PRESET SLOTS & UI BINDING
// ==========================================================================
function renderPresetSlots() {
  const grid = document.getElementById("presetSlotsGrid");
  grid.innerHTML = "";

  presetBank.forEach((p, idx) => {
    const card = document.createElement("div");
    card.className = `preset-slot-card ${idx === activeSlotIndex ? "active" : ""}`;
    card.id = `slot-card-${idx}`;

    const waveNames = ["Square", "Saw", "Sine", "Triangle"];
    const waveName = waveNames[p.wave] || "Square";
    const voiceText = p.voices === 4 ? "Poly 4v" : "Mono";

    card.innerHTML = `
      <span class="slot-num">0${idx + 1}</span>
      <span class="slot-name">${p.name}</span>
      <span class="slot-sub">${waveName} · ${voiceText}</span>
    `;

    card.addEventListener("click", () => {
      selectPresetSlot(idx, true);
    });

    grid.appendChild(card);
  });
}

function selectPresetSlot(slotIndex, sendToHardware = true) {
  if (slotIndex < 0 || slotIndex >= NUM_PRESETS) return;
  activeSlotIndex = slotIndex;
  audioPreview.stopAllVoices();

  // Update Slot Cards
  document.querySelectorAll(".preset-slot-card").forEach((c, idx) => {
    c.classList.toggle("active", idx === activeSlotIndex);
  });

  const p = presetBank[activeSlotIndex];
  loadPresetIntoUI(p);
  audioPreview.applyPreset(p);

  document.getElementById("activeSlotIndicator").textContent = `SLOT ${slotIndex + 1}`;

  if (sendToHardware) {
    serial.sendCommand(`SELECT ${slotIndex}`);
  }
}

function loadPresetIntoUI(p) {
  // Preset Name Input
  document.getElementById("presetNameInput").value = p.name;

  // Waveform selector
  document.querySelectorAll("#waveformSelector .wave-btn").forEach((btn) => {
    btn.classList.toggle("active", parseInt(btn.dataset.wave) === p.wave);
  });

  // Voices segmented (Mono vs Poly)
  const isMono = (p.voices === 1);
  document.querySelectorAll("#voicesSegmented .seg-btn").forEach((btn) => {
    btn.classList.toggle("active", parseInt(btn.dataset.voices) === p.voices);
  });

  // Enable/disable Glide knob based on Mono vs Poly
  const glideContainer = document.getElementById("glideKnobContainer");
  if (glideContainer) {
    glideContainer.classList.toggle("disabled", !isMono);
  }

  // Filter Bypass switch state
  const isFilterOn = (p.filterEnabled === true || p.filterEnabled === 1);
  document.querySelectorAll("#filterBypassSegmented .seg-btn").forEach((btn) => {
    btn.classList.toggle("active", (btn.dataset.filter === "1") === isFilterOn);
  });
  const filterCard = document.getElementById("filterModuleCard");
  if (filterCard) {
    filterCard.classList.toggle("bypassed", !isFilterOn);
  }

  // Modulation Type (Vibrato, Chorus, Tremolo)
  if (p.modType) {
    activeModType = p.modType;
  } else if (p.tremDepth > 0 && (p.vibDepth === 0 || p.tremDepth > p.vibDepth)) {
    activeModType = "tremolo";
  } else {
    activeModType = "vibrato";
  }
  p.modType = activeModType;

  document.querySelectorAll("#modTypeSegmented .seg-btn").forEach((btn) => {
    btn.classList.toggle("active", btn.dataset.mod === activeModType);
  });

  // Knobs: glide, attack, release, cutoff, resonance, contour, volume
  const knobParams = ["glide", "attack", "release", "cutoff", "resonance", "contour", "volume"];
  knobParams.forEach((param) => {
    const val = p[param] !== undefined ? p[param] : (param === "cutoff" ? 100 : 0);
    updateKnobDisplay(param, val);
  });

  // Single Depth and Speed knobs for active modulation type
  const depthVal = (activeModType === "tremolo") ? (p.tremDepth || 0) : (p.vibDepth || 0);
  const speedVal = (activeModType === "tremolo") ? (p.tremSpeed || 30) : (p.vibSpeed || 30);
  updateKnobDisplay("moddepth", depthVal);
  updateKnobDisplay("modspeed", speedVal);

  drawEnvelope();
  drawFilter();
  markClean();
}

function markDirty() {
  isDirty = true;
  const badge = document.getElementById("storageStatusBadge");
  badge.textContent = "Unsaved Edits";
  badge.classList.add("dirty");
}

function markClean() {
  isDirty = false;
  const badge = document.getElementById("storageStatusBadge");
  badge.textContent = "Hardware Synced";
  badge.classList.remove("dirty");
}

// ==========================================================================
// 9. CONTROLS SETUP (SEGMENTED BUTTONS, INPUTS, SWITCHES)
// ==========================================================================
function setupControls() {
  // Connect Button
  document.getElementById("btnConnect").addEventListener("click", () => {
    if (serial.isConnected) {
      serial.disconnect();
    } else {
      serial.connect();
    }
  });

  // Audio Preview Toggle
  const previewToggle = document.getElementById("previewToggle");
  previewToggle.addEventListener("change", (e) => {
    audioPreview.isEnabled = e.target.checked;
    logMessage(`Computer audio preview ${e.target.checked ? "enabled" : "disabled"}`, "system");
  });

  // MIDI Out Port Select
  document.getElementById("midiOutSelect").addEventListener("change", (e) => {
    midi.selectPort(e.target.value);
  });

  // Preset Name Change
  const nameInput = document.getElementById("presetNameInput");
  nameInput.addEventListener("input", (e) => {
    const val = e.target.value.trim().substring(0, 15);
    presetBank[activeSlotIndex].name = val;
    renderPresetSlots();
    markDirty();
    serial.sendCommand(`SET name "${val}"`);
  });

  // Waveform Buttons
  document.querySelectorAll("#waveformSelector .wave-btn").forEach((btn) => {
    btn.addEventListener("click", () => {
      document.querySelectorAll("#waveformSelector .wave-btn").forEach(b => b.classList.remove("active"));
      btn.classList.add("active");
      const wave = parseInt(btn.dataset.wave);
      presetBank[activeSlotIndex].wave = wave;
      audioPreview.updateLiveParam("wave", wave);
      renderPresetSlots();
      markDirty();
      serial.sendCommand(`SET wave ${wave}`);
    });
  });

  // Polyphony Segmented (Mono vs Poly (4 voices))
  document.querySelectorAll("#voicesSegmented .seg-btn").forEach((btn) => {
    btn.addEventListener("click", () => {
      document.querySelectorAll("#voicesSegmented .seg-btn").forEach(b => b.classList.remove("active"));
      btn.classList.add("active");
      const voices = parseInt(btn.dataset.voices);
      presetBank[activeSlotIndex].voices = voices;

      const isMono = (voices === 1);
      const glideContainer = document.getElementById("glideKnobContainer");
      if (glideContainer) {
        glideContainer.classList.toggle("disabled", !isMono);
      }
      updateKnobDisplay("glide", presetBank[activeSlotIndex].glide || 0);

      renderPresetSlots();
      markDirty();
      serial.sendCommand(`SET voices ${voices}`);
    });
  });

  // Filter Bypass Switch
  document.querySelectorAll("#filterBypassSegmented .seg-btn").forEach((btn) => {
    btn.addEventListener("click", () => {
      document.querySelectorAll("#filterBypassSegmented .seg-btn").forEach(b => b.classList.remove("active"));
      btn.classList.add("active");
      const isFilterOn = (btn.dataset.filter === "1");
      presetBank[activeSlotIndex].filterEnabled = isFilterOn;
      audioPreview.updateLiveParam("filter", isFilterOn ? 1 : 0);
      const card = document.getElementById("filterModuleCard");
      if (card) card.classList.toggle("bypassed", !isFilterOn);
      drawFilter();
      markDirty();
      serial.sendCommand(`SET filter ${isFilterOn ? 1 : 0}`);
    });
  });

  // Modulation Type Segmented (Vibrato vs Chorus vs Tremolo)
  document.querySelectorAll("#modTypeSegmented .seg-btn").forEach((btn) => {
    btn.addEventListener("click", () => {
      document.querySelectorAll("#modTypeSegmented .seg-btn").forEach(b => b.classList.remove("active"));
      btn.classList.add("active");
      activeModType = btn.dataset.mod; // "vibrato", "chorus", or "tremolo"
      const p = presetBank[activeSlotIndex];
      p.modType = activeModType;

      // Transfer depth & speed musically
      if (activeModType === "vibrato") {
        if (p.tremDepth > 0) p.vibDepth = p.tremDepth;
        if (!p.vibDepth || p.vibDepth === 0) p.vibDepth = 25; // Good audible depth
        p.tremDepth = 0;
        p.vibSpeed = p.tremSpeed || p.vibSpeed || 30;
      } else if (activeModType === "chorus") {
        if (p.tremDepth > 0) p.vibDepth = p.tremDepth;
        if (!p.vibDepth || p.vibDepth === 0) p.vibDepth = 35; // Rich chorus depth
        p.tremDepth = 0;
        p.vibSpeed = p.tremSpeed || p.vibSpeed || 25;
      } else { // tremolo
        if (p.vibDepth > 0) p.tremDepth = p.vibDepth;
        if (!p.tremDepth || p.tremDepth === 0) p.tremDepth = 50; // Good audible depth
        p.vibDepth = 0;
        p.tremSpeed = p.vibSpeed || p.tremSpeed || 30;
      }

      const depth = (activeModType === "tremolo") ? p.tremDepth : p.vibDepth;
      const speed = (activeModType === "tremolo") ? p.tremSpeed : p.vibSpeed;
      updateKnobDisplay("moddepth", depth);
      updateKnobDisplay("modspeed", speed);

      audioPreview.updateLiveParam("modtype", activeModType);
      audioPreview.updateLiveParam("moddepth", depth);
      audioPreview.updateLiveParam("modspeed", speed);

      markDirty();
      const modTypeId = (activeModType === "vibrato" ? 0 : (activeModType === "chorus" ? 1 : 2));
      serial.sendCommand(`SET modtype ${modTypeId}`);
      serial.sendCommand(`SET moddepth ${depth}`);
      serial.sendCommand(`SET modspeed ${speed}`);
    });
  });

  // Octave Segmented
  document.querySelectorAll("#octaveSegmented .seg-btn").forEach((btn) => {
    btn.addEventListener("click", () => {
      const oct = parseInt(btn.dataset.octave);
      setOctave(oct, true);
    });
  });

  // BLE MIDI Mode Toggle
  document.getElementById("bleMidiToggle").addEventListener("change", (e) => {
    setBleMidiMode(e.target.checked, true);
  });

  // Save to Flash
  document.getElementById("btnSaveFlash").addEventListener("click", () => {
    serial.sendCommand(`SAVE ${activeSlotIndex}`);
    markClean();
    logMessage(`Saved preset ${activeSlotIndex + 1} to ESP32 Flash`, "system");
  });

  // Export Bank JSON
  document.getElementById("btnExportBank").addEventListener("click", () => {
    const dataStr = "data:text/json;charset=utf-8," + encodeURIComponent(JSON.stringify(presetBank, null, 2));
    const dlAnchor = document.createElement("a");
    dlAnchor.setAttribute("href", dataStr);
    dlAnchor.setAttribute("download", `scout_synth_bank_${new Date().toISOString().slice(0,10)}.json`);
    dlAnchor.click();
    logMessage("Exported preset bank to JSON file", "system");
  });

  // Import Bank JSON
  const fileInput = document.getElementById("importFileInput");
  document.getElementById("btnImportBank").addEventListener("click", () => {
    fileInput.click();
  });

  fileInput.addEventListener("change", (e) => {
    const file = e.target.files[0];
    if (!file) return;
    const reader = new FileReader();
    reader.onload = (event) => {
      try {
        const imported = JSON.parse(event.target.result);
        if (Array.isArray(imported) && imported.length > 0) {
          imported.slice(0, NUM_PRESETS).forEach((p, idx) => {
            presetBank[idx] = Object.assign({}, FACTORY_PRESETS[idx], p);
            // Send each preset to hardware
            serial.sendCommand(`SET_PRESET ${idx} ${JSON.stringify(presetBank[idx])}`);
          });
          serial.sendCommand("SAVE_ALL");
          renderPresetSlots();
          loadPresetIntoUI(presetBank[activeSlotIndex]);
          logMessage("Successfully imported bank and sent to synth", "system");
        }
      } catch (err) {
        alert("Failed to parse JSON preset file: " + err.message);
      }
    };
    reader.readAsText(file);
  });

  // Factory Reset
  document.getElementById("btnFactoryReset").addEventListener("click", () => {
    if (confirm("Reset all 8 presets to original factory defaults?")) {
      presetBank = JSON.parse(JSON.stringify(FACTORY_PRESETS));
      renderPresetSlots();
      loadPresetIntoUI(presetBank[activeSlotIndex]);
      serial.sendCommand("FACTORY_RESET");
      markClean();
      logMessage("Factory reset: restored default 8 sound patches", "system");
    }
  });
}

function setOctave(oct, sendToHardware = true) {
  currentOctave = oct;
  document.querySelectorAll("#octaveSegmented .seg-btn").forEach((btn) => {
    btn.classList.toggle("active", parseInt(btn.dataset.octave) === oct);
  });
  if (sendToHardware) {
    serial.sendCommand(`SET_OCTAVE ${oct}`);
  }
}

function setBleMidiMode(active, sendToHardware = true) {
  bleMidiMode = active;
  document.getElementById("bleMidiToggle").checked = active;
  if (sendToHardware) {
    serial.sendCommand(`SET_MIDI_MODE ${active ? 1 : 0}`);
  }
}

function updateConnectionUI(connected) {
  const btn = document.getElementById("btnConnect");
  const text = document.getElementById("connectText");
  if (connected) {
    btn.classList.add("connected");
    text.textContent = "Synth Connected";
  } else {
    btn.classList.remove("connected");
    text.textContent = "Connect Synth";
  }
}

function logMessage(msg, type = "system") {
  const logs = document.getElementById("consoleLogs");
  if (!logs) return;
  const line = document.createElement("div");
  line.className = `log-line ${type}`;
  const time = new Date().toLocaleTimeString();
  line.textContent = `[${time}] ${msg}`;
  logs.appendChild(line);
  logs.scrollTop = logs.scrollHeight;
}

// ==========================================================================
// 10. INITIALIZATION
// ==========================================================================
window.addEventListener("DOMContentLoaded", () => {
  buildKeyboardUI();
  setupKnobs();
  setupControls();
  renderPresetSlots();
  loadPresetIntoUI(presetBank[0]);
  midi.init();

  logMessage("Scout Studio initialized. Plug USB cable and click 'Connect Synth'.", "system");
});
