"use strict";

// ---------------------------------------------------------------------------
// MOTEUR DSP WEB AUDIO (portage 1:1 de src/synth_engine.c et src/effects.c)
// ---------------------------------------------------------------------------
const TWO_PI = 6.28318530718;
const SYNTH_MAX_VOICES = 4;
const SYNTH_NUM_KEYS = 17;
const BLOCK_SIZE = 128;

const ENV_IDLE = 0;
const ENV_ATTACK = 1;
const ENV_DECAY = 2;
const ENV_SUSTAIN = 3;
const ENV_RELEASE = 4;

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

// Formes d'onde directes (identiques à src/synth_engine.c)
function oscSample(wave, phase) {
  switch (wave) {
    case 0:
      return phase < 0.5 ? 1.0 : -1.0;
    case 1:
      return 2.0 * phase - 1.0;
    case 3:
      return 1.0 - 4.0 * Math.abs(phase - 0.5);
    case 2:
    default:
      return Math.sin(phase * TWO_PI);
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
    this.nextVoice = 0;
    this.lastEnvPeak = 0.0;

    // État des effets (LFO + filtre RC 1er ordre)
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
      filterContour: 0.0,
      alpha: 0.5,
      prevLow: 0.0,
      prevLow2: 0.0,
    };
    this._filterUpdateAlpha(0, 8000.0);
  }

  _createVoice() {
    return {
      gate: false,
      key: -1,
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

  _filterUpdateAlpha(type, cutoffHz) {
    const fx = this.fx;
    const fc = clamp(cutoffHz, 20.0, this.sampleRate * 0.44);
    const omega = TWO_PI * fc;
    fx.alpha = omega / (omega + this.sampleRate);
    fx.filterType = type;
  }

  _filterProcess(x) {
    const fx = this.fx;
    fx.prevLow += fx.alpha * (x - fx.prevLow);

    if (fx.filterType === 2) {
      return x - fx.prevLow;
    }
    if (fx.filterType === 1) {
      fx.prevLow2 += fx.alpha * 0.25 * (fx.prevLow - fx.prevLow2);
      return (fx.prevLow - fx.prevLow2) * 1.8;
    }
    return fx.prevLow;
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
      this._filterUpdateAlpha(fx.filterType, cutoff);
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

  applyPreset(preset, resetExtraVoices = true) {
    if (!preset) return;
    if (!this.preset) {
      this.preset = { ...preset };
    } else {
      Object.assign(this.preset, preset);
    }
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

    if (resetExtraVoices && p.num_voices <= 1) {
      for (let i = 1; i < SYNTH_MAX_VOICES; i++) {
        this.voices[i].gate = false;
        this.voices[i].key = -1;
        this.voices[i].envState = ENV_IDLE;
        this.voices[i].envLevel = 0.0;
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
    fx.filterContour = clamp(p.filter_contour, 0.0, 1.0);
    this._filterUpdateAlpha(fx.filterType, fx.filterCutoffHz);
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

    // Mode monophonique : utilise toujours la voix 0
    if (this.preset.num_voices <= 1) {
      const v = this.voices[0];
      const alreadyPlaying = v.gate;
      v.key = key;
      v.gate = true;
      v.targetFreq = freq;

      if (!alreadyPlaying || this.preset.glide_ms <= 0.5) {
        v.currentFreq = freq;
      }
      if (!alreadyPlaying) {
        v.envState = ENV_ATTACK;
      }
      return;
    }

    // Mode polyphonique 4 voix : réutilise la touche, sinon voix libre, sinon rotation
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
      slot = this.nextVoice;
      this.nextVoice = (this.nextVoice + 1) % SYNTH_MAX_VOICES;
    }

    const v = this.voices[slot];
    v.key = key;
    v.gate = true;
    v.currentFreq = freq;
    v.targetFreq = freq;
    v.envState = ENV_ATTACK;
  }

  noteOff(key) {
    if (!this.preset || key < 0 || key >= SYNTH_NUM_KEYS) return;

    const maxVoices = this.preset.num_voices <= 1 ? 1 : SYNTH_MAX_VOICES;
    for (let i = 0; i < maxVoices; i++) {
      const v = this.voices[i];
      if (v.gate && v.key === key) {
        v.gate = false;
        if (v.envState !== ENV_IDLE) v.envState = ENV_RELEASE;
      }
    }
  }

  allNotesOff() {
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
    const headroom = p.num_voices > 1 ? 0.45 : 0.85;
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

        const s1 = oscSample(p.osc1_wave, v.osc1Phase);
        v.osc1Phase += clamp(v.currentFreq * f1Scale * invSr, 0.0, 0.45);
        if (v.osc1Phase >= 1.0) v.osc1Phase -= 1.0;

        let voiceSig = s1 * p.osc1_level;

        if (useOsc2) {
          const s2 = oscSample(p.osc2_wave, v.osc2Phase);
          v.osc2Phase += clamp(v.currentFreq * f2Scale * invSr, 0.0, 0.45);
          if (v.osc2Phase >= 1.0) v.osc2Phase -= 1.0;

          voiceSig += s2 * p.osc2_level;
          if (useRing) {
            voiceSig += s1 * s2 * p.ring_mod_level;
          }
        }

        if (useNoise) {
          voiceSig += (Math.random() * 2.0 - 1.0) * p.noise_level;
        }

        const env = this._adsrNext(v);
        if (env > blockEnvPeak) blockEnvPeak = env;

        mix += voiceSig * env;
      }

      mix *= headroom;
      mix *= tremGain;
      if (filterOn) {
        mix = this._filterProcess(mix);
      }
      mix *= p.master_volume;
      mix = clamp(mix, -1.0, 1.0);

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
// CONTRÔLEUR AUDIO NAVIGATEUR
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

      // Utilise la fréquence native du système (44,1/48 kHz) pour éviter le rééchantillonnage logiciel
      this.ctx = new AudioCtx({ latencyHint: "interactive" });

      this.dsp = new WebSynthDSP(this.ctx.sampleRate);
      this.dsp.dac8BitEmulation = this.dac8Bit;
      this.dsp.setOctave(this.pendingOctave);
      if (this.pendingPreset) {
        this.dsp.applyPreset(this.pendingPreset, true);
      }

      // Tampon 1024 échantillons (~21 ms à 48 kHz) pour une lecture fluide sans craquement
      this.node = this.ctx.createScriptProcessor(1024, 0, 1);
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
