// Plays the built CLAP plugin as a DAW would: a song, a chord, and what comes out.

#include <clap/clap.h>

#include <cstring>
#include <string>
#include <vector>

#include "test.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace {

constexpr double kRate = 48000;
constexpr uint32_t kBlock = 480;

std::string gPath;

const clap_plugin_entry_t* load() {
#ifdef _WIN32
  HMODULE library = LoadLibraryA(gPath.c_str());
  return library ? reinterpret_cast<const clap_plugin_entry_t*>(GetProcAddress(library, "clap_entry")) : nullptr;
#else
  void* library = dlopen(gPath.c_str(), RTLD_NOW | RTLD_LOCAL);
  if (!library) std::printf("%s\n", dlerror());
  return library ? static_cast<const clap_plugin_entry_t*>(dlsym(library, "clap_entry")) : nullptr;
#endif
}

struct Played {
  long long at;
  bool on;
  int key, channel;
};

struct Daw {
  clap_host_t host{};
  const clap_plugin_t* plugin = nullptr;
  std::vector<clap_event_note_t> notes;
  std::vector<clap_event_param_value_t> values;
  std::vector<Played> played;
  long long now = 0;

  explicit Daw(const clap_plugin_entry_t* entry) {
    host.clap_version = CLAP_VERSION;
    host.host_data = this;
    host.name = "Test";
    host.vendor = host.url = "";
    host.version = "1";
    host.get_extension = [](const clap_host_t*, const char*) -> const void* { return nullptr; };
    host.request_restart = host.request_process = host.request_callback = [](const clap_host_t*) {};
    const auto* factory = static_cast<const clap_plugin_factory_t*>(entry->get_factory(CLAP_PLUGIN_FACTORY_ID));
    plugin = factory->create_plugin(factory, &host, factory->get_plugin_descriptor(factory, 0)->id);
    plugin->init(plugin);
    plugin->activate(plugin, kRate, 1, kBlock);
    plugin->start_processing(plugin);
  }
  ~Daw() {
    plugin->stop_processing(plugin);
    plugin->deactivate(plugin);
    plugin->destroy(plugin);
  }
  Daw(const Daw&) = delete;

  void key(bool on, int key) {
    clap_event_note_t e{};
    e.header = {sizeof(e), 0, CLAP_CORE_EVENT_SPACE_ID, static_cast<uint16_t>(on ? CLAP_EVENT_NOTE_ON : CLAP_EVENT_NOTE_OFF), 0};
    e.note_id = -1;
    e.key = static_cast<int16_t>(key);
    e.velocity = 0.8;
    notes.push_back(e);
  }
  void set(clap_id param, double value) {
    clap_event_param_value_t e{};
    e.header = {sizeof(e), 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_VALUE, 0};
    e.param_id = param;
    e.note_id = e.port_index = e.channel = e.key = -1;
    e.value = value;
    values.push_back(e);
  }
  std::vector<const clap_event_header_t*> events() const {
    std::vector<const clap_event_header_t*> all;
    for (const auto& e : values) all.push_back(&e.header);
    for (const auto& e : notes) all.push_back(&e.header);
    return all;
  }

  void run(int blocks) {
    for (int i = 0; i < blocks; i++) {
      clap_event_transport_t transport{};
      transport.header = {sizeof(transport), 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_TRANSPORT, 0};
      transport.flags = CLAP_TRANSPORT_HAS_TEMPO | CLAP_TRANSPORT_HAS_BEATS_TIMELINE | CLAP_TRANSPORT_HAS_TIME_SIGNATURE | CLAP_TRANSPORT_IS_PLAYING;
      transport.tempo = 120;
      transport.tsig_num = transport.tsig_denom = 4;
      transport.song_pos_beats = static_cast<clap_beattime>(now * 2 / kRate * CLAP_BEATTIME_FACTOR);

      clap_input_events_t in{};
      in.ctx = this;
      in.size = [](const clap_input_events_t* list) { return static_cast<uint32_t>(static_cast<Daw*>(list->ctx)->events().size()); };
      in.get = [](const clap_input_events_t* list, uint32_t at) { return static_cast<Daw*>(list->ctx)->events()[at]; };
      clap_output_events_t out{};
      out.ctx = this;
      out.try_push = [](const clap_output_events_t* list, const clap_event_header_t* e) {
        static_cast<Daw*>(list->ctx)->hear(e);
        return true;
      };
      clap_process_t process{};
      process.steady_time = now;
      process.frames_count = kBlock;
      process.transport = &transport;
      process.in_events = &in;
      process.out_events = &out;
      plugin->process(plugin, &process);
      notes.clear();
      values.clear();
      now += kBlock;
    }
  }

