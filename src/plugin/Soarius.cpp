#include "Soarius.h"

#include "IPlug_include_in_plug_src.h"

#include "../ui/Editor.h"

using namespace iplug;
using namespace soarius;

namespace {

constexpr int kNumPresets = 1;
/** What the saved state begins with, to be raised if its layout ever changes. */
constexpr int kStateVersion = 1;
constexpr int kAllNotesOff = 123;
/** More than fit in the grid, to know a broken project by. */
constexpr int kMostNotes = 100000;

}  // namespace

Soarius::Soarius(const InstanceInfo& info) : iplug::Plugin(info, MakeConfig(kNumParams, kNumPresets)) {
  defineParams(*this);
  MakeDefaultPreset();

#ifdef VST3_API
  // Hosts may leave out what isn't asked for.
  processContextRequirements.needTempo();
  processContextRequirements.needProjectTimeMusic();
  processContextRequirements.needTransportState();
#endif

#if IPLUG_EDITOR
  mMakeGraphicsFunc = [this] {
    return igraphics::MakeGraphics(*this, PLUG_WIDTH, PLUG_HEIGHT, PLUG_FPS, GetScaleForScreen(PLUG_WIDTH, PLUG_HEIGHT));
  };
  mLayoutFunc = [this](igraphics::IGraphics* graphics) { layOutEditor(*graphics, *this); };
#endif
}

// --- Changes ---

void Soarius::editPattern(Pattern pattern, bool first) {
  mStore.edit(std::move(pattern), readBars(*this), first);
  DirtyParametersFromUI();
}

void Soarius::editBars(Pattern pattern, int bars) {
  editPattern(std::move(pattern));
  setBars(bars);
}

void Soarius::undo() {
  const int bars = mStore.undo();
  if (bars == 0) return;
  setBars(bars);
  DirtyParametersFromUI();
}

void Soarius::setBars(int bars) {
  if (bars == readBars(*this)) return;
  BeginInformHostOfParamChangeFromUI(kBars);
  SendParameterValueFromUI(kBars, GetParam(kBars)->ToNormalized(bars));
  EndInformHostOfParamChangeFromUI(kBars);
  SendCurrentParamValuesFromDelegate();
}

void Soarius::OnIdle() {
#if IPLUG_DSP
  // Bypassed, blocks are no longer processed, but messages are: they let go of the notes.
  const bool bypassed = GetBypassed();
  if (bypassed && !mWasBypassed) {
    IMidiMsg off;
    off.MakeControlChangeMsg(static_cast<IMidiMsg::EControlChangeMsg>(kAllNotesOff), 0);
    DeferMidiMsg(off);
  }
  mWasBypassed = bypassed;
#endif
}

// --- Sound, or rather none ---

#if IPLUG_DSP
void Soarius::ProcessBlock(sample**, sample** outputs, int nFrames) {
  for (int c = 0; c < NOutChansConnected(); c++) std::fill_n(outputs[c], nFrames, sample(0));

  Settings settings = readSettings(*this);
  Transport transport;
#ifdef APP_API
  settings.hostTempo = false;
#else
  transport.playing = GetTransportIsRunning();
  transport.tempo = GetTempo();
  transport.position = GetPPQPos();
#endif
  if (mStore.tryTake(mTaken)) mArpeggiator.setPattern(mTaken);
  mArpeggiator.process(nFrames, GetSampleRate(), settings, transport, mOutput);
}

void Soarius::ProcessMidiMsg(const IMidiMsg& msg) {
  if (GetBypassed()) {
    mArpeggiator.release(mOutput);
    SendMidiMsg(msg);
    return;
  }
  mArpeggiator.input({msg.mOffset, msg.mStatus, msg.mData1, msg.mData2});
}
#endif

// --- The project ---

bool Soarius::SerializeState(IByteChunk& chunk) const {
  chunk.Put(&kStateVersion);
  const Pattern pattern = mStore.get();
  const int notes = static_cast<int>(pattern.size()), params = kNumParams;
  chunk.Put(&notes);
  for (const PatternNote& note : pattern)
    for (const int* value : {&note.bar, &note.start, &note.length, &note.row, &note.velocity}) chunk.Put(value);
  chunk.Put(&params);
  return SerializeParams(chunk);
}

int Soarius::UnserializeState(const IByteChunk& chunk, int startPos) {
  int at = startPos;
  const auto get = [&](auto& value) { return at >= 0 && (at = chunk.Get(&value, at)) >= 0; };

  int version = 0, notes = 0, params = 0;
  if (!get(version) || version != kStateVersion || !get(notes) || notes < 0 || notes > kMostNotes) return -1;
  Pattern pattern;
  for (int i = 0; i < notes; i++) {
    PatternNote note;
    for (int* value : {&note.bar, &note.start, &note.length, &note.row, &note.velocity})
      if (!get(*value)) return -1;
    if (isValid(note)) pattern.push_back(note);
  }
  if (!get(params) || params < 0) return -1;

  mStore.load(std::move(pattern));
  for (int i = 0; i < params; i++) {
    double value = 0;
    if (!get(value)) break;
    if (i < kNumParams) GetParam(i)->Set(value);
  }
  // What the project doesn't know yet plays as it does from the start.
  for (int i = params; i < kNumParams; i++) GetParam(i)->SetToDefault();
  OnParamReset(kPresetRecall);
  return at;
}
