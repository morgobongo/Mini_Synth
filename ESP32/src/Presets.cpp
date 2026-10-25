#include "Presets.h"
#include <Preferences.h>
#include <tables/square_no_alias_2048_int8.h>
#include <tables/saw2048_int8.h>
#include <tables/sin2048_int8.h>
#include <tables/triangle2048_int8.h>

#define PRESET_NVS_VERSION 105

// Global pointer array for backward compatibility with existing code
Preset* soundBank[NUM_PRESETS] = { nullptr };

int PresetManager::_activeIndex = 0;
Preset PresetManager::_bank[NUM_PRESETS];

// 8 Curated Factory Presets (Slots 0 to 3 match the exact original synth sounds)
const PresetData PresetManager::FACTORY_PRESETS[NUM_PRESETS] = {
  // Slot 0: Original Oskitone (Square Mono, 3% glide, instant gate envelope, FILTER BYPASSED)
  { "Oskitone",       1, WAVE_SQUARE, 3, 0, 0, 100, 0, 0, 100, 0, 0, MOD_VIBRATO, 0, 30, 0, 20, GLIDE_ALL, 50 },

  // Slot 1: Modular Canvas (Square Poly 4v, expressive vibrato, FILTER BYPASSED)
  { "Modular Canvas", 4, WAVE_SQUARE, 0, 2, 0, 100, 1, 0, 100, 0, 0, MOD_VIBRATO, 50, 30, 0, 20, GLIDE_ALL, 31 },

  // Slot 2: Lead Synth (Sawtooth Mono, portamento glide, FILTER BYPASSED)
  { "Lead Synth",     1, WAVE_SAW,    8, 5, 0, 100, 10, 0, 100, 0, 0, MOD_VIBRATO, 20, 20, 0, 0, GLIDE_ALL, 63 },

  // Slot 3: Oskitone Poly (Square Poly 4v, instant gate, FILTER BYPASSED)
  { "Oskitone Poly",  4, WAVE_SQUARE, 3, 0, 0, 100, 0, 0, 100, 0, 0, MOD_VIBRATO, 0, 30, 0, 20, GLIDE_ALL, 31 },

  // Slot 4: Warm Pad (Sawtooth Poly 4v, slow attack, rich Chorus, warm MG-1 filter)
  { "Warm Pad",       4, WAVE_SAW,    0, 25, 0, 100, 30, 1, 65, 10, 15, MOD_CHORUS, 35, 25, 0, 0, GLIDE_ALL, 30 },

  // Slot 5: Sub Bass (Sine Mono, punchy decay, resonant low-pass)
  { "Sine Bass",      1, WAVE_SINE,   1, 0, 0, 100, 5, 1, 80, 25, 0, MOD_VIBRATO, 0, 0, 0, 0, GLIDE_ALL, 75 },

  // Slot 6: Theremin (Sine Mono, deep glide, singing vibrato)
  { "Theremin",       1, WAVE_SINE,   18, 10, 0, 100, 8, 1, 100, 30, 0, MOD_VIBRATO, 45, 30, 0, 0, GLIDE_ALL, 65 },

  // Slot 7: 8-Bit Trem (Square Poly 4v, rapid chiptune tremolo, resonant contour)
  { "Chiptune FX",    4, WAVE_SQUARE, 0, 0, 0, 100, 2, 1, 85, 50, 75, MOD_TREMOLO, 0, 0, 60, 70, GLIDE_ALL, 35 }
};

const int8_t* getWaveformTable(uint8_t waveType) {
  switch (waveType) {
    case WAVE_SAW:      return SAW2048_DATA;
    case WAVE_SINE:     return SIN2048_DATA;
    case WAVE_TRIANGLE: return TRIANGLE2048_DATA;
    case WAVE_SQUARE:
    default:            return SQUARE_NO_ALIAS_2048_DATA;
  }
}

