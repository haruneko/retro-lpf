# 03 既存の実装と、使い手から見た良さ

調査日: 2026-12-30。コードは読んだだけで、ビルドも試聴も測定もしていない。

印の意味:
- **[コード]** 公開コードを直接読んで確認した
- **[本文]** ページの本文を直接読んで確認した
- **[要約]** ページは開いたが、読み取りツールの要約と短い引用を通した確認(KVR などは直接取得が拒否されたため)
- **[推測]** 上の事実からの推測

## 1. 結論

1. **Naive LPF の 64bit 後継は存在する。** 同じ作者の **SCAMP**(1.3.2、Windows VST 32/64bit と Mac AU/VST)。作者のページに「Naive LPF と同じ高品質の音で、機能が多い」とある [本文]。シンセではなくフィルターのエフェクト。定価 69.95 ドル、2027-01-01 までのセールで 27.98 ドル、時間無制限の無料デモあり(ときどき音が途切れる)。VST3 版の記載はない。
2. **「64bit VST3 で 12/18/24 dB」の既製品もある。** TAL-Filter-2 が LP 24/18/12/6 dB を持つ(ただし LFO などの変調が中心で、シンプルな LPF ではない)。作る理由は「機能がない」ではなく「シンプルなものがほしい」になり、今のコンセプトと合う。
3. **Naive LPF の音の手がかりは「帰還ループと飽和を、高いサンプルレートでそのまま回す」こと。** 作者自身が brute force と呼び、透明さを目的にしていないと書いている。
4. **そのまま使えるコードは十分ある(MIT 系)。** ただし出来合いを 1 本持ってくるより、許諾のゆるい ZDF ラダーを土台に自分で書く方が合う。18 dB を持ち、歪み・補償・オーバーサンプリングまでそろった許諾のゆるい実装は、今回読んだ範囲になかった。

## 2. Naive LPF そのもの

### 作者の説明

| 事柄 | 内容 | 確度 |
|---|---|---|
| 今の扱い | 0.6.0 が現在も無料で配布中。「32 bit VST 2.3 only」、サポートと更新は終了 | [本文] A1 |
| 狙い | 現実のアナログ回路の動きに近づけ、計算を余分に使ってでも "analog feel" を出す。「"clean" や "transparent" なフィルターを意図していない」 | [本文] A1 |
| 名前 | 「今では "Not-So-Naive LPF" と呼ぶべき。実際はかなり sophisticated な実装だから」。命名の理由を直接説明した文は**見つからなかった** | [本文] A1 |
| レゾナンス | 反転した出力を入力へ帰還。上げると自己発振し、無入力でも非常に大きな音になりうる | [要約] K1, K2 |
| Stages | 1〜4 段。面の表記は -6 / -12 / -18 / -24 dB/oct | 画面の画像で確認 A2 |
| HPF | 原音から LPF 出力を引く方式 | [要約] K1 |
| Output Saturation | 0 dB を超える山を 0 dB 以下へ戻す。OFF から回すつまみ | [要約] K1、画像 A2 |
| Cutoff | ホストのサンプルレートのはるか上から 0 Hz まで | [要約] K1 |
| 内部レート | 「内部でそのサンプルレートまで処理しているので、cutoff もそこまで行く」 | [要約・引用] K3 |
| つまみの曲線 | 非線形。20 kHz が約 75% の位置 | [要約・引用] K3 |
| 全開の時 | cutoff 最大・レゾナンス 0 で「バイパスと同じ、完全に透明」。20 kHz とは聞き分けられる | [要約・引用] K3 |
| 高域の変な音 | 高いレゾナンスで cutoff が超音波域にあると、聞こえない音で回路が飽和して変な音が出る。本物も同じ、という立場 | [要約] K3 |

K3 のスレッドは製品名を本文に書いていないが、作者が「NaiveLPF の話はこちらで」と案内しているので Naive LPF の話と見ている [推測]。

画面のつまみ: Mode(HPF/LPF)、Stages、Input Trim、Output Saturation、Cutoff Frequency、Resonance、Envelope Amount(-10〜+10)、Attack Lag、Release Lag。

