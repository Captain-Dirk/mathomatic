#!/bin/sh
# Build the library and the two probes in a temporary directory, and run compare.py for
# solving and for simplifying. Arguments are passed on to compare.py, like --sympy,
# --old PROGRAM for the interactive program of version 17, or --only CATEGORY.
# With --sympy this takes minutes, without it seconds. See TESTING.md.
#
# Usage: tests/compare/run.sh [arguments of compare.py]

cd "`dirname "$0"`/../.." || exit 2
CC=${CC:-cc}
TMP=`mktemp -d` || exit 2
trap 'rm -rf "$TMP"' EXIT

for f in *.c lib/lib.c; do
	case $f in main.c) continue;; esac
	"$CC" -O2 -w -c -DLIBRARY=1 -DSECURE=1 -DHELP=0 -DVERSION=\"`cat VERSION`\" -I. -Ilib -o "$TMP/`basename $f .c`.o" $f || exit 2 &
done
wait
"$CC" -O2 -Ilib -o "$TMP/solve_probe" tests/compare/solve_probe.c "$TMP"/*.o -lm || exit 2
"$CC" -O2 -Ilib -o "$TMP/simplify_probe" tests/compare/simplify_probe.c "$TMP"/*.o -lm || exit 2
"$CC" -O2 -w -DUNIX -DVERSION=\"`cat VERSION`\" -o "$TMP/mathomatic" *.c -lm || exit 2

python3 tests/compare/compare.py solve "$TMP/solve_probe" "$@" || exit 1
echo
python3 tests/compare/compare.py simplify "$TMP/simplify_probe" --program "$TMP/mathomatic" "$@"
