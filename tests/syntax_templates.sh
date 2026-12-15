#!/usr/bin/env bash
set -u

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
MOSS="$ROOT/moss.exe"
DIR="$ROOT/tests/syntax_templates"
BACKEND="${MOSS_BACKEND:-vm}"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

pass=0
fail=0

run_case() {
  name="$1"
  source="$2"
  expected="$3"
  out="$TMP/out"
  err="$TMP/err"

  if [ "$BACKEND" = native ]; then
    "$MOSS" --experimental-syntax build "$DIR/$source" -o "$TMP/$name.exe" \
      > /dev/null 2> "$err"
    rc=$?
    if [ "$rc" -eq 0 ]; then
      "$TMP/$name.exe" > "$out" 2> "$err"
      rc=$?
    fi
  else
    "$MOSS" --experimental-syntax "$DIR/$source" > "$out" 2> "$err"
    rc=$?
  fi

  if [ "$rc" -eq 0 ] && diff -q <(sed 's/\r$//' "$out") \
      <(sed 's/\r$//' "$DIR/$expected") > /dev/null; then
    echo "ok   syntax $name"
    pass=$((pass + 1))
  else
    echo "FAIL syntax $name: $(head -1 "$err")"
    fail=$((fail + 1))
  fi
}

run_case filtered filtered.ms filtered.expected
run_case plain plain.ms plain.expected
run_case nested nested.ms nested.expected
run_case bounds bounds.ms bounds.expected
run_case range_for range_for.ms range_for.expected
run_case range_fallback range_fallback.ms range_fallback.expected

if "$MOSS" --experimental-syntax "$DIR/missing_import.ms" \
    > "$TMP/out" 2> "$TMP/err"; then
  echo "FAIL syntax missing import was accepted"
  fail=$((fail + 1))
elif grep -q "no imported syntax template matches '__go'" "$TMP/err"; then
  echo "ok   syntax missing import"
  pass=$((pass + 1))
else
  echo "FAIL syntax missing import: unexpected diagnostic"
  fail=$((fail + 1))
fi

if "$MOSS" "$DIR/filtered.ms" > "$TMP/out" 2> "$TMP/err"; then
  echo "FAIL syntax experimental flag was not required"
  fail=$((fail + 1))
elif grep -q "require the --experimental-syntax option" "$TMP/err"; then
  echo "ok   syntax experimental flag"
  pass=$((pass + 1))
else
  echo "FAIL syntax experimental flag: unexpected diagnostic"
  fail=$((fail + 1))
fi

if [ "${MOSS_TEST_PACKAGING:-0}" = 1 ]; then
  expected_output="$(tr -d '\r' < "$DIR/filtered.expected")"
  if "$MOSS" --experimental-syntax -c "$DIR/filtered.ms" \
      -o "$TMP/filtered.mbc" > "$TMP/out" 2> "$TMP/err" &&
      [ "$("$MOSS" run "$TMP/filtered.mbc" | tr -d '\r')" = \
        "$expected_output" ]; then
    echo "ok   syntax bytecode round-trip"
    pass=$((pass + 1))
  else
    echo "FAIL syntax bytecode round-trip: $(head -1 "$TMP/err")"
    fail=$((fail + 1))
  fi

  if "$MOSS" --experimental-syntax pack "$DIR/filtered.ms" \
      -o "$TMP/filtered-packed.exe" > "$TMP/out" 2> "$TMP/err" &&
      [ "$("$TMP/filtered-packed.exe" | tr -d '\r')" = \
        "$expected_output" ]; then
    echo "ok   syntax packaged executable"
    pass=$((pass + 1))
  else
    echo "FAIL syntax packaged executable: $(head -1 "$TMP/err")"
    fail=$((fail + 1))
  fi

  range_expected="$(tr -d '\r' < "$DIR/range_for.expected")"
  if "$MOSS" --experimental-syntax -c "$DIR/range_for.ms" \
      -o "$TMP/range-for.mbc" > "$TMP/out" 2> "$TMP/err" &&
      [ "$("$MOSS" run "$TMP/range-for.mbc" | tr -d '\r')" = \
        "$range_expected" ]; then
    echo "ok   syntax range bytecode round-trip"
    pass=$((pass + 1))
  else
    echo "FAIL syntax range bytecode round-trip: $(head -1 "$TMP/err")"
    fail=$((fail + 1))
  fi

  if "$MOSS" --experimental-syntax pack "$DIR/range_for.ms" \
      -o "$TMP/range-for-packed.exe" > "$TMP/out" 2> "$TMP/err" &&
      [ "$("$TMP/range-for-packed.exe" | tr -d '\r')" = \
        "$range_expected" ]; then
    echo "ok   syntax range packaged executable"
    pass=$((pass + 1))
  else
    echo "FAIL syntax range packaged executable: $(head -1 "$TMP/err")"
    fail=$((fail + 1))
  fi
fi

echo "----------------------------------------"
echo "[syntax/$BACKEND] $pass passed, $fail failed"
[ "$fail" -eq 0 ]
