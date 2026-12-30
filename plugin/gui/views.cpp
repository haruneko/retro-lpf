#include "gui/views.h"

#include <algorithm>
#include <cmath>

#include "vstgui/lib/cframe.h"
#include "vstgui/lib/events.h"

using namespace VSTGUI;

namespace rlpf::gui {

namespace color = layout::color;

namespace {

constexpr double kPi = 3.14159265358979323846;

enum class Align { Left, Center, Right };

ParamId idOf(int param) { return static_cast<ParamId>(param); }

std::string valueText(ParamId id, double normalized) {
    return plainToText(id, normalizedToPlain(id, normalized));
}

// 今の値が、このボタンの番号か。段の間の値でも、音の側と同じ番号になる。
bool isChosen(const layout::Push& i, double normalized) {
    return normalizedToPlain(idOf(i.param), normalized) == i.value;
}
PartState lampState(bool isLit) { return {isLit ? 1.0 : 0.0}; }

// mock.html の描画命令と同じ名前と引数の並び。
class Canvas {
public:
    explicit Canvas(CDrawContext& context) : c(context) { c.setDrawMode(kAntiAliasing | kNonIntegralMode); }

    void rect(double x, double y, double w, double h, layout::Color col) {
        c.setFillColor(convert(col));
        c.drawRect(CRect(CPoint(x, y), CPoint(w, h)), kDrawFilled);
    }
    void line(double x1, double y1, double x2, double y2, layout::Color col, double t) {
        // drawLine は奇数の太さのとき半画素ずらすので、同じ形の四角形を塗る。
        const double length = std::hypot(x2 - x1, y2 - y1);
        const double nx = -(y2 - y1) / length * t / 2, ny = (x2 - x1) / length * t / 2;
        c.setFillColor(convert(col));
        c.drawPolygon({{x1 + nx, y1 + ny}, {x2 + nx, y2 + ny}, {x2 - nx, y2 - ny}, {x1 - nx, y1 - ny}},
                      kDrawFilled);
    }
    void disc(double x, double y, double r, layout::Color col) {
        c.setFillColor(convert(col));
        c.drawEllipse(CRect(x - r, y - r, x + r, y + r), kDrawFilled);
    }
    double text(const std::string& s, double x, double y, double size, layout::Color col,
                Align align = Align::Left, bool isBold = false) {
        c.setFont(makeOwned<CFontDesc>(layout::kFont, size, isBold ? kBoldFace : kNormalFace));
        c.setFontColor(convert(col));
        const double w = c.getStringWidth(s.c_str());
        if (align == Align::Center) x -= w / 2;
        if (align == Align::Right) x -= w;
        c.drawString(s.c_str(), CPoint(x, y - .5));  // VSTGUI の Direct2D 側が 0.5 足すのを打ち消す
        return w;
    }

private:
    static CColor convert(layout::Color col) { return CColor(col.r, col.g, col.b); }

