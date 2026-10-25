#pragma once
#include <Arduino.h>
#include "Presets.h"
#include "KeyBuffer.h"

typedef void (*PresetLoadCallback)(Preset* p);

class SerialProtocol {
public:
  static void init(PresetLoadCallback onPresetLoad, KeyBuffer* keyBuffer, int initialOctave = 3);
  static void update();
  
  // Proactive event broadcasting to Web App
  static void notifyNoteOn(int keyIndex, int midiNote);
  static void notifyNoteOff(int keyIndex, int midiNote);
  static void notifyPresetChange(int index, const char* name);
  static void notifyOctaveChange(int octave);
  static void notifyMidiMode(bool active);

  static void setOctave(int oct);
  static int getOctave();
  
private:
  static void processLine(const String& line);
  
  static PresetLoadCallback _loadPresetCb;
  static KeyBuffer* _buffer;
  static int _octave;
  static String _rxLine;
};