SCAMP のページには仕組みがより詳しい [本文] A3:
- 応答の「特徴づけ」ではなく、信号の流れをそのまま写す "brute force, simulation-based approach"
- 内部は "highly over-sampled rate"。倍率の数値は**見つからなかった**
- "real resonance feedback loop that actually 'rings'"
- 最も高い、超音波域の cutoff に強い山を作ると、本物に似た artifact が出る。普段は避けることを勧めている

### "Naive" の意味 [推測]
DSP では、連続時間の式を素直に差分へ置き換えた形を naive と呼ぶ(stmlib にも「Naive SVF」がある [コード])。作者の brute force の説明と合わせると、「1 サンプル遅れの帰還を含む素直な積分を、高いレートで回す」形だった可能性が高い。作者がそう述べた文は確認できていない。

### 使った人の声
- 好まれた点: 太くてオーガニック、ハードのよう(P1 [本文])。飽和が良い、「ドラムのビートを完璧に crunch する」、音が「really really really good」(K4 [要約])
- 不満: 96 kHz で CPU 負荷が "monumental"(作者は「設計上、重いエフェクト」と回答)、HP/LP の切り替えが面倒、3D の画面が読みにくい(K4 [要約])。cutoff が 60 kHz まで行くのは行き過ぎで、開く時に気を使う(K3 [要約])。FL Studio や LMMS で動かない、Ableton 8 が落ちた(P1 [本文])
- 直した不具合として作者が挙げたもの: cutoff 0 付近の **denormal** による CPU の跳ね上がり(K4 [要約])

### らしさの手がかり(再現が目標でなくても、音の良さとして使えるもの)
1. 飽和がループの中にあり、レゾナンスの山が自然に頭打ちになる
2. 高い内部レートで回す
3. 全開・レゾナンス 0 で、挿しても音が変わらない
4. 段数を切り替えられる
5. 自己発振まで届く

## 3. 実装の比較

| 実装 | 構造 | 歪みの位置 | オーバーサンプリング | レゾナンスの補償 | つまみの範囲 | 平滑化 |
|---|---|---|---|---|---|---|
| JUCE LadderFilter | 4 極、1 サンプル遅れの帰還、0.3 の零点 | 入力と帰還信号に tanh の表(128 点) | なし | 入力の 0.5 倍を帰還から引く(LPF/BPF) | res 0〜1 を 0.1〜1.0 に写す。cutoff は Hz | 50 ms、直線 |
| JUCE StateVariableTPT | 2 極 ZDF SVF | なし(線形) | なし | なし | Q をそのまま | なし(呼ぶ側) |
| sst RK ラダー | 4 極、4 次ルンゲ=クッタ | 初段と各段(3 次式) | 4 倍、零詰め+簡易な窓 | 選択式 0.666 | res 0〜1 を 0〜4.5。5 Hz〜0.3 fs | 係数をブロック内で直線補間 |
| sst Huov2010 | 4 極、1 サンプル遅れ、補正多項式 | 初段だけ | フィルター内部にはなし | 選択式 0.5 | res を 0〜4.5 | 同上 |
| sst OB-Xd 4 極 | ZDF 4 極、**6/12/18/24 dB の出力** | 1 段目の状態に atan だけ | フィルター内部にはなし | なし | res 0〜1 を **0〜3.5**(理論上の発振点 4 の手前) | 同上 |
| sst K35 | ZDF 2 極(Korg35) | ループ内 tanh、量を混ぜられる | フィルター内部にはなし | なし | k は 0.01〜1.96(発振点 2 の手前) | 同上 |
| Vital ladder | 4 極、TPT 段+帰還を次状態から見積もる | 初段 tanh、各段は代数的な飽和 | 全体設定(4 段階) | 専用の低域補償なし。drive に応じて出力を下げる | res を 0.001〜4.1 に写し、drive でさらに加算。cutoff は半音単位 8〜136(約 13 Hz〜21 kHz、上限 20 kHz)、初期値 60(約 262 Hz)、res 初期値 50% | 係数はサンプルごと、他はブロック内で直線 |
| DaisySP ladder | 4 極、1 サンプル遅れ、補正多項式 | 初段だけ(有理式の tanh) | 4 倍(直線補間と平均) | 0〜0.5 で調整、初期値 0.5 | res 0〜**1.8**(1 が発振点)。5 Hz〜0.425 fs。初期値 5 kHz、0.2 | なし |
| DaisySP SVF | 2 極 Chamberlin、2 回処理 | バンドパスに 3 乗項 | 2 回処理 | なし | res 0〜1 を 4 乗根で減衰へ。上限 fs/3 | なし |
| MoogLadders Hyperion | ZDF 4 極、各段を Newton 法 | 入力と各段、入力に ADAA | 外付けで 2/4/8 倍 | なし | K = 4 × res。10 Hz〜0.45 fs | なし |
| Faust lowpassLadder4 | ZDF 4 極 | なし(線形) | なし | なし | k 0〜4、cutoff は Hz | なし |
| Airwindows ZLowpass2 | 2 極バイクアッドを最大 4 段 | 入力と各段の出力を ±1 で硬く切る | なし | レゾナンスのつまみ自体がない(Q 0.7071 固定) | cutoff は 3 乗カーブで約 19 kHz まで | 係数、音量、段数をすべて補間 |

