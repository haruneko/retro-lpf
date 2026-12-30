#pragma once

#include <cstdint>
#include <functional>
#include <string>

#include "gui/layout_generated.h"
#include "rlpf/params.h"
#include "vstgui/lib/cdrawcontext.h"
#include "vstgui/lib/controls/ccontrol.h"

namespace rlpf::gui {

// ---- 絵。ui/mock.html の同じ名前の関数と 1 対 1 で合わせる(DESIGN §6.2)。

struct PartState {
    double normalized = 0.0;  // ボタンでは、点いていれば 1、いなければ 0
};

void drawBody(VSTGUI::CDrawContext& context);
void drawTitle(VSTGUI::CDrawContext& context, const layout::Title& i);
void drawLouver(VSTGUI::CDrawContext& context, const layout::Louver& i);
void drawPanel(VSTGUI::CDrawContext& context, const layout::Panel& i);
void drawKnob(VSTGUI::CDrawContext& context, const layout::Knob& i, const PartState& state);
void drawPush(VSTGUI::CDrawContext& context, const layout::Push& i, const PartState& state);
void drawHint(VSTGUI::CDrawContext& context, const layout::Hint& i);

// 1 枚に全部描く。normalized は ID から正規化値を返す。
void drawAll(VSTGUI::CDrawContext& context, const std::function<double(ParamId)>& normalized);

// ---- 部品

class KnobView;

// 部品だけではできないことを頼む相手。Editor がこれになる。
class PartHost {
public:
    virtual ~PartHost() = default;
    // 今の正規化値。CControl の値は float なので、表示が DAW と食い違うことがある。
    virtual double valueOf(ParamId id) const = 0;
    // 数値の入力欄が開いている間は、ホイールを効かせない。
    virtual bool ignoresWheel() const = 0;
    // つまみが掴まれた。この後の動きと離れは host が受け、dragTo と finishEdit で伝える。
    virtual void onGrab(KnobView& knob) = 0;
    // マウスの下にあるもののカーソル。掴んでいる間は、離すまで見た目を変えない。
    virtual void showCursor(VSTGUI::CCursorType cursor) = 0;
};

// 縦ドラッグ、ホイール、ダブルクリックで動かす。
class KnobView final : public VSTGUI::CControl, private VSTGUI::CMouseWheelEditingSupport {
public:
    KnobView(const VSTGUI::CRect& area, VSTGUI::IControlListener* listener, PartHost& host,
             const layout::Knob& item);

    ParamId id() const { return id_; }
    void dragTo(const VSTGUI::CPoint& at, bool isFine);
    // ドラッグかホイールの操作が続いていれば、その場で終わりを伝える。
    void finishEdit();

    void draw(VSTGUI::CDrawContext* context) override;
    void onMouseDownEvent(VSTGUI::MouseDownEvent& event) override;
    void onMouseWheelEvent(VSTGUI::MouseWheelEvent& event) override;
    void onMouseEnterEvent(VSTGUI::MouseEnterEvent& event) override;
    void onMouseExitEvent(VSTGUI::MouseExitEvent& event) override;

    CLASS_METHODS_NOCOPY(KnobView, CControl)

private:
    void moveBy(double delta);

    PartHost& host_;
    const layout::Knob& item_;
    const ParamId id_;
    bool isDragging_ = false;
    double lastY_ = 0.0;
    double position_ = 0.0;  // 段に丸める前の位置。ゆっくり動かしても進むように持つ
};

// 押すと、パラメータを自分の番号にする。今の値が自分の番号ならランプが点く。
class ChoiceView final : public VSTGUI::CControl {
public:
    ChoiceView(const VSTGUI::CRect& area, VSTGUI::IControlListener* listener, PartHost& host,
               const layout::Push& item);

    void draw(VSTGUI::CDrawContext* context) override;
    void onMouseDownEvent(VSTGUI::MouseDownEvent& event) override;
    void onMouseEnterEvent(VSTGUI::MouseEnterEvent& event) override;
    void onMouseExitEvent(VSTGUI::MouseExitEvent& event) override;

    CLASS_METHODS_NOCOPY(ChoiceView, CControl)

private:
    bool isLit() const;

    PartHost& host_;
    const layout::Push& item_;
    const ParamId id_;
};

// uidesc の custom-view-name(background、knob、push.<番号>)から作る。
// 知らない名前や、配置に無いパラメータと番号なら nullptr。
VSTGUI::CView* createPart(const std::string& name, const VSTGUI::CRect& area,
                          VSTGUI::IControlListener* listener, PartHost& host, std::int32_t tag);

}  // namespace rlpf::gui
