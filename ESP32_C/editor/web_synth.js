"use strict";

// ---------------------------------------------------------------------------
// MOTEUR DSP WEB AUDIO (portage 1:1 de src/synth_engine.c et src/effects.c)
// ---------------------------------------------------------------------------
const TWO_PI = 6.28318530718;
const PI = 3.14159265359;
const SINE_LUT_N = 256;
const SYNTH_MAX_VOICES = 4;
const SYNTH_NUM_KEYS = 17;
const BLOCK_SIZE = 128;

const ENV_IDLE = 0;
const ENV_ATTACK = 1;
const ENV_DECAY = 2;
const ENV_SUSTAIN = 3;
const ENV_RELEASE = 4;

const SINE_LUT = new Float32Array(SINE_LUT_N + 1);
for (let i = 0; i <= SINE_LUT_N; i++) {
  SINE_LUT[i] = Math.sin((i / SINE_LUT_N) * TWO_PI);
}

function clamp(v, lo, hi) {
  if (v < lo) return lo;
  if (v > hi) return hi;
  return v;
}

// Convertit un index de touche (0..16) et une octave en fréquence (Hz)
function keyToFreqHz(key, octave) {
  const midiNote = 60 + key + (octave - 2) * 12;
  return 440.0 * Math.pow(2.0, (midiNote - 69) / 12.0);
}

// Résidu PolyBLEP identique au firmware C
function polyBlep(t, dt) {
  if (dt <= 0.0) return 0.0;
  if (t < dt) {
    const x = t / dt;
    return x + x - x * x - 1.0;
  }
  if (t > 1.0 - dt) {
    const x = (t - 1.0) / dt;
    return x * x + x + x + 1.0;
  }
  return 0.0;
}

function oscSample(wave, phase, dt) {
  switch (wave) {
    case 0: {
      // WAVE_SQUARE
      let y = phase < 0.5 ? 1.0 : -1.0;
      y += polyBlep(phase, dt);
      let shifted = phase + 0.5;
      if (shifted >= 1.0) shifted -= 1.0;
      y -= polyBlep(shifted, dt);
      return y;
    }
    case 1: {
      // WAVE_SAW
      let y = 2.0 * phase - 1.0;
      y -= polyBlep(phase, dt);
      return y;
    }
    case 3: {
      // WAVE_TRIANGLE
      return 1.0 - 4.0 * Math.abs(phase - 0.5);
    }
    case 2:
    default: {
      // WAVE_SINE (LUT 256 points)
      const idxF = phase * SINE_LUT_N;
      const idx = idxF | 0;
      const frac = idxF - idx;
      return SINE_LUT[idx] + frac * (SINE_LUT[idx + 1] - SINE_LUT[idx]);
    }
  }
}

class WebSynthDSP {
  constructor(sampleRate) {
    this.sampleRate = sampleRate > 0 ? sampleRate : 44100;
    this.preset = null;
    this.octave = 3;
    this.dac8BitEmulation = true;

    this.osc1Mult = 1.0;
    this.osc2Mult = 1.0;
    this.glideCoeff = 1.0;

    this.voices = [];
    for (let i = 0; i < SYNTH_MAX_VOICES; i++) {
      this.voices.push(this._createVoice());
    }
    this.voiceAgeCounter = 0;
    this.monoStack = [];

    this.noiseLfsr = 0xace1;
    this.lastEnvPeak = 0.0;

    // État des effets (LFO + filtre SVF)
    this.fx = {
      modType: 0,
      vibPhase: 0.0,
      vibRateHz: 0.0,
      vibDepthSemi: 0.0,
      tremPhase: 0.0,
      tremRateHz: 0.0,
      tremDepth: 0.0,
      osc1PitchMult: 1.0,
      osc2PitchMult: 1.0,
      tremGain: 1.0,
      filterEnabled: false,
      filterType: 0,
      filterCutoffHz: 8000.0,
      filterResonance: 0.0,
      filterContour: 0.0,
      svfG: 0.0,
      svfK: 2.0,
      svfA1: 1.0,
      svfA2: 0.0,
      svfA3: 0.0,
      ic1eq: 0.0,
      ic2eq: 0.0,
    };
    this._svfUpdateCoeffs(0, 8000.0, 0.0);
  }

