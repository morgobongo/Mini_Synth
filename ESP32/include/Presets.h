#pragma once
#include <Arduino.h>

enum PolyGlideMode : uint8_t {
  GLIDE_ALL = 0,
  GLIDE_LOWEST = 1,
  GLIDE_HIGHEST = 2
};

enum ModulationType : uint8_t {
  MOD_VIBRATO = 0,
  MOD_CHORUS = 1,
  MOD_TREMOLO = 2
};

enum WaveformType : uint8_t {
  WAVE_SQUARE = 0,
  WAVE_SAW = 1,
  WAVE_SINE = 2,
  WAVE_TRIANGLE = 3
};

#define PRESET_NAME_LEN 16
#define NUM_PRESETS 8

struct PresetData {
  char name[PRESET_NAME_LEN];
  uint8_t numVoices;         // 1 for Mono, 4 for Poly
  uint8_t waveform;          // WaveformType (0: Square, 1: Saw, 2: Sine, 3: Triangle)
  uint8_t glidePct;          // 0-100% (0 - 300 ms, Mono only)
  uint8_t attackPct;         // 0-100% (2 - 500 ms)
  uint8_t decayPct;          // 0-100% (default 0)
  uint8_t sustainPct;        // 0-100% (default 100)
  uint8_t releasePct;        // 0-100% (2 - 5000 ms)
  uint8_t filterEnabled;     // 0: Bypass, 1: Active
  uint8_t filterCutoffPct;   // 0-100% (Cutoff Freq)
  uint8_t filterResonancePct;// 0-100% (Peak Emphasis)
  uint8_t filterContourPct;  // 0-100% (Contour Cutoff envelope sweep)
  uint8_t modType;           // ModulationType (0: Vibrato, 1: Chorus, 2: Tremolo)
  uint8_t vibDepthPct;       // 0-100% (0 - 50, logarithmic taper)
  uint8_t vibSpeedPct;       // 0-100% (0.5 - 8.0 Hz)
  uint8_t tremDepthPct;      // 0-100% (0 - 255, logarithmic taper)
  uint8_t tremSpeedPct;      // 0-100% (0.5 - 8.0 Hz)
  uint8_t polyGlideMode;     // PolyGlideMode (always GLIDE_ALL)
  uint8_t masterVolumePct;   // 0-100% (0 - 255)
};

struct Preset {
  PresetData data;              // Holds original 0-100% values and name
  
  // Computed values for Mozzi:
  int numVoices;                // 1 or 4
  const int8_t* waveform;       // Wavetable pointer
  int glideTimeMs;              // 0-300 ms
  int envAttack;                // ms
  int envDecay;                 // ms
  int envSustainLevel;          // 0-255
  int envRelease;               // ms
  bool filterEnabled;           // true if filter active, false if bypassed
  uint8_t filterCutoff;         // 20-250 for Mozzi
  uint8_t filterResonance;      // 0-240 for Mozzi
  uint8_t filterContour;        // 0-250 for Mozzi
  ModulationType modType;       // MOD_VIBRATO, MOD_CHORUS, MOD_TREMOLO
  int vibratoDepth;             // 0-50
  float vibratoSpeed;           // Hz
  int tremoloDepth;             // 0-255
  float tremoloSpeed;           // Hz
  PolyGlideMode polyGlideMode;
  int masterVolume;             // 0-255
};

constexpr int mapPct(int pct, int minVal, int maxVal) {
    return minVal + (pct * (maxVal - minVal)) / 100;
}

constexpr float mapPctFloat(int pct, float minVal, float maxVal) {
    return minVal + (pct * (maxVal - minVal)) / 100.0f;
}

const int8_t* getWaveformTable(uint8_t waveType);

class PresetManager {
public:
  static void init();
  static int getNumPresets();
  static int getActiveIndex();
  static void setActiveIndex(int index);
  static Preset* getActivePreset();
  static Preset* getPreset(int index);
  static PresetData& getPresetData(int index);
  
  static bool setParam(int index, const char* paramName, int value);
  static bool setParam(int index, const char* paramName, const char* strValue);
  static void updateComputed(int index);
  
  static bool savePreset(int index);
  static bool saveAll();
  static void factoryReset();
  
  static String getPresetJson(int index);
  static bool applyPresetJson(int index, const String& json);
  
private:
  static int _activeIndex;
  static Preset _bank[NUM_PRESETS];
  static const PresetData FACTORY_PRESETS[NUM_PRESETS];
  static void applyData(Preset& p, const PresetData& d);
};

// Global array pointer for backward compatibility
extern Preset* soundBank[NUM_PRESETS];
