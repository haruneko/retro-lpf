# 基本設計(第二版。設計の 3 面レビューを反映。段階 4〜8 と受け入れで直した所は §15)

上流は CONCEPT.md、REQUIREMENTS.md、DECISIONS.md。この文書はそれらを変えず、実装者が迷わない形に落とす。
判断の基準は CONCEPT の設計原理(音はなるべくよく、でも複雑にしない)。変えたほうがよいと考えた要求は §12 に提案として書いた。
第一版(commit 7d8a752)へのレビュー(docs/research/05_review_*.md)の指摘と、その採否は §14。実装で測って直した所は §15。

印の意味:
- 【確】 設計時の試作(§11.3)で数値を確かめた。レビュー側の独立した実装でも同じ値が出た物は「再現済み」と書く。
- 【見】 見込み。最初の実装で測り、合わなければこの文書の値を直す(テストを緩める前に、設計の誤りを疑う)。
- 【耳】 耳で決める値。`core/src/tuning.h` の 1 か所に集めてある(§3.7)。

お手本は 2 つ。どちらも同じ作者、同じ SDK、同じ作り方で、部品を写して名前を変える。
- **Retro-PC-Beeper**(以下 Beeper): 画面、数値入力、パラメータ表と `CoreParameter`、ビルド、CI、配布。
- **SimplePanner**(以下 SP): エフェクトとしての接続部(音声の入出力、オートメーションの直線、テスト用のホスト役)。

---

## 1. 構成

### 1.1 三つの層(Beeper と同じ)

| 層 | 役割 | 依存 |
|---|---|---|
| 中核 `rlpf_core` | 音のすべてと、パラメータ表 | C++17 標準ライブラリだけ。WSL の g++ と、Windows の MSVC でテストする |
| 接続部 `plugin/` | VST3 の呼び出しを中核の呼び出しに変える。音の計算をしない | VST3 SDK |
| 画面 `plugin/gui/` | 絵と操作。パラメータの読み書きだけ | VSTGUI |

### 1.2 ディレクトリ

```
CMakeLists.txt              RLPF_BUILD_PLUGIN(Windows で ON)、RLPF_SANITIZE。版は 0.1.0
core/
  include/rlpf/params.h     パラメータ表(§2)
  include/rlpf/engine.h     中核の公開インターフェース(§3.1)
  src/tuning.h              耳で決める定数(§3.7)
  src/coeffs.h .cpp         つまみの値 → 係数(§3.3)
  src/filter.h              飽和と 1 サンプルの計算(§3.4)。ヘッダーだけ
  src/halfband.h            2 倍の行き帰り(§3.5)。ヘッダーだけ
  src/params.cpp  src/engine.cpp
  tests/                    main.cpp spectrum.h signals.h timing.h alloc_counter.* test_*.cpp
plugin/
  ids.h                     プラグイン ID(今の値を引き継ぐ)
  plugin.h .cpp  process_block.h .cpp  state.h .cpp  factory.cpp
  gui/                      editor / views / value_entry / layout_generated.h(生成物)
  resource/                 editor.uidesc(生成物)、plugin.ico
  tests/                    main.cpp host.h test_plugin.cpp test_gui.cpp
ui/                         mock.html(絵の原本) gen_layout.py test_gen_layout.py
tools/                      sdk.lock fetch-sdk.sh build-win.sh
packaging/                  make-zip.sh version.sh test_packaging.sh README.txt
third_party/doctest/        Beeper から写す
.github/workflows/ci.yml
```

名前空間は `rlpf`、CMake のターゲットは `rlpf_core` `rlpf_core_tests` `rlpf_plugin` `rlpf_plugin_tests` `Retro-LPF`。

---

## 2. パラメータ

表は `core/include/rlpf/params.h` に 1 か所だけ持つ。宣言の形は Beeper の `rpb/params.h` とほぼ同じ(`ParamInfo` は `isSaved` を持たない。ほかに `paramTable`、`findParam`、`clampPlain`、`normalizedToPlain`、`plainToNormalized`、`plainToText`、`textToPlain`)。`kParamCount = 3`、`pitchBendToBipolar` と `intervalSyncQuarters` は無い。

```cpp
enum class ParamId : std::uint32_t { Cutoff = 100, Resonance = 101, Slope = 102 };
enum class Slope { Db12 = 0, Db18 = 1, Db24 = 2 };   // 番号がそのまま実値
```

| ID | 名前 | 実値の範囲 | 初期値 | 段階 | カーブ | 表示 |
|---|---|---|---|---|---|---|
| 100 | Cutoff | 20〜40000 Hz | 40000 | 連続 | 指数 `Hz = 20 × 2000^正規化値` | 下の表 |
| 101 | Resonance | 0〜100 % | 0 | 連続 | 直線 | `50.0 %` |
| 102 | Slope | 0 / 1 / 2 | 0 | 3 択(`stepCount` 2、`kIsList`) | — | `-12 dB` `-18 dB` `-24 dB` |

- 3 つとも `kCanAutomate`、状態に保存する。
- **公開後に変えない物**: プラグイン ID、上の ID・範囲・カーブ・段階、状態の形式(§4.4)。名前と表示の文字は変えられる。Slope の段数も変えられない(減らすと、正規化値の割り当てがずれて既存のオートメーションが別の Slope を指す)ので、**-24 dB を残すかは公開前に決める**。
- Cutoff の 20 kHz から上の 1 オクターブは「開ける区間」(§3.3)。つまみのどこを動かしても音が変わる(無反応の区間は無い)。表示は実値のまま出す。

Cutoff の表示(`plainToText`)。**段は、丸めた後の値で選ぶ**(999.7 → `1.00 kHz`。`1000 Hz` にしない):

| 実値 v | `withUnit = true` | `withUnit = false`(入力欄に最初に入れる文字。常に Hz) |
|---|---|---|
| v < 99.95 | `%.1f Hz`(`20.0 Hz`) | `%.1f`(`20.0`) |
| v < 999.5 | `%.0f Hz`(`632 Hz`) | `%.0f`(`632`) |
| v < 9995 | `%.2f kHz`(v/1000。`1.25 kHz`) | `%.0f`(整数の Hz。`1250`) |
| それ以上 | `%.1f kHz`(`12.5 kHz`) | `%.0f`(整数の Hz。`12500`) |

Resonance の `withUnit = false` は `50.0`。Slope は `withUnit` によらず同じ。

`textToPlain` は Beeper の DESIGN §4.6 の手順 2(全角を半角に、マイナスに見える文字を `-` に、空白を捨てる、小文字に)と手順 5(数の形。指数表記、コンマ、`inf`、`nan` は読まない)をそのまま使う。違う所だけ:
- Cutoff: 末尾の単位は `khz` か `k`(1000 倍)、`hz`(1 倍)、無し(Hz)。長い順に 1 回だけ外す。読めたら範囲に丸める。
- Resonance: 末尾の `%` を 1 回だけ外す。範囲に丸める。
- Slope: 末尾の `db` と先頭の `-` を 1 回ずつ外し、残りが `12` `18` `24` のどれかなら読める。ほかは読めない。

読み方の表(テストの元):

| パラメータ | 文字 | 値 |
|---|---|---|
| Cutoff | `1000`、`1k`、`1 kHz`、`１ｋＨｚ`、`1000hz`、`1.25 kHz`、`.5k` | 1000、1000、1000、1000、1000、1250、500 |
| Cutoff | `5`、`0`、`-3`、`99999`、`50k` | 20、20、20、40000、40000 |
| Cutoff | 空、`abc`、`k`、`1e3`、`1,000`、`1 khz x`、`1 %` | 読めない |
| Resonance | `50`、`50 %`、`５０％`、`12.34`、`-1`、`150` | 50、50、50、12.34、0、100 |
| Resonance | 空、`%`、`50 hz` | 読めない |
| Slope | `-12 dB`、`12`、`-18`、`24db`、`２４` | 0、0、1、2、2 |
| Slope | `6`、`-6 dB`、`13`、空 | 読めない |

表示 → 読み戻し → 表示が同じ文字になること(全パラメータ、端と中間、段の境目の 99.96 / 999.7 / 9996 Hz)もテストする。

---

## 3. 音の計算

### 3.1 中核の公開インターフェース

```cpp
// core/include/rlpf/engine.h
namespace rlpf {

class Engine {
public:
    static constexpr int kLatencySamples = 3;                 // §3.5
    // 入力が厳密に 0 になってから出力が厳密に 0 になるまでのサンプル数の上限。prepare の前でも呼べる。
    static int tailSamplesFor(double sampleRate) noexcept;    // ceil(sampleRate × tuning::kTailSec)

    Engine();  ~Engine();
    Engine(const Engine&) = delete;  Engine& operator=(const Engine&) = delete;

    // オーディオスレッド以外から呼ぶ。reset も済ませる。設定値は残す。
    // 有限で正の値でなければ 48000 とみなす。呼ぶ前の process は 48000 として動く。
    void prepare(double sampleRate);
    // フィルターと 2 倍の行き帰りの状態を 0 にし、動いている途中の値を目標に揃える。設定値は残す。
    // 次の process までに届いた setParam は、滑らかにせずすぐ効く。確保しない。
    void reset();

    // 以下はオーディオスレッドから呼ぶ。確保・ロック・例外なし。
    void setParam(ParamId id, double plain);  // clampPlain と同じ丸め。未知の ID は無視。次のサンプルから効く
    // 入力と出力は同じ場所でもよい。inL と inR が同じ場所でもよい。
    // 入力が nullptr のチャンネルは無音として扱う。outR が nullptr ならモノラル(左だけ処理)。
    // 渡された出力は必ず全部書く。
    void process(const float* inL, const float* inR, float* outL, float* outR, int numSamples);
    // 状態がすべて 0 で、入力が 0 のままなら出力が 0 だけになる状態か(§5 の 7)。
    bool isSilent() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;    // 確保はコンストラクターだけ
};

}
```

- サンプル位置は呼び出し順で表す。どう区切って `process` を呼んでも、同じ呼び出し列なら出力はビット単位で同じ。
- 計算は double、入出力は float。乱数、時計、処理モードを使わない。

### 3.2 信号の流れ

```
入力 → 壊れた値の手当て(§5 の 8)→ 2 倍に上げる → フィルター(2 回)→ 半分に下げる → 出力の手当て → 出力
```

- つまみの値は、ホストのサンプルごとに平滑化し(§3.6)、動いている間だけ係数を作り直す。左右は同じ係数、状態は別。
- 内部の計算倍率は常に 2 倍。ホストのサンプルレートで切り替えない。

### 3.3 つまみの値 → 係数(`coeffs`)

```cpp
// core/src/coeffs.h
namespace rlpf {
struct Coeffs { double G; double k; };   // G = g/(1+g)。k は帰還量
// Cutoff が高い所での Resonance の上限(1〜0)。
double resonanceLimitAt(double cutoffHz) noexcept;
// stages は 2 / 3 / 4。amount は効かせる Resonance の量 ρ(0〜1)。
Coeffs makeCoeffs(int stages, double cutoffHz, double amount, double internalRate) noexcept;
}
```

```
resonanceLimitAt(fc):
  t = clamp( log2(fc / kResFadeLoHz) / log2(kResFadeHiHz / kResFadeLoHz), 0, 1 )
  return 1 - t²(3 - 2t)

makeCoeffs(N, fc, ρ, fs):                       // fs は内部のレート(ホストの 2 倍)
  f  = min(fc, kOpenFromHz, kMaxRatio × fs)
  g0 = tan(π × f / fs)
  if fc > kOpenFromHz:                           // 開ける区間。1/g を直線で 1/kOpenG まで下げる
    x  = log2(fc / kOpenFromHz) / log2(40000 / kOpenFromHz)        // 0〜1
    g0 = 1 / ( (1 - x)/g0 + x/kOpenG )
  q = min(ρ / kOscStart, 1)
  θ = (π/2) × (1 - (1 - q)^kResCurve)            // 0 = 山なし、π/2 = 発振の境目
  N = 2:    k = 2 - 2cosθ                       A = 1
  N = 3,4:  k = ( sinθ / sin(θ + π/N) )^N       A = sin(π/N) / sin(θ + π/N)
  k = k × (1 + kOscOver × max(0, (ρ - kOscStart) / (1 - kOscStart)))
  g = g0 / A                                    // 必ず tan の後で A を割る
  return { g/(1+g), k }
```

Engine が渡す ρ は `min(Resonance のつまみ(0〜1), resonanceLimitAt(fc)) × (1 - kIdleCut × idleLevel)`(§3.6)。

