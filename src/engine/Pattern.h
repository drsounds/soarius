#pragma once

#include <cstdint>
#include <vector>

namespace soarius {

/** Ticks to a quarter note. Every line of every grid is a whole number of them. */
constexpr int kTicksPerBeat = 96;
/** The rows of the grid: the first note of the chord, the second, and so on. */
constexpr int kRows = 8;
constexpr int kMaxBars = 8;
/** The velocity that plays a note as loud as its key was pressed. */
constexpr int kPlainVelocity = 100;

/** A time signature. */
struct Meter {
  int numerator = 4, denominator = 4;
  int beatTicks() const { return kTicksPerBeat * 4 / denominator; }
  int barTicks() const { return numerator * beatTicks(); }
};

/** One note in the grid. It says which note of the chord to play, not which pitch. */
struct PatternNote {
  int bar = 0;
  /** From the start of its bar, in ticks. */
  int start = 0;
  int length = 0;
  /** 0 is the first note of the chord. */
  int row = 0;
  /** 1..127 */
  int velocity = kPlainVelocity;

  int end() const { return start + length; }
  bool operator==(const PatternNote& o) const {
    return bar == o.bar && start == o.start && length == o.length && row == o.row && velocity == o.velocity;
  }
};

/**
 * What is drawn in the grid, in any order. Times are in ticks, so a finer or coarser grid leaves the
 * music as it is. Notes of a row never overlap.
 */
using Pattern = std::vector<PatternNote>;

bool isValid(const PatternNote& note);
/** The index of the note that sounds there, or -1. */
int noteAt(const Pattern& pattern, int bar, int row, int tick);
/** Adds a note. It cuts off a note that it begins in, and takes the place of those it covers. */
void place(Pattern& pattern, PatternNote note);
void clearBar(Pattern& pattern, int bar);
/** Takes a bar away. Those after it move up. */
void removeBar(Pattern& pattern, int bar);
/** Replaces the notes of `to` with those of `source`, which may come from any bar. */
void pasteBar(Pattern& pattern, const Pattern& source, int to);
Pattern notesOfBar(const Pattern& pattern, int bar);

/** The orders to begin with. */
enum class Fill { Up, Down, UpDown, DownUp, OutsideIn, Random, Chords, Count };
/** Fills a bar with one note, or chord, on every line of the grid. `rows` is how many rows to use. */
void fillBar(Pattern& pattern, int bar, Fill fill, int rows, int gridTicks, const Meter& meter, unsigned seed = 0);

/** What a new project begins with: two bars, up and then up and down. */
Pattern firstPattern();

}  // namespace soarius
