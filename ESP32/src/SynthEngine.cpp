#include "SynthEngine.h"
#include <tables/square_no_alias_2048_int8.h>

SynthEngine::SynthEngine(Notes& notesManager) : 
  voices {
    { Oscil<2048, AUDIO_RATE>(SQUARE_NO_ALIAS_2048_DATA), Oscil<2048, AUDIO_RATE>(SQUARE_NO_ALIAS_2048_DATA), ADSR<CONTROL_RATE, AUDIO_RATE>(), Line<float>(), 440.0f, 440.0f, 0, false, 0 },
    { Oscil<2048, AUDIO_RATE>(SQUARE_NO_ALIAS_2048_DATA), Oscil<2048, AUDIO_RATE>(SQUARE_NO_ALIAS_2048_DATA), ADSR<CONTROL_RATE, AUDIO_RATE>(), Line<float>(), 440.0f, 440.0f, 0, false, 0 },
    { Oscil<2048, AUDIO_RATE>(SQUARE_NO_ALIAS_2048_DATA), Oscil<2048, AUDIO_RATE>(SQUARE_NO_ALIAS_2048_DATA), ADSR<CONTROL_RATE, AUDIO_RATE>(), Line<float>(), 440.0f, 440.0f, 0, false, 0 },
    { Oscil<2048, AUDIO_RATE>(SQUARE_NO_ALIAS_2048_DATA), Oscil<2048, AUDIO_RATE>(SQUARE_NO_ALIAS_2048_DATA), ADSR<CONTROL_RATE, AUDIO_RATE>(), Line<float>(), 440.0f, 440.0f, 0, false, 0 }
  },
  currentVibrato(0),
  currentTremolo(255),
  activePreset(nullptr),
  notes(notesManager), 
  activeVoiceCount(0),
  lastMonoFreq(0.0f),
  monoReleaseFrames(255),
  vibratoLfo(SIN2048_DATA),
  tremoloLfo(SIN2048_DATA),
  lastAudioMaxEnv(0)
{
}

void SynthEngine::init() {
  startMozzi(64); // Control rate of 64 Hz
}

void SynthEngine::loadPreset(Preset* p) {
  activePreset = p;
  for (int i = 0; i < NUM_VOICES; i++) {
    voices[i].vco.setTable(p->waveform);
    voices[i].vcoChorus.setTable(p->waveform);
    voices[i].envelope.setADLevels(255, p->envSustainLevel);
    voices[i].envelope.setTimes(p->envAttack, p->envDecay, 1000000, p->envRelease);
  }
  vibratoLfo.setFreq(p->vibratoSpeed);
  tremoloLfo.setFreq(p->tremoloSpeed);
}

