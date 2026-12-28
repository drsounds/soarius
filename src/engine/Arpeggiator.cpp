#include "Arpeggiator.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace soarius {

namespace {

constexpr int kNoteOff = 0x80, kNoteOn = 0x90, kController = 0xB0;
constexpr int kSustainPedal = 64, kAllSoundOff = 120, kAllNotesOff = 123;

/** Hosts round their song position. A jump is more than that, in ticks. */
constexpr double kJump = 2;
/** After a jump, a note this close behind still plays, in ticks. */
constexpr double kSlack = 0.01;
/** Fingers never land at once. Without a song to keep up with, the first note waits for them. */
constexpr double kGatherSeconds = 0.02;

}  // namespace

// --- Time ---

int Arpeggiator::sampleOf(double tick) const {
  const double sample = std::ceil((tick - mBase) / mPerSample - 1e-3);
  return static_cast<int>(std::clamp(sample, 0.0, 1e9));
}

void Arpeggiator::startClock(int offset) {
  endAll(offset);
  mRunning = true;
  // The song itself is on time, so there a chord starts at once.
  const double gather = mHostPlays ? 0 : kGatherSeconds * mSettings.tempo / 60 * kTicksPerBeat;
  // `tempo` is the one in use here, see process().
  mBase = -offset * mPerSample - gather;
  mNextTick = 0;
}

int64_t Arpeggiator::nextStart() const {
  const int64_t length = patternTicks();
  const int bar = mSettings.meter.barTicks();
  int64_t best = -1;
  for (const PatternNote& note : mPattern) {
    if (note.bar >= mSettings.bars || note.start >= bar) continue;
    // The first time round that isn't over yet. Songs can begin before zero.
    int64_t wait = (static_cast<int64_t>(note.bar) * bar + note.start - mNextTick) % length;
    if (wait < 0) wait += length;
    if (best < 0 || wait < best) best = wait;
  }
  return best;
}

void Arpeggiator::process(int frames, double sampleRate, const Settings& settings, const Transport& transport, MidiSink& out) {
  mOut = &out;
  const bool holdEnded = mSettings.hold && !settings.hold;
  mSettings = settings;
  if (settings.hostTempo && transport.tempo > 0) mSettings.tempo = transport.tempo;
  mPerSample = mSettings.tempo / 60 * kTicksPerBeat / sampleRate;
  if (mLetGo.exchange(false)) release(out);

  const bool songStopped = mHostPlays && !transport.playing;
  mHostPlays = transport.playing;
  if (songStopped) {
    // Held chords stop with the song. Keys that are still down go on.
    forgetReleased();
    dropKeys(0);
  } else if (holdEnded) {
    dropKeys(0);
  }
  chordChanged();

  const bool inSong = settings.followSong && transport.playing;
  if (inSong) {
    const double position = transport.position * kTicksPerBeat;
    // The song is at the host's tempo, whatever the setting says.
    mPerSample = std::max(1.0, transport.tempo) / 60 * kTicksPerBeat / sampleRate;
    if (!mInSong || std::abs(position - mExpected) > kJump) {
      endAll(0);
      mNextTick = static_cast<int64_t>(std::ceil(position - kSlack));
    }
    mBase = position;
    mRunning = true;
  } else if (mInSong) {
    endAll(0);
    mRunning = false;
    if (mKeyCount > 0) startClock(0);
  }
  mInSong = inSong;

  int next = 0;
  for (int t = 0; t < frames;) {
    // Keys first: a chord that comes on the beat is played on it.
    while (next < mInputs && mInput[next].offset <= t) take(mInput[next++], t);

    int until = next < mInputs ? std::min(frames, mInput[next].offset) : frames;
    if (mRunning) {
      for (int i = mSoundingCount - 1; i >= 0; i--) {
        const int end = sampleOf(mSounding[i].end);
        if (end <= t) endSounding(i, t);
        else until = std::min(until, end);
      }
      for (int64_t wait; (wait = nextStart()) >= 0;) {
        const int64_t tick = mNextTick + wait;
        const int start = sampleOf(static_cast<double>(tick));
        if (start > t) {
          until = std::min(until, start);
          break;
        }
        play(tick, t);
        mNextTick = tick + 1;
      }
      // What has just begun may also end within the block.
      for (int i = 0; i < mSoundingCount; i++) until = std::min(until, sampleOf(mSounding[i].end));
    }
    t = std::max(t + 1, until);
  }
  // Hosts may be careless with offsets. Nothing may be lost, least of all a key that goes up.
  while (next < mInputs) take(mInput[next++], std::max(0, frames - 1));
  mInputs = 0;

  if (mRunning) {
    // Times that passed without notes can't be played later, when notes are drawn there.
    const double last = mBase + (std::max(0, frames - 1) + 1e-3) * mPerSample;
    if (frames > 0) mNextTick = std::max(mNextTick, static_cast<int64_t>(std::floor(last)) + 1);
    mBase += frames * mPerSample;
    mExpected = mBase;
    const double length = static_cast<double>(patternTicks());
    mPlayhead = mBase < 0 ? 0 : std::fmod(mBase, length);
  } else {
    mPlayhead = -1;
  }
}

