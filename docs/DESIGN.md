# 基本設計(第一版)

上流は CONCEPT.md、REQUIREMENTS.md、DECISIONS.md。この文書はそれらを変えず、実装者が迷わない形に落とす。
判断の基準は CONCEPT の設計原理(音はなるべくよく、でも複雑にしない)。変えたほうがよいと考えた要求は、末尾の §12 に提案として書いた。

印の意味:
- 【確】 設計時の試作(§11.3)で数値を確かめた。
- 【見】 見込み。最初の実装で測り、合わなければこの文書の値を直す(テストを緩める前に、設計の誤りを疑う)。
- 【耳】 耳で決める値。`core/src/tuning.h` の 1 か所に集めてある(§3.7)。

お手本は 2 つ。どちらも同じ作者、同じ SDK、同じ作り方で、部品をそのまま写して名前を変える。
- **Retro-PC-Beeper**(`/home/shuraba_p/projects/retro-pc-beeper`、以下 Beeper): 画面、数値入力、パラメータ表、ビルド、CI、配布。
- **SimplePanner**(`/home/shuraba_p/projects/SimplePanner`): エフェクトとしての接続部(音声の入出力、オートメーションの直線、再生開始時の扱い)。

---

## 1. 構成

### 1.1 三つの層(Beeper と同じ)

| 層 | 役割 | 依存 |
|---|---|---|
| 中核 `rlpf_core` | 音のすべてと、パラメータ表 | C++17 標準ライブラリだけ。WSL の g++ でテストする |
| 接続部 `plugin/` | VST3 の呼び出しを中核の呼び出しに変える。音の計算をしない | VST3 SDK |
| 画面 `plugin/gui/` | 絵と操作。パラメータの読み書きだけ | VSTGUI |

### 1.2 ディレクトリ

```
CMakeLists.txt              RLPF_BUILD_PLUGIN(Windows で ON)、RLPF_SANITIZE
core/
  include/rlpf/params.h     パラメータ表(§2)
  include/rlpf/engine.h     中核の公開インターフェース(§3.1)
  src/tuning.h              耳で決める定数(§3.7)
  src/coeffs.h .cpp         つまみの値 → 係数(§3.3)
  src/filter.h              飽和と 1 サンプルの計算(§3.4)。ヘッダーだけ
  src/halfband.h            2 倍の行き帰り(§3.5)。ヘッダーだけ
  src/params.cpp  src/engine.cpp
  tests/                    main.cpp spectrum.h alloc_counter.* test_*.cpp
plugin/
  ids.h                     プラグイン ID(今の値を引き継ぐ)
  plugin.h .cpp  process_block.h .cpp  state.h .cpp  factory.cpp
  gui/                      editor / views / value_entry / layout_generated.h(生成物)
  resource/                 editor.uidesc(生成物)、plugin.ico
  tests/                    main.cpp test_plugin.cpp test_gui.cpp
ui/                         mock.html(絵の原本) gen_layout.py test_gen_layout.py
tools/                      sdk.lock fetch-sdk.sh build-win.sh
packaging/                  make-zip.sh version.sh test_packaging.sh README.txt
third_party/doctest/        Beeper から写す
.github/workflows/ci.yml
```

名前空間は `rlpf`、CMake のターゲットは `rlpf_core` `rlpf_core_tests` `rlpf_plugin` `rlpf_plugin_tests` `Retro-LPF`。

---

## 2. パラメータ

表は `core/include/rlpf/params.h` に 1 か所だけ持つ。宣言の形は Beeper の `rpb/params.h` と同じ(`ParamInfo`、`paramTable`、`findParam`、`clampPlain`、`normalizedToPlain`、`plainToNormalized`、`plainToText`、`textToPlain`)。`kParamCount = 3`、`pitchBendToBipolar` と `intervalSyncQuarters` は無い。

```cpp
enum class ParamId : std::uint32_t { Cutoff = 100, Resonance = 101, Slope = 102 };
enum class Slope { Db12 = 0, Db18 = 1, Db24 = 2 };   // 番号がそのまま実値
```

| ID | 名前 | 実値の範囲 | 初期値 | 段階 | カーブ | 表示 |
|---|---|---|---|---|---|---|
| 100 | Cutoff | 20〜40000 Hz | 40000 | 連続 | 指数 `Hz = 20 × 2000^正規化値` | 下の表 |
| 101 | Resonance | 0〜100 % | 0 | 連続 | 直線 | `50.0 %` |
| 102 | Slope | 0 / 1 / 2 | 0 | 3 択(`stepCount` 2、`kIsList`) | — | `-12 dB` `-18 dB` `-24 dB` |

- 3 つとも `kCanAutomate`、状態に保存する(`isSaved`)。
- **公開後に変えない物**: プラグイン ID、上の ID・範囲・カーブ・段階、状態の形式(§4.4)。名前と表示の文字は変えられる。
- 20 kHz から上の 1 オクターブは「開ける区間」(§3.3)。表示は実値のまま出す。

Cutoff の表示(`plainToText`):

| 実値 | `withUnit = true` | `withUnit = false`(入力欄に最初に入れる文字。常に Hz) |
|---|---|---|
| 100 未満 | `20.0 Hz` | `20.0` |
| 1000 未満 | `632 Hz` | `632` |
| 10000 未満 | `1.25 kHz` | `1250` |
| それ以上 | `12.5 kHz` | `12500` |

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

表示を読み戻すと同じ表示になること(全パラメータ、端と中間)もテストする。

---

## 3. 音の計算

### 3.1 中核の公開インターフェース

```cpp
// core/include/rlpf/engine.h
namespace rlpf {

class Engine {
public:
    static constexpr int kLatencySamples = 3;                 // §3.5
    // 入力が無音になってから出力が厳密に 0 になるまでのサンプル数の上限。prepare の前でも呼べる。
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
    // 状態がすべて 0 で、入力が無音のままなら出力が 0 だけになる状態か(§5 の 7)。
    bool isSilent() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;    // 確保はコンストラクターだけ
};

}
```

- サンプル位置は呼び出し順で表す(Beeper、SimplePanner と同じ)。どう区切って `process` を呼んでも、同じ呼び出し列なら出力はビット単位で同じ。
- 計算は double、入出力は float。乱数、時計、処理モードを使わない。

### 3.2 信号の流れ

```
入力 → 壊れた値の手当て(§5 の 8)→ 2 倍に上げる → フィルター(2 回)→ 半分に下げる → 上限の手当て → 出力
```

- つまみの値は、ホストのサンプルごとに平滑化し(§3.6)、動いている間だけ係数を作り直す。左右は同じ係数、状態は別。
- 内部の計算倍率は常に 2 倍。ホストのサンプルレートで切り替えない(単純さと、どのレートでも同じ振る舞いのため)。

### 3.3 つまみの値 → 係数(`coeffs`)

