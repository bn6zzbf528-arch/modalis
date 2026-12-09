#include "dsp/engine.h"

#include <algorithm>
#include <cmath>

#include "stmlib/dsp/dsp.h"

namespace modalis {

using namespace stmlib;

namespace {

constexpr float kReferenceRate = 48000.0f;  // Rings-Abtastrate (siehe modal_tone.cc)

inline float SemitonesToRatio(float s) { return std::exp2(s / 12.0f); }
inline float DbToGain(float db) { return std::pow(10.0f, db / 20.0f); }
inline float MidiToHz(float note) { return 440.0f * SemitonesToRatio(note - 69.0f); }

}  // namespace

void Engine::Init(float sample_rate) {
  sample_rate_ = sample_rate;
  for (auto& t : tones_) {
    t.Init(sample_rate);
    t.set_resolution(kModesPerTone);
  }
  Reset();
}

void Engine::Reset() {
  for (auto& t : tones_) t.Reset();
  input_filter_.Init();
  for (auto& f : click_filter_) f.Init();
  stack_.Clear();
  pending_glide_ = -1;
  pending_click_ = 0.0f;
  limiter_peak_ = 0.5f;
  first_block_ = true;
}

// ---------------------------------------------------------------------------
// MIDI
// ---------------------------------------------------------------------------

void Engine::NoteOn(int key, float velocity, const EngineParams& p) {
  if (!p.midi_on) return;
  const bool legato = !stack_.empty();  // es wurde noch eine Taste gehalten
  stack_.Push(key);
  last_key_ = key;
  pending_glide_ = (p.glide_mode == GLIDE_ALWAYS) ||
                   (p.glide_mode == GLIDE_LEGATO && legato);
  if (p.click_on) {
    pending_click_ = std::max(pending_click_, velocity);
  }
}

void Engine::NoteOff(int key, const EngineParams& p) {
  const bool was_top = (stack_.top() == key);
  stack_.Remove(key);
  if (was_top && !stack_.empty()) {
    // Zurueck zur vorher gehaltenen Taste: ohne Klick, Glide zaehlt als Legato.
    last_key_ = stack_.top();
    pending_glide_ = (p.glide_mode != GLIDE_OFF);
  }
  // Letzte Taste losgelassen: Tonhoehe bleibt, der Resonator klingt aus.
}

// ---------------------------------------------------------------------------
// Akkord bestimmen
// ---------------------------------------------------------------------------

void Engine::UpdateTargets(const EngineParams& p) {
  int step;
  if (p.midi_on && last_key_ >= 0) {
    step = NoteToStep(last_key_, p.root, p.mode);
  } else {
    // Ohne MIDI (oder bevor eine Note kam): Stufe und Oktave von Hand.
    step = 7 * (p.manual_octave + 1) + std::clamp(p.manual_degree, 0, 6);
  }
  const int degree = ((step % 7) + 7) % 7;
  const Chord chord = BuildChord(step, p.root, p.mode, p.degrees[degree]);

  // Glide nur bei Notenwechseln laut Glide-Modus; bei Reglerwechseln
  // (Skala, Akkordtyp ...) nur im Modus "Immer".
  bool glide = pending_glide_ >= 0 ? (pending_glide_ == 1)
                                   : (p.glide_mode == GLIDE_ALWAYS);
  if (first_block_) glide = false;
  pending_glide_ = -1;

  for (int i = 0; i < chord.num_notes; ++i) {
    const float t = static_cast<float>(chord.notes[i]);
    const bool was_active = i < active_tones_;
    if (t != target_[i] || !was_active) {
      target_[i] = t;
      if (glide && was_active && !first_block_) {
        gliding_[i] = true;
      } else {
        // Neuer Ton oder kein Glide: sofort springen.
        pitch_[i] = t;
        gliding_[i] = false;
      }
    }
  }
  chord_ = chord;
  active_tones_ = chord.num_notes;
}

// ---------------------------------------------------------------------------
// Audio
// ---------------------------------------------------------------------------

void Engine::Process(const EngineParams& p, const float* in_l, const float* in_r,
                     float* out_l, float* out_r, size_t size) {
  UpdateTargets(p);
  size_t done = 0;
  while (done < size) {
    const size_t n = std::min(kBlockSize, size - done);
    RenderBlock(p, in_l ? in_l + done : nullptr, in_r ? in_r + done : nullptr,
                out_l + done, out_r + done, n);
    done += n;
  }
}

void Engine::RenderBlock(const EngineParams& p, const float* in_l, const float* in_r,
                         float* out_l, float* out_r, size_t size) {
  const float rate_ratio = kReferenceRate / sample_rate_;

  // --- 1. Glide: Tonhoehen Richtung Ziel bewegen ------------------------------
  // Exponentielles Gleiten; nach 'glide_ms' sind ca. 95 % des Weges geschafft.
  const float glide_seconds = std::max(p.glide_ms, 1.0f) * 0.001f / 3.0f;
  const float glide_coef =
      1.0f - std::exp(-static_cast<float>(size) / (glide_seconds * sample_rate_));
  for (int i = 0; i < kNumTones; ++i) {
    if (gliding_[i]) {
      pitch_[i] += (target_[i] - pitch_[i]) * glide_coef;
      if (std::fabs(target_[i] - pitch_[i]) < 0.001f) {
        pitch_[i] = target_[i];
        gliding_[i] = false;
      }
    }
  }

  // --- 2. Pegel glaetten (gegen Knackser beim Drehen) --------------------------
  const float smooth = first_block_ ? 1.0f : 0.2f;
  const float target_tone_gain = 1.0f / std::sqrt(static_cast<float>(std::max(active_tones_, 1)));
  tone_gain_ += (target_tone_gain - tone_gain_) * smooth;
  const float in_gain_start = in_gain_, mix_start = mix_, out_gain_start = out_gain_;
  in_gain_ += (DbToGain(p.input_gain_db) - in_gain_) * smooth;
  mix_ += (std::clamp(p.mix, 0.0f, 1.0f) - mix_) * smooth;
  out_gain_ += (DbToGain(p.output_db) - out_gain_) * smooth;
  first_block_ = false;

  // --- 3. Anregung aus dem Audiosignal (wie Rings bei gestecktem Eingang) ------
  // Rings: Tiefpass, dessen Grenzfrequenz mit Brightness steigt.
  const float c = p.brightness * (2.0f - p.brightness);
  float input[kBlockSize];
  {
    float cutoff = 0.4f * SemitonesToRatio((c - 1.0f) * 108.0f) * rate_ratio;
    input_filter_.set_f_q<FREQUENCY_DIRTY>(std::min(cutoff, 0.499f), 0.8f);
    const float step = (in_gain_ - in_gain_start) / static_cast<float>(size);
    for (size_t j = 0; j < size; ++j) {
      float l = in_l ? in_l[j] : 0.0f;
      float r = in_r ? in_r[j] : l;
      if (!in_l && in_r) l = r;
      input[j] = 0.5f * (l + r) * (in_gain_start + step * static_cast<float>(j + 1));
    }
    input_filter_.Process<FILTER_MODE_LOW_PASS>(input, input, size);
  }

  // --- 4. Die vier Toene ------------------------------------------------------
  float wet_l[kBlockSize] = {};
  float wet_r[kBlockSize] = {};
  const float click = pending_click_ * p.click_level;
  pending_click_ = 0.0f;

  for (int i = 0; i < kNumTones; ++i) {
    const bool active = i < active_tones_;
    const float hz = MidiToHz(pitch_[i]);
    const float frequency48 = hz / kReferenceRate;

    // Klick wie Rings' interner Anreger im Modal-Modus: ein einzelner Impuls,
    // durch einen Tiefpass, der relativ zur Tonhoehe und mit Brightness steigt.
    float tone_in[kBlockSize] = {};
    float click_cutoff48 =
        std::min(frequency48 * SemitonesToRatio((c - 0.5f) * 96.0f), 0.499f);
    if (active && click > 0.0f) {
      // Ein Einzel-Sample-Impuls enthaelt bei hoeherer Abtastrate weniger
      // Energie -> mit (Rate / 48 kHz) ausgleichen, damit der Klick gleich laut ist.
      tone_in[0] = click * (sample_rate_ / kReferenceRate) * 0.25f *
                   SemitonesToRatio(click_cutoff48 * click_cutoff48 * 24.0f) /
                   click_cutoff48;
    }
    click_filter_[i].set_f_q<FREQUENCY_DIRTY>(
        std::min(click_cutoff48 * rate_ratio, 0.499f), 1.5f);
    click_filter_[i].Process<FILTER_MODE_LOW_PASS>(tone_in, tone_in, size);

    if (active) {
      for (size_t j = 0; j < size; ++j) tone_in[j] += input[j];
    }

    ModalTone& t = tones_[i];
    t.set_frequency_hz(hz);
    t.set_structure(p.structure);
    t.set_brightness(p.brightness * p.brightness);  // wie in Rings
    t.set_damping(p.damping);
    t.set_position(p.position);
    // Inaktive Toene bekommen keine neue Anregung, klingen aber natuerlich aus.
    t.Process(tone_in, wet_l, wet_r, size, tone_gain_);
  }

  // --- 5a. Stereobreite --------------------------------------------------------
  // Rings gibt ungerade Moden am ODD-, gerade am EVEN-Ausgang aus. Steckt nur
  // ein Kabel, kommt die Summe heraus. "Stereo" blendet zwischen beidem:
  // 0 = Summe auf beiden Seiten, 1 = harte Trennung wie Rings mit zwei Kabeln.
  // Wichtig, weil Position = 50 % die geraden Moden ausloescht (Anschlag in
  // der Mitte) - bei harter Trennung waere rechts dann fast still.
  {
    const float cross = 1.0f - std::clamp(p.stereo, 0.0f, 1.0f);
    for (size_t j = 0; j < size; ++j) {
      const float odd = wet_l[j], even = wet_r[j];
      wet_l[j] = odd + cross * even;
      wet_r[j] = even + cross * odd;
    }
  }

  // --- 5. Limiter (aus Rings, Vorverstaerkung 1,4 wie im Modal-Modus) ----------
  for (size_t j = 0; j < size; ++j) {
    const float l_pre = wet_l[j] * 1.4f;
    const float r_pre = wet_r[j] * 1.4f;
    const float peak = std::max(std::max(std::fabs(l_pre), std::fabs(r_pre)),
                                std::fabs(r_pre - l_pre));
    SLOPE(limiter_peak_, peak, 0.05f * rate_ratio, 0.00002f * rate_ratio);
    const float gain = limiter_peak_ <= 1.0f ? 1.0f : 1.0f / limiter_peak_;
    wet_l[j] = SoftLimit(l_pre * gain * 0.8f);
    wet_r[j] = SoftLimit(r_pre * gain * 0.8f);
  }

  // --- 6. Trocken/Nass mischen, Ausgangspegel ----------------------------------
  const float inv = 1.0f / static_cast<float>(size);
  for (size_t j = 0; j < size; ++j) {
    const float a = static_cast<float>(j + 1) * inv;
    const float m = mix_start + (mix_ - mix_start) * a;
    const float g = out_gain_start + (out_gain_ - out_gain_start) * a;
    const float dry_l = in_l ? in_l[j] : (in_r ? in_r[j] : 0.0f);
    const float dry_r = in_r ? in_r[j] : dry_l;
    out_l[j] = (dry_l * (1.0f - m) + wet_l[j] * m) * g;
    out_r[j] = (dry_r * (1.0f - m) + wet_r[j] * m) * g;
  }
}

}  // namespace modalis