  _createVoice() {
    return {
      gate: false,
      key: -1,
      age: 0,
      currentFreq: 440.0,
      targetFreq: 440.0,
      osc1Phase: 0.0,
      osc2Phase: 0.0,
      envState: ENV_IDLE,
      envLevel: 0.0,
      attackStep: 0.01,
      decayStep: 0.01,
      sustainLevel: 1.0,
      releaseStep: 0.01,
    };
  }

  _nextWhiteNoise() {
    let x = this.noiseLfsr;
    if (x & 1) {
      x = ((x >>> 1) ^ 0xb400) & 0xffff;
    } else {
      x = (x >>> 1) & 0xffff;
    }
    this.noiseLfsr = x;
    return (x & 0xff) * (1.0 / 127.5) - 1.0;
  }

  _svfUpdateCoeffs(type, cutoffHz, resonance) {
    const fx = this.fx;
    const fc = clamp(cutoffHz, 20.0, this.sampleRate * 0.44);
    fx.svfG = Math.tan((PI * fc) / this.sampleRate);
    const res = clamp(resonance, 0.0, 1.0);
    fx.svfK = 2.0 - res * 1.94;
    fx.svfA1 = 1.0 / (1.0 + fx.svfG * (fx.svfG + fx.svfK));
    fx.svfA2 = fx.svfG * fx.svfA1;
    fx.svfA3 = fx.svfG * fx.svfA2;
    fx.filterType = type;
  }

  _svfProcess(v0) {
    const fx = this.fx;
    let v1 = fx.svfA1 * fx.ic1eq + fx.svfA2 * (v0 - fx.ic2eq);

    // Saturation type Acid dans la boucle de résonance
    if (fx.filterType === 3) {
      v1 = v1 - v1 * v1 * v1 * 0.15;
    }

    const v2 = fx.ic2eq + fx.svfA2 * fx.ic1eq + fx.svfA3 * (v0 - fx.ic2eq);
    fx.ic1eq = 2.0 * v1 - fx.ic1eq;
    fx.ic2eq = 2.0 * v2 - fx.ic2eq;

    if (Math.abs(fx.ic1eq) < 1e-6) fx.ic1eq = 0.0;
    if (Math.abs(fx.ic2eq) < 1e-6) fx.ic2eq = 0.0;

    switch (fx.filterType) {
      case 1:
        return v1 * 2.0;
      case 2:
        return (v0 - fx.svfK * v1 - v2) * 1.2;
      case 3:
        return v2 * (1.0 + (1.0 - fx.svfK) * 0.45);
      case 0:
      default:
        return v2 * (1.0 + (1.0 - fx.svfK) * 0.2);
    }
  }

  _effectsUpdateBlock(numSamples, envPeak) {
    const fx = this.fx;
    const dt = numSamples / this.sampleRate;

    fx.osc1PitchMult = 1.0;
    fx.osc2PitchMult = 1.0;
    fx.tremGain = 1.0;

    if (fx.modType === 1 && fx.vibDepthSemi > 0.0001) {
      const lfo = Math.sin(fx.vibPhase * TWO_PI);
      fx.vibPhase = (fx.vibPhase + fx.vibRateHz * dt) % 1.0;
      const mult = Math.pow(2.0, (lfo * fx.vibDepthSemi) / 12.0);
      fx.osc1PitchMult = mult;
      fx.osc2PitchMult = mult;
    } else if (fx.modType === 2 && fx.vibDepthSemi > 0.0001) {
      const lfo = Math.sin(fx.vibPhase * TWO_PI);
      fx.vibPhase = (fx.vibPhase + fx.vibRateHz * dt) % 1.0;
      fx.osc2PitchMult = Math.pow(2.0, (lfo * fx.vibDepthSemi) / 12.0);
    } else if (fx.modType === 3 && fx.tremDepth > 0.0001) {
      const lfo = Math.sin(fx.tremPhase * TWO_PI);
      fx.tremPhase = (fx.tremPhase + fx.tremRateHz * dt) % 1.0;
      const unipolar = (lfo + 1.0) * 0.5;
      fx.tremGain = 1.0 - unipolar * fx.tremDepth;
    }

    if (fx.filterEnabled) {
      let cutoff = fx.filterCutoffHz;
      if (fx.filterContour > 0.001) {
        const sweep = clamp(envPeak, 0.0, 1.0) * (6000.0 - cutoff) * fx.filterContour;
        if (sweep > 0.0) cutoff += sweep;
      }
      this._svfUpdateCoeffs(fx.filterType, cutoff, fx.filterResonance);
    }
  }

