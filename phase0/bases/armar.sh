#!/bin/sh
# octo-base: bases.js + pc.js con su motor de JavaScript (QuickJS-ng, MIT, ~1 MB), para la ISO y para Windows. Uso: armar.sh CARPETA_DE_SALIDA   (requiere pip install ziglang)
set -eu; mkdir -p "$1"; S=$(realpath "$1"); cd "$(dirname "$0")"; T=${TRABAJO:-$(mktemp -d)}; mkdir -p "$T"
V=v0.19.0; [ -d "$T/quickjs" ] || git clone -q --depth 1 --branch $V https://github.com/quickjs-ng/quickjs "$T/quickjs"
python3 - "$S/octo-base.js" <<'PY'
import json, sys
l = lambda f: open(f, encoding="utf-8").read().replace('"use strict";\n', "", 1)
open(sys.argv[1], "w", encoding="utf-8").write('"use strict";\n' + l("excel.js") + "const EXCEL_JS=" + json.dumps(l("excel.js"), ensure_ascii=False).replace("</", "<\\/") + ";\n" + l("bases.js").split("if(typeof module")[0] + l("pc.js"))
PY
[ -z "${SOLO_JS:-}" ] || exit 0
Q="$T/quickjs"; F="$Q/quickjs.c $Q/libregexp.c $Q/libunicode.c $Q/quickjs-libc.c $Q/qjs.c $Q/gen/repl.c $Q/gen/standalone.c"; for x in dtoa cutils; do [ -f "$Q/$x.c" ] && F="$F $Q/$x.c"; done
python3 -I -m ziglang cc -target x86_64-linux-musl -mcpu=x86_64 -static -s -O2 -w -D_GNU_SOURCE -fno-sanitize=undefined $F -o "$S/qjs" -lm
python3 -I -m ziglang cc -target x86_64-windows-gnu -mcpu=x86_64 -s -O2 -w -DWIN32_LEAN_AND_MEAN -D_WIN32_WINNT=0x0601 -fno-sanitize=undefined $F -o "$S/qjs.exe" -lm
python3 -I -m ziglang cc -target aarch64-linux-musl -static -s -O2 -w -D_GNU_SOURCE -fno-sanitize=undefined $F -o "$S/qjs-arm64" -lm      # para el escritorio Linux del celular
rm -f "$S"/*.pdb; ls -la "$S"