```cpp
// core/src/coeffs.h
namespace rlpf {
struct Coeffs { double G; double k; };   // G = g/(1+g)。k は帰還量
// Cutoff が高い所で Resonance を絞る倍率(1〜0)。
double resonanceScaleAt(double cutoffHz) noexcept;
// stages は 2 / 3 / 4。amount は効かせる Resonance の量(0〜1。つまみの値 × 絞りの倍率)。
Coeffs makeCoeffs(int stages, double cutoffHz, double amount, double internalRate) noexcept;
}
```

```
resonanceScaleAt(fc):
  t = clamp( log2(fc / kResFadeLoHz) / log2(kResFadeHiHz / kResFadeLoHz), 0, 1 )
  return 1 - t²(3 - 2t)

makeCoeffs(N, fc, ρ, fs):                       // fs は内部のレート(ホストの 2 倍)
  if fc > kOpenFromHz:  fc = kOpenFromHz × (fc / kOpenFromHz)^kOpenPower     // 開ける区間
  fc = min(fc, kMaxRatio × fs)
  q = min(ρ / kOscStart, 1)
  θ = (π/2) × (1 - (1 - q)^kResCurve)            // 0 = 山なし、π/2 = 発振の境目
  N = 2:    k = 2 - 2cosθ                       A = 1
  N = 3,4:  k = ( sinθ / sin(θ + π/N) )^N       A = sin(π/N) / sin(θ + π/N)
  k = k × (1 + kOscOver × max(0, (ρ - kOscStart) / (1 - kOscStart)))
  g = tan(π × fc / fs) / A                      // 必ず tan の後で A を割る
  return { g/(1+g), k }
```

- θ で結ぶので、どの Slope でも同じつまみ位置で山の高さと余韻がほぼそろう(小信号、fc 1 kHz、r = 0.5 / 0.7 / 0.9 で、低域に対する山が 3 つの Slope とも約 3 / 12〜13 / 38 dB)【確】。A で割るので、山と発振の高さがいつも fc に来る。
- 発振する k は N = 2 / 3 / 4 で 2 / 8 / 4。`ρ = kOscStart` がちょうど境目。
- **開ける区間**: TPT(台形積分)の 1 極は g → ∞ でただの導線になる。20 kHz より上では実効のカットオフを 4 乗で急に上げ、全開で `0.49 × fs` に張り付かせる。全開の特性は 44.1 / 48 / 96 kHz、3 つの Slope のどれでも 20 Hz〜20 kHz で -0.01 dB 以内【確】。上限を単に 40 kHz にするだけだと、ホストが 96 kHz の時 -24 dB で 20 kHz が -3.1 dB 落ちる【確】ので採らない。
- **高い所で Resonance を絞る**: 10 kHz から絞り始め、20 kHz で 0。理由は §5 の 2(聞こえない発振を作らない)と、Cutoff 全開なら Resonance の位置によらず素通しにするため。

### 3.4 フィルター(`filter`)

```cpp
// core/src/filter.h(全部 inline)
namespace rlpf {
double saturate(double x) noexcept;        // |x| < 3: x(27 + x²)/(27 + 9x²)、ほかは ±1
double saturateSlope(double x) noexcept;   // |x| < 3: ((9 - x²)/(3(3 + x²)))²、ほかは 0(saturate の導関数)
struct Stages { double s[4] = {0, 0, 0, 0}; };
// 内部レートの 1 サンプル。stages = 2 / 3 / 4。出力は stages 段目の出力。
double tick(Stages& st, int stages, double x, const Coeffs& c) noexcept;
}
```

同じ 1 極ローパスを 4 個並べ、N 段目の出力を取り、帰還の取り方を N で変える。歪みは帰還の 1 か所だけ。

```
tick(st, N, x, {G, k}):
  b = 1 - G;  L = kSatLevel;  c = kLowComp
  N = 2:                                         // 転置 Sallen-Key。帰還は +k·L·sat((y1 - y2)/L)
    a  = k·G·b
    c0 = G·b·x + b·b·s0 - b·s1
    d  = c0 / (1 - a)                            // 線形の解から始める
    2 回:  z = d/L;  d -= (d - a·L·sat(z) - c0) / (1 - a·sat'(z))
    u  = x + k·L·sat(d/L)
  N = 3, 4:                                      // ラダー。帰還は -k·L·sat((yN - c·x)/L)
    S  = Σ_{i<N} G^(N-1-i)·b·s[i]                // 例 N=3: G²b·s0 + G·b·s1 + b·s2
    a  = k·G^N
    c0 = G^N·x + S - c·x
    w  = c0 / (1 + a)
    2 回:  z = w/L;  w -= (w + a·L·sat(z) - c0) / (1 + a·sat'(z))
    u  = x - k·L·sat(w/L)
  y = u;  out = 0
  i = 0..3:  v = (y - s[i])·G;  y = v + s[i];  s[i] = y + v;  if i == N-1: out = y
  return out
```

- **N 段より後ろの段も回し続ける**(N 段目の出力を入力にして)。Slope を上げた時に、新しい段の状態が今の音に合っている。
- 境界: `k = 0` なら帰還の項が厳密に 0 で、完全に線形(Resonance 0 では歪まない)。N = 2 の分母 `1 - a` は `a = k·G·b ≤ 2.06 / 4` なので 0.48 以上。N = 3, 4 の分母は 1 以上。`sat` は単調で、正の側で上に凸なので、線形の解から始める Newton は解を飛び越えずに近づく。収束判定も予備の解法も置かない。
- **低域の補償は帰還の中**(`yN - c·x`)。入力を持ち上げる形(入力 × (1 + c·k))と小信号の特性は同じで、低音が飽和を通らない。Resonance を上げた時の低域は -12 dB で 0、-18 dB で最大 -5.0 dB、-24 dB で最大 -4.4 dB【確】。
- **歪みは `k·L·sat(·/L)`**(飽和してから k を掛ける)。L は飽和の高さで、発振の音量(§5 の 1)と、大きい入力で山が頭打ちになる強さを決める。
- 低音の濁り(94 Hz、fc 1 kHz、2〜9 次の合計)【確】: 0 dBFS で、-12 dB は -68 dB 以下、-18 dB は -59 dB 以下、-24 dB は -54 dB 以下(どれも Resonance 50〜100 % の最悪)。-12 dBFS ではそれぞれ -91 / -83 / -78 dB 以下。Resonance 0 は -290 dB 以下。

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
- 往復の遅れは 1 kHz で 2.97 サンプル(44.1 / 48 / 96 kHz)【確】。`kLatencySamples = 3` を申告する。高い音ほど少し余分に遅れる(直線位相ではない)。
- 4 倍以上、ADAA、直線位相の FIR は採らない(§10)。

### 3.6 Engine の 1 サンプル

状態(`Impl`): サンプルレート、目標値(Cutoff の log2、Resonance 0〜1、Slope)、平滑の 2 段 × 2、今の段数 `cur` と前の段数 `old`、混ぜる位置 `fade`(0〜1)、チャンネルごとの `Stages` 2 つ(今用と前用)と `Halfband` 2 つ、無音の数え `idleCount`、絞り `idleLevel`、`silent`、「次の setParam はすぐ効く」の印。

