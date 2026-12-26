#!/bin/sh
# Compile the symbolic math library and lib_test.c in a temporary directory
# and run the test. Also checks that solving writes nothing to stdout or stderr.
#
# Then solve typical and random relations with score_test.c, and compare the
# generated code with the solutions. This fails if the score is worse than the
# last line in lib_score.txt. If it is better, append the line displayed.
#
# Usage: ./lib_test.sh [-v]
#	-v also displays the random relations with false or missing roots.
#
# Requires a C compiler ($CC or cc). Exits 0 if all checks pass.

cd "`dirname "$0"`/.." || exit 2
CC=${CC:-cc}
TMP=`mktemp -d` || exit 2
trap 'rm -rf "$TMP"' EXIT

for f in *.c lib/lib.c; do
	case $f in main.c) continue;; esac
	"$CC" -O2 -w -c -DLIBRARY=1 -DSECURE=1 -DHELP=0 -DSHARED_LIB=1 -DVERSION="\"`cat VERSION`\"" \
	    -I. -Ilib -o "$TMP/`basename $f .c`.o" $f &
done
wait
"$CC" -O2 -Wall -DSHARED_LIB=1 -Ilib -o "$TMP/lib_test" tests/lib_test.c "$TMP"/*.o -lm || exit 2
"$CC" -O2 -Wall -DSHARED_LIB=1 -Ilib -o "$TMP/score_test" tests/score_test.c "$TMP"/*.o -lm || exit 2
"$TMP/score_test" tests/lib_score.txt "$TMP/code.c" $1 >"$TMP/score" 2>&1 &
"$TMP/lib_test" >"$TMP/out" 2>&1
rv=$?
cat "$TMP/out"
if grep -v '^ok: \|^FAIL: \|^  got: \|^skipped: \|library tests' "$TMP/out" >"$TMP/stray"; then
	echo "FAIL: the library wrote to stdout or stderr:"
	cat "$TMP/stray"
	rv=1
fi
wait $! || rv=1
cat "$TMP/score"
"$CC" -O1 -w -o "$TMP/code" "$TMP/code.c" -lm && "$TMP/code" || rv=1

# The library once more, as a program with fast arithmetic compiles it. It has to tell NaN and infinity
# from numbers, so -fno-finite-math-only is the least it needs:
FAST="-O3 -ffast-math -fno-finite-math-only"
mkdir "$TMP/fast.d"
for f in *.c lib/lib.c; do
	case $f in main.c) continue;; esac
	"$CC" $FAST -w -c -DLIBRARY=1 -DSECURE=1 -DHELP=0 -DSHARED_LIB=1 -DVERSION="\"`cat VERSION`\"" \
	    -I. -Ilib -o "$TMP/fast.d/`basename $f .c`.o" $f 2>/dev/null &
done
wait
if "$CC" -O2 -w -DSHARED_LIB=1 -Ilib -o "$TMP/fast.d/lib_test" tests/lib_test.c "$TMP"/fast.d/*.o -lm 2>/dev/null; then
	if "$TMP/fast.d/lib_test" >"$TMP/fast.d/out" 2>&1; then
		echo "ok: the library compiled with $FAST"
	else
		grep -v '^ok: \|^skipped: ' "$TMP/fast.d/out"
		echo "FAIL: the library compiled with $FAST"
		rv=1
	fi
else
	echo "skipped: the compiler has no -ffast-math"
fi
exit $rv
