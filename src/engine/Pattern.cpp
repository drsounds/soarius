#include "Pattern.h"

#include <algorithm>
#include <random>

namespace soarius {

namespace {

/** The longest bar there is, 6/4 or 12/8. */
constexpr int kLongestBar = 6 * kTicksPerBeat;

int rowOf(Fill fill, int step, int rows) {
  const int turn = std::max(1, 2 * rows - 2);
  const int up = step % turn < rows ? step % turn : turn - step % turn;
  switch (fill) {
    case Fill::Down: return rows - 1 - step % rows;
    case Fill::UpDown: return up;
    case Fill::DownUp: return rows - 1 - up;
    case Fill::OutsideIn: {
      const int i = step % rows;
      return i % 2 == 0 ? i / 2 : rows - 1 - i / 2;
    }
    default: return step % rows;
  }
}

}  // namespace

bool isValid(const PatternNote& n) {
  return n.bar >= 0 && n.bar < kMaxBars && n.row >= 0 && n.row < kRows && n.start >= 0 && n.start < kLongestBar && n.length > 0 &&
         n.length <= kLongestBar && n.velocity >= 1 && n.velocity <= 127;
}

int noteAt(const Pattern& pattern, int bar, int row, int tick) {
  for (size_t i = 0; i < pattern.size(); i++) {
    const PatternNote& n = pattern[i];
    if (n.bar == bar && n.row == row && tick >= n.start && tick < n.end()) return static_cast<int>(i);
  }
  return -1;
}

void place(Pattern& pattern, PatternNote note) {
  pattern.erase(std::remove_if(pattern.begin(), pattern.end(),
                               [&](const PatternNote& n) {
                                 return n.bar == note.bar && n.row == note.row && n.start >= note.start && n.start < note.end();
                               }),
                pattern.end());
  for (PatternNote& n : pattern)
    if (n.bar == note.bar && n.row == note.row && n.start < note.start) n.length = std::min(n.length, note.start - n.start);
  pattern.push_back(note);
}

void clearBar(Pattern& pattern, int bar) {
  pattern.erase(std::remove_if(pattern.begin(), pattern.end(), [&](const PatternNote& n) { return n.bar == bar; }), pattern.end());
}

void removeBar(Pattern& pattern, int bar) {
  clearBar(pattern, bar);
  for (PatternNote& n : pattern)
    if (n.bar > bar) n.bar--;
}

Pattern notesOfBar(const Pattern& pattern, int bar) {
  Pattern out;
  std::copy_if(pattern.begin(), pattern.end(), std::back_inserter(out), [&](const PatternNote& n) { return n.bar == bar; });
  return out;
}

void pasteBar(Pattern& pattern, const Pattern& source, int to) {
  clearBar(pattern, to);
  for (PatternNote note : source) {
    note.bar = to;
    pattern.push_back(note);
  }
}

void fillBar(Pattern& pattern, int bar, Fill fill, int rows, int gridTicks, const Meter& meter, unsigned seed) {
  rows = std::clamp(rows, 1, kRows);
  clearBar(pattern, bar);
  std::minstd_rand random(seed + 1);
  int last = -1;
  for (int step = 0; step * gridTicks < meter.barTicks(); step++) {
    PatternNote note;
    note.bar = bar;
    note.start = step * gridTicks;
    note.length = std::min(gridTicks, meter.barTicks() - note.start);
    if (fill == Fill::Chords) {
      for (note.row = 0; note.row < rows; note.row++) pattern.push_back(note);
      continue;
    }
    if (fill == Fill::Random) {
      // Never the same note twice in a row.
      do note.row = static_cast<int>(random() % static_cast<unsigned>(rows));
      while (rows > 1 && note.row == last);
      last = note.row;
    } else {
      note.row = rowOf(fill, step, rows);
    }
    pattern.push_back(note);
  }
}

Pattern firstPattern() {
  Pattern pattern;
  fillBar(pattern, 0, Fill::Up, 4, kTicksPerBeat / 4, Meter());
  fillBar(pattern, 1, Fill::UpDown, 4, kTicksPerBeat / 4, Meter());
  return pattern;
}

}  // namespace soarius
