Retro-LPF @VERSION@

つまみ数個で、すぐ使えるローパスフィルターの VST3 エフェクトです。
多機能なローパスフィルターがたくさんある中で、シンプルなものがほしくて作りました。


■ 動作環境

- 64bit の Windows
- VST3 に対応した 64bit の DAW


■ 入れ方

1. DAW を終了する。
2. 中の Retro-LPF.vst3 を「フォルダーごと」次の場所へコピーする。
     C:\Program Files\Common Files\VST3\
   管理者の許可を求められたら「続行」を選ぶ。
3. DAW を起動する。一覧に出ないときは、DAW でプラグインを再検索する。

新しい版に入れ替えるときは、古い Retro-LPF.vst3 フォルダーを
削除してからコピーしてください。


■ 外し方

DAW を終了し、次のフォルダーを削除する。
  C:\Program Files\Common Files\VST3\Retro-LPF.vst3


■ 使い方

- Cutoff: これより高い音を削る(20 Hz〜40 kHz)
  20 kHz から上は、全開にするための区間です。
- Resonance: Cutoff の高さの音を持ち上げる(0〜100 %)
  10 kHz から上では、Resonance が弱まっていき、20 kHz で効かなくなります。
- Slope: 削り方の急さ(-12、-18、-24 dB)。ボタンを押して 1 つを選ぶ

挿した時は Cutoff が全開、Resonance が 0 で、音はほとんど変わりません。

つまみ(Cutoff、Resonance)の操作です。

- ドラッグ、ホイール: 値を変える(Shift を押しながらだと細かく動く)
- ダブルクリック: 初期値に戻す
- 右クリック: 数値を入力する(Enter で確定、Esc で取り消し。欄の外を押しても確定)
  単位(Hz、%)は省略できます。1.5k のようにも書けます。全角のままでも入ります。


■ 音量に気をつけてください

Resonance を上げると、Cutoff の高さに重なった音がとても大きくなります。
元の音が小さめでも 0 dB を超えることがあるので、
必要なら後ろで音量を下げてください。

Resonance を最大近くまで上げると、音が入っている間、Cutoff の高さで
ピーという音が鳴り続けます(自己発振)。
発振させる時は、音量を控えめにしてください。

発振は小さめに抑え、音が止まれば数秒で消えるようにしてありますが、
アンプやほかのプラグインで大きくした音は抑えられません。
高い音を大きな音量で鳴らし続けると、耳やスピーカーを傷めるおそれがあります。

録音の雑音のような小さな音が残っていると、発振が消えないことがあります。


■ 不具合について

このソフトウェアは As-Is で提供されるものです。不具合などがあったら言ってくれたら直すかもしれませんが、
Claude などの AI を買ってソースコードからお直しいただいた方が確実かと思われます。


■ ライセンス

本体は MIT ライセンスです(LICENSE.txt)。
使っているライブラリのライセンスは THIRD-PARTY-NOTICES.txt にあります。

ソースコード: https://github.com/haruneko/retro-lpf

VST は Steinberg Media Technologies GmbH の商標です。


------------------------------------------------------------
English
------------------------------------------------------------

A simple low-pass filter (VST3 effect) with just three controls.

Requirements: 64-bit Windows and a 64-bit DAW that supports VST3.

Install:
1. Close your DAW.
2. Copy the whole Retro-LPF.vst3 folder to
     C:\Program Files\Common Files\VST3\
3. Start your DAW. If the plug-in is not listed, rescan your plug-ins.
To update, delete the old folder first. To uninstall, delete the folder.

Controls:
- Cutoff (20 Hz to 40 kHz): removes the sound above this frequency.
  Above 20 kHz the filter gradually opens up completely.
- Resonance (0 to 100 %): boosts the sound around the cutoff.
  Above 10 kHz it gets weaker, and at 20 kHz it has no effect.
- Slope: -12, -18 or -24 dB. Press a button to choose one.
With the default settings the sound is almost unchanged.

Knobs (Cutoff, Resonance):
- Drag or use the wheel to change a value (hold Shift for fine steps).
- Double-click to reset.
- Right-click to type a value. Enter or a click outside the box applies
  it, Esc cancels. The unit (Hz, %) is optional, 1.5k also works, and
  so do full-width characters.

Watch your volume: raising the Resonance makes sound at the cutoff
frequency much louder, and even fairly quiet input can go over 0 dB, so
turn the level down after the plug-in if needed.
Near the maximum Resonance, the filter whistles at the
cutoff frequency while sound is coming in (self-oscillation).
When you use it that way, keep the volume low. The whistle is kept
fairly quiet and fades out a few seconds after the input stops (it may
keep going if faint noise, such as recording hiss, is still coming in),
but the plug-in cannot limit what your amplifier or other plug-ins add.
Loud, long, high-pitched tones can damage your ears and speakers.

The software is provided as-is. If you find a bug, tell me and I might
fix it, but getting an AI such as Claude and having it fix the source
code is probably the surer way.

License: MIT (LICENSE.txt).
Third-party licenses: THIRD-PARTY-NOTICES.txt
Source code: https://github.com/haruneko/retro-lpf

VST is a trademark of Steinberg Media Technologies GmbH.
