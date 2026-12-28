#pragma once

#include <array>
#include <memory>

#include "../plugin/Soarius.h"
#include "Theme.h"

namespace soarius::ui {

/** What the window shows, and what was copied in it. */
struct View {
  int bar = 0;
  /** Turns to the bar that is playing. */
  bool follow = false;
  bool copied = false;
  Pattern clipboard;
};
using SharedView = std::shared_ptr<View>;

/** The bars of the pattern, small, one after the other. One of them is in the grid. */
class BarsControl final : public IControl {
public:
  BarsControl(const IRECT& bounds, Soarius& plugin, SharedView view);

  void Draw(IGraphics& g) override;
  void OnMouseDown(float x, float y, const IMouseMod& mod) override;
  bool IsDirty() override;

private:
  struct Shown {
    unsigned version = 0;
    int bars = 0, bar = 0, barTicks = 0, playhead = -1;
    bool operator==(const Shown& o) const {
      return version == o.version && bars == o.bars && bar == o.bar && barTicks == o.barTicks && playhead == o.playhead;
    }
  };
  IRECT tile(int bar) const { return mRECT.SubRectHorizontal(kMaxBars, bar).GetHPadded(-3); }

  Soarius& mPlugin;
  SharedView mView;
  Shown mShown;
  Pattern mPattern;
};

/**
 * One bar. A row for each note of the chord, the first at the bottom, and time from left to right.
 * Below it, how loud the notes are.
 */
class GridControl final : public IControl {
public:
  GridControl(const IRECT& bounds, Soarius& plugin, SharedView view);

  void Draw(IGraphics& g) override;
  void OnMouseDown(float x, float y, const IMouseMod& mod) override;
  void OnMouseDrag(float x, float y, float dX, float dY, const IMouseMod& mod) override;
  void OnMouseUp(float x, float y, const IMouseMod& mod) override;
  void OnMouseOver(float x, float y, const IMouseMod& mod) override;
  void OnMouseOut() override;
  bool IsDirty() override;

private:
  enum class Drag { None, Length, Move, Erase, Velocity };
  struct Shown {
    unsigned version = 0;
    int bar = 0, barTicks = 0, beatTicks = 0, grid = 0, playhead = -1;
    std::array<int, kRows> pitches{};
    bool operator==(const Shown& o) const {
      return version == o.version && bar == o.bar && barTicks == o.barTicks && beatTicks == o.beatTicks && grid == o.grid &&
             playhead == o.playhead && pitches == o.pitches;
    }
  };

  IRECT cells() const { return mRECT.GetReducedFromLeft(kLabels).GetReducedFromTop(kRuler).GetReducedFromBottom(kVelocities + kGap); }
  IRECT velocities() const { return mRECT.GetReducedFromLeft(kLabels).GetFromBottom(kVelocities); }
  float xOf(double tick) const { return cells().L + cells().W() * static_cast<float>(tick / mShown.barTicks); }
  int tickAt(float x) const;
  int rowAt(float y) const;
  IRECT boxOf(const PatternNote& note) const;
  /** The line of the grid at or before a time. */
  int lineBefore(int tick) const { return tick / mShown.grid * mShown.grid; }
  bool nearEnd(const PatternNote& note, float x) const;

  void change(Pattern pattern);
  void erase(float x, float y);
  void setVelocity(float x, float y);

  static constexpr float kLabels = 62, kRuler = 22, kVelocities = 74, kGap = 8;

  Soarius& mPlugin;
  SharedView mView;
  Shown mShown;
  Pattern mPattern;

  Drag mDrag = Drag::None;
  /** Whether this press has changed anything yet. */
  bool mChanged = false;
  /** The note being dragged, as it was, and the pattern without it. */
  PatternNote mNote;
  Pattern mOthers;
  int mGrabbed = 0;
  /** Where the line of velocities was drawn to. */
  float mLastX = 0, mLastY = 0;
  float mMouseX = -1, mMouseY = -1;
};

/** The colour of a row: warm for the first notes of the chord, cool for the last. */
IColor colorOf(int row);

}  // namespace soarius::ui
