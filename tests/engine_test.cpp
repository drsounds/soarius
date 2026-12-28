#include <algorithm>
#include <map>
#include <random>
#include <string>

#include "../src/engine/Arpeggiator.h"
#include "../src/engine/PatternStore.h"
#include "test.h"

using namespace soarius;

namespace {

constexpr double kRate = 48000;
/** Samples of a sixteenth at 120 bpm. */
constexpr int kStep = 6000;

struct Note {
  int64_t at, until;
  int pitch, velocity, channel;
};

/** A host: a song that goes on block by block, keys to press, and an ear for what comes out. */
struct Host : MidiSink {
  Arpeggiator arp;
  Settings settings;
  Transport transport;
  int64_t now = 0;
  int block = 512;
  std::vector<Note> notes;
  std::vector<MidiEvent> others;
  /** Note ons without an off, and the other way round. */
  std::map<int, int> open;
  int strayOffs = 0, doubleOns = 0;

  Host() {
    settings.gate = 1;
    settings.bars = 1;
    transport.playing = true;
  }

  void send(const MidiEvent& e) override {
    const int kind = e.status & 0xF0, key = (e.status & 0x0F) * 128 + e.data1;
    CHECK(e.offset >= 0 && e.offset < block);
    if (kind == 0x90) {
      if (open.count(key)) doubleOns++;
      open[key] = static_cast<int>(notes.size());
      notes.push_back({now + e.offset, -1, e.data1, e.data2, e.status & 0x0F});
    } else if (kind == 0x80) {
      if (!open.count(key)) {
        strayOffs++;
        return;
      }
      notes[open[key]].until = now + e.offset;
      open.erase(key);
    } else {
      others.push_back(e);
    }
  }

  void draw(Pattern pattern) { arp.setPattern(pattern); }
  void midi(int status, int data1, int data2, int offset = 0) {
    arp.input({offset, static_cast<uint8_t>(status), static_cast<uint8_t>(data1), static_cast<uint8_t>(data2)});
  }
  void press(std::vector<int> pitches, int velocity = 100, int offset = 0) {
    for (int p : pitches) midi(0x90, p, velocity, offset);
  }
  void lift(std::vector<int> pitches, int offset = 0) {
    for (int p : pitches) midi(0x80, p, 0, offset);
  }
  void run(int64_t samples) {
    for (const int64_t end = now + samples; now < end;) {
      const int frames = static_cast<int>(std::min<int64_t>(block, end - now));
      arp.process(frames, kRate, settings, transport, *this);
      now += frames;
      if (transport.playing) transport.position += frames * transport.tempo / 60 / kRate;
    }
  }
  std::string pitches() const {
    std::string out;
    for (const Note& n : notes) out += (out.empty() ? "" : " ") + std::to_string(n.pitch);
    return out;
  }
};

/** A sixteenth on each of the rows, one after the other. Below 0 is a rest. */
Pattern line(std::vector<int> rows, int bar = 0, int ticks = 24) {
  Pattern out;
  for (size_t i = 0; i < rows.size(); i++)
    if (rows[i] >= 0) out.push_back({bar, static_cast<int>(i) * ticks, ticks, rows[i], kPlainVelocity});
  return out;
}

}  // namespace

TEST("plays the chord's notes in the order of the grid, on time", {
  Host host;
  host.draw(line({0, 2, 1, -1, 2}));
  host.press({67, 60, 64});
  host.run(kStep * 8);
  CHECK(host.pitches() == "60 67 64 67");
  CHECK(host.notes[0].at == 0 && host.notes[1].at == kStep && host.notes[2].at == 2 * kStep && host.notes[3].at == 4 * kStep);
  for (const Note& n : host.notes) CHECK(n.until - n.at == kStep);
})

TEST("goes round after its last bar, and each bar can be different", {
  Host host;
  host.settings.bars = 2;
  Pattern pattern = line({0});
  for (const PatternNote& n : line({1, 2}, 1)) pattern.push_back(n);
  // Beyond the bars in use
  for (const PatternNote& n : line({3}, 2)) pattern.push_back(n);
  host.draw(pattern);
  host.press({60, 64, 67});
  host.run(kStep * 16 * 4);
  CHECK(host.pitches() == "60 64 67 60 64 67");
  CHECK(host.notes[1].at == 16 * kStep && host.notes[3].at == 32 * kStep);
})

