#!/usr/bin/env bash
# check.sh <okrun> <image>: what an initialiser is told of the start is this start's, at the first and at the next ones.
set -uo pipefail
okrun=$1 image=$2
cd "$(mktemp -d)" || exit 2
echo "the text of a file" > asks.txt
failed=0

told() {   # told <what> <made|refused>: whether a program that asks for it has a snapshot
  local at
  export ASK=$1 OKRUN_CACHE=$PWD/../cache-$$-$1
  mkdir -p "$OKRUN_CACHE"
  for at in first second third; do
    "$okrun" "$image" > out.txt 2>&1 && grep -q '^one answer' out.txt \
      && { [ "$1" != line ] || grep -q '^a line of the initialiser' out.txt; } \
      || { echo "FAILED $1, the $at start: $(tr -d '\r' < out.txt | tr '\n' '|')"; failed=1; }
    for i in $(seq 50); do grep -qs '^made\|^refused' "$OKRUN_CACHE"/*.sealing && break; sleep 0.1; done
  done
  grep -qs "^$2" "$OKRUN_CACHE"/*.sealing || { echo "FAILED $1: not $2: $(cat "$OKRUN_CACHE"/*.sealing)"; failed=1; }
  rm -rf "$OKRUN_CACHE"
}
rm -f out.txt; touch out.txt
for what in file stat directory current whole terminal stream duplicate process thread clock line; do told $what refused; done
OKM_ASKED="a named value" told value made
told guard made
told nothing made
[ $failed = 0 ] && echo "-- failures: 0 --"
exit $failed
