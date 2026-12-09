// Modalis - die CLAP-Huelle.
// Hier wird die Engine an die DAW angeschlossen: Parameter, Noten, Audio,
// Speichern/Laden und Bitwigs Remote-Control-Seiten.
// Die eigentliche Klangerzeugung steckt in src/dsp, die Musiklogik in src/music.

#include <clap/clap.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <string>
#include <vector>

#if defined(__x86_64__) || defined(_M_X64) || defined(__i386__) || defined(_M_IX86)
#include <xmmintrin.h>
#define MODALIS_X86 1
#endif

#include "dsp/engine.h"
#include "music/theory.h"
#include "plugin/params.h"

#ifndef MODALIS_VERSION
#define MODALIS_VERSION "0.1.0"
#endif

namespace modalis {
namespace {

// ===========================================================================
// Parametertabelle
// ===========================================================================

const char* kDegreeRoman[7] = {"I", "II", "III", "IV", "V", "VI", "VII"};

std::vector<ParamDef> BuildParamTable() {
  std::vector<ParamDef> t = {
      {P_STRUCTURE, "Structure", "Resonator", 0, 1, 0.25, KIND_CONTINUOUS, UNIT_PERCENT},
      {P_BRIGHTNESS, "Brightness", "Resonator", 0, 1, 0.5, KIND_CONTINUOUS, UNIT_PERCENT},
      {P_DAMPING, "Damping", "Resonator", 0, 1, 0.5, KIND_CONTINUOUS, UNIT_PERCENT},
      {P_POSITION, "Position", "Resonator", 0, 1, 0.5, KIND_CONTINUOUS, UNIT_PERCENT},
      {P_INPUT_GAIN, "Eingang", "Pegel", -24, 24, 0, KIND_CONTINUOUS, UNIT_DB},
      {P_CLICK_LEVEL, "Klick", "Pegel", 0, 1, 0.7, KIND_CONTINUOUS, UNIT_PERCENT},
      {P_MIX, "Mix", "Pegel", 0, 1, 1, KIND_CONTINUOUS, UNIT_PERCENT},
      {P_OUTPUT, "Ausgang", "Pegel", -24, 12, 0, KIND_CONTINUOUS, UNIT_DB},
      {P_STEREO, "Stereo", "Pegel", 0, 1, 0.25, KIND_CONTINUOUS, UNIT_PERCENT},

      {P_MIDI_ON, "MIDI", "Spielweise", 0, 1, 1, KIND_BOOL, UNIT_NONE},
      {P_CLICK_ON, "Klick an", "Spielweise", 0, 1, 1, KIND_BOOL, UNIT_NONE},
      {P_GLIDE_MODE, "Glide", "Spielweise", 0, 2, 0, KIND_ENUM, UNIT_NONE},
      {P_GLIDE_TIME, "Glidezeit", "Spielweise", 1, 2000, 150, KIND_CONTINUOUS, UNIT_MS},
      {P_ROOT, "Grundton", "Spielweise", 0, 11, 0, KIND_ENUM, UNIT_NONE},
      {P_MODE, "Modus", "Spielweise", 0, 6, 0, KIND_ENUM, UNIT_NONE},
      {P_MANUAL_DEGREE, "Stufe", "Spielweise", 0, 6, 0, KIND_ENUM, UNIT_NONE},
      {P_MANUAL_OCTAVE, "Oktave", "Spielweise", 0, 7, 3, KIND_ENUM, UNIT_NONE},
  };
  // Namen muessen dauerhaft im Speicher liegen -> statische Strings.
  static std::string names[3][7];
  for (int d = 0; d < 7; ++d) {
    names[0][d] = std::string("Akkord ") + kDegreeRoman[d];
    names[1][d] = std::string("Umk. ") + kDegreeRoman[d];
    names[2][d] = std::string("Okt. ") + kDegreeRoman[d];
    t.push_back({uint32_t(P_CHORD_BASE + d), names[0][d].c_str(), "Akkorde", 0,
                 kNumChordTypes - 1, CHORD_TRIAD, KIND_ENUM, UNIT_NONE});
    t.push_back({uint32_t(P_INVERSION_BASE + d), names[1][d].c_str(), "Umkehrungen", 0, 3,
                 0, KIND_ENUM, UNIT_NONE});
    t.push_back({uint32_t(P_OCTAVE_BASE + d), names[2][d].c_str(), "Oktavlagen", -1, 1, 0,
                 KIND_ENUM, UNIT_NONE});
  }
  return t;
}

const std::vector<ParamDef>& Params() {
  static const std::vector<ParamDef> table = BuildParamTable();
  return table;
}

const ParamDef* FindParam(clap_id id) {
  for (const auto& p : Params())
    if (p.id == id) return &p;
  return nullptr;
}

// Text fuer Aufzaehlungswerte (Anzeige in Bitwig und auf Push 2).
const char* EnumText(clap_id id, int v) {
  static const char* kGlide[3] = {"Aus", "Immer", "Legato"};
  static char buf[32];
  if (id == P_GLIDE_MODE) return kGlide[v < 0 ? 0 : (v > 2 ? 2 : v)];
  if (id == P_ROOT) return NoteName(v);
  if (id == P_MODE) return ModeName(v);
  if (id == P_MANUAL_DEGREE) {
    std::snprintf(buf, sizeof(buf), "Stufe %s", kDegreeRoman[v < 0 ? 0 : (v > 6 ? 6 : v)]);
    return buf;
  }
  if (id == P_MANUAL_OCTAVE) {
    std::snprintf(buf, sizeof(buf), "Oktave %d", v);
    return buf;
  }
  if (id >= P_CHORD_BASE && id < P_CHORD_BASE + 7) return ChordTypeName(v);
  if (id >= P_INVERSION_BASE && id < P_INVERSION_BASE + 7) return InversionName(v);
  if (id >= P_OCTAVE_BASE && id < P_OCTAVE_BASE + 7)
    return v < 0 ? "-1 Okt." : (v > 0 ? "+1 Okt." : "0");
  return "";
}

// ===========================================================================
// Schutz vor "Denormals" (winzige Zahlen, die die CPU extrem ausbremsen,
// wenn ein Resonator ausklingt)
// ===========================================================================

struct DenormalGuard {
#if defined(MODALIS_X86)
  unsigned int saved = _mm_getcsr();
  DenormalGuard() { _mm_setcsr(saved | 0x8040); }  // FTZ + DAZ
  ~DenormalGuard() { _mm_setcsr(saved); }
#elif defined(__aarch64__)
  uint64_t saved;
  DenormalGuard() {
    asm volatile("mrs %0, fpcr" : "=r"(saved));
    uint64_t v = saved | (1ULL << 24);  // FZ
    asm volatile("msr fpcr, %0" : : "r"(v));
  }
  ~DenormalGuard() { asm volatile("msr fpcr, %0" : : "r"(saved)); }
#endif
};

// ===========================================================================
// Die Plugin-Instanz
// ===========================================================================

struct Plugin {
  clap_plugin_t clap;
  const clap_host_t* host;