TEST("the bar is as long as the time signature says", {
  Host host;
  host.settings.meter = {3, 4};
  host.draw({{0, 0, 96, 0, 100}, {0, 3 * 96, 96, 1, 100}});
  host.press({60, 64});
  host.run(kStep * 4 * 7);
  CHECK(host.pitches() == "60 60 60");
  CHECK(host.notes[1].at == 12 * kStep);
  CHECK(Meter({6, 8}).barTicks() == 3 * 96);
  CHECK(Meter({12, 8}).barTicks() == 6 * 96);
})

TEST("a note may not sound past the end of a shorter bar", {
  Host host;
  host.settings.meter = {3, 4};
  host.draw({{0, 2 * 96, 2 * 96, 0, 100}});
  host.press({60});
  host.run(kStep * 13);
  CHECK(host.notes.size() == 1 && host.notes[0].until == 12 * kStep);
})

TEST("several notes at once, and long ones", {
  Host host;
  host.draw({{0, 0, 96, 0, 100}, {0, 24, 24, 1, 100}, {0, 24, 24, 2, 100}});
  host.press({60, 64, 67});
  host.run(kStep * 8);
  CHECK(host.pitches() == "60 64 67");
  CHECK(host.notes[0].until == 4 * kStep && host.notes[1].at == host.notes[2].at && host.notes[1].until == 2 * kStep);
})

TEST("rows above the chord", {
  for (const auto& [missing, expected] : std::map<Missing, std::string>{
           {Missing::OctaveUp, "60 64 67 72 76"}, {Missing::SameOctave, "60 64 67 60 64"}, {Missing::Nothing, "60 64 67"}}) {
    Host host;
    host.settings.missing = missing;
    host.draw(line({0, 1, 2, 3, 4}));
    host.press({60, 64, 67});
    host.run(kStep * 8);
    CHECK(host.pitches() == expected);
  }
})

TEST("in the order the keys were pressed", {
  Host host;
  host.settings.order = Order::AsPlayed;
  host.draw(line({0, 1, 2}));
  host.press({67, 60, 64});
  host.run(kStep * 4);
  CHECK(host.pitches() == "67 60 64");
})

TEST("octave, channel and velocity", {
  Host host;
  host.settings.octave = -1;
  host.settings.outputChannel = 9;
  Pattern pattern = line({0, 1});
  pattern[1].velocity = 50;
  host.draw(pattern);
  host.press({60, 64}, 80);
  host.run(kStep * 2);
  CHECK(host.pitches() == "48 52");
  CHECK(host.notes[0].channel == 9 && host.notes[0].velocity == 80 && host.notes[1].velocity == 40);

  Host even;
  even.settings.keyVelocity = 0;
  even.draw(line({0}));
  even.press({60}, 20);
  even.run(kStep);
  CHECK(even.notes[0].velocity == 100);
})

TEST("pitches there are no notes for are left out", {
  Host host;
  host.settings.octave = 3;
  host.draw(line({0, 1}));
  host.press({60, 110});
  host.run(kStep * 2);
  CHECK(host.pitches() == "96");
})

TEST("note length", {
  Host host;
  host.settings.gate = 0.5;
  host.draw(line({0}));
  host.press({60});
  host.run(kStep * 2);
  CHECK(host.notes[0].until == kStep / 2);
})

TEST("a new chord takes over in the middle of the pattern", {
  Host host;
  host.draw(line({0, 1, 0, 1}));
  host.press({60, 64});
  host.run(kStep * 2);
  host.lift({60, 64});
  host.press({62, 65});
  host.run(kStep * 2);
  CHECK(host.pitches() == "60 64 62 65");
  CHECK(host.open.empty() || host.open.size() == 1);
  CHECK(host.strayOffs == 0 && host.doubleOns == 0);
})

TEST("a note ends when its key goes up", {
  Host host;
  host.draw({{0, 0, 384, 0, 100}, {0, 0, 384, 1, 100}});
  host.press({60, 64});
  host.run(kStep);
  host.lift({64}, 100);
  host.run(kStep);
  CHECK(host.notes[1].until == kStep + 100);
  CHECK(host.notes[0].until == -1);
  host.lift({60});
  host.run(kStep);
  CHECK(host.open.empty());
})