- θ で結ぶので、どの Slope でも同じつまみ位置で山の高さと余韻がほぼそろう。小信号(-80 dBFS)、fc 1 kHz、Resonance 30 / 50 / 73 % で、低域に対する山は -12 / -18 / -24 dB の順に 3.9 / 3.1 / 3.1、16.0 / 14.8 / 14.9、40.8 / 39.6 / 39.7 dB【確】。約 75 % から上は境目のすぐ近くで、山の高さは飽和で決まり、つまみを回してもほとんど変わらない(利用者が聴いて選んだ形)。A で割るので、山と発振の高さがいつも fc に来る。
- 発振する k は N = 2 / 3 / 4 で 2 / 8 / 4。`ρ = kOscStart` がちょうど境目。
- **開ける区間**(20〜40 kHz): TPT の 1 極は g → ∞ でただの導線になる。20 kHz での g から `kOpenG = 32`(G = 0.97)まで、**1/g を直線で**下げる。高域の落ち(ほぼ 1/g の 2 乗に比例)が区間の端から端まで一様に減るので、無反応の区間ができない。-24 dB、Resonance 0、48 kHz で、つまみ 20 / 25 / 32 / 36 / 40 kHz の時の 20 kHz の落ちは -12.0 / -6.7 / -1.9 / -0.5 / -0.01 dB(96 kHz でもほぼ同じ)【確】。全開の特性は 44.1〜192 kHz、どの Slope でも 20 Hz〜20 kHz で -0.013 dB 以内【確】。
- **高い所での Resonance の上限**: 10 kHz から下がり始め、20 kHz で 0。掛け算ではなく上限(`min`)なので、中くらいの Resonance は上限に当たるまでそのまま効く(70 %、-18 dB、Cutoff の高さでの入力比は 10〜12 kHz で 30.1 dB のまま、13 kHz で 27.3 dB、14 kHz で 11.7 dB。16 kHz でほぼ無くなる【確】)。理由は §5 の 2 と、Cutoff 全開なら Resonance の位置によらず素通しにするため。

### 3.4 フィルター(`filter`)

```cpp
// core/src/filter.h(全部 inline)
namespace rlpf {
double saturate(double x) noexcept;        // |x| < 3: x(27 + x²)/(27 + 9x²)、ほかは ±1
double saturateSlope(double x) noexcept;   // |x| < 3: ((9 - x²)/(3(3 + x²)))²、ほかは 0(saturate の導関数)
struct Stages { double s[4] = {0, 0, 0, 0}; };
// 内部レートの 1 サンプル。stages = 2 / 3 / 4。出力は stages 段目の出力。
// newtonSteps は試験が精度を比べるための口。製品のコードは既定値だけを使う。
double tick(Stages& st, int stages, double x, const Coeffs& c, int newtonSteps = 2) noexcept;
}
```

同じ 1 極ローパスを N 個並べ、最後の段の出力を取り、帰還の取り方を N で変える。歪みは帰還の 1 か所だけ。

```
tick(st, N, x, {G, k}, n = 2):
  b = 1 - G;  L = kSatLevel;  c = kLowComp
  N = 2:                                         // 転置 Sallen-Key。帰還は +k·L·sat((y1 - y2)/L)
    a  = k·G·b
    c0 = G·b·x + b·b·s0 - b·s1
    d  = c0 / (1 - a)                            // 線形の解から始める
    n 回:  z = d/L;  d -= (d - a·L·sat(z) - c0) / (1 - a·sat'(z))
    u  = x + k·L·sat(d/L)
  N = 3, 4:                                      // ラダー。帰還は -k·L·sat((yN - c·x)/L)
    S  = Σ_{i<N} G^(N-1-i)·b·s[i]                // 例 N=3: G²b·s0 + G·b·s1 + b·s2
    a  = k·G^N
    c0 = G^N·x + S - c·x
    w  = c0 / (1 + a)
    n 回:  z = w/L;  w -= (w + a·L·sat(z) - c0) / (1 + a·sat'(z))
    u  = x - k·L·sat(w/L)
  y = u
  i = 0..N-1:  v = (y - s[i])·G;  y = v + s[i];  s[i] = y + v
  return y
```

- 境界: `k = 0` なら帰還の項が厳密に 0 で、完全に線形(Resonance 0 では歪まない)。N = 2 の分母 `1 - a` は `a = k·G·b ≤ 2.06 / 4` なので 0.48 以上。N = 3, 4 の分母は 1 以上。`sat` は単調で、正の側で上に凸なので、線形の解から始める Newton は解を飛び越えずに近づく(レビューで 3 つの Slope とも確認済み)。収束判定も予備の解法も置かない。
- **低域の補償は帰還の中**(`yN - c·x`)。Resonance を上げた時の低域は -12 dB で 0、-18 dB で最大 -5.0 dB、-24 dB で最大 -4.4 dB【確。再現済み】。
- **歪みは `k·L·sat(·/L)`**(飽和してから k を掛ける)。L は飽和の高さで、発振の音量(§5 の 1)と、大きい入力で山が頭打ちになる強さを決める。
- 低音の濁り(94 Hz の正弦、fc 1 kHz、2〜9 次の合計。Resonance 50〜94 % の最悪)【確】: 0 dBFS で -12 / -18 / -24 dB の順に -99 / -95 / -89 dB、-12 dBFS で -123 / -119 / -113 dB。Resonance 0 は -290 dB 以下。
- **直流**: 上下が非対称の大きい入力(ノコギリ波、幅の狭いパルス)では、帰還の飽和が小さな直流を作る。レビューの実測の最悪は、0 dBFS のノコギリ波、-12 dB、Resonance 70 % で -27 dBFS。-12 dBFS の入力なら -54 dBFS 以下。直流カットは入れない(§5 の理由 3)。

### 3.5 2 倍の行き帰り(`halfband`)

```cpp
// core/src/halfband.h(全部 inline)
namespace rlpf {
struct Halfband {
    void reset() noexcept;
    void up(double in, double& out0, double& out1) noexcept;   // 1 サンプル → 2 サンプル(out0 が先)
    double down(double in0, double in1) noexcept;              // 2 サンプル(in0 が先)→ 1 サンプル
private:
    double x_[8] = {}, y_[8] = {};
};
}
```

HIIR(Laurent de Soras、WTFPL)の 8 係数のポリフェーズ IIR。係数:

```
0.044076093956155402, 0.16209555156378622, 0.32057678606990592, 0.48526821501990786,
0.63402005787429128,  0.75902855561016014, 0.86299283427175177, 0.9547836337311687
```

```
ap(i, v):  t = (v - y_[i])·C[i] + x_[i];  x_[i] = v;  y_[i] = t;  return t
up(in):    a = b = in;      i = 0,2,4,6:  a = ap(i, a);  b = ap(i+1, b);   out0 = a;  out1 = b
down(i0,i1): a = i1; b = i0; i = 0,2,4,6:  a = ap(i, a);  b = ap(i+1, b);   return 0.5·(a + b)
```

- 上げ用と下げ用で `Halfband` を 1 つずつ、チャンネルごとに持つ。
- 往復の遅れは 1 kHz で 2.96 サンプル【確】。`kLatencySamples = 3` を申告する。高い音ほど少し余分に遅れる(直線位相ではない)。
- 位相が回るので、Resonance 0 で全開でも、波形の山は入力と同じにならない(§5 の 5)。

### 3.6 Engine の 1 サンプル

状態(`Impl`): サンプルレート、目標値(Cutoff の log2、Resonance 0〜1、Slope)、平滑の 2 段 × 3(Cutoff、Resonance、Resonance の上限)、今の段数 `cur` と前の段数 `old`、混ぜる位置 `fade`(0〜1)、チャンネルごとの `Stages` 2 つ(今用と前用)と `Halfband` 2 つ、数え 2 つ(`idleCount`、`zeroCount`)、絞り `idleLevel`、`silent`、今の ρ。

```
process の頭: FTZ/DAZ を立て、終わりで戻す(§5 の 8)

ホストの 1 サンプルごとに:
 1. 入力を読む。有限でないか |x| > kHardLimit のサンプルは 0 にする。
    全チャンネルが |x| ≤ kIdleThreshold なら idleCount += 1。そうでなければ idleCount = 0、idleLevel = 0(すぐ戻す)
    全チャンネルが厳密に 0 なら zeroCount += 1。そうでなければ zeroCount = 0、silent = false
 2. silent なら: 出力に 0 を書いて次のサンプルへ
 3. 平滑: a = 1 - exp(-1 / (kSmoothMs/1000 × fs))。Resonance だけは kResSmoothMs
      p1 += a(目標 - p1);  p2 += a(p1 - p2)      // Cutoff は log2(Hz)、Resonance は 0〜1、Resonance の上限は resonanceLimitAt(目標の Cutoff) で
    |目標 - p2| が 1e-9 未満になったら p1 = p2 = 目標(止まった後は係数を作り直さない)
 4. Slope: fade ≥ 1 かつ 目標の段数 ≠ cur なら
      old = cur;  cur = 目標;  fade = 0;  前用の Stages ← 今用の Stages
      今用の Stages を 0 に(写さない)
    fade < 1 なら fade = min(1, fade + 1 / (kSlopeFadeMs/1000 × fs));  m = fade²(3 - 2·fade)
 5. 無音の時の絞り: idleCount > kIdleHoldSec × fs なら
      idleLevel += (1 - exp(-1 / (kIdleFadeMs/1000 × fs))) × (1 - idleLevel)
 6. fc = 2^p2(Cutoff)
    ρ = min(p2(Resonance), p2(上限)) × (1 - kIdleCut × idleLevel)
    係数 = makeCoeffs(cur, fc, ρ, 2·fs)。混ぜている間は old の係数も作る
    (3〜5 のどれも動いていなければ、前のサンプルの係数を使う)
 7. チャンネルごとに: up → 2 つの内部サンプルそれぞれで
      y = tick(今用, cur, x, 係数)
      混ぜている間: y = m·y + (1 - m)·tick(前用, old, x, old の係数)
    → down
 8. 出力: 有限でなければ 0 を書き、このブロックの終わりで reset と同じ事をする。±kHardLimit に丸める
 9. zeroCount ≥ kTailSec × fs になったら: 全部の状態(Stages、Halfband、idleLevel)を厳密に 0 にし、つまみを目標に揃え、silent = true

setParam: 目標値を変える。silent なら、つまみを目標に揃える(すぐ効く)
つまみを揃える = 平滑の値を目標に、cur = old = 目標の段数、fade = 1
```

- **無音の判定は 2 つ**。`kIdleThreshold`(-80 dBFS)以下が 1 秒続くと Resonance を緩める(手順 5)。処理を休むのは、入力が**厳密に 0** のまま 4 秒たった時だけ(手順 9)。ディザーのような小さい入力は、緩めるだけで、消さずに通し続ける。
- 入力が戻ったら `idleLevel` をすぐ 0 に戻す。休符明けの頭 20 ms の大きさは、緩めなかった時と 0.1 dB 以内で同じ。4 kHz より上に出る雑音は、30 Hz の発振が残っている所へ戻した最悪で -108 dBFS【確】。
- 混ぜている最中に Slope がまた変わったら、終わるまで待ってから次へ進む(手順 4 の条件がそれ)。
- **Slope の切り替えでは状態を写さず、新しい側を 0 から始めて 60 ms かけて混ぜる。** 写すと段の途中の大きな振幅が出口に出て、切り替えるたびに膨らむ(§5 の理由 1)。0 から始めても、60 ms あれば低い Cutoff の音もほぼ落ち着いてから入れ替わる(§11.4)。
- **Resonance の上限も滑らかにする。** 上限は 10〜20 kHz の間だけで 1 から 0 に変わるので、Cutoff が全開から飛ぶとそこを約 0.3 ms で通り過ぎる。そのまま掛けると、-18 / -24 dB の低音の音量(Resonance で 3〜5 dB 下がる)が段になり、プチッという(E11 の c)。
- つまみが「すぐ効く」のは `silent` の間だけ。`reset()` の直後も、休んでいる間も同じ扱いになる(状態が 0 なので、揃えても音は途切れない)。
- `reset()` の直後は `cur = old = 目標`、`fade = 1`、平滑は目標値、`idleLevel = 0`、数えは 0、`silent = true`(状態が 0 なので)。
- `isSilent()` は `silent` を返す。

### 3.7 耳で決める定数(`core/src/tuning.h`)

実装のほかの場所に数値を直接書かない。試聴後はこのファイルと、この表だけを直す。

