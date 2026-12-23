#!/usr/bin/env bash
set -euo pipefail

BIN="${1:-./build/lsb_steg}"
ROOT_DIR="$(pwd)"
BIN_ABS="$(cd "$(dirname "$BIN")" && pwd)/$(basename "$BIN")"
COVER="$ROOT_DIR/sample_data/beautiful.bmp"
SECRET="$ROOT_DIR/sample_data/secret.txt"
TMPDIR="$(mktemp -d)"

cleanup() {
    rm -rf "$TMPDIR"
}
trap cleanup EXIT

echo "=== Running CLI Integration Tests against $BIN ==="

# 1. Help and version flags
"$BIN" -h >/dev/null
"$BIN" --help >/dev/null
"$BIN" -v | grep -q "lsb_steg"
"$BIN" --version | grep -q "lsb_steg"
echo "[CLI] help and version flags ... PASS"

# 2. Inspect BMP info
INFO_OUT="$("$BIN" -i "$COVER")"
echo "$INFO_OUT" | grep -q "1024 x 768"
echo "$INFO_OUT" | grep -q "24 bpp"
echo "[CLI] inspect BMP (-i) ... PASS"

# 3. Basic encode & decode with explicit paths
"$BIN" -e "$COVER" "$SECRET" "$TMPDIR/stego.bmp" >/dev/null
"$BIN" -d "$TMPDIR/stego.bmp" "$TMPDIR/recovered.txt" >/dev/null
cmp "$SECRET" "$TMPDIR/recovered.txt"
echo "[CLI] encode & decode (explicit paths) ... PASS"

# 4. Encode & decode with passcode
"$BIN" -e "$COVER" "$SECRET" "$TMPDIR/stego_p.bmp" -p "s3cr3tPass" >/dev/null
"$BIN" -d "$TMPDIR/stego_p.bmp" "$TMPDIR/recovered_p.txt" -p "s3cr3tPass" >/dev/null
cmp "$SECRET" "$TMPDIR/recovered_p.txt"
echo "[CLI] encode & decode with passcode ... PASS"

# 5. Flexible CLI: omit optional output file while passing -p passcode
(
    cd "$TMPDIR"
    "$BIN_ABS" -e "$COVER" "$SECRET" -p "flexKey" >/dev/null
    test -f "steged_img.bmp"
    "$BIN_ABS" -d "steged_img.bmp" -p "flexKey" >/dev/null
    test -f "decoded.txt"
    cmp "$SECRET" "decoded.txt"
)
echo "[CLI] default filenames with -p passcode ... PASS"

# 6. Output stem auto-appends original extension (.txt)
"$BIN" -d "$TMPDIR/stego.bmp" "$TMPDIR/my_stem" >/dev/null
test -f "$TMPDIR/my_stem.txt"
cmp "$SECRET" "$TMPDIR/my_stem.txt"
echo "[CLI] auto-append decoded extension to stem ... PASS"

# 7. Binary payload round-trip (4096 random bytes) & passcode-before-output order
dd if=/dev/urandom of="$TMPDIR/payload.bin" bs=1024 count=4 2>/dev/null
"$BIN" -e "$COVER" "$TMPDIR/payload.bin" -p "binKey" "$TMPDIR/stego_bin.bmp" >/dev/null
"$BIN" -d "$TMPDIR/stego_bin.bmp" -p "binKey" "$TMPDIR/out_bin" >/dev/null
test -f "$TMPDIR/out_bin.bin"
cmp "$TMPDIR/payload.bin" "$TMPDIR/out_bin.bin"
echo "[CLI] binary payload round-trip (reordered flags) ... PASS"

# 8. Negative & safety tests (must return non-zero exit code and preserve inputs)
if "$BIN" -d "$TMPDIR/stego_p.bmp" "$TMPDIR/fail.txt" -p "wrongPass" >/dev/null 2>&1; then
    echo "FAIL: wrong passcode should have failed" >&2
    exit 1
fi
if "$BIN" -d "$TMPDIR/stego_p.bmp" "$TMPDIR/fail.txt" >/dev/null 2>&1; then
    echo "FAIL: missing passcode should have failed" >&2
    exit 1
fi
if "$BIN" -d "$COVER" "$TMPDIR/fail.txt" >/dev/null 2>&1; then
    echo "FAIL: plain cover BMP should have failed decoding" >&2
    exit 1
fi
if "$BIN" -x >/dev/null 2>&1; then
    echo "FAIL: invalid option should have failed" >&2
    exit 1
fi
if "$BIN" -e "$COVER" "$SECRET" "$COVER" >/dev/null 2>&1; then
    echo "FAIL: identical cover and output path should have failed" >&2
    exit 1
fi
cp "$TMPDIR/stego.bmp" "$TMPDIR/stego_guard.bmp"
if "$BIN" -d "$TMPDIR/stego.bmp" "$TMPDIR/./stego.bmp" >/dev/null 2>&1; then
    echo "FAIL: aliased stego and output path should have failed" >&2
    exit 1
fi
cmp "$TMPDIR/stego.bmp" "$TMPDIR/stego_guard.bmp"
if "$BIN" -d "$TMPDIR/stego.bmp" "$TMPDIR/" >/dev/null 2>&1; then
    echo "FAIL: directory output path should have failed" >&2
    exit 1
fi
if "$BIN" -e "$COVER" "$TMPDIR" "$TMPDIR/dir_secret.bmp" >/dev/null 2>&1; then
    echo "FAIL: directory secret path should have failed" >&2
    exit 1
fi
echo "[CLI] negative/error handling and safety tests ... PASS"

echo "=== All CLI integration tests PASSED ==="