void PresetManager::applyData(Preset& p, const PresetData& d) {
  p.data = d;
  p.numVoices = (d.numVoices > 1) ? 4 : 1;
  p.waveform = getWaveformTable(d.waveform);
  p.glideTimeMs = mapPct(d.glidePct, 0, 300);      // Tight musical glide: 0 to 300 ms
  p.envAttack = mapPct(d.attackPct, 2, 500);       // Musical attack: 2ms to 500ms
  p.envDecay = mapPct(d.decayPct, 2, 2000);
  p.envSustainLevel = mapPct(d.sustainPct, 0, 255);
  p.envRelease = mapPct(d.releasePct, 2, 5000);
  p.filterEnabled = (d.filterEnabled > 0);
  p.filterCutoff = (uint8_t)mapPct(d.filterCutoffPct, 20, 250);
  p.filterResonance = (uint8_t)mapPct(d.filterResonancePct, 0, 240);
  p.filterContour = (uint8_t)mapPct(d.filterContourPct, 0, 240);
  p.modType = (ModulationType)constrain(d.modType, 0, 2);

  // Logarithmic / Quadratic depth response for natural potentiometer feel
  long effVib = ((long)d.vibDepthPct * d.vibDepthPct); // 0 to 10000
  p.vibratoDepth = (int)((effVib * 50) / 10000);
  p.vibratoSpeed = mapPctFloat(d.vibSpeedPct, 0.5f, 8.0f);  // Musical LFO: 0.5 to 8.0 Hz

  long effTrem = ((long)d.tremDepthPct * d.tremDepthPct); // 0 to 10000
  p.tremoloDepth = (int)((effTrem * 255) / 10000);
  p.tremoloSpeed = mapPctFloat(d.tremSpeedPct, 0.5f, 8.0f); // Musical LFO: 0.5 to 8.0 Hz

  p.polyGlideMode = (PolyGlideMode)constrain(d.polyGlideMode, 0, 2);
  p.masterVolume = mapPct(d.masterVolumePct, 0, 255);
}

void PresetManager::init() {
  Preferences prefs;
  prefs.begin("scout_synth", false);
  
  uint32_t savedVersion = prefs.getUInt("ver", 0);
  bool needInit = (savedVersion != PRESET_NVS_VERSION);

  PresetData rawBank[NUM_PRESETS];

  if (needInit) {
    memcpy(rawBank, FACTORY_PRESETS, sizeof(FACTORY_PRESETS));
    prefs.putBytes("bank", rawBank, sizeof(rawBank));
    prefs.putUInt("ver", PRESET_NVS_VERSION);
    prefs.putInt("active", 0);
  } else {
    size_t len = prefs.getBytes("bank", rawBank, sizeof(rawBank));
    if (len != sizeof(rawBank)) {
      memcpy(rawBank, FACTORY_PRESETS, sizeof(FACTORY_PRESETS));
      prefs.putBytes("bank", rawBank, sizeof(rawBank));
    }
  }

  _activeIndex = prefs.getInt("active", 0);
  if (_activeIndex < 0 || _activeIndex >= NUM_PRESETS) {
    _activeIndex = 0;
  }
  prefs.end();

  // Convert raw bank to internal Presets
  for (int i = 0; i < NUM_PRESETS; i++) {
    applyData(_bank[i], rawBank[i]);
    soundBank[i] = &_bank[i];
  }
}

int PresetManager::getNumPresets() {
  return NUM_PRESETS;
}

int PresetManager::getActiveIndex() {
  return _activeIndex;
}

void PresetManager::setActiveIndex(int index) {
  if (index >= 0 && index < NUM_PRESETS) {
    _activeIndex = index;
    Preferences prefs;
    prefs.begin("scout_synth", false);
    prefs.putInt("active", _activeIndex);
    prefs.end();
  }
}

Preset* PresetManager::getActivePreset() {
  return &_bank[_activeIndex];
}

Preset* PresetManager::getPreset(int index) {
  if (index >= 0 && index < NUM_PRESETS) {
    return &_bank[index];
  }
  return &_bank[0];
}

PresetData& PresetManager::getPresetData(int index) {
  if (index >= 0 && index < NUM_PRESETS) {
    return _bank[index].data;
  }
  return _bank[0].data;
}

void PresetManager::updateComputed(int index) {
  if (index >= 0 && index < NUM_PRESETS) {
    applyData(_bank[index], _bank[index].data);
  }
}