TEST("the size of the blocks makes no difference", {
  std::vector<Note> expected;
  for (int block : {64, 1, 37, 480, 6000, 48000}) {
    Host host;
    host.block = block;
    host.transport.tempo = 133.7;
    host.settings.gate = 0.8;
    host.draw(line({0, 1, 2, 3, 2, 1, 0, 1, 2, 3}));
    host.press({60, 64, 67});
    host.run(48000 * 3);
    CHECK(host.notes.size() == 20);
    if (expected.empty()) expected = host.notes;
    for (size_t i = 0; i < std::min(expected.size(), host.notes.size()); i++) {
      CHECK_NEAR(host.notes[i].at, expected[i].at, 1);
      CHECK_NEAR(host.notes[i].until, expected[i].until, 1);
      CHECK(host.notes[i].pitch == expected[i].pitch);
    }
    CHECK(host.doubleOns == 0 && host.strayOffs == 0);
  }
})

TEST("follows the song when it jumps, without leaving notes behind", {
  Host host;
  host.draw({{0, 0, 384, 0, 100}, {0, 96, 24, 1, 100}});
  host.press({60, 64});
  host.run(kStep * 2);
  host.transport.position = 1;
  host.run(kStep);
  CHECK(host.pitches() == "60 64");
  CHECK(host.notes[0].until == 2 * kStep && host.notes[1].at == 2 * kStep);
  // A loop of one beat, round and round
  for (int i = 0; i < 3; i++) {
    host.transport.position = 1;
    host.run(kStep * 4);
  }
  CHECK(host.pitches() == "60 64 64 64 64");
  CHECK(host.doubleOns == 0 && host.strayOffs == 0);
})

TEST("positions that hosts have rounded don't double or lose notes", {
  Host host;
  host.block = 100;
  host.draw(line({0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1}));
  host.press({60, 64});
  const double exact = 100 * 2 / kRate;
  for (int i = 0; i < 950; i++) {
    host.transport.position = i * exact + (i % 3 - 1) * 1e-4;
    host.run(100);
  }
  CHECK(host.notes.size() == 16);
})

TEST("songs can begin before zero", {
  Host host;
  host.transport.position = -4;
  host.draw(line({0, 1}));
  host.press({60, 64});
  host.run(kStep * 18);
  CHECK(host.pitches() == "60 64 60 64");
  CHECK(host.notes[2].at == 16 * kStep);
})

TEST("notes drawn while it plays don't sound for the past", {
  Host host;
  host.draw({});
  host.press({60, 64});
  host.run(kStep * 8);
  CHECK(host.notes.empty());
  host.draw(line({0, 0, 0, 0, 0, 0, 0, 0, 0, 1}));
  host.run(kStep * 4);
  CHECK(host.pitches() == "60 64");
})

TEST("without a song it begins with the chord, when all fingers are down", {
  Host host;
  host.transport.playing = false;
  host.draw(line({0, 1}));
  host.run(1000);
  // The highest first, 10 ms before the others
  host.press({64});
  host.run(480);
  host.press({60});
  host.run(kStep * 2);
  CHECK(host.pitches() == "60 64");
  CHECK(host.notes[0].at == 1000 + 960);
  CHECK(host.arp.playhead() > 0);
  host.lift({60, 64});
  host.run(kStep);
  CHECK(host.open.empty());
  CHECK(host.arp.playhead() < 0);
  host.press({62});
  host.run(kStep);
  CHECK(host.pitches() == "60 64 62");
})

TEST("in a song, the pattern can begin with each chord", {
  Host host;
  host.settings.followSong = false;
  host.transport.position = 2;
  host.draw(line({0, 1, 2}));
  host.run(1000);
  host.press({60, 64, 67}, 100, 0);
  host.run(kStep + 10);
  CHECK(host.pitches() == "60 64");
  CHECK(host.notes[0].at == 1000);
  host.lift({60, 64, 67});
  host.press({62, 65, 69});
  host.run(kStep + 10);
  CHECK(host.pitches() == "60 64 62 65");
  CHECK(host.notes[2].at == 1000 + kStep + 10);
})