  Engine engine;
  // Parameterwerte: werden im Audio-Thread geschrieben und im Haupt-Thread
  // gelesen (und umgekehrt beim Laden) -> atomar.
  std::atomic<double> values[P_MAX_ID];
  // Modulation (Bitwig-Modulatoren): nur im Audio-Thread.
  double mods[P_MAX_ID];

  Plugin() {
    for (auto& v : values) v.store(0.0);
    for (auto& m : mods) m = 0.0;
    for (const auto& p : Params()) values[p.id].store(p.def);
  }

  double Get(uint32_t id) const { return values[id].load(std::memory_order_relaxed); }

  float Cont(uint32_t id) const {
    const ParamDef* d = FindParam(id);
    double v = Get(id) + mods[id];
    if (v < d->min) v = d->min;
    if (v > d->max) v = d->max;
    return static_cast<float>(v);
  }
  int Int(uint32_t id) const { return static_cast<int>(std::lround(Get(id))); }

  EngineParams BuildEngineParams() const {
    EngineParams p;
    p.structure = Cont(P_STRUCTURE);
    p.brightness = Cont(P_BRIGHTNESS);
    p.damping = Cont(P_DAMPING);
    p.position = Cont(P_POSITION);
    p.input_gain_db = Cont(P_INPUT_GAIN);
    p.click_level = Cont(P_CLICK_LEVEL);
    p.mix = Cont(P_MIX);
    p.output_db = Cont(P_OUTPUT);
    p.stereo = Cont(P_STEREO);
    p.midi_on = Int(P_MIDI_ON) != 0;
    p.click_on = Int(P_CLICK_ON) != 0;
    p.glide_mode = Int(P_GLIDE_MODE);
    p.glide_ms = Cont(P_GLIDE_TIME);
    p.root = Int(P_ROOT);
    p.mode = Int(P_MODE);
    p.manual_degree = Int(P_MANUAL_DEGREE);
    p.manual_octave = Int(P_MANUAL_OCTAVE);
    for (int d = 0; d < kNumDegrees; ++d) {
      p.degrees[d].chord_type = Int(P_CHORD_BASE + d);
      p.degrees[d].inversion = Int(P_INVERSION_BASE + d);
      p.degrees[d].octave = Int(P_OCTAVE_BASE + d);
    }
    return p;
  }