```
process の頭: FTZ/DAZ を立て、終わりで戻す(§5 の 8)

ホストの 1 サンプルごとに:
 1. 入力を読む。有限でなければ 0、範囲は ±kHardLimit に丸める。
    両チャンネルとも |x| ≤ kIdleThreshold なら idleCount += 1、そうでなければ idleCount = 0、silent = false
 2. silent なら: 平滑の値を目標に揃え、出力に 0 を書いて次のサンプルへ
 3. 平滑: a = 1 - exp(-1 / (kSmoothMs/1000 × fs))
      p1 += a(目標 - p1);  p2 += a(p1 - p2)      // Cutoff は log2(Hz)、Resonance は 0〜1 で
    |目標 - p2| が 1e-9 未満になったら p1 = p2 = 目標(止まった後は係数を作り直さない)
 4. Slope: fade ≥ 1 かつ 目標の段数 ≠ cur なら
      old = cur;  cur = 目標;  fade = 0;  前用の Stages ← 今用の Stages(写す)
    fade < 1 なら fade = min(1, fade + 1 / (kSlopeFadeMs/1000 × fs));  m = fade²(3 - 2·fade)
 5. 無音の時の絞り: 目標 = (idleCount > kIdleHoldSec × fs) ? 1 : 0
      idleLevel += (1 - exp(-1 / (kIdleFadeMs/1000 × fs))) × (目標 - idleLevel)
 6. fc = 2^p2(Cutoff);  ρ = p2(Resonance) × resonanceScaleAt(fc) × (1 - kIdleCut × idleLevel)
    係数 = makeCoeffs(cur, fc, ρ, 2·fs)。混ぜている間は old の係数も作る
    (3〜5 のどれも動いていなければ、前のサンプルの係数を使う)
 7. チャンネルごとに: up → 2 つの内部サンプルそれぞれで
      y = tick(今用, cur, x, 係数)
      混ぜている間: y = m·y + (1 - m)·tick(前用, old, x, old の係数)
    → down
 8. 出力: 有限でなければ 0 を書き、このブロックの終わりで reset 相当(状態を 0 に)。±kHardLimit に丸める
 9. idleCount ≥ kTailSec × fs になったら: 全部の状態を厳密に 0 にし、silent = true
```

- 混ぜている最中に Slope がまた変わったら、終わるまで待ってから次へ進む(手順 4 の条件がそれ)。
- `reset()` の直後は `cur = old = 目標`、`fade = 1`、平滑は目標値、`idleLevel = 0`、`idleCount = 0`、`silent = true`(状態が 0 なので)。
- `isSilent()` は `silent` を返す。

### 3.7 耳で決める定数(`core/src/tuning.h`)

実装のほかの場所に数値を直接書かない。試聴後はこのファイルと、この表だけを直す。

| 定数 | 初期値 | 意味 | 動かせる範囲(安全のテストが守らせる) |
|---|---|---|---|
| `kSatLevel` | 0.7 | 飽和の高さ L。大きいほど山が頭打ちになりにくく、歪みが減り、発振が大きくなる | `kOscOver` と組で、発振が -11 dBFS 以下(§5 の 1) |
| `kOscOver` | 0.03 | つまみ最大で、発振の境目を何割超えるか。0 にすると発振しない | 同上 |
| `kOscStart` | 0.95 | 発振が始まるつまみ位置 | 自由 |
| `kResCurve` | 2 | Resonance の効き方の曲線。大きいほど手前から効く | 自由 |
| `kLowComp` | 0.5 | 低域の補償。0 = 補償なし(最大 -19 dB)、1 = 痩せない | 0〜1 |
| `kResFadeLoHz` / `kResFadeHiHz` | 10000 / 20000 | Resonance を絞り始める高さ / 0 になる高さ | 12.5 kHz 以上で発振しない(§5 の 2) |
| `kOpenFromHz` / `kOpenPower` | 20000 / 4 | 開ける区間の始まりと急さ | 全開で素通し(§8 の E6) |
| `kSmoothMs` | 2.5 | つまみの平滑(1 段あたり) | 自由 |
| `kSlopeFadeMs` | 10 | Slope を混ぜる長さ | 自由 |
| `kIdleThreshold` | 3e-5(約 -90 dBFS) | これ以下を無音とみなす | 自由 |
| `kIdleHoldSec` | 1.0 | 無音がこれだけ続いたら Resonance を緩める | `kTailSec` 以内に -140 dBFS 未満(§5 の 4) |
| `kIdleCut` / `kIdleFadeMs` | 0.3 / 50 | 緩める割合と速さ | 同上 |

耳で決めない定数(同じファイル): `kTailSec = 4.0`、`kHardLimit = 16.0`(+24 dBFS)、`kMaxRatio = 0.49`。

公開後は、上の値を変えると既存の曲の音が変わる。変える前に利用者に確かめる。

---

## 4. 接続部

SimplePanner の `plugin/`(`plugin`、`process_block`、`state`、`factory`、`CoreParameter`)を土台にし、名前と下の違いだけを直す。

### 4.1 入出力
- 入力 1 本、出力 1 本。モノラルどうし、ステレオどうしを受ける。ほかは断り、ステレオどうしに直して答える。32 bit float のみ。イベント入力なし。
- モノラルでは `process(in, nullptr, out, nullptr, n)`。無音の印が付いた入力チャンネルは `nullptr`(無音)で渡す。
- 分類は `Fx|Filter`、クラス名 `Retro-LPF`、ベンダー `Hal@shurabaP`、版は CMake の `project(VERSION)`。プラグイン ID は今の `plugin/ids.h` のまま。
- バイパスのパラメータは持たない(ホストのバイパスに任せる)。

### 4.2 process の流れ
SimplePanner の `processBlock` と同じ。
- **オートメーション**: 点と点の間を直線とみなし、直線の途中は 1 サンプルごとにその位置の値を `setParam` する(規格どおり。区切る大きさで結果が変わらない)。Slope も同じ道を通る(`normalizedToPlain` が最も近い段にする)。その後ろで中核が平滑化する。
- `numSamples == 0` や出力なしの呼び出しでは、変更だけ適用する。
- 出力の無音の印: ブロックの終わりに `isSilent()` なら全チャンネルに立て、そうでなければ 0。

### 4.3 止める、始める
- `setActive(true)`: `prepare(サンプルレート)`。
- `setProcessing(true)` と、再生が始まった瞬間(`ProcessContext::kPlaying` の立ち上がり): 次の `process` の頭で `reset()`。残っていた余韻や発振を消し、再生のたびに同じ状態から始める(再生と書き出しで同じ音)。SimplePanner の `needsReset_` と `watchTransport` の形。`startFresh` は要らない。
- `getLatencySamples()` は `Engine::kLatencySamples`。`getTailSamples()` は `Engine::tailSamplesFor(サンプルレート)`(`setActive` の前にも答えられる)。