bool PresetManager::setParam(int index, const char* paramName, int value) {
  if (index < 0 || index >= NUM_PRESETS) return false;
  PresetData& d = _bank[index].data;
  
  if (strcasecmp(paramName, "voices") == 0) {
    d.numVoices = (value > 1) ? 4 : 1;
  } else if (strcasecmp(paramName, "wave") == 0) {
    d.waveform = constrain(value, 0, 3);
  } else if (strcasecmp(paramName, "glide") == 0) {
    d.glidePct = constrain(value, 0, 100);
  } else if (strcasecmp(paramName, "attack") == 0) {
    d.attackPct = constrain(value, 0, 100);
  } else if (strcasecmp(paramName, "decay") == 0) {
    d.decayPct = constrain(value, 0, 100);
  } else if (strcasecmp(paramName, "sustain") == 0) {
    d.sustainPct = constrain(value, 0, 100);
  } else if (strcasecmp(paramName, "release") == 0) {
    d.releasePct = constrain(value, 0, 100);
  } else if (strcasecmp(paramName, "filter") == 0) {
    d.filterEnabled = (value > 0) ? 1 : 0;
  } else if (strcasecmp(paramName, "vibdepth") == 0) {
    d.vibDepthPct = constrain(value, 0, 100);
  } else if (strcasecmp(paramName, "vibspeed") == 0) {
    d.vibSpeedPct = constrain(value, 0, 100);
  } else if (strcasecmp(paramName, "tremdepth") == 0) {
    d.tremDepthPct = constrain(value, 0, 100);
  } else if (strcasecmp(paramName, "tremspeed") == 0) {
    d.tremSpeedPct = constrain(value, 0, 100);
  } else if (strcasecmp(paramName, "modtype") == 0) {
    // 0: Vibrato, 1: Chorus, 2: Tremolo
    d.modType = constrain(value, 0, 2);
    if (d.modType == 0 || d.modType == 1) {
      if (d.vibDepthPct == 0 && d.tremDepthPct > 0) d.vibDepthPct = d.tremDepthPct;
      if (d.vibDepthPct == 0) d.vibDepthPct = 30; // sensible default
      d.tremDepthPct = 0;
    } else {
      if (d.tremDepthPct == 0 && d.vibDepthPct > 0) d.tremDepthPct = d.vibDepthPct;
      if (d.tremDepthPct == 0) d.tremDepthPct = 40; // sensible default
      d.vibDepthPct = 0;
    }
  } else if (strcasecmp(paramName, "moddepth") == 0) {
    int v = constrain(value, 0, 100);
    if (d.modType == 2) {
      d.tremDepthPct = v;
      d.vibDepthPct = 0;
    } else {
      d.vibDepthPct = v;
      d.tremDepthPct = 0;
    }
  } else if (strcasecmp(paramName, "modspeed") == 0) {
    int v = constrain(value, 0, 100);
    d.vibSpeedPct = v;
    d.tremSpeedPct = v;
  } else if (strcasecmp(paramName, "cutoff") == 0) {
    d.filterCutoffPct = constrain(value, 0, 100);
  } else if (strcasecmp(paramName, "resonance") == 0) {
    d.filterResonancePct = constrain(value, 0, 100);
  } else if (strcasecmp(paramName, "contour") == 0) {
    d.filterContourPct = constrain(value, 0, 100);
  } else if (strcasecmp(paramName, "glidemode") == 0) {
    d.polyGlideMode = constrain(value, 0, 2);
  } else if (strcasecmp(paramName, "volume") == 0) {
    d.masterVolumePct = constrain(value, 0, 100);
  } else {
    return false;
  }

  updateComputed(index);
  return true;
}

bool PresetManager::setParam(int index, const char* paramName, const char* strValue) {
  if (index < 0 || index >= NUM_PRESETS) return false;
  if (strcasecmp(paramName, "name") == 0) {
    strncpy(_bank[index].data.name, strValue, PRESET_NAME_LEN - 1);
    _bank[index].data.name[PRESET_NAME_LEN - 1] = '\0';
    return true;
  }
  return false;
}

bool PresetManager::savePreset(int index) {
  if (index < 0 || index >= NUM_PRESETS) return false;
  return saveAll();
}

bool PresetManager::saveAll() {
  Preferences prefs;
  if (!prefs.begin("scout_synth", false)) return false;

  PresetData rawBank[NUM_PRESETS];
  for (int i = 0; i < NUM_PRESETS; i++) {
    rawBank[i] = _bank[i].data;
  }

  size_t written = prefs.putBytes("bank", rawBank, sizeof(rawBank));
  prefs.putUInt("ver", PRESET_NVS_VERSION);
  prefs.putInt("active", _activeIndex);
  prefs.end();

  return (written == sizeof(rawBank));
}

void PresetManager::factoryReset() {
  for (int i = 0; i < NUM_PRESETS; i++) {
    applyData(_bank[i], FACTORY_PRESETS[i]);
  }
  saveAll();
}

