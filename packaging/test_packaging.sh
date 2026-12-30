#!/usr/bin/env bash
# version.sh と make-zip.sh のテスト。偽の .vst3 フォルダーを使うので、どの環境でも走る。
set -uo pipefail
here=$(cd "$(dirname "$0")" && pwd)
repo=$(dirname "$here")
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
fails=0
check() { # check <説明> <コマンド...>
  local name=$1; shift
  if "$@" >"$tmp/log" 2>&1; then echo "ok   $name"; else echo "FAIL $name"; sed 's/^/     /' "$tmp/log"; fails=$((fails + 1)); fi
}
rejects() { # 終了コード 1 で断ることを確かめる(スクリプトが無い 126/127 と区別する)
  "$@"; [ $? -eq 1 ]
}

# 版
mkdir "$tmp/v"
printf 'cmake_minimum_required(VERSION 3.25)\nproject(x VERSION 1.2.3 LANGUAGES CXX)\n' > "$tmp/v/CMakeLists.txt"
version() { RLPF_REPO=$tmp/v bash "$here/version.sh" "$@"; }
prints_version() { [ "$(version)" = 1.2.3 ]; }
check "CMake の版を読む" prints_version
check "一致するタグを通す" version v1.2.3
check "違うタグを断る" rejects version v1.2.4
check "前方一致だけのタグを断る" rejects version v1.2.3-rc1
check "v の無いタグを断る" rejects version 1.2.3

# zip
fake() { # fake <親フォルダー>
  mkdir -p "$1/Retro-LPF.vst3/Contents/x86_64-win" "$1/Retro-LPF.vst3/Contents/Resources"
  echo dll > "$1/Retro-LPF.vst3/Contents/x86_64-win/Retro-LPF.vst3"
  echo '{}' > "$1/Retro-LPF.vst3/Contents/Resources/moduleinfo.json"
  cp "$repo/plugin/resource/plugin.ico" "$1/Retro-LPF.vst3/PlugIn.ico"
}
zip_name=Retro-LPF-$(bash "$here/version.sh")-win64.zip
make_zip() { bash "$here/make-zip.sh" "$@"; }

fake "$tmp/good"
check "zip を作る" make_zip "$tmp/good/Retro-LPF.vst3" "$tmp/out"
check "zip の名前" test -f "$tmp/out/$zip_name"
mkdir "$tmp/x"
(cd "$tmp/x" && cmake -E tar xf "$tmp/out/$zip_name")
top_level() {
  local got; got=$(cd "$tmp/x" && LC_ALL=C ls)
  echo "$got"
  [ "$got" = $'LICENSE.txt\nREADME.txt\nRetro-LPF.vst3\nTHIRD-PARTY-NOTICES.txt' ]
}
check "zip の直下は設計どおりの 4 つ" top_level
check "プラグインの中身が同じ" diff -r "$tmp/good/Retro-LPF.vst3" "$tmp/x/Retro-LPF.vst3"
check "LICENSE が同じ" cmp "$repo/LICENSE" "$tmp/x/LICENSE.txt"
check "NOTICES が同じ" cmp "$repo/THIRD-PARTY-NOTICES.txt" "$tmp/x/THIRD-PARTY-NOTICES.txt"
readme_version() { grep -q "$(bash "$here/version.sh")" "$tmp/x/README.txt" && ! grep -q '@VERSION@' "$tmp/x/README.txt"; }
check "README に版が入る" readme_version
says() { # says <ファイル> <文字列...>  全部含むことを確かめる
  local file=$1 text; shift
  for text in "$@"; do grep -qF -- "$text" "$file" || { echo "$file に無い: $text"; return 1; }; done
}
check "NOTICES に HIIR(係数の出どころ)が入る" says "$tmp/x/THIRD-PARTY-NOTICES.txt" \
  "HIIR" "Laurent de Soras" "DO WHAT THE FUCK YOU WANT TO PUBLIC LICENSE"
# 説明書に要る文(DESIGN §7)。zip の中の README.txt と、リポジトリの README.md の両方を見る
for doc in "$tmp/x/README.txt" "$repo/README.md"; do
  name=$(basename "$doc")
  check "$name: 発振させる時の音量の注意" says "$doc" "発振させる時は、音量を控えめに" "keep the volume low"
  check "$name: 20 kHz から上の区間" says "$doc" "20 kHz から上は、全開にするための区間" "Above 20 kHz"
  check "$name: 10 kHz から上の Resonance" says "$doc" "10 kHz から上では、Resonance が" "Above 10 kHz"
  check "$name: 数値入力の説明" says "$doc" "数値を入力する" "ight-click to type a value"
  check "$name: 商標の一文" says "$doc" "VST は Steinberg Media Technologies GmbH の商標です。"
done

fake "$tmp/nodll"; rm "$tmp/nodll/Retro-LPF.vst3/Contents/x86_64-win/Retro-LPF.vst3"
check "本体が無ければ断る" rejects make_zip "$tmp/nodll/Retro-LPF.vst3" "$tmp/out2"
fake "$tmp/logo"; echo other > "$tmp/logo/Retro-LPF.vst3/PlugIn.ico"
check "自前でないアイコンを断る" rejects make_zip "$tmp/logo/Retro-LPF.vst3" "$tmp/out3"
check "断ったら zip を残さない" test ! -e "$tmp/out3/$zip_name"

[ "$fails" -eq 0 ] && echo "すべて合格" || { echo "$fails 件失敗"; exit 1; }
