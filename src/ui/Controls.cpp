#include "Controls.h"

#include <algorithm>
#include <sstream>

#include "../plugin/Params.h"

namespace soarius::ui {

namespace {

constexpr float kCorner = 5;

void drawLabel(IGraphics& g, const IRECT& bounds, const std::string& label, bool hovered) {
  if (hovered) g.FillRoundRect(faded(kCream, 0.06), bounds, kCorner);
  g.DrawText(letters(15, faded(kCream, hovered ? 1 : 0.72)), label.c_str(), bounds.GetPadded(-8, 0, 0, 0));
}

void drawArrow(IGraphics& g, const IRECT& bounds) {
  const float x = bounds.R - 12, y = bounds.MH();
  g.FillTriangle(faded(kCream, 0.6), x - 4, y - 2, x + 4, y - 2, x, y + 3);
}

void drawChoice(IGraphics& g, const IRECT& bounds, const char* value) {
  g.FillRoundRect(faded(kCream, 0.09), bounds, kCorner);
  g.PathClipRegion(bounds.GetPadded(0, 0, -20, 0));
  g.DrawText(letters(16, kCream), value, bounds.GetPadded(-9, 0, -20, 0));
  g.PathClipRegion();
  drawArrow(g, bounds);
}

}  // namespace

std::vector<std::string> wrap(IGraphics& g, const std::string& text, const IText& style, float width) {
  std::vector<std::string> lines;
  std::istringstream words(text);
  std::string line, word;
  while (words >> word) {
    const std::string longer = line.empty() ? word : line + " " + word;
    IRECT measured;
    g.MeasureText(style, longer.c_str(), measured);
    if (measured.W() <= width || line.empty()) {
      line = longer;
      continue;
    }
    lines.push_back(line);
    line = word;
  }
  if (!line.empty()) lines.push_back(line);
  return lines;
}

// --- ButtonControl ---

ButtonControl::ButtonControl(const IRECT& bounds, std::function<Look()> look, std::function<void()> press)
    : IControl(bounds), mLook(std::move(look)), mPress(std::move(press)), mShown(mLook()) {}

void ButtonControl::Draw(IGraphics& g) {
  if (mShown.text.empty()) return;
  const IRECT box = mRECT.GetPadded(-1);
  if (mShown.lit) g.FillRoundRect(mMouseIsOver ? kGold : kPitchColor, box, kCorner);
  else g.FillRoundRect(faded(kCream, mMouseIsOver ? 0.2 : 0.1), box, kCorner);
  g.DrawText(letters(16, mShown.lit ? kNight : kCream, EAlign::Center, kSemiBold), mShown.text.c_str(), box);
}

void ButtonControl::OnMouseDown(float, float, const IMouseMod&) {
  if (!mShown.text.empty()) mPress();
  SetDirty(false);
}

bool ButtonControl::IsDirty() {
  Look look = mLook();
  const bool changed = look.text != mShown.text || look.lit != mShown.lit;
  mShown = std::move(look);
  return changed || IControl::IsDirty();
}

// --- MenuButton ---

MenuButton::MenuButton(const IRECT& bounds, std::string text, std::initializer_list<const char*> items,
                       std::function<void(int)> choose)
    : IControl(bounds), mText(std::move(text)), mChoose(std::move(choose)) {
  for (const char* item : items) mMenu.AddItem(item);
}

void MenuButton::Draw(IGraphics& g) {
  const IRECT box = mRECT.GetPadded(-1);
  g.FillRoundRect(faded(kCream, mMouseIsOver ? 0.2 : 0.1), box, kCorner);
  g.DrawText(letters(16, kCream, EAlign::Center, kSemiBold), mText.c_str(), box.GetPadded(0, 0, -14, 0));
  drawArrow(g, box);
}

void MenuButton::OnMouseDown(float, float, const IMouseMod&) {
  GetUI()->CreatePopupMenu(*this, mMenu, mRECT);
  SetDirty(false);
}

void MenuButton::OnPopupMenuSelection(IPopupMenu* menu, int) {
  if (menu && menu->GetChosenItemIdx() >= 0) mChoose(menu->GetChosenItemIdx());
  SetDirty(false);
}

// --- RowControl ---

RowControl::RowControl(const IRECT& bounds, int param) : IControl(bounds, param) {
  mDblAsSingleClick = true;
  // iPlug2 ignores PromptUserInput(), for menus and for typing, unless a control asks for it.
  DisablePrompt(false);
  mText = IText(16, kCream, kMedium, EAlign::Center, EVAlign::Middle, 0, kDusk, kCream);
}

RowControl::Kind RowControl::kind() const {
  switch (GetParam()->Type()) {
    case iplug::IParam::kTypeBool: return Kind::Switch;
    case iplug::IParam::kTypeEnum: return Kind::Choice;
    default: return Kind::Number;
  }
}

void RowControl::Draw(IGraphics& g) {
  const iplug::IParam* param = GetParam();
  drawLabel(g, mRECT, capitals(param->GetName()), mMouseIsOver);
  WDL_String value;
  param->GetDisplay(GetValue(), true, value);
  const IRECT box = valueBounds();
  switch (kind()) {
    case Kind::Choice: drawChoice(g, box, value.Get()); break;
    case Kind::Switch: {
      const bool on = GetValue() > 0.5;
      const IRECT track = box.GetFromRight(38).GetVPadded(-1);
      g.FillRoundRect(on ? kPitchColor : faded(kCream, 0.14), track, track.H() / 2);
      g.FillCircle(on ? kCream : faded(kCream, 0.6), on ? track.R - track.H() / 2 : track.L + track.H() / 2, track.MH(),
                   track.H() / 2 - 3);
      break;
    }
    case Kind::Number: {
      g.FillRoundRect(faded(kCream, 0.09), box, kCorner);
      // From zero, where zero is in the middle.
      const float zero = static_cast<float>(param->GetMin() < 0 ? param->ToNormalized(0) : 0);
      const float at = static_cast<float>(GetValue());
      const IRECT fill(box.L + box.W() * std::min(zero, at), box.T, box.L + box.W() * std::max(zero, at), box.B);
      if (fill.W() > 0.5f) g.FillRoundRect(faded(kPitchColor, mPressed ? 0.55 : 0.36), fill, std::min(kCorner, fill.W() / 2));
      if (const char* unit = param->GetLabel(); *unit) {
        value.Append(" ");
        value.Append(unit);
      }
      g.DrawText(letters(16, kCream, EAlign::Center), value.Get(), box);
      break;
    }
  }
}

void RowControl::OnMouseDown(float, float, const IMouseMod& mod) {
  mPressed = mMoved = false;
  if (mod.R) {
    SetValueToDefault();
    return;
  }
  switch (kind()) {
    case Kind::Switch: SetValueFromUserInput(GetValue() > 0.5 ? 0 : 1); break;
    case Kind::Choice: PromptUserInput(valueBounds()); break;
    case Kind::Number:
      mPressed = true;
      mDragged = GetValue();
      break;
  }
  SetDirty(false);
}

void RowControl::OnMouseDrag(float, float, float dX, float, const IMouseMod& mod) {
  if (!mPressed || (dX == 0 && !mMoved)) return;
  mMoved = true;
  mDragged = std::clamp(mDragged + dX / valueBounds().W() * (mod.S ? 0.1 : 1), 0.0, 1.0);
  const double value = GetParam()->ConstrainNormalized(mDragged);
  if (value != GetValue()) SetValue(value);
  SetDirty();
}

void RowControl::OnMouseUp(float, float, const IMouseMod&) {
  const bool clicked = mPressed && !mMoved;
  mPressed = false;
  if (clicked) PromptUserInput(valueBounds());
  SetDirty(false);
}

void RowControl::OnMouseWheel(float, float, const IMouseMod&, float d) {
  if (kind() != Kind::Number) return;
  const iplug::IParam* param = GetParam();
  const double value = param->FromNormalized(GetValue()) + (d > 0 ? 1 : -1) * param->GetStep();
  SetValueFromUserInput(param->ToNormalized(std::clamp(value, param->GetMin(), param->GetMax())));
}

// --- HelpControl ---

bool HelpControl::IsDirty() {
  const int over = GetUI()->GetMouseOver();
  const IControl* control = over >= 0 ? GetUI()->GetControl(over) : nullptr;
  const char* help = !control ? "" : control->GetParamIdx() >= 0 ? helpFor(control->GetParamIdx()) : control->GetTooltip();
  // What was read stays while the mouse crosses a gap.
  const bool changed = help && *help && mShown != help;
  if (changed) mShown = help;
  return changed || IControl::IsDirty();
}

void HelpControl::Draw(IGraphics& g) {
  const IText style = letters(14, faded(kCream, 0.7));
  float y = mRECT.T;
  for (const std::string& line : wrap(g, mShown, style, mRECT.W())) {
    g.DrawText(style, line.c_str(), IRECT(mRECT.L, y, mRECT.R, y + 16));
    y += 16;
  }
}

}  // namespace soarius::ui
