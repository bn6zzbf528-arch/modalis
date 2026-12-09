// Modalis - Musiktheorie: Kirchentonarten, leitereigene Akkorde, Umkehrungen.
// Reine Rechenfunktionen ohne Audio - dadurch einfach zu testen.

#pragma once

#include <array>

namespace modalis {

constexpr int kNumModes = 7;      // Kirchentonarten
constexpr int kNumDegrees = 7;    // Stufen einer Skala
constexpr int kNumChordTypes = 8;
constexpr int kMaxChordNotes = 4;

enum ChordType {
  CHORD_SINGLE = 0,   // Einzelton
  CHORD_FIFTH,        // Grundton + Quinte
  CHORD_TRIAD,        // Dreiklang
  CHORD_SUS2,
  CHORD_SUS4,
  CHORD_SIXTH,        // Dreiklang + Sexte
  CHORD_SEVENTH,      // Dreiklang + Septime
  CHORD_ADD9,         // Dreiklang + None
};

// Einstellungen einer Stufe.
struct DegreeSetting {
  int chord_type = CHORD_TRIAD;
  int inversion = 0;   // 0 = Grundstellung, 1..3 = Umkehrungen
  int octave = 0;      // -1, 0, +1
};

struct Chord {
  int num_notes = 0;
  // Index = Akkordton (0 = Grundton, 1 = Terz/2./4., 2 = Quinte, 3 = Zusatzton).
  // Die Reihenfolge bleibt beim Akkordwechsel gleich, damit Glide
  // immer Grundton -> Grundton, Terz -> Terz usw. zieht.
  std::array<int, kMaxChordNotes> notes{};  // MIDI-Notennummern
};

// Halbtonabstand der Stufe 'degree' (0..6) im Modus 'mode' (0 = Ionisch).
int ModeInterval(int mode, int degree);

// Absolute "Skalenschritte": Schritt s -> MIDI-Note.
// Schritt 0 = Grundton in Oktave -1 (MIDI 0..11), jede 7 Schritte = 1 Oktave.
int StepToNote(int step, int root, int mode);

// MIDI-Note auf den naechsten Skalenton runden (bei Gleichstand: abwaerts)
// und als absoluten Skalenschritt zurueckgeben.
int NoteToStep(int midi_note, int root, int mode);

// Baut den leitereigenen Akkord auf Skalenschritt 'step'.
Chord BuildChord(int step, int root, int mode, const DegreeSetting& setting);

// Namen fuer die Anzeige in Bitwig.
const char* NoteName(int pitch_class);
const char* ModeName(int mode);
const char* ChordTypeName(int type);
const char* InversionName(int inversion);

}  // namespace modalis
