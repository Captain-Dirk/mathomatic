#!/bin/sh
# Compile the symbolic math library and lib_test.c in a temporary directory
# and run the test. Also checks that the library writes nothing to stdout or stderr
# and can't, that it exports nothing but its interface if it is a shared library,
# and that the interface and the library itself compile as C++, too.
#
# Then solve typical and random relations with score_test.c, and compare the
# generated code with the solutions. This fails if the score is worse than the
# last line in lib_score.txt. If it is better, append the line displayed.
#
# At last the library test once more with the library compiled with -ffast-math.
#
# Usage: ./lib_test.sh [-v]
#	-v also displays the random relations with false or missing roots.
#
# Requires a C compiler ($CC or cc). Exits 0 if all checks pass.

cd "`dirname "$0"`/.." || exit 2
CC=${CC:-cc}
TMP=`mktemp -d` || exit 2
trap 'rm -rf "$TMP"' EXIT

FLAGS="-DLIBRARY=1 -DSECURE=1 -DHELP=0 -DSHARED_LIB=1 -DVERSION=\"`cat VERSION`\" -I. -Ilib"
for f in *.c lib/lib.c; do
	case $f in main.c) continue;; esac
	o=$TMP/`basename $f .c`
	{ "$CC" -O2 -w -fPIC -fvisibility=hidden -c $FLAGS -o "$o.o" $f || echo $f >"$o.failed"; } &
done
wait
ls "$TMP"/*.failed >/dev/null 2>&1 && exit 2
"$CC" -O2 -Wall -DSHARED_LIB=1 -Ilib -o "$TMP/lib_test" tests/lib_test.c "$TMP"/*.o -lm || exit 2
"$CC" -O2 -Wall -DSHARED_LIB=1 -Ilib -o "$TMP/score_test" tests/score_test.c "$TMP"/*.o -lm || exit 2
"$TMP/score_test" tests/lib_score.txt "$TMP/code.c" $1 >"$TMP/score" 2>&1 &
score=$!
"$TMP/lib_test" >"$TMP/out" 2>&1
rv=$?
cat "$TMP/out"
if grep -v '^ok: \|^FAIL: \|^  got: \|^skipped: \|library tests' "$TMP/out" >"$TMP/stray"; then
	echo "FAIL: the library wrote to stdout or stderr:"
	cat "$TMP/stray"
	rv=1
fi
wait $score || rv=1
cat "$TMP/score"

# The functions used by the library, and the ones it offers:
if "$CC" -shared -o "$TMP/lib.so" "$TMP"/*.o -lm 2>/dev/null && nm -D "$TMP/lib.so" >"$TMP/nm" 2>/dev/null; then
	sed -n 's/^ *U \([a-z_]*\).*/\1/p' "$TMP/nm" | grep -E '^_*(v?f?printf(_chk)?|puts|fputs|putchar|putc|fputc|fwrite|write|perror|fopen|open|exit|abort|system|popen|signal|sigaction|setlocale|getenv)$' >"$TMP/bad"
	sed -n 's/^[0-9a-f]* [A-TV-Z] //p' "$TMP/nm" | grep -v '^matho_\|^_' >>"$TMP/bad"
	if [ -s "$TMP/bad" ]; then
		echo "FAIL: the library uses or exports:" `cat "$TMP/bad"`
		rv=1
	else
		echo "ok: functions used and exported"
	fi
fi

# The interface in C and C++, and the library in C++:
CXX=${CXX:-c++}
echo '#include "mathomatic.h"' >"$TMP/h.c"
"$CC" -std=c99 -pedantic-errors -Wall -Wextra -Werror -Ilib -fsyntax-only "$TMP/h.c" || { echo "FAIL: mathomatic.h in C99"; rv=1; }
if command -v "$CXX" >/dev/null 2>&1; then
	cp "$TMP/h.c" "$TMP/h.cc"
	"$CXX" -pedantic-errors -Wall -Wextra -Werror -Ilib -fsyntax-only "$TMP/h.cc" || { echo "FAIL: mathomatic.h in C++"; rv=1; }
	for f in *.c lib/lib.c; do
		case $f in main.c) continue;; esac
		"$CXX" -x c++ -w -fsyntax-only $FLAGS $f || echo $f >>"$TMP/cxx" &
	done
	wait
	if [ -s "$TMP/cxx" ]; then
		echo "FAIL: not C++:" `cat "$TMP/cxx"`
		rv=1
	else
		echo "ok: C++"
	fi
fi

"$CC" -O1 -w -o "$TMP/code" "$TMP/code.c" -lm && "$TMP/code" || rv=1

# The functions of matho_function_code() once more, compiled so that a compiler may leave out
# what is there for NaN and infinity:
if "$CC" -O2 -ffast-math -w -o "$TMP/fast" "$TMP/code.c.fast.c" -lm 2>/dev/null; then
	"$TMP/fast" || rv=1
else
	echo "skipped: the compiler has no -ffast-math"
fi

# The library once more, as a program with fast arithmetic compiles it. It has to tell NaN and infinity
# from numbers, so -fno-finite-math-only is the least it needs:
FAST="-O3 -ffast-math -fno-finite-math-only"
mkdir "$TMP/fast.d"
for f in *.c lib/lib.c; do
	case $f in main.c) continue;; esac
	"$CC" $FAST -w -c $FLAGS -o "$TMP/fast.d/`basename $f .c`.o" $f 2>/dev/null &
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