void SynthEngine::updateControl(KeyBuffer& buffer, int octave, bool isPreviewing) {
  if (isPreviewing) {
    activeVoiceCount = (activePreset->numVoices > 1) ? 2 : 1;
  } else {
    activeVoiceCount = buffer.getSize();
  }

  // LFO Modulations
  currentVibrato = (vibratoLfo.next() * activePreset->vibratoDepth) >> 8; 
  currentTremolo = 255 - (((tremoloLfo.next() + 128) * activePreset->tremoloDepth) >> 8);

  // VOICE ALLOCATION LOGIC
  
  if (activePreset->numVoices == 1) {
    // ----------------------------------------------------
    // MONOPHONIC MODE (Last-Note Priority & Glide with Portamento Memory)
    // ----------------------------------------------------
    if (activeVoiceCount > 0) {
      char key = isPreviewing ? 0 : buffer.getAt(0); // Index 0 is the most recently pressed key
      float targetFreq = notes.get(key) / 4 * pow(2, octave);
      float steps = (float)(activePreset->glideTimeMs * AUDIO_RATE) / 1000.0f;
      
      if (!voices[0].isActive) {
        // Key just pressed, no note currently held
        // If played within portamento memory window (< ~1.25s / 80 frames at 64Hz control rate), glide from last note!
        if (steps > 0 && lastMonoFreq > 20.0f && monoReleaseFrames < 80) {
          voices[0].glide.set(lastMonoFreq, targetFreq, steps);
          voices[0].currentFreq = lastMonoFreq;
        } else {
          voices[0].glide.set(targetFreq, targetFreq, 1);
          voices[0].currentFreq = targetFreq;
        }
        voices[0].targetFreq = targetFreq;
        voices[0].isActive = true;
        voices[0].currentKey = key;
        voices[0].envelope.noteOn();
      } else if (voices[0].currentKey != key) {
        // Legato glide while note is held
        voices[0].targetFreq = targetFreq;
        if (steps > 0) {
          voices[0].glide.set(voices[0].currentFreq, targetFreq, steps);
        } else {
          voices[0].glide.set(targetFreq, targetFreq, 1);
        }
        voices[0].isActive = true; // Resume if we were in the tolerance window
        voices[0].currentKey = key;
        voices[0].envelope.noteOn();
      }
      voices[0].legatoFrames = 0; // Reset tolerance counter
      lastMonoFreq = targetFreq;
      monoReleaseFrames = 0;
    } else {
      // No keys pressed
      if (voices[0].isActive) {
        voices[0].envelope.noteOff();
        voices[0].legatoFrames++;
        // Give a 4-frame (~60ms) tolerance window before breaking the legato/glide
        if (voices[0].legatoFrames > 4) {
          voices[0].isActive = false;
        }
      }
      if (monoReleaseFrames < 255) {
        monoReleaseFrames++;
      }
    }
    
  } else {
    // ----------------------------------------------------
    // POLYPHONIC MODE 
    // ----------------------------------------------------
    bool matched[NUM_VOICES] = {false};
    
    // First, maintain currently held keys
    for (int i = 0; i < activeVoiceCount; i++) {
      char key = isPreviewing ? (i == 0 ? 0 : 4) : buffer.getAt(i);
      
      for (int v = 0; v < NUM_VOICES; v++) {
        if (voices[v].isActive && voices[v].currentKey == key && !matched[v]) {
          matched[v] = true; // Key is still held
          voices[v].legatoFrames = 0;
          break;
        }
      }
    }
    
    // Process key releases
    for (int v = 0; v < NUM_VOICES; v++) {
      if (voices[v].isActive && !matched[v]) {
        voices[v].envelope.noteOff();
        voices[v].legatoFrames++;
        if (voices[v].legatoFrames > 4) {
          voices[v].isActive = false; // Officially free after tolerance
        }
      }
    }
    
    // Find min and max keys for glide logic
    char minKey = 127;
    char maxKey = -1;
    for (int i = 0; i < activeVoiceCount; i++) {
      char k = isPreviewing ? (i == 0 ? 0 : 4) : buffer.getAt(i);
      if (k < minKey) minKey = k;
      if (k > maxKey) maxKey = k;
    }
    
    // Now allocate new keys
    for (int i = 0; i < activeVoiceCount; i++) {
      char key = isPreviewing ? (i == 0 ? 0 : 4) : buffer.getAt(i);
      bool alreadyAssigned = false;
      
      for (int v = 0; v < NUM_VOICES; v++) {
        if (voices[v].isActive && voices[v].currentKey == key) {
          alreadyAssigned = true;
          break;
        }
      }
      
      if (!alreadyAssigned) {
        // Find a free voice
        int allocatedVoice = -1;
        
        // Priority 1: Completely inactive voices
        for (int v = 0; v < NUM_VOICES; v++) {
          if (!voices[v].isActive) {
            allocatedVoice = v;
            break;
          }
        }
        
        // Priority 2: Voices in release phase (isActive but not matched, meaning they were released but within tolerance)
        if (allocatedVoice == -1) {
          for (int v = 0; v < NUM_VOICES; v++) {
            if (voices[v].isActive && !matched[v]) {
              allocatedVoice = v;
              break;
            }
          }
        }
        
        // Allocate!
        if (allocatedVoice != -1) {
          int v = allocatedVoice;
          float targetFreq = notes.get(key) / 4 * pow(2, octave);
          float steps = (float)(activePreset->glideTimeMs * AUDIO_RATE) / 1000.0f;
          voices[v].targetFreq = targetFreq;
          voices[v].currentFreq = targetFreq;
          voices[v].glide.set(targetFreq, targetFreq, 1);
          
          voices[v].isActive = true;
          voices[v].currentKey = key;
          matched[v] = true;
          voices[v].legatoFrames = 0;
          voices[v].envelope.noteOn();
        }
      }
    }
  }
  
  // ----------------------------------------------------
  // UPDATE ALL ACTIVE ENVELOPES & MG-1 RESONANT FILTER
  // ----------------------------------------------------
  for (int v = 0; v < NUM_VOICES; v++) {
    voices[v].envelope.update();
  }

  // Modulate filter cutoff with Contour amount
  int baseCutoff = activePreset->filterCutoff;
  int contourAmt = ((int)activePreset->filterContour * lastAudioMaxEnv) >> 8;
  int finalCutoff = constrain(baseCutoff + contourAmt, 20, 250);
  lpf.setCutoffFreqAndResonance((uint8_t)finalCutoff, activePreset->filterResonance);
}

