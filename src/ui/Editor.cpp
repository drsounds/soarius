#include "Editor.h"

#include <chrono>

#include "../plugin/Soarius.h"
#include "Controls.h"
#include "Grid.h"

namespace soarius {

using namespace ui;

namespace {

struct Section {
  const char* name;
  std::vector<int> params;
};

const std::vector<Section>& sections() {
  static const std::vector<Section> all = {
      {"PATTERN", {kMeter, kGrid, kBars, kStart}},
      {"NOTES", {kOrder, kMissing, kNoteLength, kOctave, kKeyVelocity, kHold}},
      {"MIDI", {kInputChannel, kOutputChannel}},
#ifdef APP_API
      {"TEMPO", {kTempo}},
#else
      {"TEMPO", {kHostTempo, kTempo}},
#endif
  };
  return all;
}

/** A row of the chord for each key that is down, or for four of them. */
int rowsToFill(const Soarius& plugin) {
  const int held = plugin.arpeggiator().chordSize();
  return held >= 2 ? std::min(held, kRows) : 4;
}

/** What can be done with the bar in the grid. */
void layOutTools(IGraphics& graphics, const IRECT& bounds, Soarius& plugin, const SharedView& view) {
  float x = bounds.L;
  const auto next = [&](float width) {
    const IRECT box(x, bounds.T, x + width, bounds.B);
    x += width + 6;
    return box;
  };
  const auto button = [&](const IRECT& box, const char* tooltip, std::function<ButtonControl::Look()> look, std::function<void()> press) {
    graphics.AttachControl(new ButtonControl(box, std::move(look), std::move(press)))->SetTooltip(tooltip);
  };
  const auto always = [](const char* text) { return [text] { return ButtonControl::Look{text}; }; };

  graphics
      .AttachControl(new MenuButton(next(110), "Fill bar", {"Up", "Down", "Up and down", "Down and up", "Outside in", "Random", "Whole chords"},
                                    [&plugin, view](int chosen) {
                                      Pattern pattern = plugin.pattern().get();
                                      const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
                                      fillBar(pattern, view->bar, static_cast<Fill>(chosen), rowsToFill(plugin), readGrid(plugin),
                                              readMeter(plugin), static_cast<unsigned>(now));
                                      plugin.editPattern(std::move(pattern));
                                    }))
      ->SetTooltip("Replaces the bar with a pattern to begin with: one note on every line of the grid, for as many keys as you hold.");
  button(next(80), "Copies the bar.", always("Copy"), [&plugin, view] {
    view->clipboard = notesOfBar(plugin.pattern().get(), view->bar);
    view->copied = true;
  });
  button(
      next(80), "Replaces the bar with the one that was copied.", [view] { return ButtonControl::Look{view->copied ? "Paste" : ""}; },
      [&plugin, view] {
        Pattern pattern = plugin.pattern().get();
        pasteBar(pattern, view->clipboard, view->bar);
        plugin.editPattern(std::move(pattern));
      });

  x = bounds.R - (80 + 80 + 100 + 140 + 3 * 6);
  button(next(80), "Takes back the last change to the pattern.",
         [&plugin] { return ButtonControl::Look{plugin.pattern().canUndo() ? "Undo" : ""}; }, [&plugin] { plugin.undo(); });
  button(next(80), "Removes every note of the bar.", always("Clear"), [&plugin, view] {
    Pattern pattern = plugin.pattern().get();
    clearBar(pattern, view->bar);
    plugin.editPattern(std::move(pattern));
  });
  button(
      next(100), "Takes the bar away. Those after it move up.",
      [&plugin] { return ButtonControl::Look{readBars(plugin) > 1 ? "Remove bar" : ""}; },
      [&plugin, view] {
        Pattern pattern = plugin.pattern().get();
        removeBar(pattern, view->bar);
        plugin.editBars(std::move(pattern), readBars(plugin) - 1);
      });
  button(
      next(140), "Shows the bar that is playing.", [view] { return ButtonControl::Look{"Follow playback", view->follow}; },
      [view] { view->follow = !view->follow; });
}

}  // namespace

void layOutEditor(IGraphics& graphics, Soarius& plugin) {
  IGraphics* g = &graphics;
  g->LoadFont(kMedium, FONT_MEDIUM_FN);
  g->LoadFont(kSemiBold, FONT_SEMIBOLD_FN);
  g->EnableMouseOver(true);
  g->AttachCornerResizer(EUIResizerMode::Scale, false, faded(kCream, 0.25), faded(kCream, 0.6), kPitchColor);
#ifdef APP_API
  // Without a MIDI keyboard, the computer's plays: A is C, W is C#, S is D and so on.
  g->SetQwertyMidiKeyHandlerFunc();
#endif

  const IRECT bounds = g->GetBounds();
  g->AttachPanelBackground(kNight);
  g->AttachControl(new ILambdaControl(
      bounds, [](ILambdaControl*, IGraphics& g, IRECT& r) { fillBands(g, r, {{kNight, 0}, {kViolet, 0.6f}, {kDusk, 1}}); },
      DEFAULT_ANIMATION_DURATION, false, false, iplug::kNoParameter, true));

  const IRECT inside = bounds.GetPadded(-16);
  const IRECT settings = inside.GetFromRight(270);
  const IRECT play = inside.GetReducedFromRight(270 + 16);
  const auto view = std::make_shared<View>();

  const IRECT header = play.GetFromTop(34);
  g->AttachControl(new ITextControl(header, "SOARIUS", letters(28, kCream, EAlign::Near, kSemiBold)));
  g->AttachControl(new ILambdaControl(header.GetFromRight(400), [&plugin](ILambdaControl*, IGraphics& g, IRECT& r) {
    const int keys = plugin.arpeggiator().chordSize();
    const std::string text = keys == 0 ? "Play a chord to begin" : keys == 1 ? "1 key" : std::to_string(keys) + " keys";
    g.DrawText(letters(16, faded(kCream, keys ? 1 : 0.6), EAlign::Far), text.c_str(), r);
  }, DEFAULT_ANIMATION_DURATION, true, true, iplug::kNoParameter, true));

  const IRECT strip(play.L, header.B + 8, play.R, header.B + 8 + 60);
  g->AttachControl(new BarsControl(strip, plugin, view));
  const IRECT tools = play.GetFromBottom(34);
  g->AttachControl(new GridControl(IRECT(play.L, strip.B + 6, play.R, tools.T - 10), plugin, view));
  layOutTools(*g, tools, plugin, view);

  g->AttachControl(new IPanelControl(settings, kPanel, false));
  const IRECT rows = settings.GetPadded(-10);
  float y = rows.T - 2;
  for (const Section& section : sections()) {
    g->AttachControl(new ITextControl(IRECT(rows.L + 8, y, rows.R, y + 22), section.name, letters(13, kGold, EAlign::Near, kSemiBold)));
    y += 22;
    for (int param : section.params) {
      g->AttachControl(new RowControl(IRECT(rows.L, y, rows.R, y + RowControl::kHeight), param));
      y += RowControl::kHeight + 1;
    }
    y += 5;
  }
  g->AttachControl(new HelpControl(IRECT(rows.L + 8, y + 2, rows.R - 8, rows.B)));
}

}  // namespace soarius