  _adsrConfigure(v, attackMs, decayMs, sustain, releaseMs) {
    const atkSamples = Math.max(1.0, attackMs * 0.001 * this.sampleRate);
    const decSamples = Math.max(1.0, decayMs * 0.001 * this.sampleRate);
    const relSamples = Math.max(1.0, releaseMs * 0.001 * this.sampleRate);

    v.sustainLevel = clamp(sustain, 0.0, 1.0);
    v.attackStep = 1.0 / atkSamples;
    v.decayStep = (1.0 - v.sustainLevel) / decSamples;
    v.releaseStep = Math.max(v.sustainLevel, 0.05) / relSamples;
  }

  _adsrNext(v) {
    switch (v.envState) {
      case ENV_ATTACK:
        v.envLevel += v.attackStep;
        if (v.envLevel >= 1.0) {
          v.envLevel = 1.0;
          v.envState = v.sustainLevel < 0.999 ? ENV_DECAY : ENV_SUSTAIN;
        }
        break;
      case ENV_DECAY:
        v.envLevel -= v.decayStep;
        if (v.envLevel <= v.sustainLevel) {
          v.envLevel = v.sustainLevel;
          v.envState = ENV_SUSTAIN;
        }
        break;
      case ENV_SUSTAIN:
        v.envLevel = v.sustainLevel;
        break;
      case ENV_RELEASE:
        v.envLevel -= v.releaseStep;
        if (v.envLevel <= 0.0) {
          v.envLevel = 0.0;
          v.envState = ENV_IDLE;
        }
        break;
      case ENV_IDLE:
      default:
        v.envLevel = 0.0;
        break;
    }
    return v.envLevel;
  }

  applyPreset(preset, resetVoices) {
    if (!preset) return;
    const prevVoices = this.preset ? this.preset.num_voices : preset.num_voices;
    this.preset = { ...preset };
    const p = this.preset;

    this.osc1Mult = Math.pow(2.0, p.osc1_octave);
    const detuneMult = Math.pow(2.0, p.osc2_detune_cents / 1200.0);
    this.osc2Mult = Math.pow(2.0, p.osc2_octave) * detuneMult;

    if (p.glide_ms > 0.5) {
      const glideSamples = p.glide_ms * 0.001 * this.sampleRate;
      this.glideCoeff = 1.0 - Math.exp(-4.6 / glideSamples);
    } else {
      this.glideCoeff = 1.0;
    }

    for (let i = 0; i < SYNTH_MAX_VOICES; i++) {
      this._adsrConfigure(
        this.voices[i],
        p.attack_ms,
        p.decay_ms,
        p.sustain_level,
        p.release_ms
      );
    }

    if (resetVoices) {
      this.monoStack.length = 0;
    }
    if (p.num_voices <= 1 && (resetVoices || prevVoices > 1)) {
      for (let i = 1; i < SYNTH_MAX_VOICES; i++) {
        this.voices[i].gate = false;
        this.voices[i].key = -1;
        if (this.voices[i].envState !== ENV_IDLE) {
          this.voices[i].envState = ENV_RELEASE;
        }
      }
    }

    const fx = this.fx;
    fx.modType = p.mod_type;
    fx.vibRateHz = clamp(p.vib_rate_hz, 0.0, 20.0);
    fx.vibDepthSemi = clamp(p.vib_depth_semitones, 0.0, 2.0);
    fx.tremRateHz = clamp(p.trem_rate_hz, 0.0, 20.0);
    fx.tremDepth = clamp(p.trem_depth, 0.0, 1.0);

    fx.filterEnabled = Boolean(p.filter_enabled);
    fx.filterType = p.filter_type;
    fx.filterCutoffHz = clamp(p.filter_cutoff_hz, 20.0, this.sampleRate * 0.44);
    fx.filterResonance = clamp(p.filter_resonance, 0.0, 1.0);
    fx.filterContour = clamp(p.filter_contour, 0.0, 1.0);
    this._svfUpdateCoeffs(fx.filterType, fx.filterCutoffHz, fx.filterResonance);
  }