  void hear(const clap_event_header_t* e) {
    if (e->type == CLAP_EVENT_NOTE_ON || e->type == CLAP_EVENT_NOTE_OFF) {
      const auto* note = reinterpret_cast<const clap_event_note_t*>(e);
      played.push_back({now + e->time, e->type == CLAP_EVENT_NOTE_ON, note->key, note->channel});
    } else if (e->type == CLAP_EVENT_MIDI) {
      const uint8_t* data = reinterpret_cast<const clap_event_midi_t*>(e)->data;
      const int kind = data[0] & 0xF0;
      if (kind == 0x90 || kind == 0x80) played.push_back({now + e->time, kind == 0x90 && data[2] > 0, data[1], data[0] & 15});
    }
  }
  std::string heard() const {
    std::string out;
    for (const Played& p : played)
      if (p.on) out += (out.empty() ? "" : " ") + std::to_string(p.key);
    return out;
  }

  clap_id param(const char* name) const {
    const auto* params = static_cast<const clap_plugin_params_t*>(plugin->get_extension(plugin, CLAP_EXT_PARAMS));
    clap_param_info_t info;
    for (uint32_t i = 0; i < params->count(plugin); i++)
      if (params->get_info(plugin, i, &info) && std::strcmp(info.name, name) == 0) return info.id;
    CHECK(!"the parameter is there");
    return 0;
  }
  std::string save() const {
    const auto* state = static_cast<const clap_plugin_state_t*>(plugin->get_extension(plugin, CLAP_EXT_STATE));
    std::string data;
    clap_ostream_t out{&data, [](const clap_ostream_t* stream, const void* bytes, uint64_t size) {
                         static_cast<std::string*>(stream->ctx)->append(static_cast<const char*>(bytes), size);
                         return static_cast<int64_t>(size);
                       }};
    CHECK(state->save(plugin, &out));
    return data;
  }
  bool open(const std::string& data) {
    const auto* state = static_cast<const clap_plugin_state_t*>(plugin->get_extension(plugin, CLAP_EXT_STATE));
    std::string left = data;
    clap_istream_t in{&left, [](const clap_istream_t* stream, void* bytes, uint64_t size) {
                        auto& from = *static_cast<std::string*>(stream->ctx);
                        const uint64_t count = std::min<uint64_t>(size, from.size());
                        std::memcpy(bytes, from.data(), count);
                        from.erase(0, count);
                        return static_cast<int64_t>(count);
                      }};
    return state->load(plugin, &in);
  }
};

const clap_plugin_entry_t* gEntry = nullptr;

}  // namespace

TEST("plays a chord through the pattern it begins with", {
  Daw daw(gEntry);
  for (int key : {60, 64, 67}) daw.key(true, key);
  // Two bars: up, then up and down
  daw.run(400);
  CHECK(daw.heard() ==
        "60 64 67 72 60 64 67 72 60 64 67 72 60 64 67 72 "
        "60 64 67 72 67 64 60 64 67 72 67 64 60 64 67 72");
  int i = 0;
  for (const Played& p : daw.played)
    if (p.on) CHECK_NEAR(static_cast<double>(p.at), 6000.0 * i++, 1);
  for (int key : {60, 64, 67}) daw.key(false, key);
  daw.run(1);
  int sounding = 0;
  for (const Played& p : daw.played) sounding += p.on ? 1 : -1;
  CHECK(sounding == 0);
})

TEST("sends to the channel that was chosen", {
  Daw daw(gEntry);
  daw.set(daw.param("Output channel"), 5);
  daw.run(1);
  daw.key(true, 60);
  daw.run(50);
  CHECK(!daw.played.empty());
  for (const Played& p : daw.played) CHECK(p.channel == 4);
})

TEST("a project keeps the pattern and the settings", {
  Daw first(gEntry);
  first.set(first.param("Octave"), 1);
  first.set(first.param("Bars"), 1);
  first.run(1);
  const std::string project = first.save();
  Daw second(gEntry);
  CHECK(second.open(project));
  CHECK(second.save() == project);
  second.key(true, 60);
  second.key(true, 64);
  second.run(50);
  CHECK(second.heard() == "72 76 84 88");
  CHECK(!second.open("nonsense"));
})

int main(int count, char** arguments) {
  if (count < 2) return 2;
  gPath = arguments[1];
  gEntry = load();
  if (!gEntry || !gEntry->init(gPath.c_str())) {
    std::printf("%s can't be opened\n", gPath.c_str());
    return 1;
  }
  return runTests();
}