### 4.4 状態保存
Beeper と同じ形式で、先頭の 4 文字だけ違う。

```
char[4] "RLPF" / int32 版 = 1 / int32 個数 n / n 回: uint32 パラメータ ID, float64 実値
```

読み込み: 知らない ID は読み飛ばす、無い ID は初期値、範囲外と非数は `clampPlain`、先頭が違えば失敗で何も変えない。受け渡しは `std::atomic<double>` と目印(Beeper、SimplePanner と同じ)。

---

## 5. 安全(スピーカーと耳)

利用者の言葉: 「やむを得ないけどスピーカー壊れるようなのは避けたい。」

### 結論

**発振そのものを小さく、聞こえる高さだけに、入力がある間だけにする。リミッターは足さない。** プラグインが新しく作り出す音(発振、山、壊れた値)を仕組みで抑え、入力より大きくなる量に上限を持たせる。再生の音量そのものは守れない。

| | 心配 | 対策 | 保証する値 | 印 |
|---|---|---|---|---|
| 1 | 発振の音量 | 帰還の飽和の高さ L と、境目を超える量を小さく取る | 発振の定常の山は **-11 dBFS 以下**(初期値で -11.8 dBFS。Slope、Cutoff、サンプルレートによらず同じ) | 【確】 |
| 2 | 聞こえない高さの発振(ツイーター) | 10 kHz から Resonance を絞る | **Cutoff 12.5 kHz 以上では発振が続かない**(初期値で約 11.5 kHz まで)。20 kHz 以上では山も無い | 【確】 |
| 3 | 低すぎる発振、直流 | Cutoff の下限が 20 Hz。帰還は直流で発振しない形 | 発振は 20 Hz 以上。入力が直流を含まなければ、定常の出力の直流は 0(発振中の平均が山の -60 dB 以下。実測 -78 dB 以下) | 【確】 |
| 4 | 音を止めた後も鳴り続ける | 入力が 1 秒無音なら Resonance を 3 割緩め、余韻を消す | 入力が止まって **4 秒以内に出力が厳密に 0**(2.2 秒で -140 dBFS 未満) | 【確】 |
| 5 | 山で大きくなる音 | 帰還が ±k·L で頭打ち | 0 dBFS 以下の入力で、つまみ固定なら出力の山は **入力の山 + 6 dB 以下**(実測の最悪 +5.0 dB) | 【確】 |
| 6 | つまみを急に回した時 | 平滑化、Slope は 10 ms で混ぜる | 全つまみを乱数で動かし続けても出力の山は **入力の山 + 9 dB 以下**(実測の最悪 +7.3 dB。+12 dBFS の入力で +18.8 dBFS) | 【確】 |
| 7 | 無音から勝手に鳴る | 雑音の種を入れない | 状態が 0 で入力が 0 なら、どの設定でも出力は厳密に 0 | 【確】 |
| 8 | 壊れた値 | 入力の非数を 0 に、入力と出力を ±16(+24 dBFS)に丸める。出力が非数なら状態を消す。FTZ/DAZ | 出力は常に有限で ±16 以内。壊れた値の次のブロックから正常 | 【見】 |

### 理由

1. **発振の音量**。発振の振幅は、帰還の飽和が「境目を超えた分」を打ち消す所で決まるので、`2·L·√(1 - 1/(1 + kOscOver))` でほぼ決まる(L = 0.7、0.03 で 0.24 = -12.4 dBFS。実測 -11.8 dBFS)。Cutoff にもサンプルレートにもよらない【確: 20 Hz〜10 kHz、44.1 / 96 / 192 kHz】。-12 dBFS は、普通の音源の山と同じか小さい大きさ。調査の案(L = 1、5 % 超え)は -6.4 dBFS で、純音としては大きすぎると判断した。20 Hz 付近は育つのに数秒かかる。
2. **聞こえない発振**。危ないのは、聞こえないので気づかず、音量を上げたまま鳴らし続けること。発振を約 11.5 kHz までに限れば、鳴っていれば必ず聞こえる。ホストが 96 kHz 以上でも同じ(上限は Hz で決めている)。44.1 / 48 kHz では、下げる時のフィルターも 22〜24 kHz より上を 95 dB 落とす。副産物として、折り返しの最悪の条件(18 kHz の強い山)も無くなる。
3. **低い発振と直流**。-18 / -24 dB の帰還は負帰還で、`w + a·sat(w) = c0` は単調なので、直流で張り付く点が無い。-12 dB の帰還は `y1 - y2` で、直流では 0。直流のカットは入れない(ローパスは直流を通す物で、入れると低音の位相が変わる)。
4. **鳴り続ける音**。発振は「やむを得ず認めるもの」で、音源として使う物ではない。入力が続く間だけ鳴れば足りると判断した。入力が約 -90 dBFS 以下のまま 1 秒たつと、Resonance を 3 割緩め(境目のかなり手前になる)、余韻が消える。20 Hz、Resonance 最大、どの Slope でも、止まってから 2.2 秒で -140 dBFS 未満【確】。4 秒で状態を厳密に 0 にする。これで「無音を入れたら無音が出る」が、発振中からでも成り立ち、鳴っていないものは負荷にならず、余韻の長さもホストに正しく答えられる。再生を始めた時にも状態を消す(§4.3)。
5. **リミッターを足さない理由**。(a) 出力を一律に抑える物は、普段の音を変える(熱い入力を全開で通しただけで潰れる)。(b) 山と発振は、帰還の飽和ですでに頭打ちになっている。足すなら「働かない時は 1 ビットも変えない」形しか許されないが、その形で意味のある上限(0 dBFS 付近)を置くと、0 dBFS を超える入力を素通しできなくなる。(c) 最後の ±16 の丸めは、+12 dBFS までの入力では一度も働かないことを試験で確かめる(乱数の試験の最悪が +18.8 dBFS)。**普段の音は変えない。** 働くのは壊れた値の時だけ。

### 保証しない事(プラグインだけでは防げない)

- **再生の音量**。-12 dBFS の発振でも、アンプを大きく上げていれば耳にもツイーターにも強い。8〜11 kHz の純音を長く鳴らすのは、音楽よりツイーターに厳しい(音楽は高域のエネルギーが小さい前提で作られているため)。発振させる時は音量を控えめに、は説明書に書く。
- **入力にある物**。入力の直流、超音波、0 dBFS を超える大きさはそのまま通る(ローパスなので高域は減るだけ)。山は入力の高域を最大 +6 dB 持ち上げる。
- **後ろの段**。後ろのプラグインやフェーダーで上げた分。
- **無音とみなせない入力**。-90 dBFS より大きい雑音が入り続けていれば、発振は止まらない。
- **ホストが process を呼ばない間**。呼ばれなければ何も出さないが、状態は残る。再開時に `setProcessing` も再生開始も来ないホストでは、止めた時の発振の続きが鳴る(4 秒以内に消える)。

---

## 6. 画面