根拠の行 [コード]:
- JUCE: 処理 https://github.com/juce-framework/JUCE/blob/2c30378c68f3a28774cb91b27bd2321992767d96/modules/juce_dsp/widgets/juce_LadderFilter.cpp#L130-L154 / モードと補償 https://github.com/juce-framework/JUCE/blob/2c30378c68f3a28774cb91b27bd2321992767d96/modules/juce_dsp/widgets/juce_LadderFilter.cpp#L53-L76 / 50 ms https://github.com/juce-framework/JUCE/blob/2c30378c68f3a28774cb91b27bd2321992767d96/modules/juce_dsp/widgets/juce_LadderFilter.cpp#L166-L176 / res の写像 https://github.com/juce-framework/JUCE/blob/2c30378c68f3a28774cb91b27bd2321992767d96/modules/juce_dsp/widgets/juce_LadderFilter.h#L135 / SVF https://github.com/juce-framework/JUCE/blob/2c30378c68f3a28774cb91b27bd2321992767d96/modules/juce_dsp/processors/juce_StateVariableTPTFilter.cpp#L108-L137
- sst: RK https://github.com/surge-synthesizer/sst-filters/blob/83ca02c12b21e66032d8e83a072a2f3258279ee8/include/sst/filters/VintageLadders.h#L115-L271 / Huov https://github.com/surge-synthesizer/sst-filters/blob/83ca02c12b21e66032d8e83a072a2f3258279ee8/include/sst/filters/VintageLadders.h#L280-L433 / Huov2010 https://github.com/surge-synthesizer/sst-filters/blob/83ca02c12b21e66032d8e83a072a2f3258279ee8/include/sst/filters/VintageLadders.h#L435-L514 / OB-Xd https://github.com/surge-synthesizer/sst-filters/blob/83ca02c12b21e66032d8e83a072a2f3258279ee8/include/sst/filters/OBXDFilter.h#L128-L133 と https://github.com/surge-synthesizer/sst-filters/blob/83ca02c12b21e66032d8e83a072a2f3258279ee8/include/sst/filters/OBXDFilter.h#L311-L390 / K35 https://github.com/surge-synthesizer/sst-filters/blob/83ca02c12b21e66032d8e83a072a2f3258279ee8/include/sst/filters/K35Filter.h#L82-L149 / 係数の平滑化 https://github.com/surge-synthesizer/sst-filters/blob/83ca02c12b21e66032d8e83a072a2f3258279ee8/include/sst/filters/FilterCoefficientMaker_Impl.h#L883-L884
- Vital: 処理 https://github.com/mtytel/vital/blob/636ca0ef517a4db087a6a08a6a8a5e704e21f836/src/synthesis/filters/ladder_filter.cpp#L191-L208 / 定数 https://github.com/mtytel/vital/blob/636ca0ef517a4db087a6a08a6a8a5e704e21f836/src/synthesis/filters/ladder_filter.h#L29-L37 / 段 https://github.com/mtytel/vital/blob/636ca0ef517a4db087a6a08a6a8a5e704e21f836/src/synthesis/filters/one_pole_filter.h#L48-L55 / つまみ https://github.com/mtytel/vital/blob/636ca0ef517a4db087a6a08a6a8a5e704e21f836/src/common/synth_parameters.cpp#L421-L426
- DaisySP: https://github.com/electro-smith/DaisySP/blob/2c72eaf9eac5fc0dca1919d65d606da907832618/Source/Filters/ladder.cpp#L71-L156 / https://github.com/electro-smith/DaisySP/blob/2c72eaf9eac5fc0dca1919d65d606da907832618/Source/Filters/ladder.h#L82-L121 / SVF https://github.com/electro-smith/DaisySP/blob/2c72eaf9eac5fc0dca1919d65d606da907832618/Source/Filters/svf.cpp#L31-L86
- MoogLadders: Hyperion https://github.com/ddiakopoulos/MoogLadders/blob/a968ec6ddfe1cf9b228faea277cb0e66a060639a/src/HyperionModel.h#L1-L38 / 外付けオーバーサンプリング https://github.com/ddiakopoulos/MoogLadders/blob/a968ec6ddfe1cf9b228faea277cb0e66a060639a/src/LadderFilterOversampledBase.h#L59-L128
- Faust: https://github.com/grame-cncm/faustlibraries/blob/80906de2327f2a8f81264d154ad2b86ee3433a35/vaeffects.lib#L309-L350
- Airwindows: https://github.com/airwindows/airwindows/blob/2b01569fde968f0ff7cd6c8caa0cbb5bea7eff89/plugins/LinuxVST/src/ZLowpass2/ZLowpass2Proc.cpp#L22-L115
- stmlib(MIT、2 極 ZDF SVF の最小の例): https://github.com/pichenettes/stmlib/blob/d18def816c51d1da0c108236928b2bbd25c17481/dsp/filter.h#L177-L247

