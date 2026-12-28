#include "Params.h"

#include <iterator>

namespace soarius {

using iplug::IParam;
using iplug::IPluginBase;

namespace {

constexpr Meter kMeters[] = {{2, 4}, {3, 4}, {4, 4}, {5, 4}, {6, 4}, {5, 8}, {6, 8}, {7, 8}, {9, 8}, {12, 8}};
constexpr int kGrids[] = {kTicksPerBeat, kTicksPerBeat / 2, kTicksPerBeat / 3, kTicksPerBeat / 4, kTicksPerBeat / 6, kTicksPerBeat / 8};

}  // namespace

void defineParams(IPluginBase& plugin) {
  const Settings s;
  const char* group = "";
  const auto choice = [&](int param, const char* name, auto value, std::initializer_list<const char*> options, int flags = 0) {
    plugin.GetParam(param)->InitEnum(name, static_cast<int>(value), options, flags, group);
  };
  const auto toggle = [&](int param, const char* name, bool value) { plugin.GetParam(param)->InitBool(name, value, "", 0, group); };

  group = "Pattern";
  choice(kMeter, "Time signature", 2, {"2/4", "3/4", "4/4", "5/4", "6/4", "5/8", "6/8", "7/8", "9/8", "12/8"});
  // Only says where notes are drawn, so there is nothing to automate.
  choice(kGrid, "Grid", 3, {"1/4", "1/8", "1/8 triplet", "1/16", "1/16 triplet", "1/32"}, IParam::kFlagCannotAutomate);
  plugin.GetParam(kBars)->InitInt("Bars", s.bars, 1, kMaxBars, "", 0, group);
  choice(kStart, "Pattern follows", 0, {"the song", "each chord"});

  group = "Notes";
  choice(kOrder, "First note is", s.order, {"the lowest", "pressed first"});
  choice(kMissing, "Extra rows", s.missing, {"octave up", "same octave", "silent"});
  plugin.GetParam(kNoteLength)->InitDouble("Note length", s.gate * 100, 5, 100, 5, "%", 0, group);
  plugin.GetParam(kOctave)->InitInt("Octave", s.octave, -3, 3, "", 0, group);
  plugin.GetParam(kKeyVelocity)->InitDouble("Key velocity", s.keyVelocity * 100, 0, 100, 5, "%", 0, group);
  toggle(kHold, "Hold", s.hold);

  group = "MIDI";
  IParam* input = plugin.GetParam(kInputChannel);
  input->InitInt("Input channel", 0, 0, 16, "", 0, group);
  input->SetDisplayText(0, "all");
  plugin.GetParam(kOutputChannel)->InitInt("Output channel", s.outputChannel + 1, 1, 16, "", 0, group);

  group = "Tempo";
  toggle(kHostTempo, "Host's tempo", s.hostTempo);
  plugin.GetParam(kTempo)->InitDouble("Tempo", s.tempo, 20, 300, 1, "bpm", 0, group);
}

const char* helpFor(int param) {
  switch (param) {
    case kMeter: return "How long a bar of the grid is. Notes past the end of a shorter bar are kept, but not played.";
    case kGrid: return "Where new notes snap to. Notes that are there already keep their time.";
    case kBars: return "How many bars the pattern has before it starts over. Each can be different.";
    case kStart:
      return "The song: the pattern lies along the song's bars while it plays. Each chord: it starts from the first bar with every new chord.";
    case kOrder: return "Which key is row 1 of the grid: the lowest one, or the one pressed first.";
    case kMissing: return "What the rows above the chord's last note play: the chord again an octave up, the same notes again, or nothing.";
    case kNoteLength: return "How much of its length in the grid a note sounds.";
    case kOctave: return "Moves everything that is played by octaves.";
    case kKeyVelocity: return "How much it matters how hard you press the keys. At 0 only the grid's velocities count.";
    case kHold: return "Goes on playing the chord when you let go, until you press the next one or the song stops.";
    case kInputChannel: return "The MIDI channel the chords come from. Notes on other channels pass through as they are.";
    case kOutputChannel: return "The MIDI channel the arpeggio is sent to.";
    case kHostTempo: return "Follows the tempo of the DAW. The app has a tempo of its own.";
    case kTempo: return "The tempo when it doesn't follow the DAW's.";
    default: return "";
  }
}

Meter readMeter(const IPluginBase& plugin) { return kMeters[plugin.GetParam(kMeter)->Int() % std::size(kMeters)]; }
int readBars(const IPluginBase& plugin) { return plugin.GetParam(kBars)->Int(); }
int readGrid(const IPluginBase& plugin) { return kGrids[plugin.GetParam(kGrid)->Int() % std::size(kGrids)]; }

Settings readSettings(const IPluginBase& plugin) {
  const auto value = [&](int param) { return plugin.GetParam(param)->Value(); };
  const auto whole = [&](int param) { return plugin.GetParam(param)->Int(); };
  Settings s;
  s.meter = readMeter(plugin);
  s.bars = readBars(plugin);
  s.followSong = whole(kStart) == 0;
  s.hostTempo = plugin.GetParam(kHostTempo)->Bool();
  s.tempo = value(kTempo);
  s.order = static_cast<Order>(whole(kOrder));
  s.missing = static_cast<Missing>(whole(kMissing));
  s.gate = value(kNoteLength) / 100;
  s.octave = whole(kOctave);
  s.keyVelocity = value(kKeyVelocity) / 100;
  s.hold = plugin.GetParam(kHold)->Bool();
  s.inputChannel = whole(kInputChannel) - 1;
  s.outputChannel = whole(kOutputChannel) - 1;
  return s;
}

}  // namespace soarius