String PresetManager::getPresetJson(int index) {
  if (index < 0 || index >= NUM_PRESETS) return "{}";
  PresetData& d = _bank[index].data;

  char buf[340];
  snprintf(buf, sizeof(buf),
    "{\"slot\":%d,\"name\":\"%s\",\"voices\":%d,\"wave\":%d,\"glide\":%d,"
    "\"attack\":%d,\"decay\":%d,\"sustain\":%d,\"release\":%d,"
    "\"filterEnabled\":%d,\"cutoff\":%d,\"resonance\":%d,\"contour\":%d,"
    "\"modType\":%d,\"vibDepth\":%d,\"vibSpeed\":%d,\"tremDepth\":%d,\"tremSpeed\":%d,"
    "\"glideMode\":%d,\"volume\":%d}",
    index, d.name, (int)d.numVoices, (int)d.waveform, (int)d.glidePct,
    (int)d.attackPct, (int)d.decayPct, (int)d.sustainPct, (int)d.releasePct,
    (int)d.filterEnabled, (int)d.filterCutoffPct, (int)d.filterResonancePct, (int)d.filterContourPct,
    (int)d.modType, (int)d.vibDepthPct, (int)d.vibSpeedPct, (int)d.tremDepthPct, (int)d.tremSpeedPct,
    (int)d.polyGlideMode, (int)d.masterVolumePct
  );
  return String(buf);
}

// Simple JSON parser for preset data
static int extractJsonInt(const String& json, const String& key, int defaultVal) {
  int keyPos = json.indexOf("\"" + key + "\"");
  if (keyPos == -1) return defaultVal;
  int colonPos = json.indexOf(':', keyPos);
  if (colonPos == -1) return defaultVal;
  int start = colonPos + 1;
  while (start < json.length() && (json[start] == ' ' || json[start] == '\"')) start++;
  int end = start;
  while (end < json.length() && (isDigit(json[end]) || json[end] == '-')) end++;
  return json.substring(start, end).toInt();
}

static String extractJsonString(const String& json, const String& key, const String& defaultVal) {
  int keyPos = json.indexOf("\"" + key + "\"");
  if (keyPos == -1) return defaultVal;
  int colonPos = json.indexOf(':', keyPos);
  if (colonPos == -1) return defaultVal;
  int quote1 = json.indexOf('\"', colonPos);
  if (quote1 == -1) return defaultVal;
  int quote2 = json.indexOf('\"', quote1 + 1);
  if (quote2 == -1) return defaultVal;
  return json.substring(quote1 + 1, quote2);
}

bool PresetManager::applyPresetJson(int index, const String& json) {
  if (index < 0 || index >= NUM_PRESETS) return false;
  PresetData& d = _bank[index].data;

  String name = extractJsonString(json, "name", d.name);
  strncpy(d.name, name.c_str(), PRESET_NAME_LEN - 1);
  d.name[PRESET_NAME_LEN - 1] = '\0';

  d.numVoices = extractJsonInt(json, "voices", d.numVoices);
  d.waveform = extractJsonInt(json, "wave", d.waveform);
  d.glidePct = extractJsonInt(json, "glide", d.glidePct);
  d.attackPct = extractJsonInt(json, "attack", d.attackPct);
  d.decayPct = extractJsonInt(json, "decay", d.decayPct);
  d.sustainPct = extractJsonInt(json, "sustain", d.sustainPct);
  d.releasePct = extractJsonInt(json, "release", d.releasePct);
  d.filterEnabled = extractJsonInt(json, "filterEnabled", d.filterEnabled);
  d.filterCutoffPct = extractJsonInt(json, "cutoff", d.filterCutoffPct);
  d.filterResonancePct = extractJsonInt(json, "resonance", d.filterResonancePct);
  d.filterContourPct = extractJsonInt(json, "contour", d.filterContourPct);
  d.modType = extractJsonInt(json, "modType", d.modType);
  d.vibDepthPct = extractJsonInt(json, "vibDepth", d.vibDepthPct);
  d.vibSpeedPct = extractJsonInt(json, "vibSpeed", d.vibSpeedPct);
  d.tremDepthPct = extractJsonInt(json, "tremDepth", d.tremDepthPct);
  d.tremSpeedPct = extractJsonInt(json, "tremSpeed", d.tremSpeedPct);
  d.polyGlideMode = extractJsonInt(json, "glideMode", d.polyGlideMode);
  d.masterVolumePct = extractJsonInt(json, "volume", d.masterVolumePct);

  updateComputed(index);
  return true;
}
