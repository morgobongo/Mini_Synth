#include <Arduino.h>
#define MOZZI_AUDIO_MODE MOZZI_OUTPUT_I2S_DAC
#define MOZZI_AUDIO_CHANNELS 1
#include <MozziGuts.h>
#include <Oscil.h>
#include <ADSR.h>
#include <Line.h>
#include <tables/square_no_alias_2048_int8.h>
#include <tables/saw2048_int8.h>
#include <tables/sin2048_int8.h>
#include "KeyBuffer.h"
#include "Notes.h"
#include "Presets.h"
#include "MidiManager.h"
#include "SerialProtocol.h"

#include "SynthEngine.h"

// ---------------------------------------------------------
// PUSH BUTTONS & BANK CONFIG
// ---------------------------------------------------------
#define BUTTON_PRESET_PIN 33
#define BUTTON_OCTAVE_PIN 15

int currentPresetIndex = 0;
Preset* activePreset = nullptr;

unsigned long lastPresetTouch = 0;
unsigned long lastOctaveTouch = 0;
const unsigned long TOUCH_DEBOUNCE_MS = 300;

// SETTINGS
int octave = 3;
bool printToSerial = false;
const int STARTING_NOTE_DISTANCE_FROM_MIDDLE_A = -9;

Notes notes(STARTING_NOTE_DISTANCE_FROM_MIDDLE_A);
KeyBuffer buffer;
SynthEngine synth(notes);

void blink(int count = 2, int wait = 200) {
  const int LED_BRIGHTNESS = 178; // 7/10 (environ 70% de 255)
  while (count >= 0) {
    analogWrite(LED_BUILTIN, LED_BRIGHTNESS);
    delay(wait);
    analogWrite(LED_BUILTIN, 0);
    delay(wait);
    count--;
  }
}

void loadPreset(Preset* p) {
  activePreset = p;
  synth.loadPreset(p);
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_BUILTIN, OUTPUT);
  
  pinMode(BUTTON_PRESET_PIN, INPUT_PULLUP);
  pinMode(BUTTON_OCTAVE_PIN, INPUT_PULLUP);

  // Initialize NVS storage and load presets
  PresetManager::init();
  currentPresetIndex = PresetManager::getActiveIndex();
  activePreset = PresetManager::getActivePreset();
  loadPreset(activePreset);

  // Initialize Serial Protocol for Web App communication
  SerialProtocol::init(loadPreset, &buffer, octave);

  startMozzi(64); // Control rate of 64 Hz
  
  // Setup BLE MIDI
  MidiManager::begin();

  blink();
}

void updateControl() {
  // ----------------------------------------------------
  // PUSH BUTTONS (PRESETS & OCTAVE)
  // ----------------------------------------------------
  unsigned long now = millis();
  
  bool presetPressed = (digitalRead(BUTTON_PRESET_PIN) == LOW);
  bool octavePressed = (digitalRead(BUTTON_OCTAVE_PIN) == LOW);

  static unsigned long bothHeldStart = 0;
  static bool bothWereHeld = false;
  static bool ignoreNextRelease = false;
  
  static bool lastPresetState = false;
  static bool lastOctaveState = false;

  bool presetJustPressed = presetPressed && !lastPresetState;
  bool octaveJustPressed = octavePressed && !lastOctaveState;

  if (presetPressed && octavePressed) {
    if (!bothWereHeld) {
      bothWereHeld = true;
      bothHeldStart = now;
    } else if (now - bothHeldStart > 2000 && !ignoreNextRelease) {
      // Toggle MIDI Mode
      bool newMode = !MidiManager::isModeActive();
      MidiManager::setMode(newMode);
      SerialProtocol::notifyMidiMode(newMode);
      ignoreNextRelease = true;
      if (printToSerial) {
        Serial.print("MIDI Mode: ");
        Serial.println(newMode ? "ON" : "OFF");
      }
      if (newMode) {
        analogWrite(LED_BUILTIN, 178); // 7/10
      } else {
        analogWrite(LED_BUILTIN, 0);
      }
    }
  } else {
    bothWereHeld = false;
    if (ignoreNextRelease && !presetPressed && !octavePressed) {
      ignoreNextRelease = false;
    }
  }

  if (!bothWereHeld && !ignoreNextRelease) {
    if (presetJustPressed && (now - lastPresetTouch > TOUCH_DEBOUNCE_MS)) {
      lastPresetTouch = now;
      currentPresetIndex++;
      if (currentPresetIndex >= NUM_PRESETS) currentPresetIndex = 0;
      PresetManager::setActiveIndex(currentPresetIndex);
      loadPreset(PresetManager::getActivePreset());
      octave = 3; // Reset octave to default when mode changes
      SerialProtocol::setOctave(octave);
      SerialProtocol::notifyPresetChange(currentPresetIndex, PresetManager::getActivePreset()->data.name);
      if (printToSerial) {
        Serial.print("Preset: ");
        Serial.println(PresetManager::getActivePreset()->data.name);
      }
    }
    
    if (octaveJustPressed && (now - lastOctaveTouch > TOUCH_DEBOUNCE_MS)) {
      lastOctaveTouch = now;
      if (octave == 3) octave = 2;
      else if (octave == 2) octave = 4;
      else octave = 3;
      SerialProtocol::setOctave(octave);
      if (printToSerial) {
        Serial.print("Octave: ");
        Serial.println(octave);
      }
    }
  }

  // Keep synchronized with SerialProtocol in case web app changed octave or preset
  octave = SerialProtocol::getOctave();

  // ----------------------------------------------------
  // MIDI & BUFFER LOGIC
  // ----------------------------------------------------
  bool isKeyActive[17] = {false};
  
  for (int k = 0; k < 17; k++) {
    isKeyActive[k] = buffer.isKeyPressed(k);
  }

  MidiManager::processKeys(isKeyActive, octave);
  if (MidiManager::isModeActive()) {
    MidiManager::setSustain(presetPressed && !octavePressed);
  }
  
  bool isPreviewing = false;
  if (!MidiManager::isModeActive() && (presetPressed || octavePressed) && !bothWereHeld && !ignoreNextRelease) {
    if (buffer.isEmpty()) {
      isPreviewing = true;
    }
  }

  // Print buffer changes (and no LED flashing anymore!)
  static char lastKey = -1;
  if (!buffer.isEmpty()) {
    char currentKey = buffer.getFirst();
    if (currentKey != lastKey) {
      if (printToSerial) buffer.print();
      lastKey = currentKey;
    }
  } else {
    lastKey = -1;
  }

  if (!MidiManager::isModeActive()) {
    synth.updateControl(buffer, octave, isPreviewing);
  }

  // Update last states
  lastPresetState = presetPressed;
  lastOctaveState = octavePressed;
}

int updateAudio() {
  if (MidiManager::isModeActive()) return 0;
  return synth.updateAudio();
}

void loop() {
  for (int i = 0; i < 16; i++) {
    audioHook(); 
  }
  buffer.populate(); 
  SerialProtocol::update();
}
