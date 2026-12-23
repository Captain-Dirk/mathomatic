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
exit $rv