  setOctave(octave) {
    this.octave = clamp(octave | 0, 1, 6);
    for (let i = 0; i < SYNTH_MAX_VOICES; i++) {
      const v = this.voices[i];
      if (v.gate && v.key >= 0) {
        const freq = keyToFreqHz(v.key, this.octave);
        v.targetFreq = freq;
        v.currentFreq = freq;
      }
    }
  }

  noteOn(key) {
    if (!this.preset || key < 0 || key >= SYNTH_NUM_KEYS) return;
    const freq = keyToFreqHz(key, this.octave);

    if (this.preset.num_voices <= 1) {
      const wasHeld = this.monoStack.length > 0;
      this.monoStack = this.monoStack.filter((k) => k !== key);
      this.monoStack.push(key);

      const v = this.voices[0];
      v.key = key;
      v.gate = true;
      v.targetFreq = freq;

      if (!wasHeld && v.envState === ENV_IDLE) {
        v.currentFreq = freq;
        v.envState = ENV_ATTACK;
      } else if (!wasHeld) {
        if (this.preset.glide_ms <= 0.5) v.currentFreq = freq;
        v.envState = ENV_ATTACK;
      } else if (this.preset.glide_ms <= 0.5) {
        v.currentFreq = freq;
      }
      return;
    }

    // Mode polyphonique 4 voix
    let slot = -1;
    for (let i = 0; i < SYNTH_MAX_VOICES; i++) {
      if (this.voices[i].key === key && this.voices[i].envState !== ENV_IDLE) {
        slot = i;
        break;
      }
    }
    if (slot < 0) {
      for (let i = 0; i < SYNTH_MAX_VOICES; i++) {
        if (this.voices[i].envState === ENV_IDLE) {
          slot = i;
          break;
        }
      }
    }
    if (slot < 0) {
      let minLevel = 2.0;
      for (let i = 0; i < SYNTH_MAX_VOICES; i++) {
        if (this.voices[i].envState === ENV_RELEASE && this.voices[i].envLevel < minLevel) {
          minLevel = this.voices[i].envLevel;
          slot = i;
        }
      }
    }
    if (slot < 0) {
      let oldest = Infinity;
      for (let i = 0; i < SYNTH_MAX_VOICES; i++) {
        if (this.voices[i].age < oldest) {
          oldest = this.voices[i].age;
          slot = i;
        }
      }
    }

    if (slot >= 0) {
      const v = this.voices[slot];
      v.key = key;
      v.gate = true;
      v.age = ++this.voiceAgeCounter;
      v.currentFreq = freq;
      v.targetFreq = freq;
      v.envState = ENV_ATTACK;
    }
  }