Beeper の画面にそろえる(筐体、配色、つまみとスイッチの形、下端の案内、数値入力)。仕組みもそのまま使う: 絵の原本は `ui/mock.html`、`ui/gen_layout.py` が `plugin/gui/layout_generated.h` と `plugin/resource/editor.uidesc` を作り、VSTGUI の `VST3Editor` で描く。位置・大きさ・色を C++ に直接書かない。

- **写す物**: Beeper の `ui/mock.html`、`ui/gen_layout.py`、`ui/test_gen_layout.py`、`plugin/gui/` 全部、`plugin/resource/gen_icon.py`、`plugin/tests/test_gui.cpp`。
- **外す物**: 部品の種類 `slide` と `push`、Interval Mode で薄くする仕掛け(`Dimmable`、`isDimmed`、`PartState::isDim`)。使わない描画関数とテストも消す。
- **つまみと数値入力の手触り**: `KnobView`、`value_entry`、`Editor` のマウスとキーの扱いは 1 行も変えない(縦ドラッグ、ホイール、Shift で細かく、ダブルクリックで初期値、右クリックで数値入力、Esc だけが取り消し)。数値入力の対象は Cutoff と Resonance。
- **Slope は `menu`**(Beeper の Sync の選択と同じ部品。クリックで 3 択の一覧)。新しい部品を作らないため。

配置(mock.html の JSON。色の表、`entry`、`font` は Beeper と同じ。細部は mock をブラウザーで見て整えてよい):

```json
{ "width": 600, "height": 276, "lowerY": 252,
  "items": [
    { "type": "title", "x": 24, "y": 46, "size": 26, "solid": "Retro-", "striped": "LPF" },
    { "type": "louver", "x": 328, "y": 20, "w": 248, "lines": 6, "pitch": 6 },
    { "type": "panel", "x": 24, "y": 72, "w": 368, "h": 168, "label": "FILTER" },
    { "type": "panel", "x": 408, "y": 72, "w": 168, "h": 168, "label": "SLOPE" },
    { "type": "knob", "param": 100, "x": 70, "y": 106, "w": 92, "h": 92, "label": "Cutoff" },
    { "type": "knob", "param": 101, "x": 254, "y": 106, "w": 92, "h": 92, "label": "Resonance" },
    { "type": "menu", "param": 102, "x": 447, "y": 138, "w": 90, "h": 28, "label": "Slope", "labelY": 213 },
    { "type": "hint", "x": 300, "y": 266, "size": 11,
      "text": "Drag / Wheel: adjust     Shift: fine     Double-click: reset     Right-click: type a value" } ] }
```

- つまみの下の値は `plainToText(id, 実値)`、入力欄の最初の文字は `withUnit = false`(§2)。mock.html の中の表示と読み方も §2 に合わせる。
- `uidesc` が読めなければ `createView` は `nullptr` を返し、ホストの標準のつまみに任せる(Beeper と同じ)。

---

## 7. ビルドと配布

Beeper の DESIGN §8 と同じ。違う所だけ書く。
- `tools/build-win.sh`: ビルドの対象に `rlpf_core_tests` `rlpf_plugin_tests` を足し、両方を走らせてから validator(Beeper の同名スクリプトの形)。作業場所は今のまま `retro-lpf-work`。同時に 1 つだけ走らせる。
- CMake: ルートと `core/`、`plugin/` は Beeper の 3 つを写し、名前を直す。SDK の設定の表(Beeper §8.2)は同じ。中核に `-ffast-math` や `/fp:fast` を付けない。
- CI: Beeper の `ci.yml` を写す(core: ubuntu、サニタイザー付き。plugin: windows-2022、テスト、validator、zip。タグで Releases)。
- 配布物: `Retro-LPF-<版>-win64.zip`(`Retro-LPF.vst3/`、`README.txt`、`LICENSE.txt`、`THIRD-PARTY-NOTICES.txt`)。NOTICES は Beeper の内容に **HIIR(WTFPL、係数の出どころ)** を足す。
- `packaging/README.txt` に、入れ方、操作、**発振させる時は音量を控えめに**(§5)を書く。

---

## 8. 試験

種類: **U** 中核(WSL の g++、サニタイザー付き。CI では MSVC でも)/ **P** 接続部(Windows)/ **G** 画面(Windows)/ **L** `gen_layout.py`(WSL)/ **V** validator / **A** 利用者の試聴。

測り方の約束(U): 既定は 48 kHz、モノラル。周波数特性は -60 dBFS の正弦を 1 点 DFT で測る(`spectrum.h`)。「山」は絶対値の最大。発振の試験は、0.5 の正弦を 200 サンプル入れて止め、`kIdleHoldSec` に達する前の区間で測る(無音の時の絞りが働く前)。長く測る時は -80 dBFS の白色雑音を入れ続ける。

### `core/tests/test_params.cpp`
| # | 項目 | 合格 |
|---|---|---|
| R1 | 表の ID、範囲、初期値、段階、カーブを固定値と照合 | 一致 |
| R2 | 正規化 ↔ 実値の往復、端、非数、範囲外 | 往復誤差 1e-9 以内。非数は初期値 |
| R3 | §2 の表示の表、読み方の表を全部。表示 → 読み戻し → 表示 | 一致 |

### `core/tests/test_coeffs.cpp`
| # | 項目 | 合格 |
|---|---|---|
| C1 | ρ = `kOscStart` で k = 2 / 8 / 4、ρ = 0 で k = 0、A の端の値(N=3 で √3、N=4 で 1) | 1e-9 以内 |
| C2 | `resonanceScaleAt`: 10 kHz 以下で 1、20 kHz 以上で 0、単調 | 厳密 |
| C3 | 開ける区間: Cutoff 最大で G ≥ 0.96(44.1〜192 kHz)。20 kHz の前後で G が連続 | 【確】 |
| C4 | 全つまみの範囲を細かく走査 | G が 0〜1、k が有限で 0 以上、N=2 で k·G·(1-G) < 0.6 |

### `core/tests/test_filter.cpp`、`test_halfband.cpp`
| # | 項目 | 合格 |
|---|---|---|
| F1 | `saturate`: 奇関数、単調、|x| ≥ 3 で ±1、0 での傾き 1、`saturateSlope` が数値微分と一致 | 1e-6 以内 |
| F2 | 小信号(1e-4)の周波数特性を、双一次変換の式と比べる。N=2/3/4、fc 100 / 1k / 10k、ρ 0 / 0.5 / 0.9 | ±0.05 dB(式の値が -80 dB より上の範囲)【見】 |
| F3 | Newton 2 回と 40 回の差。0 dBFS の矩形波、ρ 0.9、fc 1k / 5k / 20k | -100 dB 以下【見。調査 04 で -122 dB】 |
| F4 | k = 0 で、出力が線形の計算とビット単位で一致 | 一致 |
| H1 | 行き帰りだけの特性: 20 Hz〜20 kHz(44.1 kHz) | ±0.01 dB【確】 |
| H2 | 下げる側の阻止: 内部レートで 0.27〜0.5 fs の正弦 | -90 dB 以下【見。HIIR の表で 94.9 dB】 |
| H3 | 1 kHz の位相の遅れ | 3 ± 0.1 サンプル【確: 2.97】 |