### 傾きの切り替え方は 2 通りある
- **取り出し型**: 4 極のループを回し続け、出力を 2 段目、3 段目、4 段目から取る(JUCE、Vital、DaisySP、OB-Xd)。傾きを変えてもレゾナンスの効きと発振点が動かず、出力の切り替えも滑らかに混ぜられる。
- **段数型**: ループの段数そのものを変える(K35 や SVF は 2 極のループ)。傾きごとに山の性格が変わり、発振に要る帰還量も変わる。
- Naive LPF がどちらかは**分からなかった**。
- 取り出し型の 12 dB は「2 極のフィルター」ではなく、4 極のレゾナンスを持つ 2 極目の音になる。どちらが好きかは耳で決める所。

## 4. コメントと不具合から拾った注意点

作者がコメントやフォーラムで述べているもの:
- 直前の値で帰還すると高域で応答がずれ、不安定になる。Faust の moog_vcf は cutoff を fs/7.6 以下に保つよう書いている https://github.com/grame-cncm/faustlibraries/blob/80906de2327f2a8f81264d154ad2b86ee3433a35/vaeffects.lib#L53-L74
- 状態の大きさを信号と同程度に保つ。出力側にまとめて利得を置くと、cutoff が跳んだ時に 1e6 倍の出力が出た、と修正の経緯が書かれている https://github.com/grame-cncm/faustlibraries/blob/80906de2327f2a8f81264d154ad2b86ee3433a35/vaeffects.lib#L105-L110
- 帰還量は 4 を大きく超えても、音程の外れた自己発振になるだけ。Surge は 4.5 で止めている https://github.com/surge-synthesizer/sst-filters/blob/83ca02c12b21e66032d8e83a072a2f3258279ee8/include/sst/filters/VintageLadders.h#L131-L133
- 高い cutoff ではレゾナンスが不安定になりやすく、Surge は耳で上限を下げている https://github.com/surge-synthesizer/sst-filters/blob/83ca02c12b21e66032d8e83a072a2f3258279ee8/include/sst/filters/VintageLadders.h#L332-L337
- レゾナンス最大で通過域の音量は元の Moog で 12 dB 下がり、0.5 の補償で 6 dB に減る https://github.com/ddiakopoulos/MoogLadders/blob/a968ec6ddfe1cf9b228faea277cb0e66a060639a/src/SimplifiedModel.h#L39-L42
- ADAA をループ内の各段に入れると、折り返しも音程も悪くなった。入力だけの方が良い、という測定値付きのコメント https://github.com/ddiakopoulos/MoogLadders/blob/a968ec6ddfe1cf9b228faea277cb0e66a060639a/src/HyperionModel.h#L30-L38
- JUCE の setMode は内部状態を消す。毎ブロック呼んでブツブツ鳴った事例がある [要約] F1、https://github.com/juce-framework/JUCE/blob/2c30378c68f3a28774cb91b27bd2321992767d96/modules/juce_dsp/widgets/juce_LadderFilter.cpp#L74-L75
- Vital 1.5.3 のエフェクト欄で「中くらいのレゾナンスでも、入力が止まった後に鳴り続ける」という報告(返信なし、原因未確定)[要約] F2。drive がレゾナンスを最大 5.0 加算する作り https://github.com/mtytel/vital/blob/636ca0ef517a4db087a6a08a6a8a5e704e21f836/src/synthesis/filters/ladder_filter.cpp#L109-L110 が関わる可能性はある [推測]