  void HandleEvent(const clap_event_header_t* hdr) {
    if (hdr->space_id != CLAP_CORE_EVENT_SPACE_ID) return;
    switch (hdr->type) {
      case CLAP_EVENT_NOTE_ON: {
        auto* ev = reinterpret_cast<const clap_event_note_t*>(hdr);
        engine.NoteOn(ev->key, static_cast<float>(ev->velocity), BuildEngineParams());
        break;
      }
      case CLAP_EVENT_NOTE_OFF:
      case CLAP_EVENT_NOTE_CHOKE: {
        auto* ev = reinterpret_cast<const clap_event_note_t*>(hdr);
        if (ev->key < 0)
          engine.AllNotesOff();
        else
          engine.NoteOff(ev->key, BuildEngineParams());
        break;
      }
      case CLAP_EVENT_MIDI: {
        auto* ev = reinterpret_cast<const clap_event_midi_t*>(hdr);
        const uint8_t status = ev->data[0] & 0xF0;
        if (status == 0x90 && ev->data[2] > 0) {
          engine.NoteOn(ev->data[1], ev->data[2] / 127.0f, BuildEngineParams());
        } else if (status == 0x80 || (status == 0x90 && ev->data[2] == 0)) {
          engine.NoteOff(ev->data[1], BuildEngineParams());
        } else if (status == 0xB0 && (ev->data[1] == 123 || ev->data[1] == 120)) {
          engine.AllNotesOff();
        }
        break;
      }
      case CLAP_EVENT_PARAM_VALUE: {
        auto* ev = reinterpret_cast<const clap_event_param_value_t*>(hdr);
        if (ev->param_id < P_MAX_ID && FindParam(ev->param_id))
          values[ev->param_id].store(ev->value);
        break;
      }
      case CLAP_EVENT_PARAM_MOD: {
        auto* ev = reinterpret_cast<const clap_event_param_mod_t*>(hdr);
        if (ev->param_id < P_MAX_ID && FindParam(ev->param_id))
          mods[ev->param_id] = ev->amount;
        break;
      }
      default:
        break;
    }
  }