    CDrawContext& c;
};

}  // namespace

void drawBody(CDrawContext& context) {
    using namespace layout;
    Canvas c(context);
    c.rect(0, 0, kWidth, kHeight, color::body);
    c.rect(0, kLowerY, kWidth, kHeight - kLowerY, color::lower);
    c.rect(0, kLowerY - 1, kWidth, 1, color::bodyShade);
    c.rect(0, kLowerY, kWidth, 1, color::bodyLight);
    c.rect(0, 0, kWidth, 2, color::bodyLight);
    c.rect(0, kHeight - 2, kWidth, 2, color::bodyShade);
}

void drawTitle(CDrawContext& context, const layout::Title& i) {
    Canvas c(context);
    const double w = c.text(i.solid, i.x, i.y, i.size, color::print, Align::Left, true);
    const double w2 = c.text(i.striped, i.x + w, i.y, i.size, color::print, Align::Left, true);
    // 後半の文字は、本体の色の横線を重ねて縞にする。
    for (double y = i.y - i.size + 3; y < i.y + 7; y += 3) c.rect(i.x + w, y, w2 + 1, 1, color::body);
}

void drawLouver(CDrawContext& context, const layout::Louver& i) {
    Canvas c(context);
    for (int n = 0; n < i.lines; ++n) {
        c.rect(i.x, i.y + n * i.pitch, i.w, 2, color::groove);
        c.rect(i.x, i.y + n * i.pitch + 2, i.w, 1, color::bodyLight);
    }
}

void drawPanel(CDrawContext& context, const layout::Panel& i) {
    Canvas c(context);
    c.rect(i.x, i.y, i.w, i.h, color::panel);
    c.rect(i.x, i.y, i.w, 1, color::bodyShade);
    c.rect(i.x, i.y, 1, i.h, color::bodyShade);
    c.rect(i.x, i.y + i.h - 1, i.w, 1, color::bodyLight);
    c.rect(i.x + i.w - 1, i.y, 1, i.h, color::bodyLight);
    c.text(i.label, i.x + 10, i.y + 18, 12, color::print, Align::Left, true);
}

void drawKnob(CDrawContext& context, const layout::Knob& i, const PartState& state) {
    Canvas c(context);
    const double x = i.x + i.w / 2, y = i.y + i.h / 2, r = i.w / 2 - 8;
    const auto at = [](double v) { return kPi * (.75 + 1.5 * v); };
    for (int n = 0; n <= 10; ++n) {
        const double a = at(n / 10.0), dx = std::cos(a), dy = std::sin(a);
        c.line(x + dx * (r + 3), y + dy * (r + 3), x + dx * (r + 8), y + dy * (r + 8), color::print, 1);
    }
    c.disc(x, y, r, color::knobEdge);
    c.disc(x, y, r - 4, color::knob);
    const double a = at(state.normalized), dx = std::cos(a), dy = std::sin(a);
    c.line(x + dx * r * .3, y + dy * r * .3, x + dx * (r - 1), y + dy * (r - 1), color::pointer, 3);
    c.text(i.label, x, i.y + i.h + 15, 12, color::print, Align::Center);
    c.text(valueText(idOf(i.param), state.normalized), x, i.y + i.h + 30, 12, color::print, Align::Center,
           true);
}

// 1 つのパラメータに 3 つ並び、今の値と番号が合う 1 つだけが点く。
void drawPush(CDrawContext& context, const layout::Push& i, const PartState& state) {
    Canvas c(context);
    const bool on = state.normalized >= .5;
    const double d = on ? 1 : 0;
    c.rect(i.x - 2, i.y - 2, i.w + 4, i.h + 4, color::groove);
    c.rect(i.x, i.y, i.w, i.h, on ? color::buttonShade : color::buttonLight);
    c.rect(i.x + 1, i.y + 1 + d, i.w - 1 - d, i.h - 1 - d, on ? color::button : color::buttonShade);
    c.rect(i.x + 1, i.y + 1 + d, i.w - 2, i.h - 3, color::button);
    c.rect(i.x + i.w + 10, i.y + 8, 14, 8, color::slot);
    c.rect(i.x + i.w + 11, i.y + 9, 12, 6, on ? color::ledOn : color::ledOff);
    c.text(i.label, i.x + i.w + 34, i.y + 17, 12, on ? color::print : color::printSoft, Align::Left, on);
}

void drawHint(CDrawContext& context, const layout::Hint& i) {
    Canvas(context).text(i.text, i.x, i.y, i.size, color::print, Align::Center);
}

namespace {

void drawBackground(CDrawContext& context) {
    drawBody(context);
    for (const auto& i : layout::kTitle) drawTitle(context, i);
    for (const auto& i : layout::kLouver) drawLouver(context, i);
    for (const auto& i : layout::kPanel) drawPanel(context, i);
    for (const auto& i : layout::kHint) drawHint(context, i);
}

class BackgroundView final : public CView {
public:
    explicit BackgroundView(const CRect& area) : CView(area) { setMouseEnabled(false); }
    void draw(CDrawContext* context) override {
        drawBackground(*context);
        setDirty(false);
    }
};

}  // namespace

void drawAll(CDrawContext& context, const std::function<double(ParamId)>& normalized) {
    drawBackground(context);
    for (const auto& i : layout::kKnob) drawKnob(context, i, {normalized(idOf(i.param))});
    for (const auto& i : layout::kPush) {
        const ParamId id = idOf(i.param);
        drawPush(context, i, lampState(isChosen(i, normalized(id))));
    }
}

namespace {

// 1 px で動く量と、ホイール 1 刻みの量。mock.html と同じ。
constexpr double kDragStep = 1.0 / 200, kDragStepFine = 1.0 / 2000;
constexpr double kWheelStep = .02, kWheelStepFine = .002;

// 絵は目盛りやラベルの分だけ広いので、押せる範囲を部品の本体に絞る。
template <class Item>
CRect bodyOf(const Item& i) {
    return CRect(CPoint(i.x, i.y), CPoint(i.w, i.h));
}

// 開始・変更・終了が必ず 1 組になる、1 回きりの変更。
void changeOnce(CControl& control, double normalized) {
    control.beginEdit();
    control.setValueNormalized(static_cast<float>(normalized));
    control.valueChanged();
    control.endEdit();
    control.invalid();
}

}  // namespace

KnobView::KnobView(const CRect& area, IControlListener* listener, PartHost& host,
                   const layout::Knob& item)
    : CControl(area, listener, item.param), host_(host), item_(item), id_(idOf(item.param)) {
    setMouseableArea(bodyOf(item));
    setTransparency(true);
}

void KnobView::draw(CDrawContext* context) {
    drawKnob(*context, item_, {host_.valueOf(id_)});
    setDirty(false);
}

ChoiceView::ChoiceView(const CRect& area, IControlListener* listener, PartHost& host,
                       const layout::Push& item)
    : CControl(area, listener, item.param), host_(host), item_(item), id_(idOf(item.param)) {
    setMouseableArea(bodyOf(item));
    setTransparency(true);
}

bool ChoiceView::isLit() const { return isChosen(item_, host_.valueOf(id_)); }

void ChoiceView::draw(CDrawContext* context) {
    drawPush(*context, item_, lampState(isLit()));
    setDirty(false);
}

void KnobView::onMouseDownEvent(MouseDownEvent& event) {
    if (!event.buttonState.isLeft()) return;
    finishEdit();
    event.consumed = true;
    event.ignoreFollowUpMoveAndUpEvents(true);  // この後の動きは host から受ける
    if (event.clickCount == 2) {
        changeOnce(*this, plainToNormalized(id_, findParam(id_)->defaultPlain));
        return;
    }
    isDragging_ = true;
    lastY_ = event.mousePosition.y;
    position_ = getValueNormalized();
    beginEdit();
    host_.onGrab(*this);
}

void KnobView::dragTo(const CPoint& at, bool isFine) {
    moveBy((lastY_ - at.y) * (isFine ? kDragStepFine : kDragStep));
    lastY_ = at.y;
}

void KnobView::onMouseWheelEvent(MouseWheelEvent& event) {
    event.consumed = true;
    if (host_.ignoresWheel()) return;
    const double delta = event.deltaY != 0 ? event.deltaY : event.deltaX;
    if (isDragging_ || delta == 0) return;
    const int steps = findParam(id_)->stepCount;
    const bool isFine = event.modifiers.has(ModifierKey::Shift);
    const double step = steps > 0 ? 1.0 / steps : isFine ? kWheelStepFine : kWheelStep;
    const double now = getValueNormalized();
    // 段の途中まで溜めた位置は、外から値が変わったら捨てる。
    const double kept = plainToNormalized(id_, normalizedToPlain(id_, position_));
    if (std::fabs(kept - now) > 1e-6) position_ = now;
    onMouseWheelEditing(this);
    moveBy(delta * step);
}

void KnobView::onMouseEnterEvent(MouseEnterEvent&) { host_.showCursor(kCursorVSize); }
void KnobView::onMouseExitEvent(MouseExitEvent&) { host_.showCursor(kCursorDefault); }

void KnobView::moveBy(double delta) {
    position_ = std::clamp(position_ + delta, 0.0, 1.0);
    const float before = getValue();
    setValueNormalized(static_cast<float>(plainToNormalized(id_, normalizedToPlain(id_, position_))));
    if (getValue() == before) return;
    valueChanged();
    invalid();
}

void KnobView::finishEdit() {
    invalidMouseWheelEditTimer(this);
    if (!isDragging_) return;
    isDragging_ = false;
    endEdit();
}

void ChoiceView::onMouseDownEvent(MouseDownEvent& event) {
    if (!event.buttonState.isLeft()) return;
    if (!isLit()) changeOnce(*this, plainToNormalized(id_, item_.value));
    event.consumed = true;
    event.ignoreFollowUpMoveAndUpEvents(true);
}

void ChoiceView::onMouseEnterEvent(MouseEnterEvent&) { host_.showCursor(kCursorHand); }
void ChoiceView::onMouseExitEvent(MouseExitEvent&) { host_.showCursor(kCursorDefault); }

CView* createPart(const std::string& name, const CRect& area, IControlListener* listener,
                  PartHost& host, std::int32_t tag) {
    if (name == "background") return new BackgroundView(area);
    for (const auto& i : layout::kKnob)
        if (name == "knob" && i.param == tag) return new KnobView(area, listener, host, i);
    for (const auto& i : layout::kPush)
        if (name == "push." + std::to_string(i.value) && i.param == tag)
            return new ChoiceView(area, listener, host, i);
    return nullptr;
}

}  // namespace rlpf::gui