| 定数 | 初期値 | 意味 | 動かせる範囲(安全のテストが守らせる) |
|---|---|---|---|
| `kSatLevel` | 2.8 | 飽和の高さ L。大きいほど山が頭打ちになりにくく、歪みが減り、発振が大きくなる | `kOscOver` と組で、発振が -11 dBFS 以下(S1) |
| `kOscOver` | 0.0019 | つまみ最大で、発振の境目を何割超えるか。0 にすると発振しない | 同上 |
| `kOscStart` | 0.95 | 発振が始まるつまみ位置 | 自由 |
| `kResCurve` | 4 | Resonance の効き方の曲線。大きいほど手前から効く | 自由 |
| `kLowComp` | 0.5 | 低域の補償。0 = 補償なし(最大 -19 dB)、1 = 痩せない | 0〜1 |
| `kResFadeLoHz` / `kResFadeHiHz` | 10000 / 20000 | Resonance の上限が下がり始める高さ / 0 になる高さ | 12.5 kHz 以上で発振しない(S2)。**試聴の候補: 6000 にすると発振は約 7.1 kHz まで**(§8 の A) |
| `kOpenG` | 32 | 全開の時の g | 全開で素通し(E6) |
| `kSmoothMs` | 2.5 | Cutoff(と、それで決まる Resonance の上限)の平滑(1 段あたり) | 自由 |
| `kResSmoothMs` | 10 | Resonance の平滑(1 段あたり)。約 66 ms で 99 % 着く | 7.5 以上(S1b。§5 の理由 1)。速すぎると、低い Cutoff で速く上げ下げした時に発振が育つ |
| `kSlopeFadeMs` | 60 | Slope を混ぜる長さ | 長いほど切り替えの「ボッ」や「ポン」が小さく、切り替わりはゆっくりになる。10 では E13 が落ちる |
| `kIdleThreshold` | 1e-4(-80 dBFS) | これ以下を無音とみなす(山で判定) | 16 bit のディザーで発振が止まる(S4) |
| `kIdleHoldSec` | 1.0 | 無音がこれだけ続いたら Resonance を緩める | `kTailSec` 以内に -140 dBFS 未満(S4) |
| `kIdleCut` / `kIdleFadeMs` | 0.6 / 300 | 緩める割合と速さ | 同上。`kResCurve` を上げると、緩めても境目の近くに残るので、一緒に上げる(4 で 0.3 のままだと S4 が落ちる) |

耳で決めない定数(同じファイル): `kOpenFromHz = 20000`、`kTailSec = 4.0`、`kHardLimit = 16.0`(+24 dBFS)、`kMaxRatio = 0.45`(極端に低いサンプルレートで tan が暴れないための歯止め。44.1 kHz 以上では働かない)。

公開後は、上の値を変えると既存の曲の音が変わる。変える前に利用者に確かめる。

---

## 4. 接続部

SP の `plugin/`(`plugin`、`process_block`、`state`、`factory`、`tests/host.h`)を土台にし、下の違いを直す。**`CoreParameter` は Beeper の `plugin.cpp` の物を使う**(`kIsList` を立て、`textToPlain` の引数が合うため)。

### 4.1 入出力
- 入力 1 本、出力 1 本。**モノラルどうし、ステレオどうし**を受ける。ほかは断り、ステレオどうしに直して答える。32 bit float のみ。イベント入力なし。
- 分類は `Fx|Filter`、クラス名 `Retro-LPF`、ベンダー `Hal@shurabaP`、版は CMake の `project(VERSION)`。プラグイン ID は今の `plugin/ids.h` のまま。
- バイパスのパラメータは持たない(ホストのバイパスに任せる)。

### 4.2 process の流れ
SP の `processBlock` を写し、次を変える(SP は出力が常にステレオで、モノラル入力を左右に写す作りのため)。
- `hasOutput`: 出力のチャンネルが 1 つ以上あり、ポインターが有効なら真。
- チャンネル数は**出力の `numChannels`** で決める。1 なら `process(in0, nullptr, out0, nullptr, n)`、2 以上なら左右。`processTo` は 1 チャンネルの時に `out[1]` に触らない。
- `setBusArrangements`: §4.1 のとおり(SP のモノラル → ステレオは受けない)。
- 無音の印が付いた入力チャンネルと、無い入力チャンネルは `nullptr`(無音)で渡す。
- **オートメーション**は SP のまま: 点と点の間を直線とみなし、直線の途中は 1 サンプルごとにその位置の値を `setParam` する。Slope も同じ道を通る(`normalizedToPlain` が正規化値を 3 等分して段にする)。その後ろで中核が平滑化する。
- `numSamples == 0` や出力なしの呼び出しでは、変更だけ適用する。
- 出力の無音の印: ブロックの終わりに `isSilent()` で、かつ書いた出力がすべて厳密に 0 なら全チャンネルに立て、そうでなければ 0(SP は常に 0 を書くので、ここを変える)。

### 4.3 止める、始める
- `setActive(true)`: `prepare(サンプルレート)`。
- `setProcessing(true)`: 次の `process` の頭で `reset()`(SP の `needsReset_` の形)。
- **再生の開始は見ない**(SP の `watchTransport` と `startFresh` は写さない)。再生開始で状態を消すと、鳴り続けている生の入力がプチッと途切れる。SP が再生開始を見るのは、つまみの値が 0.5 秒かけて動くのを避けるためで、こちらの平滑は約 5 ms なので要らない。前の余韻は、入力が 0 になって 4 秒で厳密に消える(§3.6)。
- `getLatencySamples()` は `Engine::kLatencySamples`。`getTailSamples()` は `Engine::tailSamplesFor(サンプルレート)`(`setActive` の前にも答えられる)。

### 4.4 状態保存
Beeper と同じ形式で、先頭の 4 文字だけ違う。

```
char[4] "RLPF" / int32 版 = 1 / int32 個数 n / n 回: uint32 パラメータ ID, float64 実値
```

読み込み: 知らない ID は読み飛ばす、無い ID は初期値、範囲外と非数は `clampPlain`、先頭が違えば失敗で何も変えない。受け渡しは `std::atomic<double>` と目印(Beeper、SP と同じ)。

---

## 5. 安全(スピーカーと耳)

利用者の言葉: 「やむを得ないけどスピーカー壊れるようなのは避けたい。」

### 結論

**発振そのものを小さく、聞こえる高さだけに、入力がある間だけにする。リミッターは足さない。** プラグインが新しく作り出す音(発振、山、壊れた値)を仕組みで抑える。保証は、最悪の条件を含めて言い切れる物だけを書く。再生の音量そのものは守れない。

| | 心配 | 対策 | 保証する値 | 印 |
|---|---|---|---|---|
| 1 | 発振の音量 | 帰還の飽和の高さ L と、境目を超える量の組で小さく取る。Slope の切り替えでは状態を写さない | 入力が無音とみなせる大きさ(-70 dBFS 以下)で落ち着いた時、入力が雑音なら発振の山は **-11 dBFS 以下**(初期値で約 -11.7)、Cutoff と同じ高さの音が混じれば **-9.5 dBFS 以下**(実測の最悪 -9.8)。Slope、Cutoff、サンプルレートによらず、つまみを動かし続けても育たない。例外: 低い Cutoff で発振中に Resonance を急に下げると、一度だけ **-9 dBFS** まで(実測の最悪 -10.4)。**大きい音で持ち上がった山の余韻は、これより大きい所からゆっくり減る**(理由 1)。44.1 kHz 以上のサンプルレートで | 【確】 |
| 2 | 聞こえない高さの発振(ツイーター) | 10 kHz から Resonance の上限を下げる | 発振が続くのは**約 11.0 kHz まで**。Cutoff 12.5 kHz 以上では 2 秒で消える。20 kHz 以上では山も無い | 【確】再現済み |
| 3 | 低すぎる発振、直流 | Cutoff の下限が 20 Hz。帰還は直流で発振しない形 | 発振は 20 Hz 以上。**発振だけの時**、出力の直流は山の -60 dB 以下(実測 -74 dB) | 【確】再現済み |
| 4 | 音を止めた後も鳴り続ける | 入力が -80 dBFS 以下のまま 1 秒たつと Resonance を 6 割緩める | 入力が厳密に 0 なら、止まって 3 秒で -140 dBFS 未満、**4 秒で厳密に 0**(Slope を切り替え続けても同じ)。16 bit のディザーだけが残る時も、発振は 4 秒以内に消える | 【確】0 の場合は再現済み |
| 5 | 山で大きくなる音 | 帰還が ±k·L で頭打ち | つまみ固定、Cutoff 10 kHz 以下、0 dBFS 以下の正弦・ノコギリ・矩形・雑音で、**出力の山 ≤ 入力の山 + 3.5**(絶対値。0 dBFS の入力で +13.1 dBFS、-20 dBFS の入力で +11.1 dBFS)。実測の最悪は、Cutoff の約 0.88 倍の高さで、帯域を絞らない矩形波の +3.26。正弦では +2.75、一様な雑音では +2.76。±1 の 2 値の雑音は対象外(+3.4) | 【確】 |
| 6 | つまみを急に回した時 | 平滑化(Resonance の上限も)、Slope は 60 ms で混ぜる | 全つまみを乱数で動かし続けても、**出力の山 ≤ 入力の山 × 4 + 2.0**(±16 の丸めも働く)。実測の最悪は、±1 の 2 値の雑音で入力の 3.3 倍。乱数の入力での実測に基づく(例外は理由 5) | 【確】 |
| 7 | 無音から勝手に鳴る | 雑音の種を入れない | 状態が 0 で入力が 0 なら、どの設定でも出力は厳密に 0 | 【確】再現済み |
| 8 | 壊れた値 | 有限でないか絶対値が 16 を超える入力サンプルは 0 に置き換える。出力が非数なら状態を消す。出力は ±16 に丸める。FTZ/DAZ | 出力は常に有限で ±16 以内。壊れたサンプルが来た時の出力は、**そのサンプルが 0 だった時の出力と同じ** | 【確】ビット単位で一致 |

### 理由と、率直に書いておく事

1. **発振の音量**。発振の振幅は、帰還の飽和が「境目を超えた分」を打ち消す所で決まり、ほぼ `2·L·√(1 - 1/(1 + kOscOver))`(L = 2.8、0.0019 で 0.24)。Cutoff にもサンプルレートにもよらない。山 -11.8 dBFS は実効値で約 -15 dBFS。-20 dBFS を 83 dB SPL に合わせた再生なら約 88 dB SPL で、不快だが短時間で耳を傷める大きさではない(レビューの概算。長時間は避けたい)。境目を超える量が小さいので、静かな所から育つのは遅い(-70 dBFS の雑音から -20 dBFS に届くまで、100 Hz で -12 / -18 / -24 dB の順に約 4 / 23 / 17 秒)。
   - **大きい音の後の余韻**。Cutoff の高さの正弦(-12 / 0 dBFS)を Resonance 100 % に通し、-70 dBFS の雑音に変えると、山は約 +5 / +9 dBFS から減り、-11 dBFS に落ち着くまで 長いほうで 1 kHz で約 0.4 秒、100 Hz で約 4 秒、20 Hz で約 20 秒かかる(-12 dB は短く、20 Hz でも約 4 秒)【確】。育つのではなく減り続ける。入力が無音なら、理由 4 の仕組みで 2 秒弱で消える。
   - 状態を写して Slope を切り替えると、連打で膨らむ。写す側と写さない側を Resonance の高さで分ける形も試したが、境目(0.95、0.8、0.6)をどこに置いても、発振中に Resonance を数 ms だけ下げ、その間に Slope を切り替える動きで抜け道が残った(0.6 で -3.4 dBFS)。**いつも写さなければ、膨らむ仕組みそのものが無い。** 前に最悪だった並びも -11.7 dBFS で、続けても育たない【確】。
   - **Resonance だけを速く上げ下げしても育ちうる。** 帰還の強さを周期に合わせて揺らすと、ブランコをこぐように振幅がたまる。Resonance の平滑が 2.5 ms だと、Cutoff 20 Hz、-18 dB で 0 % と 100 % を約 28 ms ごとに往復させた時に -0.3 dBFS まで育って続いた(約 45 Hz 以下、上が 90 % 以上、下がほぼ 0 % の時だけ)。平滑を 10 ms にすると往復が周期に追いつかず、-33 dBFS 以下まで消える【確】。
   - 残る例外は 2 つで、どちらも一度だけ(次の数値は前の `kSatLevel` 0.7 の時。今は、前者が -10.4、後者は落ち着いた発振からなら -11.5 dBFS)。低い Cutoff で発振させたまま Resonance を急に下げると、帰還が弱まり、手前の段にたまっていた大きい振幅が出口に出る(-18 dB、20 Hz で最大 -10.2 dBFS)。Cutoff を急に高く飛ばした時も同じ(最大 -10.5 dBFS)。Slope の切り替えとは関係が無い【確】。
