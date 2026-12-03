#!/bin/sh
# Checks that .githooks/pre-commit rejects staged game data and accepts ordinary files.
# Uses a throwaway index with an empty blob, so the working tree and the real index are never touched.
# Run from the repository root: sh scripts/ci/test_pre_commit_guard.sh
fail=0
blob=$(git hash-object -w --stdin < /dev/null)
tmp_index="$(git rev-parse --git-dir)/guard-test-index"
trap 'rm -f "$tmp_index"' EXIT

stage() { # stage <path>: fresh index = HEAD + one empty file at <path>
    rm -f "$tmp_index"
    GIT_INDEX_FILE="$tmp_index" git read-tree HEAD
    GIT_INDEX_FILE="$tmp_index" git update-index --add --cacheinfo "100644,$blob,$1"
}

expect() { # expect <0 accept | 1 reject> <path> [hook argument]
    stage "$2"
    GIT_INDEX_FILE="$tmp_index" sh .githooks/pre-commit $3 > /dev/null 2>&1
    status=$?
    if [ "$1" = 0 ] && [ "$status" != 0 ]; then echo "FAIL: rejected $2 $3"; fail=1; fi
    if [ "$1" = 1 ] && [ "$status" = 0 ]; then echo "FAIL: accepted $2 $3"; fail=1; fi
}

expect 1 profiles/p1/game/EBOOT.BIN
expect 1 dump/test.iso
expect 1 dump/test.cso
expect 1 "dump/my game (USA).ISO"
expect 1 "dump/café.iso"
expect 1 "dump/Persona – USA.iso"
expect 1 "profiles/p1/game/ペルソナ.BIN"
expect 1 profiles/p1/generated/generated_unit_0000.cpp
expect 1 PSP_GAME/SYSDIR/BOOT.ELF
expect 1 PSP_GAME/PARAM.SFO
expect 0 docs/tmp_ok.md
expect 1 dump/test.iso --tracked   # CI mode scans every tracked file, not only staged changes
expect 0 docs/tmp_ok.md --tracked

# Linux and macOS skip a hook without the executable bit.
case "$(git ls-files -s .githooks/pre-commit)" in
    100755*) ;;
    *) echo "FAIL: .githooks/pre-commit is not executable in the index"; fail=1 ;;
esac

[ "$fail" = 0 ] && echo PASS
exit "$fail"
