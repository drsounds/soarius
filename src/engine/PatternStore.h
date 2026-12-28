#pragma once

#include <atomic>
#include <mutex>

#include "Pattern.h"

namespace soarius {

/** The pattern, between the editor and the project on one side and the audio thread on the other. */
class PatternStore {
public:
  PatternStore() : mPattern(firstPattern()), mForAudio(mPattern) {}

  Pattern get() const {
    const std::lock_guard lock(mMutex);
    return mPattern;
  }
  /** Goes up with each change. */
  unsigned version() const { return mVersion; }

  /**
   * A change by the user. The first of a gesture is where undo goes back to, with the number of bars
   * there was.
   */
  void edit(Pattern pattern, int barsBefore, bool first = true) {
    const std::lock_guard lock(mMutex);
    if (first) {
      mUndo.push_back({mPattern, barsBefore});
      if (mUndo.size() > kUndoSteps) mUndo.erase(mUndo.begin());
    }
    change(std::move(pattern));
  }
  /** Another project's pattern: there is nothing to go back to. */
  void load(Pattern pattern) {
    const std::lock_guard lock(mMutex);
    mUndo.clear();
    change(std::move(pattern));
  }
  bool canUndo() const {
    const std::lock_guard lock(mMutex);
    return !mUndo.empty();
  }
  /** Returns the number of bars to go back to, or 0 if there was nothing to undo. */
  int undo() {
    const std::lock_guard lock(mMutex);
    if (mUndo.empty()) return 0;
    Step before = std::move(mUndo.back());
    mUndo.pop_back();
    change(std::move(before.pattern));
    return before.bars;
  }

  /** For the audio thread: never waits, allocates or frees. True if `out` is new. */
  bool tryTake(Pattern& out) {
    if (!mFresh) return false;
    const std::unique_lock lock(mMutex, std::try_to_lock);
    if (!lock) return false;
    // The old one is freed by the next change, on the thread that makes it.
    out.swap(mForAudio);
    mFresh = false;
    return true;
  }

private:
  static constexpr size_t kUndoSteps = 100;
  struct Step {
    Pattern pattern;
    int bars;
  };

  void change(Pattern pattern) {
    mPattern = std::move(pattern);
    mForAudio = mPattern;
    mFresh = true;
    mVersion++;
  }

  mutable std::mutex mMutex;
  Pattern mPattern, mForAudio;
  std::vector<Step> mUndo;
  std::atomic<unsigned> mVersion{1};
  std::atomic<bool> mFresh{true};
};

}  // namespace soarius