2. **聞こえない発振**。危ないのは、聞こえないので気づかず、音量を上げたまま鳴らし続けること。発振を約 11 kHz までに限れば、多くの人に聞こえる(年齢や聴力によっては 11 kHz 付近は聞こえにくい。全員に聞こえるとは言えない)。ホストが 96 kHz 以上でも同じ(上限は Hz で決めている)。もっと下げたい場合は `kResFadeLoHz`(§3.7)。
3. **低い発振と直流**。-18 / -24 dB の帰還は負帰還で、`w + a·sat(w) = c0` は単調なので、直流で張り付く点が無い。-12 dB の帰還は `y1 - y2` で、直流では 0。ただし**非対称の大きい入力では小さな直流が出る**(§3.4。最悪 -27 dBFS)。この大きさはスピーカーを傷めない。直流カットは入れない(入れると普段の低音の位相が変わる)。
4. **鳴り続ける音**。発振は「やむを得ず認めるもの」で、音源として使う物ではない。入力が続く間だけ鳴れば足りると判断した。しきい値は山で -80 dBFS。16 bit の 1 段(3.05e-5)やディザー(山 6.1e-5)は無音とみなす。代償: -80 dBFS より小さい余韻が 1 秒続くと、その余韻にかかる Resonance も 6 割緩む(余韻は、1 秒たった所から約 0.3 秒かけて消えていく。50 ms で緩めると急に切れる。E21)。
5. **山で大きくなる音**。Resonance が足す分は、入力の大きさによらず、絶対値で約 3.3 までで頭打ちになる(前は約 1.1。利用者が効きの強いほうを選んだので広げた)。逆に言うと、**小さい入力ほど、持ち上がる量は dB では大きい**(山が Cutoff に合った時、例えば 100 Hz のノコギリ波、Cutoff 1 kHz、Resonance 100 % で、-24 dBFS の入力が約 -5 dBFS、-6 dBFS の入力が +2〜+5 dBFS になる。発振そのものより大きい)。これは Resonance の働きそのもので、抑えるなら L を下げる。また、Resonance 0 で全開でも、位相が回るので山は入力と変わる(Cutoff 全開の矩形波で +6.5 dB、±1 の 2 値の雑音で +11 dB。レビューの実測。どの IIR フィルターにもある性質で、聞こえる大きさは変わらない)。上の表の 5 と 6 の上限は、この分を含んだ値。ただし乱数の入力での実測に基づく。全開で、この位相に合わせて作った 2 値の入力なら、入力の約 5.2 倍になる(普通の音ではまず起きない)。
6. **リミッターを足さない理由**。(a) 出力を一律に抑える物は、普段の音を変える(熱い入力を全開で通しただけで潰れる)。(b) 山と発振は、帰還の飽和ですでに頭打ちになっている。(c) 最後の ±16 の丸めは、+12 dBFS までの入力では働かない(S6 の条件で確かめる。最悪 12.4。全開で ±4 の 2 値の雑音を長く流すと 15.3)。**普段の音は変えない。** ±16 は再生機器の上限(0 dBFS)より大きいので、スピーカーを守る物ではなく、数値を有限に保つための物。

### 保証しない事(プラグインだけでは防げない)

- **再生の音量**。-12 dBFS の発振でも、アンプを大きく上げていれば耳にもツイーターにも強い。8〜11 kHz の純音を長く鳴らすのは、音楽よりツイーターに厳しい(100 W のアンプを全開で 0 dBFS の正弦を出せる設定なら、発振は約 6.6 W の連続で、小さいツイーターの長時間の限度に近づきうる。レビューの概算)。発振させる時は音量を控えめに、は説明書に書く。
- **入力にある物**。入力の直流、超音波、0 dBFS を超える大きさはそのまま通る。山は、入力のうち Cutoff 付近の成分を、絶対値で最大 3.5 ぶん持ち上げる(上の 5)。**大きい音に山が重なると 0 dBFS を超える**。
- **後ろの段**。後ろのプラグインやフェーダーで上げた分。
- **無音とみなせない入力**。山が -80 dBFS を超える雑音が 1 秒に 1 回でも入っていれば、発振は止まらない。白色雑音なら、分布によるが実効値で約 -85〜-92 dBFS より大きい時。ノイズシェーピング付きのディザーや、録音の雑音はこれに当たることがある。
- **左右の片方だけ止めた時**。無音の判定は左右まとめて 1 つなので、片方に音が続いていれば、止まった側の発振も続く。
- **ホストが process を呼ばない間**。呼ばれなければ何も出さないが、状態は残る。再開時に `setProcessing` が来ないホストでは、止めた時の発振の続きが鳴る(入力が無ければ 4 秒以内に消える)。

---

## 6. 画面

決まった絵は **案 B**(`docs/drafts/retro-lpf-B.html` と `.png`。利用者の言葉: 「B がいいっす。」)。Beeper の筐体、配色、つまみ、押しボタンとランプ、下端の案内、数値入力にそろえ、**Slope は押しボタンとランプを 3 つ縦に並べ、1 つだけ点く**。

仕組みは Beeper のまま: 絵の原本は `ui/mock.html`、`ui/gen_layout.py` が `plugin/gui/layout_generated.h` と `plugin/resource/editor.uidesc` を作り、VSTGUI の `VST3Editor` で描く。位置・大きさ・色を C++ に直接書かない。

### 6.1 mock と生成
- `ui/mock.html` は `docs/drafts/retro-lpf-B.html` を元にする。JSON(大きさ 600 × 276、`lowerY` 252、部品の位置)は案 B のまま。使わない `slide` と `menu` の描画と操作のコード、Beeper の値の書式の残りを消し、表示と読み方を §2 に合わせる。
- `ui/gen_layout.py` は Beeper の物から、次を変える。
  - `FIELDS` から `slide` と `menu` を外す(残すと空の配列が生成される)。`push` に整数の `value` を足す。
  - `check`: 「同じ param が 2 つある」の検査を、**同じ `(param, value)` の組が 2 つある**に変える(`value` の無い部品は `value` なしで 1 つまで)。
  - `make_uidesc`: 部品の名前を `push.<param>.<value>`、`custom-view-name` を `push.<value>` にする(3 つとも `control-tag` は `param.102`)。つまみは今までどおり。
  - `layout_generated.h`: `layout::Push` に `value` が入る。`kEntryRect[]` はつまみ 2 つぶん。
  - `view_area` の `knob` の式は変えない。`push` は `(x - 2, y - 2, w + 84, h + 4)` にする。Beeper の式 `(x - 2, y - 2, w + 28, h + 26)` は名前がボタンの下にある前提で、案 B では名前(x = 520〜560)が範囲(x = 428〜512)の外に出て描かれず、上下の範囲も 6 px ずつ重なるため。

### 6.2 部品(`plugin/gui/`)
Beeper の `plugin/gui/` を写し、次を変える。
- **残す**: `drawBody` `drawTitle` `drawLouver` `drawPanel` `drawKnob` `drawPush` `drawHint` `drawAll`、`KnobView`、`value_entry`、`Editor`、`PartHost`、`createPart`。
- **消す**: `drawSlide` `drawMenu`、`MenuView`、`SwitchView`、`Dimmable` と `isDimmed` と `PartState::isDim`、`Editor` の中でそれらを使う所(`mode()` など)。`KnobView` は `Dimmable` を継承しなくなる。
- **変えない物**: `KnobView`、`value_entry`、`Editor` の、**マウス、ホイール、キーを処理する本体**(縦ドラッグ、ホイール、Shift で細かく、ダブルクリックで初期値、右クリックで数値入力、Esc だけが取り消し、掴んでいる間の扱い、倍率が変わった後の描き直し)。薄く描く仕掛けを外すための最小の削除だけを許す。数値入力の対象は Cutoff と Resonance。
- **新しく作る物は 1 つ**: `ChoiceView`(`SwitchView` の代わり)。

```cpp
// 押すと、パラメータを自分の番号にする。今の値が自分の番号ならランプが点く。
class ChoiceView final : public VSTGUI::CControl {
public:
    ChoiceView(const VSTGUI::CRect& area, VSTGUI::IControlListener* listener, PartHost& host,
               const layout::Push& item);     // item.param と item.value を使う
    void draw(VSTGUI::CDrawContext* context) override;
    void onMouseDownEvent(VSTGUI::MouseDownEvent& event) override;
    void onMouseEnterEvent(VSTGUI::MouseEnterEvent& event) override;   // カーソルは SwitchView と同じ
    void onMouseExitEvent(VSTGUI::MouseExitEvent& event) override;
    CLASS_METHODS_NOCOPY(ChoiceView, CControl)
};
```

  - 点いているか: `normalizedToPlain(id, host.valueOf(id)) == item.value`(音の側と同じ変換)。`drawPush(context, item, {点いていれば 1、いなければ 0})`。ボタンとランプの絵は Beeper の `drawPush` のまま(点いている側は押し込まれ、ランプが赤)。名前は Beeper と違い、mock の `drawPush` のとおりランプの右に左寄せで置き(x + w + 34、基線は y + 17)、点いていれば太字の `print`、いなければ `printSoft`。押せる範囲は Beeper と同じくボタンの本体だけ。
  - 左ボタンを押した時: 点いていなければ、操作の開始 → 値を `item.value / 2` に → 変更の通知 → 操作の終了を 1 組だけ伝える(SDK の `VST3Editor` は、つまみでもボタンでも、同じ値の変更を 2 回伝えることがある)。点いていれば何もしない。右クリック、ホイール、ダブルクリックでは何もしない。
  - 数値の入力欄が開いている時に押したら、Beeper のスイッチと同じく、欄を確定してから切り替わる。
  - `createPart` は `custom-view-name` の `push.<value>` から番号を読み、`param == tag` かつ `value` が合う `layout::Push` を探す。
- **3 つとも描き直す**: 同じパラメータに 3 つの部品が付く。値が変わったら(押した時、オートメーション、DAW 側の操作)3 つとも描き直されること。`VST3Editor` は同じ tag の部品を全部描き直す(確かめた。足す仕組みは要らない)。
- `uidesc` が読めなければ `createView` は `nullptr` を返し、ホストの標準のつまみに任せる(Beeper と同じ)。

### 6.3 画面のテスト(`plugin/tests/test_gui.cpp`)
Beeper の `test_gui.cpp`(53 件)を写し、3 つに分けて扱う。消した件名は報告に書く。
- **消す**: `slide`、`menu`、`push` の入り切り、Interval Mode の薄表示、段付きつまみ(Bend Range)だけを確かめている件。
- **書き換える**: 画面の高さ 360 を前提にした座標、補助の `center()`(`kSlide` / `kPush` を使う)と `kMoved`(9 個の ID を使う)、スイッチを押して確定する件(`ChoiceView` に置き換える)。
- **ID の置き換えだけ**: つまみ、数値入力、案内、倍率、掴んでいる間の件。Interval Time → Cutoff、Fade In → Resonance。
- **足す**(G1〜G4、§8)。

---

## 7. ビルドと配布

Beeper の DESIGN §8 と同じ。違う所だけ書く。
- `tools/build-win.sh`: 段階 0 で、ビルドの対象に `rlpf_core_tests` を足し、走らせてから validator。段階 5 で `rlpf_plugin_tests` を足す(Beeper の同名スクリプトの形になる)。作業場所は今のまま `retro-lpf-work`。**同時に 1 つだけ走らせる**。
- CMake: ルートと `core/`、`plugin/` は Beeper の 3 つを写し、名前を直す。SDK の設定の表(Beeper §8.2)は同じ。中核に `-ffast-math` や `/fp:fast` を付けない。`core/CMakeLists.txt` は `test_*.cpp` だけを ctest に登録するので、段階 0 から `test_engine.cpp` を置く。
- CI: Beeper の `ci.yml` を写す(core: ubuntu、サニタイザー付き。plugin: windows-2022、テスト、validator、zip。タグで Releases)。
- 配布物: `Retro-LPF-<版>-win64.zip`(`Retro-LPF.vst3/`、`README.txt`、`LICENSE.txt`、`THIRD-PARTY-NOTICES.txt`)。NOTICES は Beeper の内容に **HIIR(WTFPL、係数の出どころ)** を足す。
- `packaging/README.txt` に書く事: 入れ方、操作、**発振させる時は音量を控えめに**(§5)、20 kHz から上は全開にするための区間、10 kHz から上は Resonance が弱まること。

---

## 8. 試験

種類: **U** 中核(WSL の g++、サニタイザー付き。Windows の MSVC でも)/ **P** 接続部(Windows)/ **G** 画面(Windows)/ **L** `gen_layout.py`(WSL)/ **V** validator / **A** 利用者の試聴。

測り方の約束(U):
- 既定は 48 kHz、モノラル、つまみは `reset` の直後に置く(すぐ効く)。
- 「山」は絶対値の最大。「成分」は Hann 窓の 1 点 DFT(`spectrum.h`)。「小信号」は -80 dBFS の正弦。
- 発振の試験は、0.5 の正弦(Cutoff と同じ高さ)を 200 サンプル入れ、その後は **-70 dBFS の白色雑音(山 3e-4)を入れ続ける**(無音の時の絞りを働かせないため)。測るのは 3 秒後から。20 Hz 付近は 10 秒後から。
- 「4 kHz より上の山」は、出力を 2 次のバターワースのハイパス(4 kHz)に 2 回通した後の山。
- 時間を測る試験(E19、S8c)は値を表示するだけ。合否は環境変数 `RLPF_TIMING=1` を付けた Release のビルドでだけ見る。

