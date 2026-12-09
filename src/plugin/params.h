// Modalis - alle Parameter an einer Stelle.
// Die IDs sind "fuer immer": Bitwig speichert Automation und Mappings unter
// diesen Nummern. Neue Parameter bekommen neue IDs, alte werden nie umnummeriert.

#pragma once

#include <cstdint>

namespace modalis {

enum ParamId : uint32_t {
  // Seite "Resonator"
  P_STRUCTURE = 0,
  P_BRIGHTNESS = 1,
  P_DAMPING = 2,
  P_POSITION = 3,
  P_INPUT_GAIN = 4,
  P_CLICK_LEVEL = 5,
  P_MIX = 6,
  P_OUTPUT = 7,
  P_STEREO = 8,
  // Seite "Spielweise"
  P_MIDI_ON = 10,
  P_CLICK_ON = 11,
  P_GLIDE_MODE = 12,
  P_GLIDE_TIME = 13,
  P_ROOT = 14,
  P_MODE = 15,
  P_MANUAL_DEGREE = 16,
  P_MANUAL_OCTAVE = 17,
  // Seiten "Akkorde", "Umkehrungen", "Oktavlagen": je 7 Stufen
  P_CHORD_BASE = 20,      // 20..26
  P_INVERSION_BASE = 30,  // 30..36
  P_OCTAVE_BASE = 40,     // 40..46
  P_MAX_ID = 47,
};

enum ParamKind { KIND_CONTINUOUS, KIND_BOOL, KIND_ENUM };

enum ParamUnit {
  UNIT_PERCENT,   // 0..1 angezeigt als 0..100 %
  UNIT_DB,
  UNIT_MS,
  UNIT_NONE,
};

struct ParamDef {
  uint32_t id;
  const char* name;    // kurz halten: Push 2 zeigt nur wenige Zeichen
  const char* module;  // Gruppe, z. B. "Resonator"
  double min, max, def;
  ParamKind kind;
  ParamUnit unit;
};

}  // namespace modalis