TEST("a tempo of its own", {
  Host host;
  host.settings.followSong = false;
  host.settings.hostTempo = false;
  host.settings.tempo = 60;
  host.draw(line({0, 0}));
  host.press({60});
  host.run(kStep * 3);
  CHECK(host.notes.size() == 2 && host.notes[1].at == 2 * kStep);
})

TEST("hold keeps the chord until the next one", {
  Host host;
  host.settings.hold = true;
  host.draw(line({0, 1, 0, 1, 0, 1, 0, 1}));
  host.press({60, 64});
  host.run(100);
  host.lift({60, 64});
  host.run(2 * kStep - 100);
  CHECK(host.pitches() == "60 64");
  host.press({62});
  host.press({65});
  host.run(100);
  host.lift({62, 65});
  host.run(2 * kStep - 100);
  CHECK(host.pitches() == "60 64 62 65");
  host.settings.hold = false;
  host.run(kStep);
  CHECK(host.notes.size() == 4 && host.open.empty());
})

TEST("a held chord stops with the song", {
  Host host;
  host.settings.hold = true;
  host.draw(line({0, 0, 0, 0}));
  host.press({60});
  host.run(100);
  host.lift({60});
  host.run(kStep);
  host.transport.playing = false;
  host.run(kStep * 4);
  CHECK(host.notes.size() == 2 && host.open.empty());
})

TEST("the pedal holds the chord too, and stays out of the output", {
  Host host;
  host.draw(line({0, 0, 0, 0}));
  host.press({60});
  host.midi(0xB0, 64, 127);
  host.run(100);
  host.lift({60});
  host.run(kStep);
  CHECK(host.notes.size() == 2);
  host.midi(0xB0, 64, 0);
  host.run(kStep);
  CHECK(host.notes.size() == 2 && host.open.empty() && host.others.empty());
})

TEST("listens to one channel, and lets the others through", {
  Host host;
  host.settings.inputChannel = 1;
  host.settings.outputChannel = 4;
  host.draw(line({0}));
  host.midi(0x90, 50, 90);
  host.midi(0x91, 60, 90);
  host.midi(0xE1, 1, 65);
  host.midi(0xB0, 1, 7);
  host.run(kStep / 2);
  CHECK(host.pitches() == "50 60");
  CHECK(host.notes[0].channel == 0 && host.notes[1].channel == 4);
  // Wheels go where the notes go.
  CHECK(host.others.size() == 2 && host.others[0].status == 0xE4 && host.others[1].status == 0xB0);
})

TEST("a key that went down before it listened can go up", {
  Host host;
  host.lift({60});
  host.run(100);
  CHECK(host.strayOffs == 1);
})

TEST("all notes off, and letting go from another thread", {
  Host host;
  host.draw({{0, 0, 384, 0, 100}});
  host.press({60});
  host.run(1000);
  host.midi(0xB0, 123, 0, 10);
  host.run(1000);
  CHECK(host.notes[0].until == 1010 && host.others.size() == 1);
  host.transport.position = 0;
  host.press({60});
  host.run(1000);
  CHECK(host.notes.size() == 2);
  host.arp.letGo();
  host.run(1000);
  CHECK(host.open.empty() && host.arp.chordSize() == 0);
})

TEST("two rows with the same note play it once", {
  Host host;
  host.settings.missing = Missing::SameOctave;
  host.draw({{0, 0, 24, 0, 100}, {0, 0, 96, 1, 100}, {0, 48, 24, 0, 100}});
  host.press({60});
  host.run(kStep * 5);
  CHECK(host.notes.size() == 2 && host.notes[0].until == 2 * kStep);
  CHECK(host.doubleOns == 0 && host.strayOffs == 0);
})