### `core/tests/test_params.cpp`
| # | 項目 | 合格 |
|---|---|---|
| R1 | 表の ID、範囲、初期値、段階、カーブを固定値と照合 | 一致 |
| R2 | 正規化 ↔ 実値の往復、端、非数、範囲外 | 往復誤差 1e-9 以内。非数は初期値 |
| R3 | §2 の表示の表、読み方の表を全部。表示 → 読み戻し → 表示(段の境目の 99.96 / 999.7 / 9996 Hz を含む) | 一致 |

### `core/tests/test_coeffs.cpp`
| # | 項目 | 合格 |
|---|---|---|
| C1 | ρ = `kOscStart` で k = 2 / 8 / 4、ρ = 0 で k = 0、A の端の値(N=3 で √3、N=4 で 1) | 1e-9 以内 |
| C2 | `resonanceLimitAt`: 10 kHz 以下で 1、20 kHz 以上で 0、単調。10984 Hz で 0.95 ± 0.001 | そのとおり【確】 |
| C3 | 開ける区間: Cutoff 40 kHz で G = 32/33(44.1〜192 kHz)。20 kHz の前後で G が連続(差 1e-6 以内)。20〜40 kHz で G が単調に増える | そのとおり【確】 |
| C4 | 全つまみの範囲を細かく走査(サンプルレート 8 k〜192 k) | G が 0〜1、k が有限で 0 以上、N=2 で k·G·(1-G) < 0.6 |

### `core/tests/test_filter.cpp`、`test_halfband.cpp`
| # | 項目 | 合格 |
|---|---|---|
| F1 | `saturate`: 奇関数、単調、|x| ≥ 3 で ±1、0 での傾き 1、`saturateSlope` が数値微分と一致 | 1e-6 以内 |
| F2 | 小信号(1e-6)の周波数特性を、双一次変換の式と比べる。N=2/3/4、fc 100 / 1k / 10k、ρ 0 / 0.3 / 0.73 | ±0.05 dB(式の値が -80 dB より上の範囲)【確: 差 0.0001 dB 未満】 |
| F3 | `newtonSteps` 2 と 40 の差。0 dBFS の矩形波、ρ 0.9、fc 1k / 5k / 20k | -90 dB 以下【確: 最悪 -92 dB】 |
| F4 | k = 0 で、出力が線形の計算(帰還の項なし)とビット単位で一致 | 一致 |
| H1 | 行き帰りだけの特性: 20 Hz〜20 kHz(44.1 kHz) | ±0.01 dB【確。再現済み】 |
| H2 | 下げる側の阻止: 内部レートで 0.27〜0.5 fs の正弦 | -90 dB 以下【確: レビューで -95 dB】 |
| H3 | 1 kHz の位相の遅れ | 3 ± 0.1 サンプル【確: 2.96】 |

### `core/tests/test_engine.cpp`(音と道具としての要求)
段階 0 が「初期値のままなら 1 kHz の正弦がほぼそのまま出る」1 件だけで作り、段階 4 が引き継いで下を足す。

| # | 要求 | やり方 | 合格 |
|---|---|---|---|
| E1 | 傾き | fc 500 Hz、Resonance 0、小信号で 4 → 8 kHz の差 | 12 / 18 / 24 dB ± 1.0【確: -24 dB は 24.49】 |
| E2 | 効き方がそろう | fc 1 kHz、小信号。Resonance 30 / 50 / 73 % で、100 Hz に対する山の高さ(700〜1300 Hz を 0.1 % 刻みで探す) | 3 つの Slope の差が 1.5 dB 以内。山の位置が 50 % 以上で fc ± 3 %【確: 差 0.8 / 1.1 / 1.2 dB】 |
| E2 | 高い所の Resonance は掛け算でなく上限 | 小信号、Resonance 70 %、fc 10k と 12k。Cutoff の高さでの倍率 | 差 0.3 dB 以内【確: 0】 |
| E3 | 低音が痩せすぎない | 94 Hz、fc 1 kHz、Resonance 100 %、-12 dBFS | 通過ゲインが -12 dB: ±0.2 dB、-18 / -24 dB: -5.5 dB 以上【確】 |
| E4 | 濁らない | 94 Hz の正弦、fc 1 kHz、Resonance 50 / 80 / 94 %(発振しない範囲)。2〜9 次の合計 ÷ 基音 | 0 dBFS: -65 / -55 / -50 dB 以下、-12 dBFS: -90 / -78 / -73 dB 以下(-12 / -18 / -24 dB の順)【確: 0 dBFS で -99 / -95 / -89 dB】 |
| E5 | Resonance 0 では歪まない | 0 dBFS と +12 dBFS、94 Hz と 5 kHz、fc 1 kHz | -120 dB 以下【確】 |
| E6 | 全開なら素通し | Cutoff 40 kHz。Resonance 0 と 100 %、3 つの Slope、44.1 / 48 / 96 kHz、20 Hz〜20 kHz | ±0.05 dB【確: -0.013 dB】。+12 dBFS の正弦でも同じ |
| E7 | 初期値 | 作った直後の設定で E6 と同じ | 同じ |
| E8 | 発振の音程 | Resonance 100 %、fc 100 / 1k / 5k / 10k、44.1 / 48 / 96 kHz | fc ± 3 セント【確: ±1】 |
| E9 | Cutoff がレートで変わらない | fc 1 kHz、Resonance 47 % の山の位置と高さを 44.1 / 48 / 96 kHz で | 位置 ±1 %、高さ ±0.3 dB【確: どちらも差 0】 |
| E10 | 折り返し | 0 dBFS の帯域制限ノコギリ波 1100 Hz(倍音はホストのナイキストまで)、Resonance 90 %。1 秒ぶんの DFT で、100 Hz の倍数の成分のうち、**直流を除く** 20 kHz 以下の「1100 Hz の倍数でない物」÷ 全体 | 48 kHz: fc 2k で -85 dB、10k で -55 dB 以下。44.1 kHz: fc 2k で -60 dB、8k で -36 dB、10k で -45 dB 以下【確: -95 / -61 / -69 / -39 / -50】 |
| E11 | Cutoff の飛び | 0 dBFS、200 Hz の正弦、8 位相。4 kHz より上の山。(a) Resonance 30 %、200 ⇄ 4000 Hz。(b) Resonance 0、200 ⇄ 40000 Hz。(c) Resonance 16.5 / 30 %、40000 ⇄ 200 / 1000 / 4000 Hz。(d) Resonance 50 % で (a) と (c) | (a) -70 dB 以下【確: -77】、(b) -75 dB 以下【確: -82】、(c) -55 dB 以下【確: -56】、(d) 順に -40 / -20 dB 以下【確: -42 / -22。§11.4】 |
| E12 | Resonance の飛び | 同上、0 ⇄ 100 %、fc 1 kHz。ハイパスは 3 倍重ねる(鳴り続ける 1 kHz の発振の漏れを除くため) | -105 dB 以下【確: -118】 |
| E13 | Slope の切り替え | 同上、全組み合わせ。(a) fc 1 kHz。(b) fc 8 kHz、Resonance 73 %。(c) fc 60 Hz に 60 Hz の正弦、Resonance 0 / 50 %、切り替え中の山 ÷ 前後の定常の大きいほう | (a) Resonance 50 % 以下で -90 dB 以下、90 % で -58 dB 以下【確: -101 / -58】。(b) -40 dB 以下【確: -50】、Resonance 90 % では -14 dB 以下【確: -16】。(c) 1 dB 以内【確: 0.04。10 ms では 2.7】 |
| E14 | Slope の連打 | 混ぜている最中に 2 回切り替える。無音で休んでいる間に切り替えてから音を入れる | 最後の値に着く。E13 の 90 % の合格値を守る。休んだ後は最初のサンプルから新しい Slope だけ【確: -62】 |
| E15 | 区切り非依存 | 同じ入力と `setParam` の列を 1 / 17 / 64 / 512 / 4096 で | ビット単位で一致 |
| E16 | 平滑 | `reset` 直後の `setParam` はすぐ効く。`process` の後の `setParam` は、Cutoff が 20 ms、Resonance が 80 ms 以内に 99 % 着く | そのとおり |
| E17 | ステレオ | 左だけに入力 | 右が厳密に 0。モノラル(`outR = nullptr`)は左と同じ出力 |
| E18 | 確保なし | `setParam` と `process` の最中 | `operator new` が 0 回 |
| E19 | 負荷 | 48 kHz ステレオ 10 秒、Resonance 100 %、Cutoff を動かし続ける | 開発機で実時間の 5 % 以下【確: 試作で 2.1 %】 |
| E20 | 休符明け | 1 kHz、-20 dBFS のバースト、fc 1 kHz、Resonance 70 / 90 %。無音(厳密な 0)0.9 秒の後と 1.5 秒の後で、頭 20 ms の実効値を比べる | 差 0.5 dB 以内【確: 0.1】 |
| E21 | 止めた後の余韻 | 440 Hz、-12 dBFS の正弦を止める。fc 440 Hz、-18 dB、Resonance 90 % | 1 秒をまたぐ 0.1 秒で 25 dB も下がらない【確: 1.5 dB。緩める速さ 50 ms では 70 dB】 |

### `core/tests/test_safety.cpp`(§5 の表の番号と対応)
| # | やり方 | 合格 |
|---|---|---|
| S1 | 発振の山(約束の測り方)。3 つの Slope × fc 100 / 1k / 5k / 10k × 44.1 / 48 / 96 kHz | -11 dBFS 以下、かつ -14 dBFS 以上(発振はする)【確: -11.1】。別に、-70 dBFS の、Cutoff とほぼ同じ高さの正弦だけの時は -9.5 dBFS 以下【確: -9.7】 |
| S1b | 発振させてから Resonance を 80 / 90 / 94 / 100 % に置き、50 ms ごとに Slope を乱数で切り替える(fc 25 / 100 / 1k、各 60 秒。100 % 以外は、置いた後の 1 秒を除く)。同じく Cutoff を 20〜80 Hz で動かす。別に、(b) 発振中に Resonance を急に下げ、すぐ Slope を切り替える(fc 20 / 100)。(c) 約束の雑音だけを入れ、fc 20 / 25、Resonance 59.9〜94 % で、10〜88 ms の等間隔に 0↔1 と 0→1→2→1 を続ける。(d) 受け入れのレビューが探し出した、Resonance と Slope を合わせて往復させる並び。(e) Resonance だけを 0 ⇄ 100 % で、fc 20 / 30 / 40 の周期の 0.4〜1 倍で往復させる。(f) 発振中に Cutoff を 20 Hz から 200〜40000 Hz へ飛ばす | 山が -11 dBFS 以下【確: -11.7】。(b) は -9 dBFS 以下【確: -11.2】。(c) は -60 dBFS 以下(育たない)【確: -80】。(d) は -11 dBFS 以下【確: -11.8】。(e) は、小さい種から -11 dBFS 以下【確: -13.7。平滑 2.5 ms では落ちる】。(f) は -11 dBFS か、飛ばす直前の山を超えない |
| S2 | fc 12.5k / 16k / 20k / 40k で、正弦を 200 サンプル入れた後は厳密な 0 を入れ、**0.9 秒後から**の山(1 秒で始まる無音の時の絞りに頼らずに消えることを見る) | -120 dBFS 以下【確】 |
| S3 | 発振中(fc 20 / 100 Hz、約束の測り方)の 1 秒の平均 | 山の -60 dB 以下【確: -78】 |
| S4 | 0.9 の矩形波(fc と同じ高さ)を 4 秒入れて止める。fc 20 / 100 / 1k、Resonance 94 / 100 %。(a) 止めた後は厳密な 0。(b) 止めた後は 16 bit のディザーの大きさの雑音(山が ±2 段 = 6.1e-5 の三角分布)だけ。どちらも、止めて 1.1 秒後から Slope 0↔1 を等間隔に切り替え続ける場合(fc 20 Hz で 12.67 ms、25 Hz で 10.1 ms)を足す | (a) 3 秒後から -140 dBFS 未満、4 秒後から厳密に 0 で `isSilent()` が真【確: 2.2 秒】。(b) 4 秒後の山が -75 dBFS 以下で、`isSilent()` は偽【確: -86】 |
| S5 | 入力 -40 / -20 / -12 / 0 dBFS の正弦(fc)、ノコギリ(fc/3)、矩形(fc、fc/3)、白色雑音。Resonance 50 / 80 / 94 / 100 %、fc 100 / 1k / 8k / 10k。別に、6.5〜8 kHz の矩形波、Cutoff はその 1.25〜1.4 倍、Resonance 100 %、44.1 / 48 kHz。別に、Cutoff の 0.84〜0.92 倍の正弦と矩形 | 出力の山 ≤ 入力の山 + 3.5【確: 順に +2.47、+2.53、+3.2】 |
| S6 | (a) 32 / 512 / 4096 サンプルを取り混ぜた間隔で全つまみを乱数(Resonance の約 1/4 は 100 %)。入力は白色雑音、±1 の 2 値、Cutoff の高さの矩形波を取り混ぜ、-40 / -12 / 0 / +12 dBFS、44.1 と 96 kHz、各 30 秒。(b) Resonance 70〜100 %、fc 25 / 100、Cutoff の高さの正弦(-50 〜 0 dBFS)で Slope を 11 / 50 ms ごとに連打。(c) レビューが探し出した決まった周期の往復 | 全部有限。出力の山 ≤ 入力の山 × 4 + 2.0。出力の絶対値が常に 16 未満【確: 0 dBFS で 3.9、+12 dBFS で 12.2】 |
| S7 | `reset` 後、入力 0、全設定の組み合わせ、つまみを動かしながら | 出力が厳密に 0、`isSilent()` が真 |
| S8a | 入力の 1 サンプルを NaN、±Inf、1e30、-17 に置き換える(Resonance 0 / 90 %、fc 20 / 1k) | 出力が、そのサンプルを 0 に置き換えた時とビット単位で一致 |
| S8b | `setParam` に NaN、±Inf、範囲外。`prepare` に 0、負、NaN | 落ちない。出力が有限 |
| S8c | 音の後に、ごく小さい直流(1e-30、1e-40)と厳密な 0 を 10 秒ずつ、Cutoff 最大と最小。同じ事を 1e-5 の直流でした時と、同じ時刻どうしで比べる | 1 ブロックの時間が 1.5 倍以内(極小値で重くならない)。process の後、極小値の扱いがホストの設定に戻っている |

