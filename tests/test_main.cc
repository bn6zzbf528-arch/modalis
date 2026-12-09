// Modalis - Tests fuer Musiklogik und Klangkern (ohne DAW).
// Aufruf: ctest  (oder direkt ./modalis_tests)

#include <cmath>
#include <complex>
#include <cstdio>
#include <vector>

#include "dsp/engine.h"
#include "music/note_stack.h"
#include "music/theory.h"

using namespace modalis;

static int g_failures = 0;
#define CHECK(cond)                                                   \
  do {                                                                \
    if (!(cond)) {                                                    \
      std::printf("  FEHLER %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++g_failures;                                                   \
    }                                                                 \
  } while (0)

static void TestScales() {
  std::printf("Skalen ...\n");
  // C Ionisch: C D E F G A B
  const int ionian[7] = {0, 2, 4, 5, 7, 9, 11};
  for (int d = 0; d < 7; ++d) CHECK(ModeInterval(0, d) == ionian[d]);
  // D Dorisch = weisse Tasten ab D: Intervalle 0 2 3 5 7 9 10
  const int dorian[7] = {0, 2, 3, 5, 7, 9, 10};
  for (int d = 0; d < 7; ++d) CHECK(ModeInterval(1, d) == dorian[d]);
  // A Aeolisch (Moll): 0 2 3 5 7 8 10
  const int aeolian[7] = {0, 2, 3, 5, 7, 8, 10};
  for (int d = 0; d < 7; ++d) CHECK(ModeInterval(5, d) == aeolian[d]);
  // Lokrisch: 0 1 3 5 6 8 10
  const int locrian[7] = {0, 1, 3, 5, 6, 8, 10};
  for (int d = 0; d < 7; ++d) CHECK(ModeInterval(6, d) == locrian[d]);

  // Schritte <-> Noten (C-Dur): C4 = 60 = Schritt 7*5+0
  CHECK(StepToNote(35, 0, 0) == 60);
  CHECK(StepToNote(36, 0, 0) == 62);
  CHECK(NoteToStep(60, 0, 0) == 35);
  CHECK(NoteToStep(64, 0, 0) == 37);       // E
  CHECK(NoteToStep(61, 0, 0) == 35);       // C# -> C (Gleichstand: abwaerts)
  CHECK(NoteToStep(66, 0, 0) == 38);       // F# -> F
  CHECK(StepToNote(NoteToStep(59, 0, 0), 0, 0) == 59);  // B bleibt B
  // Rundreise fuer alle Skalentoene in allen Tonarten/Modi
  for (int root = 0; root < 12; ++root)
    for (int mode = 0; mode < 7; ++mode)
      for (int step = 7; step < 70; ++step)
        CHECK(NoteToStep(StepToNote(step, root, mode), root, mode) == step);
}

static void TestChords() {
  std::printf("Akkorde ...\n");
  DegreeSetting s;
  // C-Dur, Stufe I, Dreiklang: C E G
  s.chord_type = CHORD_TRIAD;
  Chord c = BuildChord(NoteToStep(60, 0, 0), 0, 0, s);
  CHECK(c.num_notes == 3 && c.notes[0] == 60 && c.notes[1] == 64 && c.notes[2] == 67);
  // Stufe II (D) Septakkord: D F A C
  s.chord_type = CHORD_SEVENTH;
  c = BuildChord(NoteToStep(62, 0, 0), 0, 0, s);
  CHECK(c.num_notes == 4 && c.notes[0] == 62 && c.notes[1] == 65 && c.notes[2] == 69 &&
        c.notes[3] == 72);
  // 1. Umkehrung von C-Dur: E G C (C eine Oktave hoeher, Platz 0 bleibt "Grundton")
  s.chord_type = CHORD_TRIAD;
  s.inversion = 1;
  c = BuildChord(NoteToStep(60, 0, 0), 0, 0, s);
  CHECK(c.notes[0] == 72 && c.notes[1] == 64 && c.notes[2] == 67);
  // Umkehrung groesser als moeglich wird begrenzt (Quinte hat nur 1 Umkehrung)
  s.chord_type = CHORD_FIFTH;
  s.inversion = 3;
  c = BuildChord(NoteToStep(60, 0, 0), 0, 0, s);
  CHECK(c.num_notes == 2 && c.notes[0] == 72 && c.notes[1] == 67);
  // Oktave +1
  s = DegreeSetting();
  s.chord_type = CHORD_SINGLE;
  s.octave = 1;
  c = BuildChord(NoteToStep(60, 0, 0), 0, 0, s);
  CHECK(c.num_notes == 1 && c.notes[0] == 72);
  // sus4 auf Stufe I: C F G ; add9: C E G D
  s = DegreeSetting();
  s.chord_type = CHORD_SUS4;
  c = BuildChord(35, 0, 0, s);
  CHECK(c.notes[0] == 60 && c.notes[1] == 65 && c.notes[2] == 67);
  s.chord_type = CHORD_ADD9;
  c = BuildChord(35, 0, 0, s);
  CHECK(c.num_notes == 4 && c.notes[3] == 74);
  // A Aeolisch, Stufe I Dreiklang: A C E (Moll)
  s.chord_type = CHORD_TRIAD;
  c = BuildChord(NoteToStep(57, 9, 5), 9, 5, s);
  CHECK(c.notes[0] == 57 && c.notes[1] == 60 && c.notes[2] == 64);
}

static void TestNoteStack() {
  std::printf("Notenstapel ...\n");
  NoteStack st;
  st.Push(60);
  st.Push(64);
  st.Push(67);
  CHECK(st.top() == 67);
  st.Remove(67);
  CHECK(st.top() == 64);
  st.Remove(60);  // nicht die oberste: aendert nichts an der klingenden
  CHECK(st.top() == 64);
  st.Push(64);  // erneut gedrueckt -> nicht doppelt
  CHECK(st.size() == 1);
}

// Frequenz mit dem staerksten Anteil in einem Signal (einfache DFT-Suche).
static double Magnitude(const std::vector<float>& x, double hz, double sr) {
  std::complex<double> acc = 0;
  for (size_t i = 0; i < x.size(); ++i) {
    const double ph = -2.0 * M_PI * hz * static_cast<double>(i) / sr;
    acc += static_cast<double>(x[i]) * std::complex<double>(std::cos(ph), std::sin(ph));
  }
  return std::abs(acc) / static_cast<double>(x.size());
}

static std::vector<float> Render(Engine& e, const EngineParams& p, int samples) {
  std::vector<float> l(samples), r(samples), mono(samples);
  e.Process(p, nullptr, nullptr, l.data(), r.data(), samples);
  for (int i = 0; i < samples; ++i) mono[i] = l[i] + r[i];
  return mono;
}

static void TestEngine(float sr) {
  std::printf("Klangkern bei %.0f Hz ...\n", sr);
  Engine e;
  e.Init(sr);
  EngineParams p;
  p.structure = 0.25f;  // harmonisch genug, Grundton deutlich
  p.damping = 0.7f;
  for (auto& d : p.degrees) d.chord_type = CHORD_SINGLE;

  // Stille ohne Anregung
  auto silent = Render(e, p, 4800);
  float maxv = 0;
  for (float v : silent) maxv = std::fmax(maxv, std::fabs(v));
  CHECK(maxv < 1e-6f);

  // Note A3 (57) -> Klick -> Grundton 220 Hz muss deutlich vorhanden sein
  e.NoteOn(57, 1.0f, p);
  auto x = Render(e, p, static_cast<int>(sr / 2));
  float peak = 0;
  bool finite = true;
  for (float v : x) {
    peak = std::fmax(peak, std::fabs(v));
    if (!std::isfinite(v)) finite = false;
  }
  CHECK(finite);
  CHECK(peak > 0.01f && peak <= 2.0f);
  const double at220 = Magnitude(x, 220.0, sr);
  const double at233 = Magnitude(x, 233.08, sr);  // Halbton daneben
  std::printf("  Pegel 220 Hz: %.5f, 233 Hz: %.5f, Spitze %.3f\n", at220, at233, peak);
  CHECK(at220 > 5.0 * at233);

  // Stereo: Position 50 % loescht gerade Moden aus -> rechts darf trotzdem
  // nicht still sein (Standard-Stereobreite 25 %)
  {
    Engine s;
    s.Init(sr);
    EngineParams q = p;
    q.position = 0.5f;
    s.NoteOn(57, 1.0f, q);
    std::vector<float> l(4800), r(4800);
    s.Process(q, nullptr, nullptr, l.data(), r.data(), 4800);
    double el = 0, er = 0;
    for (int i = 0; i < 4800; ++i) { el += l[i] * l[i]; er += r[i] * r[i]; }
    std::printf("  Stereo bei Position 50 %%: L %.3f  R %.3f\n", el, er);
    CHECK(er > 0.25 * el);
  }

  // Dreiklang C-Dur auf Note C4: 261.6 / 329.6 / 392 Hz muessen klingen
  e.Reset();
  for (auto& d : p.degrees) d.chord_type = CHORD_TRIAD;
  p.structure = 0.0f;
  e.NoteOn(60, 1.0f, p);
  x = Render(e, p, static_cast<int>(sr / 2));
  const double c4 = Magnitude(x, 261.63, sr), e4 = Magnitude(x, 329.63, sr),
               g4 = Magnitude(x, 392.0, sr), fs4 = Magnitude(x, 369.99, sr);
  std::printf("  C4 %.5f  E4 %.5f  G4 %.5f  (F#4 als Gegenprobe %.5f)\n", c4, e4, g4, fs4);
  CHECK(c4 > 3 * fs4 && e4 > 3 * fs4 && g4 > 3 * fs4);
  CHECK(e.current_chord().num_notes == 3);

  // Last Note Priority: 60 halten, 67 dazu, 67 loslassen -> wieder Akkord auf 60
  e.Reset();
  e.NoteOn(60, 1.0f, p);
  Render(e, p, 64);
  e.NoteOn(67, 1.0f, p);
  Render(e, p, 64);
  CHECK(e.current_chord().notes[0] == 67);
  e.NoteOff(67, p);
  Render(e, p, 64);
  CHECK(e.current_chord().notes[0] == 60);
  e.NoteOff(60, p);
  Render(e, p, 64);
  CHECK(e.current_chord().notes[0] == 60);  // bleibt nach dem Loslassen

  // Glide "Immer": Tonhoehe bewegt sich allmaehlich
  e.Reset();
  p.glide_mode = GLIDE_ALWAYS;
  p.glide_ms = 300;
  e.NoteOn(60, 1.0f, p);
  Render(e, p, 64);
  e.NoteOff(60, p);
  e.NoteOn(72, 1.0f, p);
  Render(e, p, static_cast<int>(sr * 0.05f));
  const float mid = e.pitch(0);
  std::printf("  Glide nach 50 ms: %.2f (Start 60, Ziel 72)\n", mid);
  CHECK(mid > 60.5f && mid < 71.5f);
  Render(e, p, static_cast<int>(sr * 1.0f));
  CHECK(std::fabs(e.pitch(0) - 72.0f) < 0.01f);

  // Glide "Legato": abgesetzt gespielt -> Sprung, gebunden -> Glide
  e.Reset();
  p.glide_mode = GLIDE_LEGATO;
  e.NoteOn(60, 1.0f, p);
  Render(e, p, 64);
  e.NoteOff(60, p);
  e.NoteOn(72, 1.0f, p);  // abgesetzt
  Render(e, p, 64);
  CHECK(e.pitch(0) == 72.0f);
  e.NoteOn(76, 1.0f, p);  // 72 noch gehalten -> gebunden
  Render(e, p, static_cast<int>(sr * 0.05f));
  CHECK(e.pitch(0) > 72.2f && e.pitch(0) < 75.8f);

  // MIDI aus: Stufe/Oktave von Hand, Anregung nur ueber Audio
  e.Reset();
  p.glide_mode = GLIDE_OFF;
  p.midi_on = false;
  p.manual_degree = 4;  // Stufe V in C-Dur = G
  p.manual_octave = 3;
  std::vector<float> in(4800, 0.0f);
  in[0] = 1.0f;
  std::vector<float> l(4800), r(4800);
  e.Process(p, in.data(), in.data(), l.data(), r.data(), 4800);
  CHECK(e.current_chord().notes[0] == 55);  // G3
  float sum = 0;
  for (float v : l) sum += std::fabs(v);
  CHECK(sum > 0.01f);
  p.midi_on = true;

  // Lange laufen lassen: keine NaN, kein Ueberlauf, Ausklingen
  e.Reset();
  p.damping = 1.0f;
  p.brightness = 1.0f;
  for (int k = 0; k < 20; ++k) {
    e.NoteOn(36 + k * 3, 1.0f, p);
    auto y = Render(e, p, 2400);
    for (float v : y) {
      if (!std::isfinite(v) || std::fabs(v) > 2.5f) {
        CHECK(false);
        break;
      }
    }
    e.NoteOff(36 + k * 3, p);
  }
}

int main() {
  TestScales();
  TestChords();
  TestNoteStack();
  TestEngine(44100.0f);
  TestEngine(48000.0f);
  TestEngine(96000.0f);
  if (g_failures) {
    std::printf("%d Test(s) FEHLGESCHLAGEN\n", g_failures);
    return 1;
  }
  std::printf("Alle Tests bestanden.\n");
  return 0;
}
