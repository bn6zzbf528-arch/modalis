// Modalis - die Klangmaschine.
// Verbindet Musiklogik (Skala, Akkord, MIDI, Glide) mit dem Resonator.
// Kennt kein CLAP: so laesst sie sich ohne DAW testen.

#pragma once

#include <array>
#include <cstddef>

#include "dsp/modal_tone.h"
#include "music/note_stack.h"
#include "music/theory.h"
#include "stmlib/dsp/filter.h"

namespace modalis {

enum GlideMode { GLIDE_OFF = 0, GLIDE_ALWAYS, GLIDE_LEGATO };

// Alle Einstellungen, die die Engine pro Block braucht (in "echten" Einheiten).
struct EngineParams {
  // Resonator (0..1 wie die Regler am Modul)
  float structure = 0.25f;
  float brightness = 0.5f;
  float damping = 0.5f;
  float position = 0.5f;
  // Pegel
  float input_gain_db = 0.0f;
  float click_level = 0.7f;   // 0..1, wird mit der Velocity multipliziert
  float mix = 1.0f;           // 0 = nur trocken, 1 = nur Resonator
  float output_db = 0.0f;
  float stereo = 0.25f;       // 0 = mono (Summe), 1 = ungerade Moden links / gerade rechts
  // Spielweise
  bool midi_on = true;
  bool click_on = true;
  int glide_mode = GLIDE_OFF;
  float glide_ms = 100.0f;
  // Tonart
  int root = 0;               // 0 = C ... 11 = B
  int mode = 0;               // 0 = Ionisch ... 6 = Lokrisch
  int manual_degree = 0;      // 0..6 (Stufe 1..7), wenn MIDI aus
  int manual_octave = 3;      // Oktave des Grundtons, wenn MIDI aus
  std::array<DegreeSetting, kNumDegrees> degrees{};
};

class Engine {
 public:
  static constexpr int kNumTones = kMaxChordNotes;  // 4 Notenplaetze
  static constexpr int kModesPerTone = 15;
  static constexpr size_t kBlockSize = 24;           // wie Rings

  void Init(float sample_rate);
  void Reset();

  // MIDI (wird von der CLAP-Huelle an der richtigen Sample-Position aufgerufen)
  void NoteOn(int key, float velocity, const EngineParams& p);
  void NoteOff(int key, const EngineParams& p);
  void AllNotesOff() { stack_.Clear(); }

  // Rendert 'size' Samples. Eingaenge duerfen nullptr sein.
  void Process(const EngineParams& p, const float* in_l, const float* in_r,
               float* out_l, float* out_r, size_t size);

  // Fuer Tests: aktuell klingender Akkord und Tonhoehen.
  const Chord& current_chord() const { return chord_; }
  float pitch(int tone) const { return pitch_[tone]; }

 private:
  void UpdateTargets(const EngineParams& p);
  void RenderBlock(const EngineParams& p, const float* in_l, const float* in_r,
                   float* out_l, float* out_r, size_t size);

  float sample_rate_ = 48000.0f;

  ModalTone tones_[kNumTones];
  stmlib::Svf input_filter_;              // Tiefpass fuer das Audiosignal
  stmlib::Svf click_filter_[kNumTones];   // Tiefpass fuer den Klick, je Ton

  NoteStack stack_;
  int last_key_ = -1;          // zuletzt gueltige MIDI-Note (bleibt nach Loslassen)
  int pending_glide_ = -1;     // -1: keine Notenaenderung; 0/1: ohne/mit Glide
  float pending_click_ = 0.0f; // Klickstaerke fuer den naechsten Block

  Chord chord_;
  int active_tones_ = 0;
  float target_[kNumTones] = {};
  float pitch_[kNumTones] = {};  // aktuelle (gleitende) Tonhoehe in Halbtoenen
  bool gliding_[kNumTones] = {};

  // Limiter-Zustand (aus Rings)
  float limiter_peak_ = 0.5f;
  // geglaettete Pegel
  float tone_gain_ = 1.0f;
  float in_gain_ = 1.0f, mix_ = 1.0f, out_gain_ = 1.0f;
  bool first_block_ = true;
};

}  // namespace modalis