int SynthEngine::updateAudio() {
  long asig = 0;
  int playingVoices = 0;
  int currentSampleMaxEnv = 0;
  
  // 1. OSCILLATEURS & 2. ATTAQUE / RELEASE
  for (int v = 0; v < NUM_VOICES; v++) {
    if (voices[v].envelope.playing()) {
      playingVoices++;
      
      // Portamento glide (strictly in mono mode when glideTimeMs > 0)
      if (activePreset->numVoices == 1 && activePreset->glideTimeMs > 0) {
        float nextFreq = voices[v].glide.next();
        if ((voices[v].currentFreq <= voices[v].targetFreq && nextFreq >= voices[v].targetFreq) ||
            (voices[v].currentFreq >= voices[v].targetFreq && nextFreq <= voices[v].targetFreq)) {
          voices[v].currentFreq = voices[v].targetFreq;
          voices[v].glide.set(voices[v].targetFreq, voices[v].targetFreq, 1);
        } else {
          voices[v].currentFreq = nextFreq;
        }
      }
      
      long osc_out = 0;
      if (activePreset->modType == MOD_CHORUS) {
        // CHORUS: Clean dry oscillator + vibrato wet oscillator superimposed
        voices[v].vco.setFreq(voices[v].currentFreq);
        voices[v].vcoChorus.setFreq(voices[v].currentFreq + currentVibrato);
        osc_out = (voices[v].vco.next() + voices[v].vcoChorus.next()) >> 1;
      } else if (activePreset->modType == MOD_VIBRATO) {
        voices[v].vco.setFreq(voices[v].currentFreq + currentVibrato);
        osc_out = voices[v].vco.next();
      } else { // MOD_TREMOLO
        voices[v].vco.setFreq(voices[v].currentFreq);
        osc_out = voices[v].vco.next();
      }

      long env_out = voices[v].envelope.next();
      if ((int)env_out > currentSampleMaxEnv) {
        currentSampleMaxEnv = (int)env_out;
      }
      asig += (osc_out * env_out) >> 8; 
    }
  }
  
  lastAudioMaxEnv = currentSampleMaxEnv;

  // 3. MODULATION (Tremolo Amplitude Modulation)
  if (activePreset->modType == MOD_TREMOLO) {
    asig = (asig * currentTremolo) >> 8;
  }
  
  // Dynamic Polyphony Gain Compensation (Ducking before filter)
  if (playingVoices == 2) {
    asig = (asig * 160) >> 8; // Headroom for 2 voices (~62% volume)
  } else if (playingVoices == 3) {
    asig = (asig * 110) >> 8; // Headroom for 3 voices (~43% volume)
  } else if (playingVoices >= 4) {
    asig = (asig * 80) >> 8;  // Headroom for 4 voices (~31% volume)
  }

  // 4. FILTRE À LA FIN (Realistic MG-1 Low-Pass Filter)
  if (activePreset->filterEnabled) {
    asig = lpf.next((int8_t)constrain(asig, -128, 127));
  }
  
  // 5. ET APRÈS, MASTER VOLUME
  asig = (asig * activePreset->masterVolume) >> 8;

  // Soft limiting to smoothly compress peaks instead of harsh digital square-wave clipping
  if (asig > 120) {
    asig = 120 + ((asig - 120) >> 2);
  } else if (asig < -120) {
    asig = -120 + ((asig + 120) >> 2);
  }
  
  // Final clamp output to 8-bit limits (-128 to 127) for DAC
  if (asig > 127) asig = 127;
  if (asig < -128) asig = -128;
  
  return (int)asig;
}