  clap_process_status Process(const clap_process_t* process) {
    DenormalGuard guard;
    const uint32_t frames = process->frames_count;
    if (process->audio_outputs_count < 1 || process->audio_outputs[0].channel_count < 1)
      return CLAP_PROCESS_ERROR;

    float* out_l = process->audio_outputs[0].data32[0];
    float* out_r = process->audio_outputs[0].channel_count > 1
                       ? process->audio_outputs[0].data32[1]
                       : nullptr;
    const float* in_l = nullptr;
    const float* in_r = nullptr;
    if (process->audio_inputs_count > 0 && process->audio_inputs[0].data32 &&
        process->audio_inputs[0].channel_count > 0) {
      in_l = process->audio_inputs[0].data32[0];
      in_r = process->audio_inputs[0].channel_count > 1 ? process->audio_inputs[0].data32[1]
                                                        : in_l;
    }
    // Mono-Ausgang: rechts in einen Hilfspuffer rechnen und verwerfen.
    float scratch[256];

    const clap_input_events_t* events = process->in_events;
    const uint32_t num_events = events ? events->size(events) : 0;
    uint32_t ev_index = 0;
    uint32_t frame = 0;

    // Block an den Zeitpunkten der Ereignisse (Noten, Regler) aufteilen,
    // damit alles sample-genau passiert.
    while (frame < frames) {
      while (ev_index < num_events) {
        const clap_event_header_t* hdr = events->get(events, ev_index);
        if (hdr->time > frame) break;
        HandleEvent(hdr);
        ++ev_index;
      }
      uint32_t next = frames;
      if (ev_index < num_events) {
        const uint32_t t = events->get(events, ev_index)->time;
        if (t < next) next = t;
      }
      const EngineParams p = BuildEngineParams();
      if (out_r) {
        engine.Process(p, in_l ? in_l + frame : nullptr, in_r ? in_r + frame : nullptr,
                       out_l + frame, out_r + frame, next - frame);
      } else {
        for (uint32_t f = frame; f < next; f += 256) {
          const uint32_t n = (next - f) < 256 ? (next - f) : 256;
          engine.Process(p, in_l ? in_l + f : nullptr, in_r ? in_r + f : nullptr,
                         out_l + f, scratch, n);
        }
      }
      frame = next;
    }
    // Ereignisse ganz am Blockende (sollte nicht vorkommen, aber sicher ist sicher)
    for (; ev_index < num_events; ++ev_index) HandleEvent(events->get(events, ev_index));

    return CLAP_PROCESS_CONTINUE_IF_NOT_QUIET;
  }
};

Plugin* Self(const clap_plugin_t* p) { return static_cast<Plugin*>(p->plugin_data); }

// ===========================================================================
// CLAP-Erweiterungen
// ===========================================================================

// --- Parameter ---------------------------------------------------------------

uint32_t ParamsCount(const clap_plugin_t*) { return static_cast<uint32_t>(Params().size()); }

bool ParamsGetInfo(const clap_plugin_t*, uint32_t index, clap_param_info_t* info) {
  if (index >= Params().size()) return false;
  const ParamDef& d = Params()[index];
  std::memset(info, 0, sizeof(*info));
  info->id = d.id;
  info->flags = CLAP_PARAM_IS_AUTOMATABLE;
  if (d.kind == KIND_CONTINUOUS) info->flags |= CLAP_PARAM_IS_MODULATABLE;
  if (d.kind == KIND_BOOL) info->flags |= CLAP_PARAM_IS_STEPPED;
  if (d.kind == KIND_ENUM) info->flags |= CLAP_PARAM_IS_STEPPED | CLAP_PARAM_IS_ENUM;
  info->cookie = nullptr;
  std::snprintf(info->name, sizeof(info->name), "%s", d.name);
  std::snprintf(info->module, sizeof(info->module), "%s", d.module);
  info->min_value = d.min;
  info->max_value = d.max;
  info->default_value = d.def;
  return true;
}

bool ParamsGetValue(const clap_plugin_t* plugin, clap_id id, double* value) {
  if (id >= P_MAX_ID || !FindParam(id)) return false;
  *value = Self(plugin)->Get(id);
  return true;
}

bool ParamsValueToText(const clap_plugin_t*, clap_id id, double value, char* out,
                       uint32_t size) {
  const ParamDef* d = FindParam(id);
  if (!d || size == 0) return false;
  if (d->kind == KIND_BOOL) {
    std::snprintf(out, size, "%s", value >= 0.5 ? "An" : "Aus");
  } else if (d->kind == KIND_ENUM) {
    std::snprintf(out, size, "%s", EnumText(id, static_cast<int>(std::lround(value))));
  } else if (d->unit == UNIT_PERCENT) {
    std::snprintf(out, size, "%.0f %%", value * 100.0);
  } else if (d->unit == UNIT_DB) {
    std::snprintf(out, size, "%+.1f dB", value);
  } else if (d->unit == UNIT_MS) {
    std::snprintf(out, size, "%.0f ms", value);
  } else {
    std::snprintf(out, size, "%.2f", value);
  }
  return true;
}

bool ParamsTextToValue(const clap_plugin_t*, clap_id id, const char* text, double* value) {
  const ParamDef* d = FindParam(id);
  if (!d || !text) return false;
  if (d->kind == KIND_BOOL) {
    if (!std::strcmp(text, "An")) { *value = 1; return true; }
    if (!std::strcmp(text, "Aus")) { *value = 0; return true; }
  }
  if (d->kind == KIND_ENUM) {
    for (int v = static_cast<int>(d->min); v <= static_cast<int>(d->max); ++v) {
      if (!std::strcmp(text, EnumText(id, v))) { *value = v; return true; }
    }
  }
  char* end = nullptr;
  double v = std::strtod(text, &end);
  if (end == text) return false;
  if (d->unit == UNIT_PERCENT) v /= 100.0;
  *value = v < d->min ? d->min : (v > d->max ? d->max : v);
  return true;
}

void ParamsFlush(const clap_plugin_t* plugin, const clap_input_events_t* in,
                 const clap_output_events_t*) {
  // Reglerwerte, die die DAW schickt, waehrend kein Audio laeuft.
  Plugin* self = Self(plugin);
  const uint32_t n = in ? in->size(in) : 0;
  for (uint32_t i = 0; i < n; ++i) {
    const clap_event_header_t* hdr = in->get(in, i);
    if (hdr->space_id == CLAP_CORE_EVENT_SPACE_ID &&
        (hdr->type == CLAP_EVENT_PARAM_VALUE || hdr->type == CLAP_EVENT_PARAM_MOD))
      self->HandleEvent(hdr);
  }
}

const clap_plugin_params_t kParamsExt = {ParamsCount, ParamsGetInfo, ParamsGetValue,
                                         ParamsValueToText, ParamsTextToValue, ParamsFlush};

// --- Bitwig Remote Controls (8 Regler pro Seite) -------------------------------

struct PageDef {
  const char* name;
  clap_id ids[8];
};
constexpr clap_id X = CLAP_INVALID_ID;
const PageDef kPages[] = {
    // Plaetze 5-8 sind frei fuer die Modellwahl (naechste Version).
    {"Resonator", {P_STRUCTURE, P_BRIGHTNESS, P_DAMPING, P_POSITION, X, X, X, X}},
    {"Pegel", {P_INPUT_GAIN, P_CLICK_LEVEL, P_STEREO, P_MIX, P_OUTPUT, X, X, X}},
    {"Spielweise", {P_ROOT, P_MODE, P_MANUAL_DEGREE, P_MANUAL_OCTAVE, P_MIDI_ON, P_CLICK_ON,
                    P_GLIDE_MODE, P_GLIDE_TIME}},
    {"Akkorde", {P_CHORD_BASE + 0, P_CHORD_BASE + 1, P_CHORD_BASE + 2, P_CHORD_BASE + 3,
                 P_CHORD_BASE + 4, P_CHORD_BASE + 5, P_CHORD_BASE + 6, X}},
    {"Umkehrungen", {P_INVERSION_BASE + 0, P_INVERSION_BASE + 1, P_INVERSION_BASE + 2,
                     P_INVERSION_BASE + 3, P_INVERSION_BASE + 4, P_INVERSION_BASE + 5,
                     P_INVERSION_BASE + 6, X}},
    {"Oktavlagen", {P_OCTAVE_BASE + 0, P_OCTAVE_BASE + 1, P_OCTAVE_BASE + 2,
                    P_OCTAVE_BASE + 3, P_OCTAVE_BASE + 4, P_OCTAVE_BASE + 5,
                    P_OCTAVE_BASE + 6, X}},
};
constexpr uint32_t kNumPages = sizeof(kPages) / sizeof(kPages[0]);

uint32_t RemoteCount(const clap_plugin_t*) { return kNumPages; }

bool RemoteGet(const clap_plugin_t*, uint32_t index, clap_remote_controls_page_t* page) {
  if (index >= kNumPages) return false;
  std::memset(page, 0, sizeof(*page));
  std::snprintf(page->section_name, sizeof(page->section_name), "Modalis");
  page->page_id = index + 1;
  std::snprintf(page->page_name, sizeof(page->page_name), "%s", kPages[index].name);
  for (int i = 0; i < 8; ++i) page->param_ids[i] = kPages[index].ids[i];
  page->is_for_preset = false;
  return true;
}

const clap_plugin_remote_controls_t kRemoteExt = {RemoteCount, RemoteGet};

// --- Speichern / Laden (Bitwig-Projekte, Presets) ------------------------------
// Format: "MDLS", Version, Anzahl, dann Paare (ID, Wert).
// Unbekannte IDs werden beim Laden uebersprungen -> spaetere Versionen
// koennen neue Parameter ergaenzen, ohne alte Projekte zu zerstoeren.

bool WriteAll(const clap_ostream_t* s, const void* data, uint64_t size) {
  const char* p = static_cast<const char*>(data);
  while (size > 0) {
    int64_t n = s->write(s, p, size);
    if (n <= 0) return false;
    p += n;
    size -= static_cast<uint64_t>(n);
  }
  return true;
}

bool ReadAll(const clap_istream_t* s, void* data, uint64_t size) {
  char* p = static_cast<char*>(data);
  while (size > 0) {
    int64_t n = s->read(s, p, size);
    if (n <= 0) return false;
    p += n;
    size -= static_cast<uint64_t>(n);
  }
  return true;
}

bool StateSave(const clap_plugin_t* plugin, const clap_ostream_t* s) {
  Plugin* self = Self(plugin);
  const char magic[4] = {'M', 'D', 'L', 'S'};
  const uint32_t version = 1;
  const uint32_t count = static_cast<uint32_t>(Params().size());
  if (!WriteAll(s, magic, 4) || !WriteAll(s, &version, 4) || !WriteAll(s, &count, 4))
    return false;
  for (const auto& d : Params()) {
    const uint32_t id = d.id;
    const double v = self->Get(id);
    if (!WriteAll(s, &id, 4) || !WriteAll(s, &v, 8)) return false;
  }
  return true;
}

bool StateLoad(const clap_plugin_t* plugin, const clap_istream_t* s) {
  Plugin* self = Self(plugin);
  char magic[4];
  uint32_t version = 0, count = 0;
  if (!ReadAll(s, magic, 4) || std::memcmp(magic, "MDLS", 4) != 0) return false;
  if (!ReadAll(s, &version, 4) || !ReadAll(s, &count, 4)) return false;
  if (count > 4096) return false;
  for (uint32_t i = 0; i < count; ++i) {
    uint32_t id;
    double v;
    if (!ReadAll(s, &id, 4) || !ReadAll(s, &v, 8)) return false;
    const ParamDef* d = FindParam(id);
    if (!d || !std::isfinite(v)) continue;
    v = v < d->min ? d->min : (v > d->max ? d->max : v);
    self->values[id].store(v);
  }
  return true;
}

const clap_plugin_state_t kStateExt = {StateSave, StateLoad};

// --- Audio- und Notenanschluesse --------------------------------------------------

uint32_t AudioPortsCount(const clap_plugin_t*, bool) { return 1; }

bool AudioPortsGet(const clap_plugin_t*, uint32_t index, bool is_input,
                   clap_audio_port_info_t* info) {
  if (index != 0) return false;
  std::memset(info, 0, sizeof(*info));
  info->id = 0;
  std::snprintf(info->name, sizeof(info->name), "%s", is_input ? "Anregung" : "Ausgang");
  info->flags = CLAP_AUDIO_PORT_IS_MAIN;
  info->channel_count = 2;
  info->port_type = CLAP_PORT_STEREO;
  info->in_place_pair = CLAP_INVALID_ID;
  return true;
}

const clap_plugin_audio_ports_t kAudioPortsExt = {AudioPortsCount, AudioPortsGet};

uint32_t NotePortsCount(const clap_plugin_t*, bool is_input) { return is_input ? 1 : 0; }

bool NotePortsGet(const clap_plugin_t*, uint32_t index, bool is_input,
                  clap_note_port_info_t* info) {
  if (!is_input || index != 0) return false;
  std::memset(info, 0, sizeof(*info));
  info->id = 0;
  info->supported_dialects = CLAP_NOTE_DIALECT_CLAP | CLAP_NOTE_DIALECT_MIDI;
  info->preferred_dialect = CLAP_NOTE_DIALECT_CLAP;
  std::snprintf(info->name, sizeof(info->name), "Noten");
  return true;
}

const clap_plugin_note_ports_t kNotePortsExt = {NotePortsCount, NotePortsGet};

// Nachhall: Der Resonator kann sehr lange ausklingen -> "unendlich".
// Die DAW erkennt Stille selbst (CLAP_PROCESS_CONTINUE_IF_NOT_QUIET).
uint32_t TailGet(const clap_plugin_t*) { return INT32_MAX; }
const clap_plugin_tail_t kTailExt = {TailGet};

// ===========================================================================
// Lebenszyklus
// ===========================================================================

bool PluginInit(const clap_plugin_t*) { return true; }

void PluginDestroy(const clap_plugin_t* plugin) { delete Self(plugin); }

bool PluginActivate(const clap_plugin_t* plugin, double sample_rate, uint32_t, uint32_t) {
  Self(plugin)->engine.Init(static_cast<float>(sample_rate));
  return true;
}

void PluginDeactivate(const clap_plugin_t*) {}
bool PluginStartProcessing(const clap_plugin_t*) { return true; }
void PluginStopProcessing(const clap_plugin_t*) {}
void PluginReset(const clap_plugin_t* plugin) { Self(plugin)->engine.Reset(); }

clap_process_status PluginProcess(const clap_plugin_t* plugin, const clap_process_t* process) {
  return Self(plugin)->Process(process);
}

const void* PluginGetExtension(const clap_plugin_t*, const char* id) {
  if (!std::strcmp(id, CLAP_EXT_PARAMS)) return &kParamsExt;
  if (!std::strcmp(id, CLAP_EXT_REMOTE_CONTROLS)) return &kRemoteExt;
  if (!std::strcmp(id, CLAP_EXT_REMOTE_CONTROLS_COMPAT)) return &kRemoteExt;
  if (!std::strcmp(id, CLAP_EXT_STATE)) return &kStateExt;
  if (!std::strcmp(id, CLAP_EXT_AUDIO_PORTS)) return &kAudioPortsExt;
  if (!std::strcmp(id, CLAP_EXT_NOTE_PORTS)) return &kNotePortsExt;
  if (!std::strcmp(id, CLAP_EXT_TAIL)) return &kTailExt;
  return nullptr;
}

void PluginOnMainThread(const clap_plugin_t*) {}

// ===========================================================================
// Beschreibung + Fabrik + Einstiegspunkt
// ===========================================================================

#ifndef MODALIS_PLUGIN_ID
#define MODALIS_PLUGIN_ID "io.github.bn6zzbf528-arch.modalis"
#endif
#ifndef MODALIS_URL
#define MODALIS_URL "https://github.com/bn6zzbf528-arch/modalis"
#endif

const char* kFeatures[] = {CLAP_PLUGIN_FEATURE_AUDIO_EFFECT, CLAP_PLUGIN_FEATURE_FILTER,
                           CLAP_PLUGIN_FEATURE_STEREO, nullptr};

const clap_plugin_descriptor_t kDescriptor = {
    CLAP_VERSION_INIT,
    MODALIS_PLUGIN_ID,
    "Modalis",
    "Modalis",
    MODALIS_URL,
    "",
    "",
    MODALIS_VERSION,
    "Modaler Resonator mit Akkorden nach Kirchentonarten (nach Mutable Instruments Rings)",
    kFeatures,
};

const clap_plugin_t* CreatePlugin(const clap_host_t* host) {
  Plugin* self = new (std::nothrow) Plugin();
  if (!self) return nullptr;
  self->host = host;
  self->clap.desc = &kDescriptor;
  self->clap.plugin_data = self;
  self->clap.init = PluginInit;
  self->clap.destroy = PluginDestroy;
  self->clap.activate = PluginActivate;
  self->clap.deactivate = PluginDeactivate;
  self->clap.start_processing = PluginStartProcessing;
  self->clap.stop_processing = PluginStopProcessing;
  self->clap.reset = PluginReset;
  self->clap.process = PluginProcess;
  self->clap.get_extension = PluginGetExtension;
  self->clap.on_main_thread = PluginOnMainThread;
  return &self->clap;
}

uint32_t FactoryCount(const clap_plugin_factory_t*) { return 1; }

const clap_plugin_descriptor_t* FactoryGetDescriptor(const clap_plugin_factory_t*,
                                                     uint32_t index) {
  return index == 0 ? &kDescriptor : nullptr;
}

const clap_plugin_t* FactoryCreate(const clap_plugin_factory_t*, const clap_host_t* host,
                                   const char* plugin_id) {
  if (!clap_version_is_compatible(host->clap_version)) return nullptr;
  if (std::strcmp(plugin_id, kDescriptor.id) != 0) return nullptr;
  return CreatePlugin(host);
}

const clap_plugin_factory_t kFactory = {FactoryCount, FactoryGetDescriptor, FactoryCreate};

bool EntryInit(const char*) { return true; }
void EntryDeinit() {}
const void* EntryGetFactory(const char* factory_id) {
  if (!std::strcmp(factory_id, CLAP_PLUGIN_FACTORY_ID)) return &kFactory;
  return nullptr;
}

}  // namespace
}  // namespace modalis

extern "C" {
const clap_plugin_entry_t clap_entry = {  // Sichtbarkeit kommt aus clap/entry.h
    CLAP_VERSION_INIT,
    modalis::EntryInit,
    modalis::EntryDeinit,
    modalis::EntryGetFactory,
};
}