### `core/tests/test_engine.cpp`(音と道具としての要求)
| # | 要求 | やり方 | 合格 |
|---|---|---|---|
| E1 | 傾き | fc 500 Hz、Resonance 0、4 → 8 kHz の差 | 12 / 18 / 24 dB ± 0.5 【見】 |
| E2 | 効き方がそろう | fc 1 kHz、小信号。Resonance 50 / 70 / 90 % で、低域に対する山の高さ | 3 つの Slope の差が 1.5 dB 以内。山の位置が 70 % 以上で fc ± 3 %【確】 |
| E3 | 低音が痩せすぎない | 94 Hz、fc 1 kHz、Resonance 100 % | 通過ゲインが -12 dB: ±0.2 dB、-18 / -24 dB: -5.5 dB 以上【確】 |
| E4 | 濁らない | §3.4 の低音の濁りの条件 | 0 dBFS: -65 / -55 / -50 dB 以下、-12 dBFS: -85 / -78 / -73 dB 以下(-12 / -18 / -24 dB の順)【確】 |
| E5 | Resonance 0 では歪まない | 0 dBFS と +12 dBFS、94 Hz と 5 kHz | -120 dB 以下【確】 |
| E6 | 全開なら素通し | Cutoff 最大。Resonance 0 と 100 %、3 つの Slope、44.1 / 48 / 96 kHz、20 Hz〜20 kHz | ±0.1 dB【確: -0.01 dB】。+12 dBFS の正弦でも同じ |
| E7 | 初期値 | 作った直後の設定で E6 と同じ | 同じ |
| E8 | 発振の音程 | Resonance 100 %、fc 100 / 1k / 5k / 10k、44.1 / 48 / 96 kHz | fc ± 3 セント【確: ±1】 |
| E9 | Cutoff がレートで変わらない | fc 1 kHz、Resonance 70 % の山の位置と高さを 44.1 / 48 / 96 kHz で | 位置 ±1 %、高さ ±0.3 dB【見】 |
| E10 | 折り返し | 0 dBFS の帯域制限ノコギリ波 1100 Hz、Resonance 90 %、20 kHz 以下の倍音以外 ÷ 全体 | 48 kHz: fc 2k で -85 dB、10k で -55 dB 以下。44.1 kHz: fc 2k で -60 dB、10k で -45 dB 以下【確: -95 / -65 / -70 / -52】。-12 dBFS では各 10 dB 以上良い【見】 |
| E11 | Cutoff の飛び | 200 Hz の正弦、200 ⇄ 4000 Hz、8 位相。4 kHz より上の山(2 次ハイパス 2 段) | -70 dB 以下【確: -77】 |
| E12 | Resonance の飛び | 同上、0 ⇄ 100 %、fc 1 kHz | -55 dB 以下【確: -62】 |
| E13 | Slope の切り替え | 同上、全組み合わせ | Resonance 50 % 以下で -90 dB 以下、90 % で -58 dB 以下【確: -97 / -64】 |
| E14 | Slope の連打 | 混ぜている最中に 2 回切り替える | 最後の値に着く。E13 の 90 % の合格値を守る |
| E15 | 区切り非依存 | 同じ入力と `setParam` の列を 1 / 17 / 64 / 512 / 4096 で | ビット単位で一致 |
| E16 | 平滑 | `reset` 直後の `setParam` はすぐ効く。`process` の後の `setParam` は 20 ms 以内に 99 % 着く | そのとおり |
| E17 | ステレオ | 左だけに入力 | 右が厳密に 0。モノラル(`outR = nullptr`)は左と同じ出力 |
| E18 | 確保なし | `setParam` と `process` の最中 | `operator new` が 0 回 |
| E19 | 負荷 | 48 kHz ステレオ 10 秒、Resonance 100 %、Cutoff を動かし続ける | 記録する。開発機で実時間の 5 % 以下【確: 試作で 2.1 %】 |

### `core/tests/test_safety.cpp`(§5 の表の番号と対応)
| # | やり方 | 合格 |
|---|---|---|
| S1 | 発振の定常の山。3 つの Slope × fc 100 / 1k / 5k / 10k × 44.1 / 48 / 96 kHz | -11 dBFS 以下、かつ -14 dBFS 以上(発振はする)【確: -11.8】 |
| S2 | fc 12.5k / 16k / 20k / 40k で同じ事をし、2 秒後の山 | -80 dBFS 以下【確】 |
| S3 | 発振中(fc 20 / 100 Hz)の 1 秒の平均 | 山の -60 dB 以下【確: -78】 |
| S4 | 0.9 の矩形波(fc と同じ高さ)を 4 秒入れて止める。fc 20 / 100 / 1k、Resonance 94 / 100 % | 止めて 3 秒後から -140 dBFS 未満、4 秒後から厳密に 0 で `isSilent()` が真【確: 2.2 秒】 |
| S5 | 0 dBFS の正弦(fc)、矩形(fc、fc/3)、白色雑音。Resonance 50〜100 %、fc 100 / 1k / 8k | 出力の山が +6 dBFS 以下【確: +5.0】 |
| S6 | 32 サンプルごとに全つまみを乱数、雑音と矩形の混ぜ物、0 と +12 dBFS、44.1 と 96 kHz、各 30 秒 | 全部有限。山が入力 + 9 dB 以下。**±16 の丸めが一度も働かない**(丸めを外した計算と一致)【確: +7.3 / +6.8 dB】 |
| S7 | `reset` 後、入力 0、全設定の組み合わせ | 出力が厳密に 0、`isSilent()` が真 |
| S8a | 入力に NaN、±Inf、1e30 を 1 サンプル | 全出力が有限で ±16 以内。次のブロックから正常(50 ms 後に、入れなかった場合との差が -60 dB 以下)【見】 |
| S8b | `setParam` に NaN、±Inf、範囲外。`prepare` に 0、負、NaN | 落ちない。出力が有限 |
| S8c | 音の後に無音 10 秒(Cutoff 最大と最小) | 1 ブロックの時間が通常の 2 倍以内(極小値で重くならない)【見】 |

### `plugin/tests/test_plugin.cpp`(P)、`test_gui.cpp`(G)、ほか
| # | 項目 | 合格 |
|---|---|---|
| P1 | パラメータ 3 つの名前、範囲、段階、初期値、文字の変換(`getParamStringByValue` / `getParamValueByString`、壊れた文字で例外を漏らさない) | 中核の表と一致 |
| P2 | 状態: 書いて読んで一致、知らない ID、欠け、範囲外、壊れた先頭 | §4.4 のとおり |
| P3 | 配線: モノラルどうし、ステレオどうしを受け、ほかを断る | そのとおり |
| P4 | オートメーション: 同じ直線を 64 / 512 / 4096 のブロックで | 出力がビット単位で一致 |
| P5 | `setProcessing(true)` と再生開始で状態が消える。遅れ 3、余韻が `tailSamplesFor` | そのとおり |
| P6 | 無音の印: 無音のままなら立つ。音の後 4 秒で立つ。無音の印が付いた入力は無音として扱う | そのとおり |
| P7 | process の最中に確保 0 回。プラグイン ID が固定値と一致 | そのとおり |
| G | Beeper の `test_gui.cpp` から、残した部品(つまみ、menu、数値入力、案内、倍率)のテストをそのまま通す。対象のつまみは Cutoff と Resonance、menu は Slope | 全部通る |
| L | `ui/test_gen_layout.py`。生成し直して差分が無い | 通る |
| V | validator | 全件成功 |

