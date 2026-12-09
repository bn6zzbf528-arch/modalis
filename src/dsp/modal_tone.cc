// Copyright 2015 Emilie Gillet (Original: rings/dsp/resonator.cc, Mutable Instruments Rings)
// Aenderungen fuer Modalis: Copyright 2026 Modalis-Autoren.
// MIT-Lizenz, vollstaendiger Text siehe modal_tone.h und THIRD_PARTY_NOTICES.md.

#include "dsp/modal_tone.h"

#include <algorithm>

#include "dsp/rings_luts.h"
#include "stmlib/dsp/cosine_oscillator.h"
#include "stmlib/dsp/dsp.h"
#include "stmlib/dsp/parameter_interpolator.h"

namespace modalis {

using namespace stmlib;

// Rings wurde fuer 48 kHz entworfen. Alle "Klangformeln" rechnen mit
// Frequenzen relativ zu 48 kHz; nur der Filterkoeffizient nutzt die echte Rate.
static constexpr float kReferenceRate = 48000.0f;

void ModalTone::Init(float sample_rate) {
  sample_rate_ = sample_rate;
  for (int i = 0; i < kMaxModes; ++i) {
    f_[i].Init();
  }
  previous_position_ = 0.0f;
}

void ModalTone::Reset() {
  for (int i = 0; i < kMaxModes; ++i) {
    f_[i].Reset();
  }
}

int ModalTone::ComputeFilters() {
  // --- ab hier weitgehend unveraendert aus Rings ---
  float stiffness = Interpolate(rings::lut_stiffness, structure_, 256.0f);
  const float frequency = frequency_hz_ / kReferenceRate;  // "Rings-Frequenz"
  float harmonic = frequency;
  float stretch_factor = 1.0f;
  float q = 500.0f * Interpolate(rings::lut_4_decades, damping_, 256.0f);
  float brightness_attenuation = 1.0f - structure_;
  // Reduziert den Brightness-Bereich bei sehr kleiner Structure (gegen Clipping).
  brightness_attenuation *= brightness_attenuation;
  brightness_attenuation *= brightness_attenuation;
  brightness_attenuation *= brightness_attenuation;
  float brightness = brightness_ * (1.0f - 0.2f * brightness_attenuation);
  float q_loss = brightness * (2.0f - brightness) * 0.85f + 0.15f;
  float q_loss_damping_rate = structure_ * (2.0f - structure_) * 0.1f;

  // Neu: Umrechnung von "Rings-Frequenz" auf die echte Abtastrate.
  const float rate_ratio = kReferenceRate / sample_rate_;

  int num_modes = 0;
  for (int i = 0; i < resolution_; ++i) {
    float partial_frequency = harmonic * stretch_factor;     // relativ zu 48 kHz
    float partial_actual = partial_frequency * rate_ratio;   // relativ zur echten Rate
    if (partial_actual >= 0.49f) {
      // Mode laege ueber der Nyquist-Grenze: wird festgeklemmt und nicht gezaehlt.
      partial_actual = 0.49f;
    } else {
      num_modes = i + 1;
    }
    f_[i].set_f_q<FREQUENCY_FAST>(partial_actual, 1.0f + partial_frequency * q);
    stretch_factor += stiffness;
    if (stiffness < 0.0f) {
      // Verhindert, dass Teiltoene in negative Frequenzen zurueckfalten.
      stiffness *= 0.93f;
    } else {
      // Erlaubt ein paar zusaetzliche Teiltoene in den Hoehen.
      stiffness *= 0.98f;
    }
    // Verhindert, dass die hoechsten Teiltoene zu schnell ausklingen.
    q_loss += q_loss_damping_rate * (1.0f - q_loss);
    harmonic += frequency;
    q *= q_loss;
  }
  return num_modes;
}

void ModalTone::Process(const float* in, float* odd_out, float* even_out,
                        size_t size, float gain) {
  const int num_modes = ComputeFilters();
  // Neu: Moden, die gerade nicht laufen (ueber Nyquist), leeren - sonst koennte
  // ein alter Filterzustand knacken, wenn sie spaeter wieder einsetzen.
  for (int i = num_modes; i < kMaxModes; ++i) {
    f_[i].Reset();
  }

  ParameterInterpolator position(&previous_position_, position_, size);
  while (size--) {
    // "Position" = Anschlagpunkt: gewichtet die Moden mit einer Kosinusfunktion.
    CosineOscillator amplitudes;
    amplitudes.Init<COSINE_OSCILLATOR_APPROXIMATE>(position.Next());

    const float input = *in++ * 0.125f;
    float odd = 0.0f;
    float even = 0.0f;
    amplitudes.Start();
    int i = 0;
    for (; i + 1 < num_modes; i += 2) {
      odd += amplitudes.Next() * f_[i].Process<FILTER_MODE_BAND_PASS>(input);
      even += amplitudes.Next() * f_[i + 1].Process<FILTER_MODE_BAND_PASS>(input);
    }
    if (i < num_modes) {  // letzte Mode bei ungerader Anzahl
      odd += amplitudes.Next() * f_[i].Process<FILTER_MODE_BAND_PASS>(input);
    }
    *odd_out++ += odd * gain;
    *even_out++ += even * gain;
  }
}

}  // namespace modalis