### `plugin/tests/test_plugin.cpp`(P)
テスト用のホスト役は SP の `plugin/tests/host.h` を写して直す。

| # | 項目 | 合格 |
|---|---|---|
| P1 | パラメータ 3 つの名前、範囲、段階、初期値、Slope に `kIsList`、文字の変換(`getParamStringByValue` / `getParamValueByString`、壊れた文字で例外を漏らさない) | 中核の表と一致 |
| P2 | 状態: 書いて読んで一致、知らない ID、欠け、範囲外、壊れた先頭 | §4.4 のとおり |
| P3 | 配線: モノラルどうし、ステレオどうしを受け、ほかを断る。**モノラルで音が出て、中核を直接呼んだ結果とビット単位で一致**。ステレオも同じ | そのとおり |
| P4 | オートメーション: 位置 0 と最後に点を置いた同じ直線(Cutoff と Resonance)を 64 / 512 / 4096 のブロックで。`processMode` が `kOffline` でも | 出力の差が 1e-6 以下(直線の値の計算が区切りで 1 ビット変わりうるため。ビット単位の一致は E15) |
| P5 | `setProcessing(true)` で状態が消える。再生開始(`kPlaying`)では消えない。遅れ 3、余韻が `tailSamplesFor` | そのとおり |
| P6 | 無音の印: 無音のままなら立つ。音の後、入力が 0 になって 4 秒で立つ。無音の印が付いた入力は無音として扱う | そのとおり |
| P7 | process の最中に確保 0 回。プラグイン ID が固定値と一致 | そのとおり |

### `plugin/tests/test_gui.cpp`(G)、ほか
| # | 項目 | 合格 |
|---|---|---|
| G0 | Beeper から残した件(§6.3) | 全部通る。消した件名を報告 |
| G1 | 3 つの `ChoiceView` ができ、初期値で -12 dB だけが点く(描いた絵が、決め打ちの状態で `drawAll` した絵と一致) | 一致 |
| G2 | 点いていないボタンを左で押すと、開始・変更・終了が 1 組だけ伝わり、値がその番号になり、**3 つとも描き直されて** 1 つだけ点く。点いているボタンを押しても何も伝わらない。右クリックとホイールでは何も起きない | そのとおり |
| G3 | 外から値を変える(`setParamNormalized` 0 / 0.5 / 1)と、点くボタンが変わる | そのとおり |
| G4 | 数値の入力欄を開いたままボタンを押すと、欄が確定してから切り替わる | そのとおり |
| L | `ui/test_gen_layout.py`(`push` の `value`、同じ `(param, value)` の重複を断る、`slide` と `menu` は知らない種類)。生成し直して差分が無い | 通る |
| V | validator | 全件成功 |

### 利用者の試聴(A)
ABILITY 6 での読み込み、音声の入出力、標準のつまみ表示は確かめない(DECISIONS)。試聴だけ:
1. `tuning.h` の【耳】の値(§3.7)。特に `kSatLevel`、`kLowComp`、`kResCurve`。
2. **高い所の Resonance**: `kResFadeLoHz` 10000 と 6000 を聴き比べる(6000 は発振が約 7.1 kHz までになり、10 kHz 付近の持ち上がりも約 8 dB 減る。代わりに 6 kHz から上の Resonance が弱まる)。
3. (決定: 残す)-24 dB を残すか。
4. Resonance のつまみの反応が遅く感じないか(`kResSmoothMs`)。発振の大きさと、止めた後の消え方が安心できるか(§5)。発振は要るか(§12 の 3)。 低い Cutoff と高い Resonance から、Cutoff を上げて Resonance を 0 にする段のオートメーションで「ピュン」が気にならないか(§11.4)。
5. 休符の後や、静かな余韻で、Resonance の効きに違和感が無いか(§5 の理由 4)。
6. Slope を切り替えた時に「ボッ」「ポン」が気にならないか、切り替わりが遅く感じないか(`kSlopeFadeMs`)。Resonance 70〜90 %、Cutoff は 100 Hz 以下と 300 Hz〜8 kHz で(§11.4)。
7. 44.1 kHz で、高い倍音の多い大きな音(ノコギリ波など)に Cutoff 8 kHz 付近、Resonance 90 % をかけた時の濁りが気にならないか(§11.4)。
8. 低い和音に Cutoff 200 Hz 付近、Resonance 70 % をかけた時の濁り(特に -12 dB)が気にならないか(§11.4)。
9. 画面が案 B のとおりか。

---

## 9. 実装の段階表

各段階は「失敗するテストを書く → 通す → 整える」。前の段階のテストは通ったままにする。**各段階の終わりに commit する。push はしない。**
始める前に、この文書と DECISIONS.md などの未 commit の変更を commit しておく(未 commit の物は新しい worktree に入らない)。

| 段階 | 担当 | 作る物 | 担当するファイル | 依存 | 先に書くテスト | 終わりの条件と確認のコマンド |
|---|---|---|---|---|---|---|
| **0 土台** | 1 体 | 構成と、この文書どおりのヘッダー(宣言だけ)。中核の中身は仮(`process` は素通し、ほかは空)。版を 0.1.0 に。今の検証用プラグインはそのままビルドできる状態を保つ | ルートと `core/` の `CMakeLists.txt`、`core/include/rlpf/*.h`、`core/src/tuning.h` `coeffs.h` `filter.h` `halfband.h`、仮の `core/src/*.cpp`、`core/tests/main.cpp` `spectrum.h` `alloc_counter.*` `test_engine.cpp`(1 件)、`third_party/doctest/`、`tools/build-win.sh`(`rlpf_core_tests` を足す)、`.github/workflows/ci.yml`、`.gitignore` | なし | `test_engine.cpp` の 1 件 | 「中核の確認」が通る。`tools/build-win.sh` で中核のテストと validator が全件成功 |
| **1+2 パラメータと部品** | 1 体(worktree A) | §2、§3.3〜§3.5 | `core/src/params.cpp` `coeffs.cpp` `filter.h` `halfband.h`、`core/tests/test_params.cpp` `test_coeffs.cpp` `test_filter.cpp` `test_halfband.cpp` | 0 | R1〜R3、C1〜C4、F1〜F4、H1〜H3 | 中核の確認 |
| **3 絵と配布まわり** | 1 体(worktree B) | §6.1 の mock と生成物、§7 の配布 | `ui/*`、`plugin/gui/layout_generated.h`、`plugin/resource/*`、`packaging/*`、`THIRD-PARTY-NOTICES.txt`、`README.md` | 0 | L、`packaging/test_packaging.sh` | `python3 ui/test_gen_layout.py && python3 ui/gen_layout.py && bash packaging/test_packaging.sh`。commit の後に `test -z "$(git status --porcelain)"`。mock.html をブラウザーで開き、案 B の png と並べた画像を報告に付ける |
| **4 Engine** | 1 体 | **最初に worktree A と B を取り込む**。§3.6、§5 | `core/src/engine.cpp`、`core/tests/test_engine.cpp` `test_safety.cpp` | 1+2、3 | S1〜S8、E1〜E20 | 中核の確認(Debug と Release)。`tools/build-win.sh`(MSVC で中核のテストが通る)。【見】の合格値は実測を報告に書く |
| **5+6 接続部と画面** | 1 体 | §4、§6.2、§6.3。先に接続部(`createView` は `nullptr`)を通してから画面 | `plugin/CMakeLists.txt`、`plugin.h` `plugin.cpp` `process_block.*` `state.*` `factory.cpp`、`plugin/gui/editor.*` `views.*` `value_entry.*`、`plugin/tests/main.cpp` `host.h` `test_plugin.cpp` `test_gui.cpp`、`tools/build-win.sh`(`rlpf_plugin_tests` を足す) | 4 | P1〜P7、G0〜G4 | `tools/build-win.sh`(中核・接続部・画面のテスト、validator 全件成功)。画面の画像を mock と並べて報告に付ける。消した Beeper のテストの件名を報告に書く |
| **7 コードの 3 面レビュー** | 3 体(並行) | 製品コードを変えない。音と数式 / 安全 / 整合の 3 面で、REQUIREMENTS とこの文書に照らす。【見】の実測と食い違いを一覧にする | (報告のみ) | 5+6 | — | 報告 3 本。WSL の確認(§10 の 1〜3)は走らせてよい。**`tools/build-win.sh` は走らせない**(作業場所が 1 つのため。必要なら `RLPF_WIN_WORK` を別にする) |
| **8 直し** | 1 体 | レビューの指摘を直す。設計の誤りなら、この文書を先に直す | 指摘のあったファイル | 7 | 指摘を再現するテスト | §10 が全部通る |

- **並行できるのは 1+2 と 3**(別々の git worktree。担当ファイルは重ならない)。ほかは順番。`tools/build-win.sh` を使う段階(0、4、5+6、8)は重ならない。
- 規模: 実装 5 体 + レビュー 3 体 + 直し 1 体。
- 段階 8 の後に利用者の試聴(§8 の A)。値が決まったら REQUIREMENTS → この文書の §3.7 → `tuning.h` → テストの順に直す。