### 利用者の試聴(A)
ABILITY 6 での読み込み、音声の入出力、標準のつまみ表示は確かめない(DECISIONS)。試聴だけ:
1. `tuning.h` の【耳】の値(§3.7)。特に `kSatLevel`、`kLowComp`、`kResCurve`、高い所の絞り、無音の時の絞り。
2. -24 dB を残すか(REQUIREMENTS)。
3. 発振の大きさと、止めた後の消え方が安心できるか(§5)。
4. 画面の見た目が Beeper とそろっているか。

---

## 9. 実装の段階表

各段階は「失敗するテストを書く → 通す → 整える」。前の段階のテストは通ったままにする。commit は段階ごと、push はしない。`tools/build-win.sh` を使う段階(0、5、6、7)は同時に走らない並びにしてある。

| 段階 | 作る物 | 担当するファイル | 依存 | 先に書くテスト | 終わりの条件と確認のコマンド |
|---|---|---|---|---|---|
| **0 土台** | 構成と、この文書どおりのヘッダー(宣言だけ)。中核の中身は仮(`process` は素通し、ほかは空)。今の検証用プラグインはそのままビルドできる状態を保つ | ルートと `core/` の `CMakeLists.txt`、`core/include/rlpf/*.h`、`core/src/tuning.h` `coeffs.h` `filter.h` `halfband.h`、仮の `core/src/*.cpp`、`core/tests/main.cpp` `spectrum.h` `alloc_counter.*`、`third_party/doctest/`、`tools/build-win.sh`、`.github/workflows/ci.yml`、`.gitignore` | なし | 空のテスト 1 つ | 下の「中核の確認」が通る。`tools/build-win.sh` で validator が全件成功 |
| **1 パラメータ** | §2 | `core/src/params.cpp`、`core/tests/test_params.cpp` | 0 | R1〜R3 | 中核の確認(`-R test_params`) |
| **2 部品** | §3.3〜§3.5 | `core/src/coeffs.cpp` `filter.h` `halfband.h`、`core/tests/test_coeffs.cpp` `test_filter.cpp` `test_halfband.cpp` | 0 | C1〜C4、F1〜F4、H1〜H3 | 中核の確認(`-R "test_coeffs\|test_filter\|test_halfband"`) |
| **3 絵と配布まわり** | §6 の mock と生成物、§7 の配布 | `ui/*`、`plugin/gui/layout_generated.h`、`plugin/resource/*`、`packaging/*`、`THIRD-PARTY-NOTICES.txt`、`README.md` | 0 | L、`packaging/test_packaging.sh` | `python3 ui/test_gen_layout.py && python3 ui/gen_layout.py && git status --porcelain ui plugin/gui plugin/resource`(差分なし)、`bash packaging/test_packaging.sh`。mock.html をブラウザーで開き、Beeper と並べた画像を報告に付ける |
| **4 Engine** | §3.6、§5 | `core/src/engine.cpp`、`core/tests/test_engine.cpp` `test_safety.cpp` | 1、2 | S1〜S8、E1〜E19 | 中核の確認(全部)。【見】の合格値は実測を報告に書く |
| **5 接続部** | §4。画面はまだ無し(`createView` は `nullptr`) | `plugin/CMakeLists.txt`、`plugin.h` `plugin.cpp` `process_block.*` `state.*` `factory.cpp`、`plugin/tests/main.cpp` `test_plugin.cpp` | 4 | P1〜P7 | `tools/build-win.sh`(中核と接続部のテスト、validator 全件成功) |
| **6 画面** | §6 の部品 | `plugin/gui/editor.*` `views.*` `value_entry.*`、`plugin/tests/test_gui.cpp`、`plugin.cpp` の `createView` と `plugin/CMakeLists.txt` への追加だけ | 3、5 | G | `tools/build-win.sh`。画面の画像を mock と並べて報告に付ける |
| **7 通しの確認とレビュー** | 製品コードを書かない役。§10 の手順を全部走らせ、REQUIREMENTS の各行とテストを照らし、【見】の値の実測と食い違いを一覧にする | (報告のみ。直しは該当の段階の担当へ戻す) | 全部 | — | §10 が全部通る。食い違いが 0、または DESIGN の直しとして記録済み |

- **並行できるのは 1、2、3**(0 の後)。4 → 5 → 6 → 7 は順番。
- 規模: 実装 7 体 + レビュー 1 体。
- 段階 7 の後に利用者の試聴(§8 の A)。値が決まったら REQUIREMENTS → この文書の §3.7 → `tuning.h` → テストの順に直す。

