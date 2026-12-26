#!/usr/bin/env bash
# check.sh <okrun> <image> [before]: the image ends in each way, says what ran, and gives its status.
#
# A runner of before 0.10.0 is not asked for the end of a program: it runs the finalisers when the program returns,
# and `exit' does without them there, as it did.
set -uo pipefail
okrun=$1 image=$2
cd "$(mktemp -d)" || exit 2
"$okrun" "$image" return > /dev/null & warm=$!     # the first run may write a snapshot of the image
( sleep 20; kill -9 $warm ) > /dev/null 2>&1 & guard=$!
wait $warm; kill $guard 2> /dev/null

failed=0
ends() {   # ends <how> <status> <line>...
  local how=$1 want=$2 got status n=0; shift 2
  "$okrun" "$image" "$how" > out 2> err & local at=$!
  while kill -0 $at 2> /dev/null && [ $n -lt 150 ]; do sleep 0.1; n=$((n + 1)); done
  if [ $n = 150 ]; then kill -9 $at; wait $at 2> /dev/null; echo "FAILED $how: it did not end"; failed=1; return; fi
  wait $at; status=$?
  got=$(tr -d '\r' < out)
  if [ "$status" = "$want" ] && [ "$got" = "$(printf '%s\n' "$@")" ]; then echo "ok $how"
  else echo "FAILED $how: status $status, not $want; it said: $(tr '\n' '|' <<< "$got") $(tr '\n' '|' < err)"; failed=1; fi
}

after=("finaliser")
[ "${3:-}" = before ] && after=()
ends return    3 main registered finaliser
ends exit      3 main registered ${after[@]+"${after[@]}"}
ends elsewhere 4 main registered ${after[@]+"${after[@]}"}
ends quick     5 main "registered for a quick end"
ends at-once   6 main
exit $failed