**中核の確認**(WSL):

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DRLPF_SANITIZE=ON -DRLPF_BUILD_PLUGIN=OFF
cmake --build build --parallel && ctest --test-dir build --output-on-failure --no-tests=error
```

Release は `-B build-release -DCMAKE_BUILD_TYPE=Release -DRLPF_SANITIZE=OFF`。時間の合否は `RLPF_TIMING=1 ctest ...` の時だけ。

---

## 10. 全体を通した確認の手順

1. 中核の確認(Debug + サニタイザー)。続けて Release でも(`RLPF_TIMING=1` 付き)。
2. `python3 ui/test_gen_layout.py`、`python3 ui/gen_layout.py` の後に `test -z "$(git status --porcelain)"`。
3. `bash packaging/test_packaging.sh`。
4. `tools/build-win.sh Release`: Windows(MSVC)で中核のテスト、接続部と画面のテスト、validator が全件成功。
5. できた `Retro-LPF.vst3` の場所を報告し、利用者が ABILITY 6 で試聴する(§8 の A)。

---

## 11. 決めた理由、捨てた案、残る点

### 11.1 調査(docs/research 01〜04)から採った物と変えた物

| 事 | 調査の案 | この設計 | 理由 |
|---|---|---|---|
| 構造 | 1 極 × N、-12 は転置 Sallen-Key、-18 / -24 はラダー、θ で調律(01、04) | そのまま採用 | 3 つの Slope で部品と歪みの場所を共用でき、効き方がそろう |
| 低域の補償 | 入力 ×(1 + 0.5k)(01)/ 帰還の中(04) | 帰還の中 | 04 の指摘どおり。低音が飽和を通らない |
| 飽和の高さと発振の強さ | L = 1、5 % 超え(-6.4 dBFS) | L = 0.7、3 % 超え(-11.8 dBFS) | 安全(§5 の 1) |
| 飽和の関数 | `std::tanh` か有理式の近似(02) | 有理式だけ。導関数もその式の物 | 速く、コンパイラーで結果が変わらず、Newton の収束の理屈がそのまま成り立つ |
| Cutoff の上限 | 40 kHz、`0.45 fs` で止める(01、02) | 20〜40 kHz を「開ける区間」にし、1/g を直線で下げる | 40 kHz で止めるだけでは、96 kHz のホストで全開が素通しにならない(-24 dB で 20 kHz が -3.1 dB)【確。再現済み】 |
| 高い所の Resonance | 何もしない | 10〜20 kHz で上限を下げる | 安全(§5 の 2)。04 の食い違い 4(18 kHz で折り返し -57 dB)も、その条件自体が無くなる |
| 鳴り続ける発振 | 余韻は無限と答える(02) | -80 dBFS 以下が 1 秒で緩め、入力が 0 なら 4 秒で 0 | 安全(§5 の 4)。「無音を入れたら無音」と軽さも満たす |
| 出力の飽和、リミッター | 入れるなら最後に、既定オフ(02) | 入れない。±16 の丸めだけ | §5 の理由 6 |
| 内部の計算倍率 | 2 倍。88.2 kHz 以上は 1 倍も可(02) | 常に 2 倍 | 切り替えの分岐と、遅れの値の変化を無くす |
| つまみの平滑 | Cutoff は log2、Resonance は k で(02) | Cutoff は log2、Resonance はつまみの値で | k は N で式が違う。つまみの値なら 1 本で済む |
| オートメーション | 点を直線でつなぐ(02) | 接続部で 1 サンプルごとに直線(SP と同じ) | 動いている実装がある |
| Slope の切り替え | 2 つ並走させ、状態を写して 10 ms で混ぜる(02) | 並走だけ採用。状態は写さず、60 ms で混ぜる | 写すと膨らむ(§5 の理由 1)。混ぜる長さを延ばせば、写さなくても切り替えの音は同じか、より小さい(§11.4)。状態を共有して出口だけ混ぜる案は Resonance 90 % で -36 dB と悪かった【確】 |
| 壊れた値 | 入力と状態の有限値チェック、FTZ/DAZ(02) | 採用。大きすぎる入力(|x| > 16)も 0 にする | 1e30 のような有限の壊れた値でも、後に残らない |

### 11.2 捨てた案

| 案 | 採らない理由 |
|---|---|
| 出力にリミッターやソフトクリップ | §5 の理由 6 |
| 直流カット | 普段の低音を変える。出る直流は小さい(§3.4) |
| 発振の音量を高さで変える | 定数が増える。上限の高さを決めるほうが単純 |
| 入力の大きさを追って Resonance を動かす | エンベロープは第一版でやらない物。無音かどうかだけ見る |
| 無音の時の絞りを、入力が戻った時に 2.5 ms や 50 ms で戻す | 50 ms は休符明けの頭が 3〜8 dB 痩せる。2.5 ms でも 0.2〜0.7 dB 痩せる。すぐ戻しても雑音は -108 dBFS 以下で、式も一番短い【確】 |
| -80 dBFS 以下が 4 秒続いたら処理を休む(数えを 1 つにする) | 小さい入力(ディザー、消えかけの余韻)を消してしまう。休むのは入力が厳密に 0 の時だけにした |
| 再生開始でフィルターの状態を消す | 鳴っている生の入力が途切れる(§4.3) |
| 開ける区間を 4 乗で開く(第一版)、smoothstep でつなぐ(レビュー案) | 4 乗は上端の 4〜7 % が無反応で、角で雑音が出る。smoothstep は両端で傾きが 0 になり、上端の手前が聞こえない変化になる。1/g の直線は式が一番短く、端から端まで一様に効く |
| Cutoff の上限を 25〜30 kHz に下げる、80 kHz に上げる | 1/g の直線なら 40 kHz のままで無反応の区間が無い。区間を狭めると、同じ変化が短いつまみの動きに詰まる。範囲は REQUIREMENTS の値のまま |
| 高い所の Resonance を掛け算で絞る(第一版) | 発振と関係のない中くらいの Resonance まで 10 kHz から痩せる。上限(`min`)なら発振の上限は同じで、音は残る |
| Slope の切り替えで、いつも新しい側を 0 から始めて **10 ms** で混ぜる | 低い Cutoff で「ボッ」が出る。60 ms に延ばせば収まるので、その形を採用した(§3.6、§15) |
| 段をずらして写す(3 段目の状態を 2 段目に、など) | 膨らみは減るが、Resonance 0 でも低い Cutoff で切り替えの「ボッ」が出る(200 Hz の正弦、fc 30 Hz で、写すだけなら 0 dB の所が定常の +22 dB)【確】 |
| 4 倍以上、ADAA、直線位相の FIR、12 係数 | 02 の結論どおり。レビューでも過剰な所は無いとされた |
| Slope を `menu`(一覧)にする(第一版) | 利用者が案 B を選んだ |
| バイパスのパラメータ | つまみは 3 つだけ(CONCEPT)。ホストのバイパスで足りる |

### 11.3 設計時に確かめた事

試作は一時置き場に作り、リポジトリには入れていない(`eng.h` が §3 の式の試作、`t1`〜`t10.cpp` が測定。`eng_v1.h` は第一版)。double、g++ -O2、聴いてはいない。「再現済み」は、レビューの 2 体が文面だけから書いた別の実装で同じ値を出した物。

### 11.4 既知の限界

- **折り返しの最悪**: 44.1 kHz、0 dBFS で 22 kHz まで倍音のあるノコギリ波、Cutoff 7.5〜8 kHz、-18 dB、Resonance 90 % で約 -39 dB(折り返しが Cutoff のすぐ近くに落ち、山で持ち上がる)。同じ入力で Cutoff 10 kHz なら -50 dB、5 kHz なら -59〜-75 dB、2 kHz なら -69 dB 以下(1100 Hz の場合)。音程が 3100 Hz だと Cutoff 1 kHz でも -37 dB になるが、出力全体が小さく、折り返しは最大で約 -73 dBFS。最悪どうしで、-12 dBFS なら約 -54 dB、48 kHz なら約 -52 dB(ノコギリ波 440 / 1000 / 1100 Hz、Cutoff 2〜17 kHz を 250 Hz 刻みで測った)。0 dBFS の時だけ目立つので、仕組みは足さず試聴で確かめる。原因の半分は、20.5 kHz より上の入力が 2 倍に上げる時に残ること。
- **直流**: 非対称の大きい入力で最大 -27 dBFS(§3.4)。
- **速い Cutoff の動きと高い Resonance**: 山が帯域を横切る時に高い成分が出る(200 → 40000 Hz の飛び、Resonance 70 % で、4 kHz より上に -51 / -44 / -45 dB。-12 / -18 / -24 dB の順。受け入れのレビューの実測)。山が通る音で、段ではない。
- **Cutoff を上げながら Resonance を下げる同時の飛び**: Cutoff は約 17 ms、Resonance は約 66 ms で着くので、高い Resonance から飛ばすと、残った山が帯域を横切って短い「ピュン」が出る。200 Hz、90 % → 8 kHz、0 %(200 Hz の正弦、-12 dBFS)で、4 kHz より上に -43 / -36 / -37 dBFS、約 5 ms。70 % からなら -83 dBFS 以下。Resonance を 90 % のまま飛ばした時(-16〜-23 dBFS)よりは小さい(受け入れのレビューの実測)。
- Resonance 0 の時、-3 dB の点は Cutoff の 0.64 / 0.51 / 0.44 倍(-12 / -18 / -24 dB)。同じ 1 極を並べる形の性質で、そのままにする。
- Resonance を上げると、-18 / -24 dB は低域が最大 5 dB 下がる(`kLowComp`)。
- 遅れは 3 サンプルと申告するが、高い音ほど少し余分に遅れる。
- Resonance は 75 % 付近で山が約 40 dB に達し、そこから上はほとんど変わらない(試聴で決めた。§3.3)。
- **Resonance が強い時の Cutoff の飛び**: 0 dBFS、200 Hz の正弦で、4 kHz より上に、Resonance 50 % で 200 ↔ 4000 Hz の飛びは -42 dB、全開をまたぐ飛びは -22 dB(E11 の (d))。80 % では -11 dB 前後。飛んだ先で強い山が鳴り出す音で、上限の平滑を 10 ms に延ばしても変わらなかった。つまみを手で回す時や、直線のオートメーションでは飛びにならない。
- **Resonance が強い時の Slope の切り替え**: 高い Cutoff では、新しい側の山が鳴り出す音が残る。山 -12 dBFS の低い和音、Cutoff 8 kHz で、73 / 80 / 90 % の順に -66 / -44 / -27 dBFS(レビューの実測)。0 dBFS の正弦での上限は E13 で守る。倍音の多い音では目立たない。
- この節の、Resonance の % を添えた数値は、特に断りがなければ前の曲線(`kResCurve` 2)で測った物。同じ効き方になる位置は、前の 30 / 50 / 70 / 90 % が今の約 17 / 30 / 46 / 73 %。折り返しと直流は、`kSatLevel` を上げた今のほうが小さい(折り返しの最悪は 44.1 kHz で -56 dB)。
- **Slope の切り替え**: 新しい側は 0 から育つ。両方を鳴らし続けて混ぜた理想との差は、200 Hz の正弦、Cutoff 1 kHz で、入力に対して Resonance 0 / 50 / 70 / 90 % の順に -78 / -80 / -61 / -19 dB、Cutoff 60 Hz で -45 / -42 / -27 / -12 dB。Resonance 90 % では余韻が長く、「ポン」と聞こえうる。発振はいったん消えて育ち直す。状態を写して 10 ms で混ぜる形と比べると、Resonance 30 % 以上では測った全条件(入力 40 / 60 / 200 Hz、Cutoff 20 Hz〜1 kHz)で同じか小さい。Resonance 0 では差が増えるが、入力より 25 dB 以上小さい。
- **和音の濁り**: Cutoff のすぐ近くに低い和音があり、Resonance が高いと、山を頭打ちにする飽和で音どうしの混ざった成分が出る。110 / 139 / 165 / 220 Hz の和音(山 -12 dBFS)、Cutoff 200 Hz で、Resonance 50 % は -39 / -46 / -44 dB、70 % は -26 / -38 / -36 dB(-12 / -18 / -24 dB の順。受け入れのレビューの実測)。Cutoff 1 kHz なら -74 dB 以下。山と発振を小さく抑える代償で、直さない。
- 20 Hz 付近の発振は育つのに数秒かかる。

### 11.5 耳と実機で確かめる事
§8 の A。加えて、ABILITY 6 がオートメーションを「直線の点」と「段」のどちらで渡すかは未確認(どちらでも破綻しない作り)。

---

## 12. 要求への提案

第一版の提案 1〜5 と、下の 1 と 2 は REQUIREMENTS.md に反映済み。

1. (反映済み)「安全」の「聞こえる高さだけ(約 11.5 kHz まで)」→ **「約 11 kHz まで」**。式から 10,984 Hz で、レビューの実測も同じ。
2. (反映済み)「道具として」の「入力が無音になったら、4 秒以内に無音になる」→ **「入力が無音(-80 dBFS 以下)になったら、発振は数秒で消える。入力が完全に 0 なら、4 秒以内に出力も完全に 0 になる」**。小さい入力を消さないようにしたため。
3. (第一版の提案 6 のまま)発振を完全に無くす選択肢もある(`kOscOver = 0`)。→ 試聴で、発振は残すと決まった。
4. Cutoff の範囲(20 Hz〜40 kHz)と「20 kHz から上は全開にするための区間」は**今の文のままでよい**。無反応の区間は、カーブの直しで無くなった。

「壊れた値が来ても、次の音から元に戻る」は今の文のままで合う(壊れたサンプルを 0 として扱うので、後に残らない)。

## 13. 仮定

- 公開は画面まで入った後。版は 0.1.0。
- 利用者の普段のサンプルレートは 44.1 か 48 kHz(96 kHz 以上でも動き、安全の保証も同じ)。
- 入出力はモノラルどうしとステレオどうしだけ。
- 画面の細部(押せる範囲、文字の位置)は案 B の html と Beeper の `view_area` のとおり。
- 再生開始では何もしない。`setProcessing(true)` では状態を消す。
- 実装とレビューの担当は DECISIONS のとおり Opus。

---

## 14. 設計レビュー(2026-12-30)の指摘と採否

報告は `docs/research/05_review_sound.md`(音)、`05_review_safety.md`(安全)、`05_review_integration.md`(整合)。番号は各報告のもの。

| 指摘 | 採否 | 直した所、または理由 |
|---|---|---|
| 音 1、安全 2: 休符明けに Resonance が抜ける | 採用 | 入力が戻ったら `idleLevel` をすぐ 0 に(§3.6)。2.5 ms 案と比べ、すぐ戻すほうが痩せず(0.1 dB 対 0.2〜0.7 dB)、雑音も -108 dBFS 以下で差が無い。E20 を追加。`idleLevel` は休む時にも 0 にすると明記 |
| 音 2、安全 5: 「直流は 0」は誤り | 採用(記述) | §3.4、§5 の 3 を「発振だけの時」に限り、非対称の入力での値を書いた。直流カットは足さない。S3 は発振だけを測ると明記 |
| 音 3、安全 7: 発振の上限は約 11.0 kHz | 採用 | §5 の 2、C2。REQUIREMENTS の文は §12 の 1 |
| 音 4: E2、E10、E4、E11 が文面どおりでは落ちる | 採用 | E2 は -80 dBFS と細かい探索、E10 は直流を除く、E4 は発振しない範囲と Hann 窓、E11 は Resonance を指定 |
| 音 5: 開ける区間の角と雑音 | 採用(別の式) | 4 乗をやめ、1/g の直線に(§3.3)。smoothstep より式が短く、上端の手前も効く。200 ⇄ 40000 Hz の飛びは -82 dB、10 kHz の正弦での 20 ⇄ 40 kHz は 2 kHz 以下に -106 dB【確】。E11 (b) を追加 |
| 音 6: 高域の絞りを `min` に | 採用 | §3.3。発振の上限は同じ(S2、C2)。70 % の山は 12 kHz まで残る【確】 |
| 音 7: 90 % の山の値、§11.4 の折り返しの文 | 採用 | 約 40 dB に。§11.4 を実測に合わせた |
| 音 参考: E1 の上限すれすれ | 採用 | 合格を ±1.0 dB に |
| 音 疑い: 休んでいる間の Slope 変更 | 採用 | 手順 2 で `cur` も揃える。E14 に追加 |
| 安全 1: 16 bit のディザーで発振が止まらない | 採用 | `kIdleThreshold` を 1e-4 に。S4 (b) を追加。代償と、保証しない雑音の大きさを §5 に書いた |
| 安全 3: 「入力 + 6 dB」は 0 dBFS 付近だけ | 採用(記述) | 保証を絶対値の形(入力 + 1.0)に改め、小さい入力ほど dB では大きく持ち上がること、位相で山が変わることを §5 の 5 に書いた。S5 に小さい入力を足した |
| 安全 4: 発振中の Slope 切り替えで膨らむ | 採用(仕組みで直す) | 発振中だけ新しい側を 0 から始める(§3.6 の手順 4)。記述で済ませる案より、条件 1 つで保証が言い切れる。S1b を追加 |
| 安全 6: 壊れた値が +19 dBFS で出る、S8a が通らない | 採用 | 有限でないか |x| > 16 の入力は 0 に。S8a は「0 に置き換えた時と一致」に |
| 安全 8: 片方だけ止めても止まらない | 採用(記述) | 保証しない事に足した |
| 安全 参考: 「必ず聞こえる」は言い過ぎ | 採用 | 「多くの人に聞こえる」に |
| 安全 参考: `kResFadeLoHz` 6000、`kSatLevel` 0.5 | 今は変えない | 試聴で比べる候補として §3.7 と §8 の A に書いた |
| 安全 参考: ±16 の丸めが働く入力がある | 採用(記述) | 「S6 の条件で働かない」に限った |
| 安全 参考、整合 14: 再生開始の reset | 採用(仕組みを減らす) | 再生開始を見るのをやめた(§4.3)。SP が見る理由(0.5 秒かけて動く値)がこちらには無い |
| 安全: §5 の 6 の「+9 dB」 | 採用(記述) | 「入力 × 3 + 1.0」に。小さい入力も S6 に足した |
| 整合 1: 段階 0 に test が無く ctest が失敗する | 採用 | 段階 0 に `test_engine.cpp` を 1 件 |
| 整合 2: build-win.sh の対象 | 採用 | 段階 0 は `rlpf_core_tests`、段階 5+6 が `rlpf_plugin_tests` を足す |
| 整合 3: SP のままではモノラルが無音 | 採用 | §4.2 に変更点を列挙。P3 に追加 |
| 整合 4: 表示と読み戻しの矛盾 | 採用 | 丸めた後の値で段を選ぶ(§2)。R3 に境目を追加 |
| 整合 5: S8a が合格できない | 採用 | 安全 6 と同じ |
| 整合 6: F3 と S6 に口が無い | 採用 | `tick` に `newtonSteps`。S6 は「16 未満」 |
| 整合 7: P4 のビット一致は保証できない | 採用 | 許容 1e-6、位置 0 に点 |
| 整合 8: Cutoff 上端の無反応の区間 | 採用(カーブで直す) | 音 5 と同じ。範囲は 40 kHz のまま(§11.2)。README にも区間の説明を書く(§7) |
| 整合 9: 中核が MSVC で試されるのが遅い | 採用 | 段階 4 の終わりに build-win.sh |
| 整合 10: test_gui.cpp はそのままでは通らない | 採用 | §6.3 に 3 区分 |
| 整合 11: CoreParameter は Beeper の物 | 採用 | §4 |
| 整合 12: 「1 行も変えない」と衝突 | 採用 | 「マウス、ホイール、キーを処理する本体」に限った(§6.2) |
| 整合 13: 時間の試験が揺れる | 採用 | `RLPF_TIMING=1` の時だけ合否 |
| 整合 15: worktree の前に commit | 採用 | §9 の頭に書いた |
| 整合 16: 段階 3 の確認コマンド | 採用 | commit の後に `test -z` |
| 整合 17: レビュー役の同時ビルド | 採用 | 段階 7 は build-win.sh を走らせない |
| 整合 C: `kOffline`、版を上げる担当、`host.h`、-24 dB の決定時期 | 採用 | P4、段階 0、段階 5+6、§2 と §8 の A |

退けた指摘は無い。ただし直し方をレビューの案から変えた物が 4 つある(音 5 は smoothstep でなく 1/g の直線、安全 2 は 2.5 ms でなくすぐ、安全 4 は記述でなく仕組み、整合 14 は副作用の明記でなく取りやめ)。

---

## 15. 実装で測って直した所(段階 4〜8、2026-12-30)

| 直した所 | 数値の根拠 |
|---|---|
| §3.6 の手順 4、§3.7、§5 の 1: 写さない条件を `kOscStart`(0.95)から `kFreshFrom`(0.8。段階 8 でさらに 0.6)に | 0.95 では、入力 -70 dBFS、Cutoff 25 Hz、Resonance 90 / 94 % の Slope の連打が +0.9 / +1.8 dBFS まで育ち、§5 の 1 と 6 の両方を破る |
| §5 の 1: 余韻が残る間の一度の切り替えを例外として書いた | Resonance を 100 % から下げた直後の切り替えで最大 -4.9 dBFS(20 Hz)。前の条件(0.95)では -3.1 |
| §5 の 6、S6: 「× 3 + 1.0」を「× 4 + 1.0」に。S6 の間隔に 512 と 4096 を足した | 32 サンプルごとでは平滑が追いつかず、つまみの端まで届かない(0 dBFS の入力で 1.0〜1.4 しか出ない)。4096 では ±4 の 2 値で 13.3 となり、13 を超えた。全開で動かさなくても 3.8 倍になる(2 倍の行き帰りの位相。§5 の理由 5) |
| S2: 2 秒後でなく 0.9 秒後から | 2 秒後では無音の時の絞りが先に発振を消すので、§3.3 の上限を外した実装でも合格してしまう |
| S8c: 厳密な 0 も測る。比べる相手を小さい入力(1e-5)にし、2 倍を 1.5 倍に | 1e-30 の直流だけでは状態が極小値にならず、FTZ/DAZ を外した実装でも合格した。普段の音と比べると、無音の時の絞りが約 2 秒間係数を作り直す手間(極小値とは無関係)だけで 1.5〜2.0 倍になる |
| S4 (b): ディザーを山 6.1e-5 に | §5 の理由 4 が無音とみなすと書いている大きさに合わせた |
| §3.6: 「次の setParam はすぐ効く」の印を無くし、`silent` で兼ねる | 休んでいる間に Slope を変え、次のサンプルから音が来ると、第二版の手順では混ぜてしまい E14 に合わない。兼ねると両方が同じ仕組みで済む |
| §4.2(段階 5): 出力の無音の印に「書いた出力がすべて 0」の条件を足した | `isSilent()` だけでは、途中で鳴り終わったブロックにも立つ。5 秒のブロックの頭に 0.5 を 1 サンプル入れると、音が出ているのに印が立ち、ホストが音を捨てうる |
| §6.2(段階 6): ボタンが点く条件を `round(値 × 2)` から `normalizedToPlain` に | 段の間の正規化値で、点くボタンと鳴る Slope が食い違う。0.3 なら音は -12 dB(`floor(0.3 × 3)` = 0)、`round(0.6)` = 1 で -18 dB が点く。0.7 でも音は -24 dB、ランプは -18 dB |
| §3.7、§5 の 1(段階 8): `kFreshFrom` を 0.8 から 0.6 に | 0.8 を決めた試験は 50 ms ごとの乱数だけだった。約 1/4 周期の等間隔では、Resonance 79.9 % で +2.4 dBFS まで育ち、止めた後も -4.6 dBFS で鳴り続ける。線形の計算での境目は 0.65 と 0.66 の間 |
| §8 の E12(段階 8): ハイパスを 3 倍重ね、-55 を -105 dB に | 前の -62 dB は鳴り続ける 1 kHz の発振の漏れで、つまみを動かさなくても同じ値だった。平滑を 4 倍速くすると -92 dB、2 倍で -104.3 dB になり、どちらも落ちる |
| §8 の E10、§11.4(段階 8): 44.1 kHz の折り返しの最悪を約 -39 dB に、試験に 8 kHz を追加 | 前は Cutoff 2 kHz と 10 kHz だけを測り、7.5〜8 kHz の谷を見落としていた |
| §2(段階 8): `isSaved` を無くした | どこからも読まれず、false にしても保存される。3 つとも保存するので要らない |
| §3.6、§3.4、§3.7、§5 の 1(受け入れ): 状態を写すのをやめ、`kFreshFrom` を無くし、`kSlopeFadeMs` を 10 から 60 に。使わない段を回し続けるのもやめた | `kFreshFrom` 0.6 でも、Resonance と Slope を合わせて往復させると -3.4 dBFS まで膨らみ、-4.6 dBFS で続いた(保証は -4)。10 ms では Cutoff 8 kHz、Resonance 90 % の切り替えが -30 dB。写さず 60 ms にすると -11.7 dBFS と -57 dB |
| §3.6(受け入れ): Resonance の上限も滑らかにする。E11 に (c) を追加 | Cutoff を全開から 200 Hz に飛ばすと、Resonance 50 % で 4 kHz より上に -37 dB のプチッが出た。前の試験は、全開をまたぐ飛びを Resonance 0 でしか測っていなかった |
| §5 の 5、S5(受け入れ): 「+ 1.0」を「+ 1.2」に。高い矩形波を試験に追加 | 44.1 kHz、7.3 kHz の帯域を絞らない矩形波、Cutoff 9.6 kHz、-18 dB、Resonance 100 % で +1.09。前は 48 kHz の限られた高さだけを測っていた |
| §3.6、§3.7、§5 の 1(受け入れの 2 回目): Resonance の平滑だけを 2.5 ms から 10 ms に(`kResSmoothMs`)。S1b に (e) と (f) を追加 | Cutoff 20 Hz で Resonance だけを往復させると -0.3 dBFS まで育って続いた。前からある抜け道で、それまでの探索は Slope の切り替えに寄っていた。7.5 / 10 / 15 ms で -19 / -33 / -48 dBFS |
| §3.7、§5 の 1・4・5・6(試聴 3 回目): `kResCurve` 4、`kSatLevel` 2.8、`kOscOver` 0.0019、`kIdleCut` 0.6。保証は「+ 1.2」を「+ 3.5」、「× 4 + 1.0」を「× 4 + 2.0」に | 利用者が Resonance の効きがおとなしいと感じ、5 段階を聴き比べて版 E を選んだ。発振の定常の大きさは L と超える量の組で前と同じ(約 -11.7 dBFS)。`kIdleCut` は、0.3 のままだと止めた後の発振が消え切らない(S4)。`kIdleFadeMs` は、急に切れないよう 50 から 300 に。試聴した版 E との違いはこの 2 つだけで、音が止まって 1 秒たつまでは同じ音 |
| §8 の F2、E2、E9、E11、E13(試聴 3 回目): Resonance の位置を、前と同じ効き方になる所へ移した。E11 に (d) を追加。F3 は -100 を -90 dB、E11 (c) は -57 を -55 dB に | 曲線が急になり、前の 50〜90 % は境目のすぐ近くに当たる。強い効きでの段は消せないので、大きさだけを守る |
| §8 の S1、S1b、S5、S6(試聴 3 回目の後の安全のレビュー): Cutoff と同じ高さの小さい音、Cutoff の 0.84〜0.92 倍の音、決まった周期の往復を試験に追加。S1b の種を小さくした | 前の試験は入力を Cutoff の 1 倍と 1/3 倍でしか測らず、一番大きくなる約 0.88 倍を見落としていた。種が大きいと、その余韻だけで長く -11 dBFS を超え、育つ物と見分けにくい |