// --- What comes in ---

void Arpeggiator::take(const MidiEvent& e, int offset) {
  const int kind = e.status & 0xF0, channel = e.status & 0x0F;
  const bool system = kind == 0xF0;
  if (system || (mSettings.inputChannel >= 0 && channel != mSettings.inputChannel)) {
    mOut->send({offset, e.status, e.data1, e.data2});
    return;
  }
  if (kind == kNoteOn && e.data2 > 0) {
    keyDown(e.data1, e.data2, offset);
    return;
  }
  if (kind == kNoteOff || kind == kNoteOn) {
    const auto end = mKeys.begin() + mKeyCount;
    if (std::any_of(mKeys.begin(), end, [&](const Key& key) { return key.pitch == e.data1; })) {
      keyUp(e.data1);
      dropKeys(offset);
    } else {
      // It began before the plugin was listening, so whatever plays it is waiting for this.
      mOut->send({offset, e.status, e.data1, e.data2});
    }
    return;
  }
  if (kind == kController && e.data1 == kSustainPedal) {
    mPedal = e.data2 >= 64;
    dropKeys(offset);
    return;
  }
  if (kind == kController && (e.data1 == kAllNotesOff || e.data1 == kAllSoundOff)) release(*mOut, offset);
  // Wheels and knobs belong to the notes, so they go where those go.
  send(offset, kind, mSettings.outputChannel, e.data1, e.data2);
}

bool Arpeggiator::anyDown() const {
  return std::any_of(mKeys.begin(), mKeys.begin() + mKeyCount, [](const Key& key) { return key.down; });
}

void Arpeggiator::keyDown(int pitch, int velocity, int offset) {
  const bool newChord = !anyDown();
  // With Hold, the old chord stays until the first key of the next one.
  if (newChord && !mPedal) mKeyCount = 0;
  const auto end = mKeys.begin() + mKeyCount;
  const auto old = std::find_if(mKeys.begin(), end, [&](const Key& key) { return key.pitch == pitch; });
  if (old != end) *old = {pitch, velocity, true};
  else mKeys[mKeyCount++] = {pitch, velocity, true};
  dropKeys(offset);
  if (!mInSong && (!mRunning || (newChord && !mSettings.followSong))) startClock(offset);
}

void Arpeggiator::keyUp(int pitch) {
  for (int i = 0; i < mKeyCount; i++)
    if (mKeys[i].pitch == pitch) mKeys[i].down = false;
}

void Arpeggiator::forgetReleased() {
  const auto end = std::remove_if(mKeys.begin(), mKeys.begin() + mKeyCount, [](const Key& key) { return !key.down; });
  mKeyCount = static_cast<int>(end - mKeys.begin());
}

