#!/bin/sh
# Checks that .githooks/pre-commit rejects staged game data and accepts ordinary files.
# Run from the repository root: sh scripts/ci/test_pre_commit_guard.sh
fail=0

expect() { # expect <exit-status-wanted: 0|1> <path>
    mkdir -p "$(dirname "$2")"
    : > "$2"
    git add -f -- "$2"
    sh .githooks/pre-commit > /dev/null 2>&1
    status=$?
    git rm --cached -q -- "$2"
    rm -f -- "$2"
    if [ "$1" = 0 ] && [ "$status" != 0 ]; then echo "FAIL: rejected $2"; fail=1; fi
    if [ "$1" = 1 ] && [ "$status" = 0 ]; then echo "FAIL: accepted $2"; fail=1; fi
}

expect 1 profiles/p1/game/EBOOT.BIN
expect 1 dump/test.iso
expect 1 dump/test.cso
expect 1 "dump/my game (USA).ISO"
expect 1 profiles/p1/generated/generated_unit_0000.cpp
expect 1 PSP_GAME/SYSDIR/BOOT.ELF
expect 1 PSP_GAME/PARAM.SFO
expect 0 docs/tmp_ok.md

[ "$fail" = 0 ] && echo PASS
exit "$fail"
