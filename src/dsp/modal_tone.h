// Copyright 2015 Emilie Gillet (Original: rings/dsp/resonator.h, Mutable Instruments Rings)
// Aenderungen fuer Modalis: Copyright 2026 Modalis-Autoren.
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.
//
// -----------------------------------------------------------------------------
//
// ModalTone: EIN Ton des Resonators = eine Bank aus resonanten Bandpaessen
// ("Moden"). Abgeleitet von rings::Resonator. Unterschiede zum Original:
//  - Frequenz wird in Hz uebergeben, die Abtastrate ist frei (Original: fest 48 kHz).
//    Die Klangformeln (Guete, Steifigkeit) rechnen intern weiter "wie bei 48 kHz",
//    damit der Klang bei 44,1 / 48 / 96 kHz gleich bleibt.
//  - Ungerade Modenzahlen (z. B. 15) werden korrekt verarbeitet.
//  - Process() ADDIERT in die Ausgabepuffer (mehrere Toene teilen sich den Ausgang).

#pragma once

#include <cstddef>
#include <cstdint>

#include "stmlib/dsp/filter.h"

namespace modalis {

class ModalTone {
 public:
  static constexpr int kMaxModes = 32;  // Platz fuer spaeteres "Aufstocken"

  void Init(float sample_rate);
  void Reset();  // Ausklingen sofort stoppen (alle Filter leeren)

  void set_frequency_hz(float hz) { frequency_hz_ = hz; }
  void set_structure(float v) { structure_ = v; }
  void set_brightness(float v) { brightness_ = v; }
  void set_damping(float v) { damping_ = v; }
  void set_position(float v) { position_ = v; }
  void set_resolution(int n) { resolution_ = n < 1 ? 1 : (n > kMaxModes ? kMaxModes : n); }

  // in: Anregung (mono). odd/even: ungerade Moden -> links, gerade -> rechts.
  // Es wird mit 'gain' multipliziert und auf die Ausgaenge ADDIERT.
  void Process(const float* in, float* odd, float* even, size_t size, float gain);

 private:
  int ComputeFilters();

  float sample_rate_ = 48000.0f;
  float frequency_hz_ = 220.0f;
  float structure_ = 0.25f;
  float brightness_ = 0.5f;
  float damping_ = 0.3f;
  float position_ = 0.999f;
  float previous_position_ = 0.0f;
  int resolution_ = 15;

  stmlib::Svf f_[kMaxModes];
};

}  // namespace modalis