void Arpeggiator::dropKeys(int offset) {
  if (!keptWithoutKey()) forgetReleased();
  for (int i = mSoundingCount - 1; i >= 0; i--) {
    const auto end = mKeys.begin() + mKeyCount;
    const int from = mSounding[i].key;
    if (std::none_of(mKeys.begin(), end, [&](const Key& key) { return key.pitch == from; })) endSounding(i, offset);
  }
  if (mKeyCount == 0 && !mInSong) mRunning = false;
  chordChanged();
}

void Arpeggiator::chordChanged() {
  std::copy_n(mKeys.begin(), mKeyCount, mChord.begin());
  if (mSettings.order == Order::LowToHigh)
    std::sort(mChord.begin(), mChord.begin() + mKeyCount, [](const Key& a, const Key& b) { return a.pitch < b.pitch; });
  for (int row = 0; row < kRows; row++) {
    Key key;
    int pitch;
    mRowPitch[row] = resolve(row, key, pitch) ? pitch : -1;
  }
  mChordSize = mKeyCount;
}

void Arpeggiator::release(MidiSink& out, int offset) {
  mOut = &out;
  endAll(offset);
  mKeyCount = 0;
  mPedal = false;
  if (!mInSong) mRunning = false;
  chordChanged();
}

// --- What goes out ---

bool Arpeggiator::resolve(int row, Key& key, int& pitch) const {
  if (mKeyCount == 0) return false;
  if (row >= mKeyCount && mSettings.missing == Missing::Nothing) return false;
  key = mChord[row % mKeyCount];
  pitch = key.pitch + 12 * mSettings.octave;
  if (mSettings.missing == Missing::OctaveUp) pitch += 12 * (row / mKeyCount);
  return pitch >= 0 && pitch <= 127;
}

void Arpeggiator::play(int64_t tick, int offset) {
  const int64_t length = patternTicks();
  const int64_t place = (tick % length + length) % length;
  const int bar = mSettings.meter.barTicks();
  for (const PatternNote& note : mPattern)
    if (note.bar == place / bar && note.start == place % bar) play(note, tick, offset);
}

void Arpeggiator::play(const PatternNote& note, int64_t tick, int offset) {
  Key key;
  int pitch;
  if (!resolve(note.row, key, pitch)) return;
  const int length = std::min(note.length, mSettings.meter.barTicks() - note.start);
  const double end = static_cast<double>(tick) + std::max(1.0, length * mSettings.gate);

  for (int i = 0; i < mSoundingCount; i++) {
    Sounding& other = mSounding[i];
    if (other.pitch != pitch || other.channel != mSettings.outputChannel) continue;
    if (other.start == tick) {
      // Two rows with the same note.
      other.end = std::max(other.end, end);
      return;
    }
    endSounding(i, offset);
    break;
  }
  if (mSoundingCount == static_cast<int>(mSounding.size())) return;

  const double played = kPlainVelocity + (key.velocity - kPlainVelocity) * mSettings.keyVelocity;
  const int velocity = std::clamp(static_cast<int>(std::lround(played * note.velocity / kPlainVelocity)), 1, 127);
  send(offset, kNoteOn, mSettings.outputChannel, pitch, velocity);
  mSounding[mSoundingCount++] = {pitch, mSettings.outputChannel, key.pitch, tick, end};
}

void Arpeggiator::send(int offset, int status, int channel, int data1, int data2) {
  mOut->send({offset, static_cast<uint8_t>(status | channel), static_cast<uint8_t>(data1), static_cast<uint8_t>(data2)});
}

void Arpeggiator::endSounding(int index, int offset) {
  const Sounding note = mSounding[index];
  mSounding[index] = mSounding[--mSoundingCount];
  send(offset, kNoteOff, note.channel, note.pitch, 0);
}

void Arpeggiator::endAll(int offset) {
  while (mSoundingCount > 0) endSounding(mSoundingCount - 1, offset);
}

}  // namespace soarius
