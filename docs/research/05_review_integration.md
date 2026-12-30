<!-- 設計レビュー(Opus、2026-12-30)の報告。対象は commit 7d8a752 の DESIGN.md。決定ではない -->

判定: **このままでは Workflow に渡せません。** 重さ A の 7 点を DESIGN で直せば渡せます。構造の作り直しは不要です。
【実】= 計算か実行で確認、【読】= コードを読んで確認、【疑】= 疑い。Beeper = retro-pc-beeper、SP = SimplePanner。

## A. 実装前に必ず直す
1. **§9 段階 0: 確認コマンドが必ず失敗する**【実】
   - core/CMakeLists.txt は `test_*.cpp` だけを ctest に登録する(Beeper core/CMakeLists.txt の foreach)。段階 0 の担当ファイルには `main.cpp` しか無い。
   - 同じ構成を作って走らせると "No tests were found!!!"、終了コード 8。
   - 案: 段階 0 に `core/tests/test_engine.cpp`(素通しの確認 1 件)を足し、段階 4 が引き継ぐと書く。
2. **§7 と §9: build-win.sh が段階 0 で通らない**【読。Windows では未実行】
   - §7 は対象に `rlpf_plugin_tests` を足すが、これができるのは段階 5。段階 0 は対象なしで止まる。段階 5 の担当には build-win.sh が無い。
   - 案: 段階 0 は `rlpf_core_tests` だけ足す。`rlpf_plugin_tests` は段階 5 が足し、担当ファイルに build-win.sh を加える。
3. **§4.2「SP の processBlock と同じ」ではモノラルが無音になる**【読】
   - SP の出力は常にステレオ。`hasOutput` が `numChannels >= 2` を求め(process_block.cpp)、偽なら `end = 0` で何も書かない。`processTo` は `out[1]` を必ず使う。
   - モノラル入力は左右に複製され、`setBusArrangements` もモノラル→ステレオを受ける(plugin.cpp)。§4.1 と逆。
   - 案: §4.2 に変更点として `hasOutput`、`processTo`、`isMono`、`setBusArrangements` を列挙。P3 に「モノラルで音が出て、中核の直接呼び出しと一致」を足す。
4. **§2 の表示の表と R3(表示→読み戻し→同じ表示)が矛盾**【読】
   - 999.7 Hz → `1000 Hz` → 1000 → `1.00 kHz`。99.96 → `100.0 Hz` → `100 Hz`。9996 → `10.00 kHz` → `10.0 kHz`。
   - 案: 「丸めた後の値で桁の段を選ぶ」と書き、この 3 つを R3 に入れる。10 kHz 以上の `withUnit=false` は「整数の Hz」と明記(例の `12500` だけでは 100 Hz 単位とも読める)。
5. **§8 S8a は合格できない条件を含む**【実。lpf_design/eng.h で 1e30→16 の 1 サンプルを注入】
   - 50 ms 後の差は、fc 1 kHz、Resonance 90 % で -53 dBFS(-12 dB)/ -29 dBFS(-24 dB)、100 % で約 -15 dBFS。fc 20 Hz、-24 dB は Resonance 0 でも -50 dBFS。合格は fc 1 kHz 以上、50 % 以下だけ。
   - REQUIREMENTS は「次の音から元に戻る」、DESIGN は「次のブロックから」で、文言も食い違う。
   - 案: 差の判定は fc 1 kHz、50 % 以下に限り、ほかは「有限で ±16 以内、S5 の上限に戻る」だけを見る。要求の文は「すぐ元に戻る」などに直す。
6. **§8 F3 と S6 に必要な口が無い**【読】
   - F3 は Newton 40 回との比較だが、`tick` は 2 回固定。S6 は「丸めを外した計算と一致」だが、Engine に外す手段が無い。
   - 案: `template <int Iterations = 2> tick`。S6 は「出力の絶対値が常に 16 未満」で足りる(入力は最大約 4)。
7. **§8 P4「ビット単位で一致」は保証できない**【実】
   - SP の `Line::at` と同じ式で 64 / 512 / 4096 を比べると、Resonance 100 %、-24 dB で 96000 サンプル中 1 個が食い違った(3e-11)。SP の同じ試験も `worst < 1e-3`(test_process.cpp、「ブロックの最後の 1 点で渡されても」の件)。
   - 位置 0 に点を置かないと、最初の直線の始点が -1 になり、差は最大 6e-5 に広がる。
   - 案: 直線は許容 1e-6、位置 0 に点を置く。ビット一致は E15(中核)と、SP の `jump` を使う段の試験に残す。