  noteOff(key) {
    if (!this.preset || key < 0 || key >= SYNTH_NUM_KEYS) return;

    if (this.preset.num_voices <= 1) {
      this.monoStack = this.monoStack.filter((k) => k !== key);
      const v = this.voices[0];

      if (this.monoStack.length > 0) {
        const prevKey = this.monoStack[this.monoStack.length - 1];
        const freq = keyToFreqHz(prevKey, this.octave);
        v.key = prevKey;
        v.targetFreq = freq;
        if (this.preset.glide_ms <= 0.5) v.currentFreq = freq;
      } else {
        v.gate = false;
        if (v.envState !== ENV_IDLE) v.envState = ENV_RELEASE;
      }
      return;
    }

    for (let i = 0; i < SYNTH_MAX_VOICES; i++) {
      const v = this.voices[i];
      if (v.gate && v.key === key) {
        v.gate = false;
        if (v.envState !== ENV_IDLE) v.envState = ENV_RELEASE;
      }
    }
  }

  allNotesOff() {
    this.monoStack.length = 0;
    for (let i = 0; i < SYNTH_MAX_VOICES; i++) {
      this.voices[i].gate = false;
      if (this.voices[i].envState !== ENV_IDLE) {
        this.voices[i].envState = ENV_RELEASE;
      }
    }
  }

  renderBuffer(out) {
    const total = out.length;
    if (!this.preset) {
      out.fill(0);
      return;
    }

    // Traite par sous-blocs de 128 échantillons pour correspondre au cadencement ESP32
    let offset = 0;
    while (offset < total) {
      const n = Math.min(BLOCK_SIZE, total - offset);
      this._renderBlock(out, offset, n);
      offset += n;
    }
  }

  _renderBlock(out, offset, numSamples) {
    const p = this.preset;
    const invSr = 1.0 / this.sampleRate;
    const polyHeadroom = p.num_voices > 1 ? 0.45 : 0.85;
    const useOsc2 = p.osc2_level > 0.001 || p.ring_mod_level > 0.001;
    const useRing = p.ring_mod_level > 0.001;
    const useNoise = p.noise_level > 0.001;
    const isMono = p.num_voices <= 1;
    const maxVoices = isMono ? 1 : SYNTH_MAX_VOICES;

    this._effectsUpdateBlock(numSamples, this.lastEnvPeak);
    const f1Scale = this.osc1Mult * this.fx.osc1PitchMult;
    const f2Scale = this.osc2Mult * this.fx.osc2PitchMult;
    const tremGain = this.fx.tremGain;
    const filterOn = this.fx.filterEnabled;

    let blockEnvPeak = 0.0;

    for (let i = 0; i < numSamples; i++) {
      let mix = 0.0;

      for (let vi = 0; vi < maxVoices; vi++) {
        const v = this.voices[vi];
        if (v.envState === ENV_IDLE) continue;

        if (isMono && this.glideCoeff < 1.0) {
          v.currentFreq += (v.targetFreq - v.currentFreq) * this.glideCoeff;
        } else {
          v.currentFreq = v.targetFreq;
        }

        const dt1 = clamp(v.currentFreq * f1Scale * invSr, 0.0, 0.45);
        const s1 = oscSample(p.osc1_wave, v.osc1Phase, dt1);
        v.osc1Phase += dt1;
        if (v.osc1Phase >= 1.0) v.osc1Phase -= 1.0;

        let voiceSig = s1 * p.osc1_level;

        if (useOsc2) {
          const dt2 = clamp(v.currentFreq * f2Scale * invSr, 0.0, 0.45);
          const s2 = oscSample(p.osc2_wave, v.osc2Phase, dt2);
          v.osc2Phase += dt2;
          if (v.osc2Phase >= 1.0) v.osc2Phase -= 1.0;

          voiceSig += s2 * p.osc2_level;
          if (useRing) {
            voiceSig += s1 * s2 * p.ring_mod_level;
          }
        }

        if (useNoise) {
          voiceSig += this._nextWhiteNoise() * p.noise_level;
        }

        const env = this._adsrNext(v);
        if (env > blockEnvPeak) blockEnvPeak = env;

        mix += voiceSig * env;
      }

      mix *= polyHeadroom;
      mix *= tremGain;
      if (filterOn) {
        mix = this._svfProcess(mix);
      }
      mix *= p.master_volume;

      // Limiteur doux identique au firmware ESP32
      if (mix > 0.85) {
        mix = 0.85 + (mix - 0.85) * 0.25;
      } else if (mix < -0.85) {
        mix = -0.85 + (mix + 0.85) * 0.25;
      }
      mix = clamp(mix, -1.0, 1.0);

      // Quantifie en 8 bits si l'émulation DAC ESP32 est activée
      if (this.dac8BitEmulation) {
        const dacVal = clamp((128 + mix * 127.0) | 0, 0, 255);
        out[offset + i] = (dacVal - 128) / 127.0;
      } else {
        out[offset + i] = mix;
      }
    }

    this.lastEnvPeak = blockEnvPeak;
  }
}

