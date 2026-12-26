#!/usr/bin/env bash
# check.sh <okrun> <image> [before]: the image ends in each way, says what ran, and gives its status.
#
# `before': the runner is one of before 0.10.0. It is not asked for the end of a program: it runs the finalisers when
# the program returns, and `exit' does without them there, as it did.
#
# Each is run twice: as it is, and from the snapshot the runner makes of an image once it has run (openkal-image,
# docs/snapshot.md), which begins this library in another way.
set -uo pipefail
okrun=$1 image=$2
cd "$(mktemp -d)" || exit 2
export OKRUN_CACHE=$PWD/cache
failed=0

run() {   # run <how>: its status in `status', what it said in `out'; 124 where it did not end
  local at n=0
  "$okrun" "$image" "$1" > out 2> err & at=$!
  while kill -0 $at 2> /dev/null && [ $n -lt 150 ]; do sleep 0.1; n=$((n + 1)); done
  if [ $n = 150 ]; then kill -9 $at; wait $at 2> /dev/null; status=124; return; fi
  wait $at; status=$?
}

ends() {   # ends <how> <status> <line>...
  local how=$1 want=$2 got; shift 2
  run "$how"
  got=$(tr -d '\r' < out)
  if [ "$status" = "$want" ] && [ "$got" = "$(printf '%s\n' "$@")" ]; then echo "ok $how, $of"
  elif [ "$status" = 124 ]; then echo "FAILED $how, $of: it did not end"; failed=1
  else echo "FAILED $how, $of: status $status, not $want; it said: $(tr '\n' '|' <<< "$got") $(tr '\n' '|' < err)"; failed=1; fi
}

object="an object of the first thread" after=(finaliser)
[ "${3:-}" = before ] && after=()
each_way() {
  ends return    3 main "$object" registered finaliser
  ends exit      3 main "$object" registered ${after[@]+"${after[@]}"}
  ends elsewhere 4 main registered ${after[@]+"${after[@]}"}
  for i in 1 2 3 4 5 6 7 8; do ends busy 3 main "$object" registered finaliser; done
  ends quick     5 main "registered for a quick end"
  ends at-once   6 main
}

mkdir cache
of="as it is"
export OKRUN_SNAPSHOT=0
each_way
unset OKRUN_SNAPSHOT
run return
for i in $(seq 50); do grep -qs '^made\|^refused' cache/*.sealing && break; sleep 0.1; done
if grep -qs '^made' cache/*.sealing; then of="from a snapshot"; each_way
else
  echo "no snapshot was made: $(cat cache/*.sealing 2> /dev/null | tr '\n' ' ')"
  [ "${3:-}" = before ] || failed=1
fi
exit $failed