コードを読んで見つけたもの(実行して確かめてはいない):
- MoogLadders の MusicDSP 版は、SetCutoff が**変換済みの** resonance を SetResonance に渡すので、cutoff を動かすたびに値が掛け重なる https://github.com/ddiakopoulos/MoogLadders/blob/a968ec6ddfe1cf9b228faea277cb0e66a060639a/src/MusicDSPModel.h#L56-L71
- 同 Oberheim 版は、SetResonance の後に alpha0 を更新しないので、次に SetCutoff を呼ぶまで帰還の計算がずれる https://github.com/ddiakopoulos/MoogLadders/blob/a968ec6ddfe1cf9b228faea277cb0e66a060639a/src/OberheimVariationModel.h#L122-L152
- 同 Microtracker 版は係数を 1 で止めるため、cutoff は fs/2π(44.1 kHz で約 7.0 kHz)より上へ開かない https://github.com/ddiakopoulos/MoogLadders/blob/a968ec6ddfe1cf9b228faea277cb0e66a060639a/src/MicrotrackerModel.h#L53-L57
- 同 Krajeski 版の補正式は 2 次の係数が 0.926。Surge と DaisySP のコメントでは 0.0926 なので、桁の写し間違いに見える [推測] https://github.com/ddiakopoulos/MoogLadders/blob/a968ec6ddfe1cf9b228faea277cb0e66a060639a/src/KrajeskiModel.h#L62-L66
- 同 Improved 版は出力の極性が反転している https://github.com/ddiakopoulos/MoogLadders/blob/a968ec6ddfe1cf9b228faea277cb0e66a060639a/src/ImprovedModel.h#L63-L83

→ この集まりは見本として便利だが、README 自身も「厳密には検証していない」「時に発散する」と断っている。コピーするなら測定が前提になる。

## 5. ライセンス

MIT の製品という前提での整理。法的な助言ではない。

| 区分 | 対象 | 条件 |
|---|---|---|
| コードを使える | DaisySP 本体(MIT)、stmlib(MIT)、Airwindows(MIT) | 著作権表示と許諾文を同梱 |
| 同上 | MoogLadders の Improved(ISC)、RKSimulation(BSD 2 条項) | 同上 |
| 同上 | MoogLadders の Hyperion、Krajeski、Stilson、Microtracker(Unlicense と記載) | 義務なし。出所は書いておくと安心 |
| 同上 | Faust の lowpassLadder4(MIT)、moogLadder など(STK-4.3、MIT 系) | 表示を同梱。改変を原作者へ送る依頼があるが、拘束力はないと明記 |
| 使えるが独自文面 | mystran の transistorLadder(KVR、2012) | 用途は自由。自作と偽らない。まとまった量のソース配布では表示を残す [要約] K5 |
| 使えるが独自文面 | MoogLadders の Oberheim(Will Pirkle の本のコード) | 手数料なしで利用可、と冒頭に引用。MIT で再配布してよいかは読み取れない |
| 考え方の参考だけ | sst-filters / Surge(GPLv3)、Vital(GPLv3、別契約あり) | 写すと製品全体が GPL になる |
| 考え方の参考だけ | JUCE の DSP モジュール(AGPLv3 か商用) | 同上 |
| 考え方の参考だけ | MoogLadders の Huovilainen(LGPLv3)、Simplified(DAFX、商用は要許可) | 避ける |
| 避ける | MoogLadders の MusicDSP(README は CC-BY-SA を「提案」) | 権利が曖昧 |

