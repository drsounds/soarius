#pragma once

#include "IPlug_include_in_plug_hdr.h"

#include "../engine/Arpeggiator.h"
#include "../engine/PatternStore.h"
#include "Params.h"

/** The plugin: chords come in as MIDI, and go out as the arpeggio that is drawn in the grid. */
class Soarius final : public iplug::Plugin {
public:
  explicit Soarius(const iplug::InstanceInfo& info);

  const soarius::PatternStore& pattern() const { return mStore; }
  const soarius::Arpeggiator& arpeggiator() const { return mArpeggiator; }

  /** Changes by the user, that the host saves with the project. `first` as in PatternStore. */
  void editPattern(soarius::Pattern pattern, bool first = true);
  void editBars(soarius::Pattern pattern, int bars);
  void undo();

  bool SerializeState(iplug::IByteChunk& chunk) const override;
  int UnserializeState(const iplug::IByteChunk& chunk, int startPos) override;

  void OnIdle() override;

#if IPLUG_DSP
  void ProcessBlock(iplug::sample** inputs, iplug::sample** outputs, int nFrames) override;
  void ProcessMidiMsg(const iplug::IMidiMsg& msg) override;
  void OnReset() override { mArpeggiator.letGo(); }
  void OnActivate(bool) override { mArpeggiator.letGo(); }
#endif

private:
  class Output final : public soarius::MidiSink {
  public:
    explicit Output(Soarius& plugin) : mPlugin(plugin) {}
    void send(const soarius::MidiEvent& e) override {
      mPlugin.SendMidiMsg(iplug::IMidiMsg(e.offset, e.status, e.data1, e.data2));
    }

  private:
    Soarius& mPlugin;
  };

  void setBars(int bars);

  soarius::PatternStore mStore;
  Output mOutput{*this};
  soarius::Arpeggiator mArpeggiator;
  /** What the arpeggiator is given and gives back, for the audio thread. */
  soarius::Pattern mTaken;
  bool mWasBypassed = false;
};
