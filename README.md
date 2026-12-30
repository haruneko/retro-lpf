# Retro-LPF

[English](#english)

つまみ数個で、すぐ使えるローパスフィルターの VST3 エフェクトです。
多機能なローパスフィルターがたくさんある中で、シンプルなものがほしくて作りました。

![Retro-LPF の画面](docs/images/screen.png)

**説明書: https://shurabap.channel/w/retro-lpf/**

このソフトウェアは As-Is で提供されるものです。不具合などがあったら言ってくれたら直すかもしれませんが、
Claude などの AI を買ってソースコードからお直しいただいた方が確実かと思われます。

AI に直してもらうときは、先に [docs/CONCEPT.md](docs/CONCEPT.md) と [docs/REQUIREMENTS.md](docs/REQUIREMENTS.md) を読ませてください。話が早いです。

## English

Retro-LPF is a free, open source (MIT) VST3 effect for 64-bit Windows: a simple low-pass filter with just three controls.

- **Install:** download the zip from [Releases](https://github.com/haruneko/retro-lpf/releases) and extract it, close your DAW, delete any older `Retro-LPF.vst3`, and copy the whole `Retro-LPF.vst3` folder to `C:\Program Files\Common Files\VST3\`.
- **Cutoff** (20 Hz to 40 kHz): removes the sound above this frequency. Above 20 kHz the filter gradually opens up completely.
- **Resonance** (0 to 100 %): boosts the sound around the cutoff. Above 10 kHz it gets weaker, and at 20 kHz it has no effect.
- **Slope:** -12, -18 or -24 dB. Press a button to choose one.
- **Watch your volume:** raising the Resonance makes sound at the cutoff frequency much louder, and even fairly quiet input can go over 0 dB, so turn the level down after the plug-in if needed. Near the maximum Resonance, the filter whistles at the cutoff frequency while sound is coming in (self-oscillation). When you use it that way, keep the volume low. The whistle is kept fairly quiet and fades out a few seconds after the input stops (it may keep going if faint noise, such as recording hiss, is still coming in), but the plug-in cannot limit what your amplifier or other plug-ins add. Loud, long, high-pitched tones can damage your ears and speakers.
- **Knobs:** drag or use the mouse wheel to change a value (hold Shift for fine adjustment), double-click to reset, right-click to type a value. Press Enter or click outside the box to apply it, or press Esc to cancel. The unit is optional, `1.5k` also works, and so do full-width characters.
- **Tested in:** ABILITY 6 only.

With the default settings the sound is almost unchanged.

The software is provided as-is. If you find a bug, tell me and I might fix it, but getting an AI such as Claude and having it fix the source code is probably the surer way.

## 動作環境

- 64bit の Windows
- VST3 に対応した 64bit の DAW(動作確認は ABILITY 6 のみです)

## 入れ方

1. [Releases](https://github.com/haruneko/retro-lpf/releases) から `Retro-LPF-<版>-win64.zip` を取って展開します。
2. DAW を終了し、中の `Retro-LPF.vst3` を**フォルダーごと** `C:\Program Files\Common Files\VST3\` へコピーします。
3. DAW を起動します。一覧に出ないときは、DAW でプラグインを再検索してください。

外すときは、コピーしたフォルダーを削除します。

## 使い方

挿した時は Cutoff が全開、Resonance が 0 で、音はほとんど変わりません。

| 部品 | 決めること | 範囲 |
|---|---|---|
| Cutoff | これより高い音を削る | 20 Hz 〜 40 kHz |
| Resonance | Cutoff の高さの音を持ち上げる | 0 〜 100 % |
| Slope | 削り方の急さ。ボタンを押して 1 つを選ぶ | -12 / -18 / -24 dB |

- Cutoff の 20 kHz から上は、全開にするための区間です。
- 10 kHz から上では、Resonance が弱まっていき、20 kHz で効かなくなります。
- Resonance は 75 % あたりでほぼ最大の効きになり、そこから上はあまり変わりません。

つまみ(Cutoff、Resonance)の操作です。

| 操作 | 動き |
|---|---|
| ドラッグ、ホイール | 値を変える。Shift を押しながらだと細かく動く |
| ダブルクリック | 初期値に戻す |
| 右クリック | 数値を入力する。Enter で確定、Esc で取り消し。欄の外を押しても確定 |

入力する数値の単位(`Hz`、`%`)は省略できます。`1.5k` のようにも書けます。全角のままでも入ります。

### 音量に気をつけてください

Resonance を上げると、Cutoff の高さに重なった音がとても大きくなります。元の音が小さめでも 0 dB を超えることがあるので、必要なら後ろで音量を下げてください。

Resonance を最大近くまで上げると、音が入っている間、Cutoff の高さでピーという音が鳴り続けます(自己発振)。**発振させる時は、音量を控えめにしてください。**

発振は小さめに抑え、音が止まれば数秒で消えるようにしてありますが、アンプやほかのプラグインで大きくした音は抑えられません。高い音を大きな音量で鳴らし続けると、耳やスピーカーを傷めるおそれがあります。

録音の雑音のような小さな音が残っていると、発振が消えないことがあります。

## ビルド

### 音の中核とテスト(Linux / WSL)

C++17 のコンパイラと CMake 3.25 以上が必要です。VST3 SDK は要りません。

```sh
cmake -S . -B build -DRLPF_SANITIZE=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

### プラグイン(WSL から)

Windows 側に Visual Studio 2022(C++ によるデスクトップ開発)が必要です。

```sh
tools/build-win.sh
```

SDK の取得、ビルド、中核と接続部のテスト、validator までを行い、最後にプラグインの場所を表示します。

### プラグイン(Windows の Git Bash から)

こちらも Visual Studio 2022(C++ によるデスクトップ開発)が必要です。同梱の CMake は PATH に入らないので、最初の行で通します(Community 版の標準の場所。別の版や場所なら読み替えてください)。

```sh
export PATH="$PATH:/c/Program Files/Microsoft Visual Studio/2022/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin"
tools/fetch-sdk.sh ../vst3sdk
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 \
  -DVST3_SDK_DIR="$(cygpath -m "$PWD/../vst3sdk")" -DCMAKE_DISABLE_FIND_PACKAGE_EXPAT=ON
cmake --build build --config Release --parallel --target Retro-LPF \
  rlpf_core_tests rlpf_plugin_tests validator
```

プラグインは `build/VST3/Release/Retro-LPF.vst3` にできます。

### 公開の手順

`CMakeLists.txt` の版を上げてコミットし、同じ版のタグ(例: 版が `0.1.0` なら `v0.1.0`)を push すると、GitHub Actions が zip を作って Releases に載せます。

## ライセンス

[MIT](LICENSE)。使っているライブラリのライセンスは [THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt) にあります。

VST は Steinberg Media Technologies GmbH の商標です。