## B. 直した方がよい
8. **§2、§3.3 Cutoff 上端に、何も起きない区間がある(公開後に変えられない)**【実】
   - 4 乗で開くため、実効の値は 44.1 kHz では 24.2 kHz、48 kHz では 24.8 kHz、96 kHz では 29.5 kHz で上限に着く。そこから 40 kHz まで、つまみの 6.6 / 6.3 / 4.0 % が完全に無反応。
   - §11.2 は 80 kHz 案を「上端が効かない区間になる」と退けたが、採用案も同じ。20 kHz 超は全体の 9 %、Resonance が弱まる 10 kHz 超は 18 % で、画面に手がかりが無い。
   - 案: 4 乗で開くなら上限 40 kHz は必須ではないので、25 kHz 前後に下げる案を公開前に利用者へ確認。40 kHz のままなら、README に「20 kHz から上は全開用、10 kHz から上は Resonance が弱まる」と書く。表示の文字は後で変えられる。
9. **§9 中核が MSVC で初めて試されるのが段階 5**【読】
   - 段階 1、2、4 は g++ だけ。`/W4 /WX` の警告や数値の差は段階 5 で出るが、その担当に `core/` が無い。
   - 案: 段階 4 の終わりの条件に build-win.sh を足す。
10. **§6「test_gui.cpp をそのまま通す」は成り立たない**【読。文字列の検索で数えた】
    - 53 件中 24 件が、無くなる部品(slide、push、Interval Mode)、段付きつまみの Bend Range、画面の高さ 360 前後の座標のどれかに触れる。ほかの多くも FadeIn などの ID の置き換えが要る。補助の `center()` は `kSlide` / `kPush` を、`kMoved` は 9 個の ID を使う。
    - 案: 「消す / 書き換える / ID の置換だけ」の 3 区分を書き、消した件名を報告させる。
11. **§4 土台にする CoreParameter が合わない**【読】SP の物は `textToPlain` が 4 引数で、`kIsList` を立てない。Beeper の plugin.cpp の物がそのまま合う。案: 「CoreParameter は Beeper から」とし、P1 で `kIsList` を確かめる。
12. **§6「1 行も変えない」と `Dimmable` を外す指示が衝突**【読】`KnobView` は `Dimmable` を継承し、`Editor` は `createView`、`valueChanged`、`mode()` で使う。案: 変えないのは「マウス、ホイール、キーの処理の本体」と限定。
13. **§8 時間の試験(E19、S8c)は CI で揺れる**【疑】Release の CI(windows-2022)でも走る。Debug で合否を外す仕組みも書かれていない。案: 普段は値の表示だけにし、合否は環境変数を付けた時だけ見る。
14. **§4.3 再生開始の `reset()` は、鳴っている音を切る**【疑】SP はこれを避けるため `startFresh` を作り、試験もある(DESIGN §4.5、test_process.cpp「鳴っている音は途切れない」)。再生ボタンで生の入力がプチッという恐れ。§13 に仮定はあるが、この副作用は書かれていない。案: 副作用を明記し、試聴の項目に足す。
15. **worktree の前に commit が要る**【実】`docs/DECISIONS.md` が未 commit で、新しい worktree には入らない。DESIGN の直しと一緒に commit してから分ける。
16. **§9 段階 3 の確認コマンド**【読】`git status --porcelain` は差分があっても終了コード 0。commit 前は必ず表示が出る。案: 「commit 後に `test -z "$(git status --porcelain)"`」(Beeper ci.yml と同じ)。
17. **3 面レビューの同時ビルド**: build-win.sh の作業場所は 1 つ。レビュー役は走らせないか、`RLPF_WIN_WORK` を分けると指示する。

## C. 参考
- E1 の -24 dB は計算値 24.49 で、合格の上限 24.5 すれすれ【実】。双一次変換の縮みが原因なので、理論値 ±0.1 dB に変えると安全。
- 要求「再生と書き出しで同じ音」に直接の試験が無い。SP のように P4 へ `kOffline` を足せば済む。
- 版を 0.0.1 → 0.1.0 に上げる担当が無い(ルートの CMakeLists.txt は段階 0 だけ)。
- P4〜P7 には SP の `plugin/tests/host.h` に当たる物が要るが、段階 5 の担当に無い。
- -24 dB を残すかは公開前に必ず決める。段数を後で変えると正規化値の割り当てがずれ、既存のオートメーションが別の Slope を指す。

## 問題なしを確かめた所
- §6 の JSON は `font` / `colors` / `entry` を足せば gen_layout.py を通り、部品の範囲も重ならない【実】。`FIELDS` から `slide` と `push` を外す指示も必要で正しい(残すと空の配列が生成される)。
- 状態の形式、value_entry の単位の扱い、menu、packaging、ci.yml は、名前の置き換えと §2、§7 の記述で写せる【読】。
- 並行する 1+2 と 3 に担当ファイルの重なりは無い。H2(実測 -95 dB 以下)は通る見込み【実】。
- 要求に無い機能の追加は見当たらない。無音時の絞りと高域の絞りは安全の要求から来ており、過剰とは見ない。

リポジトリは変更していません。実験は `/tmp/claude-1000/s/763732193111/scratchpad/review_integration/` にあります。
