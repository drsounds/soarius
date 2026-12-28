#pragma once

#include <array>
#include <atomic>
#include <cstdint>

#include "Pattern.h"

namespace soarius {

struct MidiEvent {
  /** Samples from the start of the block. */
  int offset = 0;
  uint8_t status = 0, data1 = 0, data2 = 0;
};

class MidiSink {
public:
  virtual ~MidiSink() = default;
  virtual void send(const MidiEvent& event) = 0;
};

/** Which key is the first note of the chord. */
enum class Order { LowToHigh, AsPlayed, Count };
/** What a row above the last note of the chord plays. */
enum class Missing { OctaveUp, SameOctave, Nothing, Count };

struct Settings {
  Meter meter;
  int bars = 2;
  /** The pattern lies along the song while it plays. Otherwise it begins with each new chord. */
  bool followSong = true;
  bool hostTempo = true;
  double tempo = 120;
  Order order = Order::LowToHigh;
  Missing missing = Missing::OctaveUp;
  /** How much of its length in the grid a note sounds, 0..1. */
  double gate = 0.9;
  int octave = 0;
  /** How much the keys' own velocity counts, 0..1. */
  double keyVelocity = 1;
  bool hold = false;
  /** 0..15, or -1 for all. */
  int inputChannel = -1;
  int outputChannel = 0;
};

/** What the host says about its song. */
struct Transport {
  bool playing = false;
  double tempo = 120;
  /** In quarter notes. */
  double position = 0;
};

/**
 * Takes the notes of a chord and plays them in the order of the pattern. Everything but `letGo` and
 * the last group is for the audio thread.
 */
class Arpeggiator {
public:
  void setPattern(Pattern& pattern) { mPattern.swap(pattern); }

  /** What comes in during the next block, in order. */
  void input(const MidiEvent& event) {
    if (mInputs < static_cast<int>(mInput.size())) mInput[mInputs++] = event;
  }
  void process(int frames, double sampleRate, const Settings& settings, const Transport& transport, MidiSink& out);
  /** Ends every note and forgets the keys, now. */
  void release(MidiSink& out, int offset = 0);
  /** The same with the next block, from any thread. */
  void letGo() { mLetGo = true; }

  // For the editor
  /** Where in the pattern it is, in ticks from its first bar. Below 0 when it is not running. */
  double playhead() const { return mPlayhead; }
  /** The pitch that a row plays now, or -1. */
  int pitchOfRow(int row) const { return mRowPitch[row]; }
  /** How many notes the chord has. */
  int chordSize() const { return mChordSize; }

private:
  struct Key {
    int pitch, velocity;
    /** Pressed, and not only held by the pedal or by Hold. */
    bool down;
  };
  struct Sounding {
    int pitch, channel;
    /** The key it comes from. */
    int key;
    int64_t start;
    double end;
  };

  void take(const MidiEvent& event, int offset);
  void keyDown(int pitch, int velocity, int offset);
  void keyUp(int pitch);
  void forgetReleased();
  /** Forgets the keys that nothing holds any more, and ends their notes. */
  void dropKeys(int offset);
  bool keptWithoutKey() const { return mSettings.hold || mPedal; }
  bool anyDown() const;
  void chordChanged();

  void startClock(int offset);
  /** The sample of this block at which a time has come. */
  int sampleOf(double tick) const;
  /** The first tick from mNextTick on at which notes of the pattern begin, or -1. */
  int64_t nextStart() const;
  int64_t patternTicks() const { return static_cast<int64_t>(mSettings.bars) * mSettings.meter.barTicks(); }
  void play(int64_t tick, int offset);
  void play(const PatternNote& note, int64_t tick, int offset);
  /** The key and the pitch of a row. False if it has none. */
  bool resolve(int row, Key& key, int& pitch) const;

  void send(int offset, int status, int channel, int data1, int data2);
  void endSounding(int index, int offset);
  void endAll(int offset);

  Pattern mPattern;
  Settings mSettings;
  MidiSink* mOut = nullptr;
  std::array<MidiEvent, 1024> mInput;
  int mInputs = 0;

  /** In the order they were pressed, and in the order of the rows. */
  std::array<Key, 128> mKeys{}, mChord{};
  int mKeyCount = 0;
  bool mPedal = false;
  std::array<Sounding, 128> mSounding{};
  int mSoundingCount = 0;

  bool mRunning = false, mInSong = false;
  bool mHostPlays = false;
  /** The time at the first sample of this block, and what one sample adds, in ticks. */
  double mBase = 0, mPerSample = 0;
  /** Where the host should be when the next block begins. */
  double mExpected = 0;
  /** The first tick that hasn't been played yet. */
  int64_t mNextTick = 0;

  std::atomic<bool> mLetGo{false};
  std::atomic<double> mPlayhead{-1};
  std::array<std::atomic<int>, kRows> mRowPitch{-1, -1, -1, -1, -1, -1, -1, -1};
  std::atomic<int> mChordSize{0};
};

}  // namespace soarius
