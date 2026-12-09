// Modalis - Mini-Host: laedt das fertige Plugin wie eine DAW und prueft es.
// Aufruf: modalis_host_test <Pfad zur Plugin-Binaerdatei>

#include <clap/clap.h>
#include <dlfcn.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

static int g_failures = 0;
#define CHECK(cond)                                                   \
  do {                                                                \
    if (!(cond)) {                                                    \
      std::printf("  FEHLER %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++g_failures;                                                   \
    }                                                                 \
  } while (0)

// --- minimaler Host -----------------------------------------------------------
static const void* HostGetExtension(const clap_host_t*, const char*) { return nullptr; }
static void HostNoop(const clap_host_t*) {}
static clap_host_t g_host = {CLAP_VERSION_INIT, nullptr, "Testhost", "Modalis", "", "1.0",
                             HostGetExtension, HostNoop, HostNoop, HostNoop};

// --- Ereignisliste -----------------------------------------------------------
struct EventList {
  std::vector<std::vector<uint8_t>> events;
  clap_input_events_t in;
  EventList() {
    in.ctx = this;
    in.size = [](const clap_input_events_t* l) -> uint32_t {
      return static_cast<uint32_t>(static_cast<EventList*>(l->ctx)->events.size());
    };
    in.get = [](const clap_input_events_t* l, uint32_t i) -> const clap_event_header_t* {
      return reinterpret_cast<const clap_event_header_t*>(
          static_cast<EventList*>(l->ctx)->events[i].data());
    };
  }
  template <typename T>
  void Add(const T& ev) {
    std::vector<uint8_t> b(sizeof(T));
    std::memcpy(b.data(), &ev, sizeof(T));
    events.push_back(b);
  }
  void Note(uint16_t type, uint32_t time, int16_t key, double vel) {
    clap_event_note_t ev{};
    ev.header = {sizeof(ev), time, CLAP_CORE_EVENT_SPACE_ID, type, 0};
    ev.note_id = -1;
    ev.port_index = 0;
    ev.channel = 0;
    ev.key = key;
    ev.velocity = vel;
    Add(ev);
  }
  void Param(uint32_t time, clap_id id, double value) {
    clap_event_param_value_t ev{};
    ev.header = {sizeof(ev), time, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_VALUE, 0};
    ev.param_id = id;
    ev.note_id = -1;
    ev.port_index = -1;
    ev.channel = -1;
    ev.key = -1;
    ev.value = value;
    Add(ev);
  }
};

static bool OutTryPush(const clap_output_events_t*, const clap_event_header_t*) { return true; }

// --- Speicher-Streams fuer Speichern/Laden -------------------------------------
struct Buffer {
  std::vector<uint8_t> data;
  size_t pos = 0;
};

int main(int argc, char** argv) {
  if (argc < 2) {
    std::printf("Aufruf: %s <plugin>\n", argv[0]);
    return 2;
  }
  void* lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
  if (!lib) {
    std::printf("Kann Plugin nicht laden: %s\n", dlerror());
    return 1;
  }
  auto* entry = static_cast<const clap_plugin_entry_t*>(dlsym(lib, "clap_entry"));
  CHECK(entry != nullptr);
  if (!entry) return 1;
  CHECK(entry->init(argv[1]));
  auto* factory =
      static_cast<const clap_plugin_factory_t*>(entry->get_factory(CLAP_PLUGIN_FACTORY_ID));
  CHECK(factory && factory->get_plugin_count(factory) == 1);
  const clap_plugin_descriptor_t* desc = factory->get_plugin_descriptor(factory, 0);
  std::printf("Plugin: %s (%s) Version %s\n", desc->name, desc->id, desc->version);

  const clap_plugin_t* plugin = factory->create_plugin(factory, &g_host, desc->id);
  CHECK(plugin && plugin->init(plugin));

  // Parameter
  auto* params = static_cast<const clap_plugin_params_t*>(
      plugin->get_extension(plugin, CLAP_EXT_PARAMS));
  CHECK(params != nullptr);
  const uint32_t np = params->count(plugin);
  std::printf("Parameter: %u\n", np);
  for (uint32_t i = 0; i < np; ++i) {
    clap_param_info_t info;
    CHECK(params->get_info(plugin, i, &info));
    double v;
    CHECK(params->get_value(plugin, info.id, &v));
    CHECK(v == info.default_value);
    char text[64];
    CHECK(params->value_to_text(plugin, info.id, v, text, sizeof(text)));
    double back;
    CHECK(params->text_to_value(plugin, info.id, text, &back));
    if (info.flags & CLAP_PARAM_IS_STEPPED) CHECK(back == v);
    std::printf("  [%2u] %-12s %-12s = %s\n", info.id, info.module, info.name, text);
  }

  // Remote-Control-Seiten (Bitwig): jede ID muss existieren
  auto* rc = static_cast<const clap_plugin_remote_controls_t*>(
      plugin->get_extension(plugin, CLAP_EXT_REMOTE_CONTROLS));
  CHECK(rc != nullptr);
  for (uint32_t i = 0; rc && i < rc->count(plugin); ++i) {
    clap_remote_controls_page_t page;
    CHECK(rc->get(plugin, i, &page));
    std::printf("Seite %u: %s\n", i + 1, page.page_name);
    for (int k = 0; k < CLAP_REMOTE_CONTROLS_COUNT; ++k) {
      if (page.param_ids[k] == CLAP_INVALID_ID) continue;
      double v;
      CHECK(params->get_value(plugin, page.param_ids[k], &v));
    }
  }

  // Abspielen: 2 s bei 48 kHz in 512er-Bloecken, Noten mitten im Block
  CHECK(plugin->activate(plugin, 48000.0, 32, 512));
  CHECK(plugin->start_processing(plugin));
  const uint32_t block = 512;
  std::vector<float> in_l(block, 0.0f), in_r(block, 0.0f), out_l(block), out_r(block);
  float* ins[2] = {in_l.data(), in_r.data()};
  float* outs[2] = {out_l.data(), out_r.data()};
  clap_audio_buffer_t ain{ins, nullptr, 2, 0, 0};
  clap_audio_buffer_t aout{outs, nullptr, 2, 0, 0};
  clap_output_events_t out_events{nullptr, OutTryPush};

  double energy_after_note = 0, energy_before = 0;
  bool finite = true;
  for (int b = 0; b < 188; ++b) {
    EventList ev;
    if (b == 10) ev.Note(CLAP_EVENT_NOTE_ON, 100, 57, 0.9);
    if (b == 40) ev.Param(0, 12 /*Glide*/, 1);
    if (b == 40) ev.Note(CLAP_EVENT_NOTE_ON, 300, 62, 0.8);
    if (b == 60) ev.Note(CLAP_EVENT_NOTE_OFF, 0, 62, 0);
    if (b == 80) ev.Note(CLAP_EVENT_NOTE_OFF, 0, 57, 0);
    clap_process_t proc{};
    proc.steady_time = b * block;
    proc.frames_count = block;
    proc.audio_inputs = &ain;
    proc.audio_outputs = &aout;
    proc.audio_inputs_count = 1;
    proc.audio_outputs_count = 1;
    proc.in_events = &ev.in;
    proc.out_events = &out_events;
    clap_process_status st = plugin->process(plugin, &proc);
    CHECK(st != CLAP_PROCESS_ERROR);
    for (uint32_t i = 0; i < block; ++i) {
      if (!std::isfinite(out_l[i]) || !std::isfinite(out_r[i])) finite = false;
      const double e = out_l[i] * out_l[i] + out_r[i] * out_r[i];
      if (b < 10) energy_before += e;
      else energy_after_note += e;
    }
  }
  std::printf("Energie vor Note: %.3g, danach: %.3g\n", energy_before, energy_after_note);
  CHECK(finite);
  CHECK(energy_before == 0.0);
  CHECK(energy_after_note > 1.0);

  // Speichern -> Werte aendern -> Laden -> alte Werte wieder da
  auto* state =
      static_cast<const clap_plugin_state_t*>(plugin->get_extension(plugin, CLAP_EXT_STATE));
  CHECK(state != nullptr);
  Buffer buf;
  clap_ostream_t os{&buf, [](const clap_ostream_t* s, const void* d, uint64_t n) -> int64_t {
                      auto* b = static_cast<Buffer*>(s->ctx);
                      auto* p = static_cast<const uint8_t*>(d);
                      b->data.insert(b->data.end(), p, p + n);
                      return static_cast<int64_t>(n);
                    }};
  CHECK(state->save(plugin, &os));
  double glide_before;
  params->get_value(plugin, 12, &glide_before);
  CHECK(glide_before == 1.0);  // wurde oben per Ereignis gesetzt
  {
    EventList ev;
    ev.Param(0, 12, 2);
    ev.Param(0, 0, 0.9);
    params->flush(plugin, &ev.in, &out_events);
  }
  double v;
  params->get_value(plugin, 12, &v);
  CHECK(v == 2.0);
  clap_istream_t is{&buf, [](const clap_istream_t* s, void* d, uint64_t n) -> int64_t {
                      auto* b = static_cast<Buffer*>(s->ctx);
                      // absichtlich in kleinen Happen lesen, wie manche Hosts
                      uint64_t k = std::min<uint64_t>(n, std::min<size_t>(5, b->data.size() - b->pos));
                      std::memcpy(d, b->data.data() + b->pos, k);
                      b->pos += k;
                      return static_cast<int64_t>(k);
                    }};
  CHECK(state->load(plugin, &is));
  params->get_value(plugin, 12, &v);
  CHECK(v == 1.0);
  params->get_value(plugin, 0, &v);
  CHECK(std::fabs(v - 0.25) < 1e-9);

  plugin->stop_processing(plugin);
  plugin->deactivate(plugin);
  plugin->destroy(plugin);
  entry->deinit();
  dlclose(lib);

  if (g_failures) {
    std::printf("%d Pruefung(en) FEHLGESCHLAGEN\n", g_failures);
    return 1;
  }
  std::printf("Plugin-Test bestanden.\n");
  return 0;
}
