#include "SerialProtocol.h"
#include "MidiManager.h"

PresetLoadCallback SerialProtocol::_loadPresetCb = nullptr;
KeyBuffer* SerialProtocol::_buffer = nullptr;
int SerialProtocol::_octave = 3;
String SerialProtocol::_rxLine = "";

void SerialProtocol::init(PresetLoadCallback onPresetLoad, KeyBuffer* keyBuffer, int initialOctave) {
  _loadPresetCb = onPresetLoad;
  _buffer = keyBuffer;
  _octave = initialOctave;
  _rxLine.reserve(256);
}

void SerialProtocol::update() {
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\n' || c == '\r') {
      if (_rxLine.length() > 0) {
        processLine(_rxLine);
        _rxLine = "";
      }
    } else {
      if (_rxLine.length() < 512) {
        _rxLine += c;
      }
    }
  }
}

void SerialProtocol::processLine(const String& line) {
  String trimmed = line;
  trimmed.trim();
  if (trimmed.length() == 0) return;

  int spaceIndex = trimmed.indexOf(' ');
  String cmd = (spaceIndex == -1) ? trimmed : trimmed.substring(0, spaceIndex);
  cmd.toUpperCase();
  String args = (spaceIndex == -1) ? "" : trimmed.substring(spaceIndex + 1);
  args.trim();

  if (cmd == "PING") {
    Serial.println("PONG:OSKITONE:1.0");
  } else if (cmd == "GET_STATE") {
    Serial.printf("STATE:{\"active\":%d,\"octave\":%d,\"numPresets\":%d,\"midiMode\":%d}\n",
      PresetManager::getActiveIndex(),
      _octave,
      PresetManager::getNumPresets(),
      MidiManager::isModeActive() ? 1 : 0
    );
  } else if (cmd == "GET_PRESET") {
    int slot = args.toInt();
    Serial.printf("PRESET:%d:%s\n", slot, PresetManager::getPresetJson(slot).c_str());
  } else if (cmd == "GET_ALL") {
    Serial.printf("PRESETS_START:%d\n", PresetManager::getNumPresets());
    for (int i = 0; i < PresetManager::getNumPresets(); i++) {
      Serial.printf("PRESET:%d:%s\n", i, PresetManager::getPresetJson(i).c_str());
    }
    Serial.println("PRESETS_END");
  } else if (cmd == "SELECT") {
    int slot = args.toInt();
    if (slot >= 0 && slot < PresetManager::getNumPresets()) {
      PresetManager::setActiveIndex(slot);
      if (_loadPresetCb) _loadPresetCb(PresetManager::getActivePreset());
      Serial.printf("OK:SELECT:%d\n", slot);
      notifyPresetChange(slot, PresetManager::getActivePreset()->data.name);
    } else {
      Serial.println("ERROR:INVALID_SLOT");
    }
  } else if (cmd == "SET") {
    // Example: SET attack 50 or SET name "Lead Synth"
    int argSpace = args.indexOf(' ');
    if (argSpace != -1) {
      String param = args.substring(0, argSpace);
      String valStr = args.substring(argSpace + 1);
      valStr.trim();
      int slot = PresetManager::getActiveIndex();
      bool ok = false;
      if (param.equalsIgnoreCase("name")) {
        ok = PresetManager::setParam(slot, "name", valStr.c_str());
      } else {
        int val = valStr.toInt();
        ok = PresetManager::setParam(slot, param.c_str(), val);
      }
      if (ok) {
        if (_loadPresetCb) _loadPresetCb(PresetManager::getActivePreset());
        Serial.printf("OK:SET:%s:%s\n", param.c_str(), valStr.c_str());
      } else {
        Serial.printf("ERROR:SET:%s\n", param.c_str());
      }
    }
  } else if (cmd == "SAVE") {
    int slot = args.length() > 0 ? args.toInt() : PresetManager::getActiveIndex();
    PresetManager::savePreset(slot);
    Serial.printf("OK:SAVE:%d\n", slot);
  } else if (cmd == "SAVE_ALL") {
    PresetManager::saveAll();
    Serial.println("OK:SAVE_ALL");
  } else if (cmd == "SET_PRESET") {
    // Format: SET_PRESET <slot> <JSON>
    int argSpace = args.indexOf(' ');
    if (argSpace != -1) {
      int slot = args.substring(0, argSpace).toInt();
      String json = args.substring(argSpace + 1);
      if (PresetManager::applyPresetJson(slot, json)) {
        if (slot == PresetManager::getActiveIndex() && _loadPresetCb) {
          _loadPresetCb(PresetManager::getActivePreset());
        }
        Serial.printf("OK:SET_PRESET:%d\n", slot);
      } else {
        Serial.println("ERROR:SET_PRESET");
      }
    }
  } else if (cmd == "FACTORY_RESET") {
    PresetManager::factoryReset();
    if (_loadPresetCb) _loadPresetCb(PresetManager::getActivePreset());
    Serial.println("OK:FACTORY_RESET");
  } else if (cmd == "PLAY_NOTE") {
    int key = args.toInt();
    if (_buffer && key >= 0 && key < 17) {
      _buffer->setVirtualKey(key, true);
      Serial.printf("OK:PLAY_NOTE:%d\n", key);
    }
  } else if (cmd == "STOP_NOTE") {
    int key = args.toInt();
    if (_buffer && key >= 0 && key < 17) {
      _buffer->setVirtualKey(key, false);
      Serial.printf("OK:STOP_NOTE:%d\n", key);
    }
  } else if (cmd == "SET_OCTAVE") {
    int oct = args.toInt();
    setOctave(oct);
    Serial.printf("OK:OCTAVE:%d\n", _octave);
  } else if (cmd == "SET_MIDI_MODE") {
    bool mode = (args.toInt() != 0);
    MidiManager::setMode(mode);
    notifyMidiMode(mode);
    Serial.printf("OK:MIDI_MODE:%d\n", mode ? 1 : 0);
  }
}

void SerialProtocol::notifyNoteOn(int keyIndex, int midiNote) {
  Serial.printf("EV_NOTE_ON %d %d\n", keyIndex, midiNote);
}

void SerialProtocol::notifyNoteOff(int keyIndex, int midiNote) {
  Serial.printf("EV_NOTE_OFF %d %d\n", keyIndex, midiNote);
}

void SerialProtocol::notifyPresetChange(int index, const char* name) {
  Serial.printf("EV_PRESET %d %s\n", index, name);
}

void SerialProtocol::notifyOctaveChange(int octave) {
  Serial.printf("EV_OCTAVE %d\n", octave);
}

void SerialProtocol::notifyMidiMode(bool active) {
  Serial.printf("EV_MIDI_MODE %d\n", active ? 1 : 0);
}

void SerialProtocol::setOctave(int oct) {
  _octave = constrain(oct, 2, 4);
  notifyOctaveChange(_octave);
}

int SerialProtocol::getOctave() {
  return _octave;
}
