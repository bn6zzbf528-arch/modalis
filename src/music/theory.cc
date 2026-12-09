#include "music/theory.h"

#include <algorithm>

namespace modalis {

namespace {

// Dur-Tonleiter (Ionisch). Alle Kirchentonarten sind "Rotationen" davon:
// Dorisch beginnt auf der 2. Stufe, Phrygisch auf der 3. usw.
constexpr int kIonian[7] = {0, 2, 4, 5, 7, 9, 11};

// Akkordtoene als Skalenschritte ab dem Grundton (leitereigen):
// Dreiklang = Stufen 1-3-5 -> Schritte 0, 2, 4.
struct ChordShape {
  int count;
  int steps[kMaxChordNotes];
};
constexpr ChordShape kShapes[kNumChordTypes] = {
    {1, {0, 0, 0, 0}},  // Einzelton
    {2, {0, 4, 0, 0}},  // Quinte
    {3, {0, 2, 4, 0}},  // Dreiklang
    {3, {0, 1, 4, 0}},  // sus2
    {3, {0, 3, 4, 0}},  // sus4
    {4, {0, 2, 4, 5}},  // Sexte (6)
    {4, {0, 2, 4, 6}},  // Septime (7)
    {4, {0, 2, 4, 8}},  // add9 (None = Schritt 8)
};

int FloorDiv(int a, int b) { return (a >= 0) ? a / b : -((-a + b - 1) / b); }
int Mod(int a, int b) { return a - FloorDiv(a, b) * b; }

}  // namespace

int ModeInterval(int mode, int degree) {
  mode = Mod(mode, 7);
  degree = Mod(degree, 7);
  int start = kIonian[mode];
  int idx = mode + degree;
  int value = kIonian[idx % 7] + (idx >= 7 ? 12 : 0);
  return value - start;
}

int StepToNote(int step, int root, int mode) {
  return Mod(root, 12) + 12 * FloorDiv(step, 7) + ModeInterval(mode, Mod(step, 7));
}

int NoteToStep(int midi_note, int root, int mode) {
  // Abwaerts zum naechsten Skalenton suchen (hoechstens 2 Halbtoene noetig).
  for (int down = 0; down < 12; ++down) {
    int n = midi_note - down;
    int rel = n - Mod(root, 12);
    int octave = FloorDiv(rel, 12);
    int pc = Mod(rel, 12);
    for (int d = 0; d < 7; ++d) {
      if (ModeInterval(mode, d) == pc) {
        // Gleichstand-Regel: Liegt die Note genau zwischen zwei Skalentoenen,
        // nehmen wir den unteren. Liegt sie naeher am oberen, den oberen.
        if (down > 0) {
          int up_step = 7 * octave + d + 1;
          int up_note = StepToNote(up_step, root, mode);
          if (up_note - midi_note < down) return up_step;
        }
        return 7 * octave + d;
      }
    }
  }
  return 0;  // nicht erreichbar
}

Chord BuildChord(int step, int root, int mode, const DegreeSetting& s) {
  Chord c;
  int type = std::clamp(s.chord_type, 0, kNumChordTypes - 1);
  const ChordShape& shape = kShapes[type];
  c.num_notes = shape.count;
  for (int i = 0; i < shape.count; ++i) {
    c.notes[i] = StepToNote(step + shape.steps[i], root, mode) + 12 * s.octave;
  }
  // Umkehrung k: die k tiefsten Akkordtoene eine Oktave nach oben.
  // Die Akkordtoene liegen in Grundstellung aufsteigend, daher sind das
  // genau die ersten k Eintraege.
  int inversion = std::clamp(s.inversion, 0, c.num_notes - 1);
  for (int i = 0; i < inversion; ++i) {
    c.notes[i] += 12;
  }
  return c;
}

const char* NoteName(int pc) {
  static const char* kNames[12] = {"C",  "C#", "D",  "D#", "E",  "F",
                                   "F#", "G",  "G#", "A",  "A#", "B"};
  return kNames[Mod(pc, 12)];
}

const char* ModeName(int mode) {
  static const char* kNames[7] = {"Ionisch", "Dorisch",     "Phrygisch", "Lydisch",
                                  "Mixolyd.", "Aeolisch", "Lokrisch"};
  return kNames[Mod(mode, 7)];
}

const char* ChordTypeName(int type) {
  static const char* kNames[kNumChordTypes] = {"Einzelton", "Quinte",   "Dreiklang",
                                               "sus2",      "sus4",     "Sext (6)",
                                               "Sept (7)",  "add9"};
  return kNames[std::clamp(type, 0, kNumChordTypes - 1)];
}

const char* InversionName(int inv) {
  // Kurz, damit es auf das Display von Push 2 passt.
  static const char* kNames[4] = {"Grundst.", "1. Umk.", "2. Umk.", "3. Umk."};
  return kNames[std::clamp(inv, 0, 3)];
}

}  // namespace modalis