TEST("whatever happens, every note ends", {
  Host host;
  host.block = 256;
  std::minstd_rand random(7);
  const auto any = [&](int n) { return static_cast<int>(random() % static_cast<unsigned>(n)); };
  for (int i = 0; i < 20000; i++) {
    switch (any(14)) {
      case 0: case 1: case 2: host.midi(0x90, 48 + any(24), 1 + any(127), any(256)); break;
      case 3: case 4: case 5: host.midi(0x80, 48 + any(24), 0, any(256)); break;
      case 6: host.midi(0xB0, 64, any(2) * 127, any(256)); break;
      case 7: host.settings.hold = any(2); break;
      case 8: host.settings.outputChannel = any(16); break;
      case 9: host.transport.playing = any(4) > 0; break;
      case 10: host.transport.position = any(64) / 4.0; break;
      case 11: host.settings.followSong = any(2); break;
      case 12: {
        Pattern pattern;
        fillBar(pattern, any(2), static_cast<Fill>(any(7)), 1 + any(8), 12 << any(4), Meter(), any(100));
        host.draw(pattern);
        host.settings.bars = 1 + any(2);
        break;
      }
      default: host.settings.octave = any(7) - 3; host.settings.order = static_cast<Order>(any(2)); break;
    }
    host.run(256);
  }
  CHECK(host.notes.size() > 500);
  host.settings.hold = false;
  host.midi(0xB0, 64, 0);
  for (int p = 0; p < 128; p++) host.lift({p});
  host.run(1000);
  CHECK(host.open.empty() && host.doubleOns == 0);
})

// --- The grid ---

TEST("a new note takes the place of what it covers", {
  Pattern pattern;
  place(pattern, {0, 0, 96, 0, 100});
  place(pattern, {0, 48, 24, 0, 100});
  CHECK(pattern.size() == 2 && pattern[0].length == 48);
  place(pattern, {0, 0, 96, 0, 90});
  CHECK(pattern.size() == 1 && pattern[0].velocity == 90);
  place(pattern, {0, 0, 24, 1, 100});
  place(pattern, {1, 0, 24, 0, 100});
  CHECK(pattern.size() == 3);
  CHECK(noteAt(pattern, 0, 0, 95) == 0 && noteAt(pattern, 0, 0, 96) == -1 && noteAt(pattern, 1, 0, 0) == 2);
})

TEST("filling and copying bars", {
  const auto rows = [](Fill fill, int count) {
    Pattern pattern;
    fillBar(pattern, 0, fill, count, 48, Meter());
    std::string out;
    for (const PatternNote& n : pattern) out += static_cast<char>('1' + n.row);
    return out;
  };
  CHECK(rows(Fill::Up, 3) == "12312312");
  CHECK(rows(Fill::Down, 3) == "32132132");
  CHECK(rows(Fill::UpDown, 4) == "12343212");
  CHECK(rows(Fill::DownUp, 3) == "32123212");
  CHECK(rows(Fill::OutsideIn, 4) == "14231423");
  CHECK(rows(Fill::Chords, 2) == "1212121212121212");
  CHECK(rows(Fill::UpDown, 1) == "11111111");
  const std::string random = rows(Fill::Random, 4);
  CHECK(random.size() == 8 && std::adjacent_find(random.begin(), random.end()) == random.end());

  Pattern pattern = firstPattern();
  const Pattern second = notesOfBar(pattern, 1);
  pasteBar(pattern, second, 0);
  CHECK(pattern.size() == 32 && notesOfBar(pattern, 0).size() == 16 && notesOfBar(pattern, 0)[4].row == second[4].row);

  removeBar(pattern, 0);
  CHECK(pattern.size() == 16 && notesOfBar(pattern, 0).size() == 16);

  // A bar that isn't a whole number of steps
  Pattern odd;
  fillBar(odd, 0, Fill::Up, 3, 32, {7, 8});
  CHECK(odd.size() == 11 && odd.back().end() == 336);
})

TEST("the store hands over changes once, and undoes them by gesture", {
  PatternStore store;
  Pattern audio;
  CHECK(store.tryTake(audio) && audio == firstPattern());
  CHECK(!store.tryTake(audio) && !store.canUndo());
  store.edit(line({0}), 2);
  store.edit(line({0, 1}), 3, false);
  CHECK(store.tryTake(audio) && audio.size() == 2);
  CHECK(store.undo() == 2 && store.undo() == 0);
  CHECK(store.get() == firstPattern() && !store.canUndo());
  store.edit({}, 2);
  store.load(line({1}));
  CHECK(!store.canUndo() && store.tryTake(audio) && audio.size() == 1);
})

int main() { return runTests(); }