- sst-filters の RK の元は BSD の Puckette 版なので、同じ考え方を使うなら元の方を参照する。
- 数式や構造(ZDF、TPT、段の取り出し)を自分で書き起こす分には、上の区分に縛られない。GPL の定数や補正表は写さない。
- ライセンスの出所: https://github.com/ddiakopoulos/MoogLadders/blob/a968ec6ddfe1cf9b228faea277cb0e66a060639a/README.md 、https://github.com/electro-smith/DaisySP/blob/2c72eaf9eac5fc0dca1919d65d606da907832618/LICENSE 、https://github.com/grame-cncm/faustlibraries/blob/80906de2327f2a8f81264d154ad2b86ee3433a35/licenses/stk-4.3.0.md 、https://github.com/pichenettes/stmlib/blob/d18def816c51d1da0c108236928b2bbd25c17481/LICENSE 、https://github.com/airwindows/airwindows/blob/2b01569fde968f0ff7cd6c8caa0cbb5bea7eff89/LICENSE 、https://github.com/juce-framework/JUCE/blob/2c30378c68f3a28774cb91b27bd2321992767d96/LICENSE.md

## 6. 小さいフィルタープラグインの相場

| 製品 | 傾き | cutoff | レゾナンスと発振 | 形式 | 確度 |
|---|---|---|---|---|---|
| Naive LPF | 6/12/18/24 | 0 Hz〜fs の上 | 自己発振する | Win32 VST2 | 2 節 |
| TAL-Filter-2 | LP 6/12/18/24 | 記載なし | 記載なし。4 倍オーバーサンプリング | 64bit、VST3 あり | [要約] M1, M2 |
| Polyverse Filtron(無料) | 12 | 記載なし | 自己発振する | VST2/VST3/AU/AAX | [要約] M3 |
| BPB Dirty Filter(無料) | 12/24/36/48 | 20 Hz〜20 kHz | 範囲の記載なし。Drive 0 で透明 | VST2/VST3/AU/AAX | [要約] M4 |
| Akira-Filter(無料) | 記載なし | 300 Hz〜12 kHz | 4 種の性格から選ぶ | VST3 ほか | [要約] M5 |
| Nimble Mini Filter(任意額) | 可変、値の記載なし | 記載なし | スライダーあり | 64bit VST3/AU | [要約] M6 |
| faustfilters MoogLadder | 24 | 20 Hz〜20 kHz 対数、**初期値 20 kHz** | Q 0.7072〜25、**初期値 1.0**、25 が発振点 | LV2 など | [コード] https://github.com/spotlightkid/faustfilters/blob/00cb332796b57487e5e0f384cb624345ca938561/faust/moogladder.dsp |
| Ableton Auto Filter | 12/24 | 未確認 | Clean 以外は発振可。100% を超えると鳴り続ける | Live 内蔵 | [要約] M7 |

読み取れる相場:
- 範囲は **20 Hz〜20 kHz の対数**が標準的。
- 自己発振は「届く」製品が複数ある。Ableton は**発振点を 100% に置いてその先を余白にする**、OB-Xd の移植は発振の手前で止める、と流儀が分かれる。
- 初期値を製品のページに書いている所はほとんどなく、確かめられたのは faustfilters と Vital だけ。エフェクトの faustfilters は**全開**、シンセの Vital は中ほどまで閉じている。

## 7. うちで真似る点と避ける点(すべて提案)

コンセプト(Cutoff、Resonance、Slope だけ、工夫は中で済ませる)に合わせて選んだ。

