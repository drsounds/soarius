#include "Grid.h"

#include <algorithm>
#include <cmath>

namespace soarius::ui {

namespace {

constexpr float kCorner = 5;
/** How near the end of a note it is the length that is dragged, in pixels. */
constexpr float kHandle = 9;

std::string noteName(int pitch) {
  static const char* const letters[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
  return letters[pitch % 12] + std::to_string(pitch / 12 - 1);
}

}  // namespace

IColor colorOf(int row) {
  return IColor::LinearInterpolateBetween(kPitchColor, kVolumeColor, static_cast<float>(row) / (kRows - 1));
}

// --- BarsControl ---

BarsControl::BarsControl(const IRECT& bounds, Soarius& plugin, SharedView view)
    : IControl(bounds), mPlugin(plugin), mView(std::move(view)) {
  SetTooltip("The bars of the pattern. Click one to edit it. + adds a bar that begins as a copy of the last, for you to vary.");
}

bool BarsControl::IsDirty() {
  Shown now;
  now.version = mPlugin.pattern().version();
  now.bars = readBars(mPlugin);
  mView->bar = std::min(mView->bar, now.bars - 1);
  now.barTicks = readMeter(mPlugin).barTicks();
  const double playhead = mPlugin.arpeggiator().playhead();
  const float tileWidth = tile(0).W();
  if (playhead >= 0) now.playhead = static_cast<int>(playhead / now.barTicks * tileWidth);
  now.bar = mView->bar;
  if (now.version != mShown.version) mPattern = mPlugin.pattern().get();
  const bool changed = !(now == mShown);
  mShown = now;
  return changed || IControl::IsDirty();
}

void BarsControl::Draw(IGraphics& g) {
  for (int bar = 0; bar < mShown.bars; bar++) {
    const IRECT box = tile(bar);
    const bool chosen = bar == mShown.bar;
    g.FillRoundRect(faded(kCream, chosen ? 0.16 : 0.06), box, kCorner);
    if (chosen) g.DrawRoundRect(kPitchColor, box.GetPadded(-0.5f), kCorner, nullptr, 1.5f);

    const IRECT inside = box.GetPadded(-6, -17, -6, -6);
    const auto xOf = [&](int tick) { return inside.L + inside.W() * std::min(1.f, static_cast<float>(tick) / mShown.barTicks); };
    for (const PatternNote& note : mPattern) {
      if (note.bar != bar || note.start >= mShown.barTicks) continue;
      const IRECT row = inside.SubRectVertical(kRows, kRows - 1 - note.row);
      const float left = xOf(note.start);
      g.FillRect(faded(colorOf(note.row), 0.9), IRECT(left, row.T, std::max(left + 1.5f, xOf(note.end()) - 0.5f), row.B - 0.5f));
    }
    g.DrawText(letters(13, faded(kCream, chosen ? 1 : 0.6), EAlign::Near, kSemiBold), std::to_string(bar + 1).c_str(),
               box.GetFromTop(18).GetPadded(-7, 0, 0, 0));
    const float played = mShown.playhead - bar * box.W();
    if (mShown.playhead >= 0 && played >= 0 && played < box.W())
      g.DrawLine(kCream, box.L + played, box.T + 2, box.L + played, box.B - 2, nullptr, 1.5f);
  }
  if (mShown.bars < kMaxBars) {
    const IRECT box = tile(mShown.bars);
    g.DrawRoundRect(faded(kCream, mMouseIsOver ? 0.4 : 0.2), box.GetPadded(-0.5f), kCorner);
    g.DrawText(letters(24, faded(kCream, mMouseIsOver ? 1 : 0.6), EAlign::Center), "+", box);
  }
}

void BarsControl::OnMouseDown(float x, float, const IMouseMod&) {
  const int bar = std::clamp(static_cast<int>((x - mRECT.L) / mRECT.W() * kMaxBars), 0, kMaxBars - 1);
  const int bars = readBars(mPlugin);
  if (bar < bars) {
    mView->bar = bar;
    mView->follow = false;
  } else if (bar == bars) {
    Pattern pattern = mPlugin.pattern().get();
    // One that was there before is still as it was.
    if (notesOfBar(pattern, bar).empty()) pasteBar(pattern, notesOfBar(pattern, bar - 1), bar);
    mPlugin.editBars(std::move(pattern), bars + 1);
    mView->bar = bar;
    mView->follow = false;
  }
  SetDirty(false);
}

// --- GridControl ---

GridControl::GridControl(const IRECT& bounds, Soarius& plugin, SharedView view)
    : IControl(bounds), mPlugin(plugin), mView(std::move(view)) {
  mDblAsSingleClick = true;
  SetTooltip(
      "Row 1 is the first note of the chord, row 2 the second, and so on. Click to add a note and drag to make it longer. Click a "
      "note to remove it, drag it to move it, drag its end to change its length. The bars below are velocities.");
}

bool GridControl::IsDirty() {
  Shown now;
  now.version = mPlugin.pattern().version();
  const Meter meter = readMeter(mPlugin);
  now.barTicks = meter.barTicks();
  now.beatTicks = meter.beatTicks();
  now.grid = readGrid(mPlugin);
  const double playhead = mPlugin.arpeggiator().playhead();
  if (playhead >= 0) {
    const int playing = static_cast<int>(playhead / now.barTicks);
    if (mView->follow && mDrag == Drag::None) mView->bar = std::min(playing, readBars(mPlugin) - 1);
    if (playing == mView->bar) now.playhead = static_cast<int>((playhead / now.barTicks - playing) * cells().W());
  }
  now.bar = mView->bar;
  for (int row = 0; row < kRows; row++) now.pitches[row] = mPlugin.arpeggiator().pitchOfRow(row);
  if (now.version != mShown.version) mPattern = mPlugin.pattern().get();
  const bool changed = !(now == mShown);
  mShown = now;
  return changed || IControl::IsDirty();
}

int GridControl::tickAt(float x) const {
  const IRECT area = cells();
  return std::clamp(static_cast<int>((x - area.L) / area.W() * mShown.barTicks), 0, mShown.barTicks - 1);
}

int GridControl::rowAt(float y) const {
  const IRECT area = cells();
  return std::clamp(kRows - 1 - static_cast<int>((y - area.T) / area.H() * kRows), 0, kRows - 1);
}

IRECT GridControl::boxOf(const PatternNote& note) const {
  const IRECT row = cells().SubRectVertical(kRows, kRows - 1 - note.row);
  return IRECT(xOf(note.start) + 1, row.T + 3, xOf(std::min(note.end(), mShown.barTicks)) - 1, row.B - 3);
}

bool GridControl::nearEnd(const PatternNote& note, float x) const {
  const IRECT box = boxOf(note);
  // Short notes have to leave room to be clicked.
  return x > box.R - std::min(kHandle, box.W() / 3);
}

void GridControl::Draw(IGraphics& g) {
  if (mShown.barTicks == 0) return;
  const IRECT area = cells(), low = velocities();
  g.FillRoundRect(faded(kNight, 0.55), area, kCorner);
  g.FillRoundRect(faded(kNight, 0.55), low, kCorner);

  // Every other beat is a little lighter
  for (int beat = 0; beat * mShown.beatTicks < mShown.barTicks; beat++) {
    const float left = xOf(beat * mShown.beatTicks), right = xOf((beat + 1) * mShown.beatTicks);
    if (beat % 2 == 0) {
      g.FillRect(faded(kCream, 0.035), IRECT(left, area.T, right, area.B));
      g.FillRect(faded(kCream, 0.035), IRECT(left, low.T, right, low.B));
    }
    g.DrawText(letters(14, faded(kCream, 0.6)), std::to_string(beat + 1).c_str(), IRECT(left + 3, mRECT.T, right, area.T));
  }
  for (int tick = 0; tick < mShown.barTicks; tick += mShown.grid)
    g.DrawLine(faded(kCream, 0.09), xOf(tick), area.T, xOf(tick), area.B);
  for (int tick = mShown.beatTicks; tick < mShown.barTicks; tick += mShown.beatTicks)
    g.DrawLine(faded(kCream, 0.25), xOf(tick), area.T, xOf(tick), area.B);
  for (int row = 1; row < kRows; row++) {
    const float y = area.T + area.H() * row / kRows;
    g.DrawLine(faded(kCream, 0.09), area.L, y, area.R, y);
  }

  // The rows' numbers, and what they play now
  for (int row = 0; row < kRows; row++) {
    const IRECT label = IRECT(mRECT.L, area.T, area.L - 6, area.B).SubRectVertical(kRows, kRows - 1 - row);
    const int pitch = mShown.pitches[row];
    g.DrawText(letters(19, faded(colorOf(row), pitch >= 0 ? 1 : 0.65), EAlign::Near, kSemiBold), std::to_string(row + 1).c_str(),
               label.GetPadded(-4, 0, 0, 0));
    if (pitch >= 0) g.DrawText(letters(16, kCream, EAlign::Far), noteName(pitch).c_str(), label);
  }
  g.DrawText(letters(13, faded(kCream, 0.6)), "VELOCITY", IRECT(mRECT.L + 4, low.T, low.L, low.B));

  // Where a click would put a note
  const bool inCells = mDrag == Drag::None && mMouseIsOver && area.Contains(mMouseX, mMouseY);
  const int hovered = inCells ? noteAt(mPattern, mShown.bar, rowAt(mMouseY), tickAt(mMouseX)) : -1;
  if (inCells && hovered < 0) {
    PatternNote ghost;
    ghost.row = rowAt(mMouseY);
    ghost.start = lineBefore(tickAt(mMouseX));
    ghost.length = mShown.grid;
    g.FillRoundRect(faded(colorOf(ghost.row), 0.18), boxOf(ghost), 4);
  }

  const double now = mShown.playhead >= 0 ? mShown.playhead / area.W() * mShown.barTicks : -1;
  for (size_t i = 0; i < mPattern.size(); i++) {
    const PatternNote& note = mPattern[i];
    if (note.bar != mShown.bar || note.start >= mShown.barTicks) continue;
    const IRECT box = boxOf(note);
    const bool sounds = now >= note.start && now < note.end() && mShown.pitches[note.row] >= 0;
    const IColor color = sounds ? kCream : colorOf(note.row);
    g.FillRoundRect(faded(color, 0.35 + 0.65 * note.velocity / 127), box, 4);
    if (static_cast<int>(i) == hovered) g.DrawRoundRect(kCream, box, 4);
    const float grip = box.R - 4;
    if (box.W() > 14) g.DrawLine(faded(kNight, 0.5), grip, box.T + 9, grip, box.B - 9, nullptr, 2);

    const float height = (low.H() - 6) * note.velocity / 127;
    // Notes that begin together stand beside each other.
    const float left = box.L + 3 + note.row * std::min(4.f, (xOf(mShown.grid) - xOf(0) - 6) / kRows);
    g.FillRoundRect(colorOf(note.row), IRECT(left, low.B - 3 - height, left + 3, low.B - 3), 1.5f);
    g.FillCircle(colorOf(note.row), left + 1.5f, low.B - 3 - height + 1, 3);
  }

  if (mShown.playhead >= 0) {
    const float x = area.L + mShown.playhead;
    g.DrawLine(kCream, x, area.T, x, low.B, nullptr, 1.5f);
  }
}

void GridControl::change(Pattern pattern) {
  if (pattern == mPattern) return;
  mPattern = pattern;
  mPlugin.editPattern(std::move(pattern), !mChanged);
  mChanged = true;
}

void GridControl::OnMouseDown(float x, float y, const IMouseMod& mod) {
  // A click may come before the first drawing.
  IsDirty();
  mChanged = false;
  mDrag = Drag::None;
  if (velocities().Contains(x, y)) {
    mDrag = Drag::Velocity;
    mLastX = x;
    mLastY = y;
    setVelocity(x, y);
  } else if (cells().Contains(x, y)) {
    const int tick = tickAt(x), row = rowAt(y), found = noteAt(mPattern, mShown.bar, row, tick);
    if (mod.R) {
      mDrag = Drag::Erase;
      erase(x, y);
    } else if (found >= 0) {
      mNote = mPattern[found];
      mOthers = mPattern;
      mOthers.erase(mOthers.begin() + found);
      mGrabbed = tick;
      mDrag = nearEnd(mNote, x) ? Drag::Length : Drag::Move;
    } else {
      mOthers = mPattern;
      mNote = PatternNote();
      mNote.bar = mShown.bar;
      mNote.row = row;
      mNote.start = lineBefore(tick);
      mNote.length = std::min(mShown.grid, mShown.barTicks - mNote.start);
      mDrag = Drag::Length;
      Pattern pattern = mOthers;
      place(pattern, mNote);
      change(std::move(pattern));
    }
  }
  SetDirty(false);
}

void GridControl::OnMouseDrag(float x, float y, float, float, const IMouseMod&) {
  mMouseX = x;
  mMouseY = y;
  if (mDrag == Drag::Velocity) setVelocity(x, y);
  if (mDrag == Drag::Erase) erase(x, y);
  if (mDrag == Drag::Length || mDrag == Drag::Move) {
    PatternNote note = mNote;
    const int tick = tickAt(x);
    if (mDrag == Drag::Length) {
      const int end = std::min(lineBefore(tick) + mShown.grid, mShown.barTicks);
      note.length = std::max(end - note.start, std::min(mShown.grid, mShown.barTicks - note.start));
    } else {
      const int steps = static_cast<int>(std::lround(static_cast<double>(tick - mGrabbed) / mShown.grid));
      note.start = std::clamp(note.start + steps * mShown.grid, 0, std::max(0, mShown.barTicks - mShown.grid));
      note.length = std::min(note.length, mShown.barTicks - note.start);
      note.row = rowAt(y);
      if (!mChanged && note == mNote) return;
    }
    Pattern pattern = mOthers;
    place(pattern, note);
    change(std::move(pattern));
  }
  SetDirty(false);
}

void GridControl::OnMouseUp(float, float, const IMouseMod&) {
  // Pressed without dragging it anywhere
  if (mDrag == Drag::Move && !mChanged) change(mOthers);
  mDrag = Drag::None;
  SetDirty(false);
}

void GridControl::OnMouseOver(float x, float y, const IMouseMod& mod) {
  IControl::OnMouseOver(x, y, mod);
  mMouseX = x;
  mMouseY = y;
  if (mShown.barTicks > 0) {
    const int found = cells().Contains(x, y) ? noteAt(mPattern, mShown.bar, rowAt(y), tickAt(x)) : -1;
    GetUI()->SetMouseCursor(found >= 0 && nearEnd(mPattern[found], x) ? ECursor::SIZEWE : ECursor::ARROW);
  }
  SetDirty(false);
}

void GridControl::OnMouseOut() {
  GetUI()->SetMouseCursor(ECursor::ARROW);
  IControl::OnMouseOut();
}

void GridControl::erase(float x, float y) {
  if (!cells().Contains(x, y)) return;
  const int found = noteAt(mPattern, mShown.bar, rowAt(y), tickAt(x));
  if (found < 0) return;
  Pattern pattern = mPattern;
  pattern.erase(pattern.begin() + found);
  change(std::move(pattern));
}

void GridControl::setVelocity(float x, float y) {
  // A quick mouse leaps over steps, which still get what lies on the line it drew.
  const IRECT low = velocities();
  const int here = tickAt(x), before = tickAt(mLastX);
  Pattern pattern = mPattern;
  for (PatternNote& note : pattern) {
    if (note.bar != mShown.bar || note.start >= mShown.barTicks) continue;
    const int step = lineBefore(note.start);
    if (step < lineBefore(std::min(here, before)) || step > lineBefore(std::max(here, before))) continue;
    const bool passed = step != lineBefore(here) && here != before;
    const float on = passed ? std::clamp((xOf(step + mShown.grid / 2) - mLastX) / (x - mLastX), 0.f, 1.f) : 1;
    const float height = (low.B - 3 - (mLastY + (y - mLastY) * on)) / (low.H() - 6);
    note.velocity = std::clamp(static_cast<int>(std::lround(height * 127)), 1, 127);
  }
  mLastX = x;
  mLastY = y;
  change(std::move(pattern));
}

}  // namespace soarius::ui