// ---------------------------------------------------------------------------
// CONTRÔLEUR AUDIO NAVIGATEUR (fonctionne en file:// et http://localhost)
// ---------------------------------------------------------------------------
class LocalWebAudioSynth {
  constructor() {
    this.ctx = null;
    this.node = null;
    this.dsp = null;
    this.enabled = true;
    this.dac8Bit = true;
    this.pendingPreset = null;
    this.pendingOctave = 3;
  }

  ensureStarted() {
    if (!this.enabled) return;

    if (!this.ctx) {
      const AudioCtx = window.AudioContext || window.webkitAudioContext;
      if (!AudioCtx) return;

      // Tente 32 kHz (fréquence native ESP32), sinon utilise la fréquence système
      try {
        this.ctx = new AudioCtx({ sampleRate: 32000, latencyHint: "interactive" });
      } catch (_err) {
        this.ctx = new AudioCtx({ latencyHint: "interactive" });
      }

      this.dsp = new WebSynthDSP(this.ctx.sampleRate);
      this.dsp.dac8BitEmulation = this.dac8Bit;
      this.dsp.setOctave(this.pendingOctave);
      if (this.pendingPreset) {
        this.dsp.applyPreset(this.pendingPreset, true);
      }

      // ScriptProcessorNode (512 éch.) fonctionne de façon fiable en file:// comme en localhost
      this.node = this.ctx.createScriptProcessor(512, 0, 1);
      this.node.onaudioprocess = (ev) => {
        const out = ev.outputBuffer.getChannelData(0);
        if (!this.enabled || !this.dsp) {
          out.fill(0);
          return;
        }
        this.dsp.renderBuffer(out);
      };
      this.node.connect(this.ctx.destination);
    }

    if (this.ctx && this.ctx.state === "suspended") {
      this.ctx.resume().catch(() => {});
    }
  }

  setEnabled(enabled) {
    this.enabled = Boolean(enabled);
    if (!this.enabled && this.dsp) {
      this.dsp.allNotesOff();
    }
    if (this.enabled && this.ctx && this.ctx.state === "suspended") {
      this.ctx.resume().catch(() => {});
    }
  }

  setDac8Bit(enabled) {
    this.dac8Bit = Boolean(enabled);
    if (this.dsp) {
      this.dsp.dac8BitEmulation = this.dac8Bit;
    }
  }

  loadPreset(preset) {
    this.pendingPreset = preset ? { ...preset } : null;
    if (this.dsp && preset) {
      this.dsp.applyPreset(preset, true);
    }
  }

  updatePreset(preset) {
    this.pendingPreset = preset ? { ...preset } : null;
    if (this.dsp && preset) {
      this.dsp.applyPreset(preset, false);
    }
  }

  setOctave(octave) {
    this.pendingOctave = octave;
    if (this.dsp) {
      this.dsp.setOctave(octave);
    }
  }

  noteOn(key) {
    if (!this.enabled) return;
    this.ensureStarted();
    if (this.dsp) {
      this.dsp.noteOn(key);
    }
  }

  noteOff(key) {
    if (this.dsp) {
      this.dsp.noteOff(key);
    }
  }

  allNotesOff() {
    if (this.dsp) {
      this.dsp.allNotesOff();
    }
  }
}

window.LocalWebAudioSynth = LocalWebAudioSynth;