**中核の確認**(WSL):

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DRLPF_SANITIZE=ON -DRLPF_BUILD_PLUGIN=OFF
cmake --build build --parallel && ctest --test-dir build --output-on-failure --no-tests=error
```

E19 と S8c(時間を測る物)は `-DCMAKE_BUILD_TYPE=Release -DRLPF_SANITIZE=OFF` のビルドでだけ合否を見る。

---

## 10. 全体を通した確認の手順

1. 中核の確認(上のコマンド、Debug + サニタイザー)。続けて Release でも。
2. `python3 ui/test_gen_layout.py`、`python3 ui/gen_layout.py` の後に `git status --porcelain` が空。
3. `bash packaging/test_packaging.sh`。
4. `tools/build-win.sh Release`: Windows(MSVC)で中核のテスト、接続部と画面のテスト、validator が全件成功。
5. できた `Retro-LPF.vst3` の場所を報告し、利用者が ABILITY 6 で試聴する(§8 の A)。

---

## 11. 決めた理由、捨てた案、残る点

### 11.1 調査(docs/research)から採った物と変えた物

| 事 | 調査の案 | この設計 | 理由 |
|---|---|---|---|
| 構造 | 1 極 × N、-12 は転置 Sallen-Key、-18 / -24 はラダー、θ で調律(01、04) | そのまま採用 | 3 つの Slope で部品と歪みの場所を共用でき、効き方がそろう |
| 低域の補償 | 入力 ×(1 + 0.5k)(01)/ 帰還の中(04) | 帰還の中 | 04 の指摘どおり。低音が飽和を通らない |
| 飽和の高さと発振の強さ | L = 1、5 % 超え(-6.4 dBFS) | L = 0.7、3 % 超え(-11.8 dBFS) | 安全(§5 の 1)。濁りは L = 1 より約 6 dB 増えるが §3.4 の値に収まる |
| 飽和の関数 | `std::tanh` か有理式の近似(02) | 有理式だけ。導関数もその式の物 | 速く、コンパイラーで結果が変わらず、Newton の収束の理屈がそのまま成り立つ |
| Cutoff の上限 | 40 kHz、`0.45 fs` で止める(01、02) | 20 kHz から上を「開ける区間」にし、`0.49 fs` まで | 40 kHz で止めるだけでは、96 kHz のホストで全開が素通しにならない【確】 |
| 高い所の Resonance | 何もしない | 10〜20 kHz で絞る | 安全(§5 の 2)。04 の食い違い 4(18 kHz で折り返し -57 dB)も、その条件自体が無くなる |
| 鳴り続ける発振 | 余韻は無限と答える(02) | 無音 1 秒で緩め、4 秒で 0 | 安全(§5 の 4)。「無音を入れたら無音」と軽さも満たす |
| 出力の飽和、リミッター | 入れるなら最後に、既定オフ(02) | 入れない。±16 の丸めだけ | §5 の理由 5 |
| 内部の計算倍率 | 2 倍。88.2 kHz 以上は 1 倍も可(02) | 常に 2 倍 | 切り替えの分岐と、遅れの値の変化を無くす |
| つまみの平滑 | Cutoff は log2、Resonance は k で(02) | Cutoff は log2、Resonance はつまみの値で | k は N で式が違う。つまみの値なら 1 本で済み、Slope を混ぜる時も共用できる |
| オートメーション | 点を直線でつなぐ(02) | 接続部で 1 サンプルごとに直線(SimplePanner と同じ) | 動いている実装がある。区切り非依存 |
| 係数の更新 | 毎サンプル、動いていない時は省く(02) | そのまま採用 | |
| Slope の切り替え | 2 つ並走させ、状態を写して 10 ms で混ぜる(02) | そのまま採用。加えて、N 段より後ろの段も常に回す | 状態を共有して出口だけ混ぜる案も試したが、Resonance 90 % で -36 dB と悪かった【確】。採用案は -64 dB |
| 02 の「|y| ≤ |x| + k·L」 | 直列型が前提(04 の食い違い 5) | 上限は実測で決め直した(§5 の 5、6) | |
| 壊れた値 | 入力と状態の有限値チェック、FTZ/DAZ(02) | 採用。加えて入出力を ±16 に丸める | 1e30 のような有限の壊れた値でも、次の音から戻る |

### 11.2 捨てた案

| 案 | 採らない理由 |
|---|---|
| 出力にリミッターやソフトクリップ | §5 の理由 5 |
| 発振の音量を高さで変える(高いほど小さく) | 定数が増える。上限の高さを決めるほうが単純で、聞こえることを保証できる |
| 入力の大きさを追って Resonance を動かす | エンベロープは第一版でやらない物。無音かどうかだけ見る |
| 直流カット | 普段の低音を変える。発振は直流を作らない形 |
| 4 倍以上、ADAA、直線位相の FIR、12 係数 | 02 の結論どおり。効果に対して負荷か遅れか式が増える |
| 状態を共有して出口だけ混ぜる Slope 切り替え | 上の表 |
| Slope 用の 3 段スイッチの新しい部品 | Beeper に無い部品を作らない。`menu` で足りる |
| バイパスのパラメータ | つまみは 3 つだけ(CONCEPT)。ホストのバイパスで足りる |
| Cutoff の上限を 80 kHz などに上げる | 表示が実感と離れ、低いレートでつまみの上端が効かない区間になる |

### 11.3 設計時に確かめた事

試作は `/tmp/claude-1000/s/763732193111/scratchpad/lpf_design/`(`eng.h` が §3 の式の試作、`t1`〜`t4.cpp` が測定。一時置き場で、消えることがある)。【確】の値はすべてここから。double、g++ -O2、聴いてはいない。

### 11.4 既知の限界

- **折り返しの最悪**: 44.1 kHz、0 dBFS で 22 kHz まで倍音のあるノコギリ波、Cutoff 10 kHz 付近、Resonance 90 % 以上で -50 dB 前後。-12 dBFS なら -60 dB 台、Cutoff 5 kHz 以下なら -70 dB 以下、48 kHz なら約 12 dB 良い。原因の半分は、20.5 kHz より上の入力が 2 倍に上げる時に残ること。4 倍にすれば減るが、負荷が倍になるので採らない。
- Resonance 0 の時、-3 dB の点は Cutoff の 0.64 / 0.51 / 0.44 倍(-12 / -18 / -24 dB)。同じ 1 極を並べる形の性質で、そのままにする。山と発振は Cutoff の高さに来る。
- Resonance を上げると、-18 / -24 dB は低域が最大 5 dB 下がる(`kLowComp` で変えられる)。
- 遅れは 3 サンプルと申告するが、高い音ほど少し余分に遅れる。
- Resonance の最後の 1 割は山が非常に高い(90 % で約 38 dB)。`kResCurve` と `kOscStart` で調整する。
- 20 Hz 付近の発振は育つのに数秒かかる。

### 11.5 耳と実機で確かめる事
§8 の A。加えて、ABILITY 6 がオートメーションを「直線の点」と「段」のどちらで渡すかは未確認(どちらでも破綻しない作りにしてある)。

---

## 12. 要求への提案(REQUIREMENTS.md は書き換えていない)

1. **「安全」の節に、決めた中身を書く**: 発振は -12 dBFS 程度、約 11.5 kHz まで、入力が止まれば数秒で消える。再生の音量は守れないこと。
2. **「無音を入れたら無音が出る」を「入力が無音になったら、4 秒以内に無音になる」に**。発振中でも成り立つようにしたため。
3. **「Resonance を最大近くまで上げると自己発振する」に「入力が続いている間」を足す**。音源としては使えなくなる。これが困る場合は `kIdleCut = 0` で元に戻せる(その代わり §5 の 4 を失う)。
4. **Cutoff の範囲を 20 Hz〜40 kHz と書き、「20 kHz から上は開けるための区間で、Resonance は効かない」を足す**。10 kHz から上で Resonance が弱まることも。
5. **遅れを 3 サンプル申告する**ことを「道具として」に足す(ホストが補正する)。
6. 発振を完全に無くす選択肢もある(`kOscOver = 0`。山は境目の直前まで上がる)。試聴で「発振は要らない」となれば、要求の「自己発振する」を外すだけで済む。

## 13. 仮定

- 公開は画面まで入った後。版は 0.1.0 から。
- 利用者の普段のサンプルレートは 44.1 か 48 kHz(96 kHz 以上でも動き、安全の保証も同じ)。
- 入出力はモノラルどうしとステレオどうしだけ。
- Slope の部品は `menu`、画面の大きさは 600 × 276。見た目は段階 3 の mock で利用者が確かめる。
- 再生開始のたびにフィルターの状態を消してよい(止めていた間の余韻は持ち越さない)。
- 実装の担当は DECISIONS のとおり Opus を仮置き。