真似る:
1. **ZDF の 4 極ラダーを土台にし、取り出し型で傾きを切り替える。** 許諾のゆるい Faust lowpassLadder4 と、同じ構造の OB-Xd の考え方が見本。-24 dB はこの形なら追加の手間がほぼない。
2. **飽和はループの中に置く。** 山が自然に止まり、発振しても音量が暴れない。
3. **内部で高いレートにする。** 倍率は別担当の結果に従う。
4. **全開・レゾナンス 0 でほぼ素通し**を合格条件にする。初期値もそこに置くと、挿しただけでは音が変わらない。20 kHz で止めると Naive LPF の作者の言う「聞き分けられる差」が残るので、右端だけ 20 kHz より上へ逃がすか試す価値がある。
5. **レゾナンスを上げた時の低域の痩せは、半分ほど中で補償する。** 0.5 前後が JUCE、DaisySP、Surge に共通。固定にして耳で決め、つまみには出さない。
6. **発振点をつまみの終わり近くに置く。** 90〜100% で発振に入る程度にし、その先の余白は小さくする。
7. **cutoff は音程(対数)の上で滑らかにする。** ブロック単位の階段にせず、サンプルごとか短い区間で補間する。傾きの切り替えも出力を混ぜて数十 ms で移す。

避ける:
1. 1 サンプル遅れの帰還を等倍で回し、補正多項式で直す形(cutoff と山がずれる)
2. 傾きの切り替えで内部状態を消すこと(クリックが出る)
3. cutoff とレゾナンスの係数を片方だけ更新すること、変換後の値を元の値の変数に上書きすること(4 節の 2 件)
4. drive でレゾナンスを大きく足す作り(鳴り止まない原因になりうる)
5. 零詰めだけ、直線補間だけの簡易なオーバーサンプリング
6. 60 kHz まで回るつまみ(使いにくいという声があった)
7. denormal の放置(Naive LPF も一度はまった)

試聴で決めること: 取り出し型と段数型の 12/18 dB の違い、飽和を初段だけにするか全段にするか、補償の量、発振させるか。Naive LPF と SCAMP のデモは比較用の基準音に使える。

## 8. 見つからなかったもの、確かめられなかったもの
- "Naive" という名前の由来を作者が説明した文
- Naive LPF / SCAMP のオーバーサンプリングの倍率、帰還の解き方、段数切り替えの内部構造
- 他人が作った「Naive LPF の移植」や 64bit の再現(検索では出なかった)
- 2005 年の作者サイト(admiralquality.dynu.com/vstdev/)は現在つながらない。Web Archive に 2005-11-25 の控えがあることは一覧で確認したが、一覧を何件か取った後に 429 で遮断されたため、本文は読んでいない。ブラウザで開けば読める見込み: http://web.archive.org/web/20051125102836/http://admiralquality.dynu.com:80/vstdev/
- 作者の旧フォーラム(admiralquality.com/cgi-bin/yabb2/)の中身
- SoundShockAudio の「SCAMP はシンセ」という説明は誤り。作者のページではフィルターのエフェクト
- Surge XT 本体と TAL の製品内部、Ableton の数値は未確認

## 9. 出典
- A1 https://www.admiralquality.com/product/naive-lpf/
- A2 https://www.admiralquality.com/wp-content/uploads/2018/04/NaiveLPF.jpg
- A3 https://www.admiralquality.com/product/scamp/
- K1 https://www.kvraudio.com/product/naive_lpf_by_admiral_quality
- K2 https://www.kvraudio.com/news-print.php?id=4311
- K3 https://www.kvraudio.com/forum/viewtopic.php?p=1646196
- K4 https://www.kvraudio.com/forum/viewtopic.php?t=119589 (2 ページ目は &start=15)
- K5 https://www.kvraudio.com/forum/viewtopic.php?t=349859
- P1 https://plugins4free.com/plugin/499
- F1 https://forum.juce.com/t/ladderfilter-artefacts/34262
- F2 https://forum.vital.audio/t/unwanted-self-oscillation-in-analog-and-ladder-filters-in-the-fx-section/10656
- M1 https://tal-software.com/products/tal-filter
- M2 https://splice.com/plugins/773-tal-filter-ii-vst-au-by-tal-togu-audio-line
- M3 https://www.soundonsound.com/news/free-filtron-plug-polyverse
- M4 https://bedroomproducersblog.com/free-vst-plugins/bpb-dirty-filter/
- M5 https://www.kvraudio.com/product/akira-filter-by-smaolab
- M6 https://nimble.itch.io/minifilter
- M7 https://www.ableton.com/en/live-manual/11/live-audio-effect-reference/
- SoundShockAudio https://soundshockaudio.com/naive-lpf
