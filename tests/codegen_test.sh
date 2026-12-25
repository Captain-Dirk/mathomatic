#!/bin/sh
# Test the C, Java, and integer code output of Mathomatic's "code" command.
#
# First checks the emitted text for the expected forms (fmod, cbrt, fabs,
# tgamma, warnings), then compiles the emitted modulus code with a C compiler
# and compares it numerically against reference implementations of the three
# modulus_mode semantics of Mathomatic's calc() (see simplify.c).
#
# Usage: ./codegen_test.sh [path-to-mathomatic]
#
# Requires a C compiler ($CC or cc). Exits 0 if all checks pass.

MATHO=${1:-../mathomatic}
command -v "$MATHO" >/dev/null 2>&1 || MATHO=mathomatic
command -v "$MATHO" >/dev/null 2>&1 || { echo "mathomatic binary not found"; exit 2; }
CC=${CC:-cc}

TMP=`mktemp -d` || exit 2
trap 'rm -rf "$TMP"' EXIT
fail=0

# Feed lines to mathomatic, print the last output line (the generated code).
run() {
	printf '%s\n' "$@" | "$MATHO" -q -c 2>&1 | tail -n 1
}

# check <name> <expected-substring> <actual>
check() {
	if printf '%s' "$3" | grep -qF "$2"; then
		echo "ok: $1"
	else
		echo "FAIL: $1"
		echo "  expected substring: $2"
		echo "  got:                $3"
		fail=1
	fi
}

## Results of solving, simplifying, and parsing.

# The same as run(), but the result in single-line format.
line() {
	printf '%s\n' 'set no display2d' "$@" | "$MATHO" -q -c 2>&1 | grep -v '^$' | tail -n 1
}

check "false root is removed" 'x = y - b' \
	"`line 'y = (x^2-b^2)/(x-b)' 'solve verify x' 'list'`"
check "false root is removed, more terms" 'd = y - 1 - b - s' \
	"`line 'y = b+(s^2-d^2)/(s-d)+1' 'solve verify d' 'list'`"
check "false root is removed, large constant" 'x = y - 9409' \
	"`line 'y = (9409^2-x^2)/(9409-x)' 'solve verify x' 'list'`"
check "sign of u*(-u)^.5" 'y = -1*((b - a)^(1/2))' \
	"`line 'y = (a-b)/(b-a)^.5' 'simplify'`"
check "root of a power of a negated product" 'y = x^(9/2)' \
	"`line 'y = (-((-x)^3))^1.5' 'simplify'`"

check "rounding errors of a fraction" '((a - 9)/(3*(a + (3*(x + 1)))))' \
	"`line 'y = ((2*x+4)*(3*a+2))+x+((2*a+2+5*x)/(a+3*x+3))' 'simplify'`"
check "x = 0 comes from squaring and is no solution" 'Solve failed' \
	"`line 'x-(x^2+1)^(1/2) = (4*x^2+1)^(1/2)' 'solve x'`"
check "two-line fractions in a sum that is too wide for the screen" ' + (x*((7*b) + (5*ln(1 + a))))' \
	"`printf '%s\\n' 'y = b*x + (2*b+5*a+1)/(2*a+b+2) + 14*a*x*b*z + 5*b*(5*a+2) + x*(7*b+5*ln(1+a))' | "$MATHO" -q -c 2>&1 | grep ln`"
nested=`awk 'BEGIN { for (i = 0; i < 90; i++) printf "(1+x*"; printf "x"; for (i = 0; i < 90; i++) printf ")" }'`
check "compare 90 nested parentheses" 'is equal to z' \
	"`line "y = $nested" "z = $nested" 'compare 1 2'`"

## Logarithms and other functions.

check "solve for a variable in an exponent" 'n = ln(f/p)/ln(1 + r)' \
	"`line 'f = p*(1+r)^n' 'solve n' 'list'`"
check "solve for a variable in a logarithm" 'a = e^p*b' \
	"`line 'p = ln(a/b)' 'solve a' 'list'`"
check "a function is no integer" 'y = sin(3) % 1' \
	"`line 'y = sin(3)%1'`"
check "sine of a large number" 'y = -0.852200849767' \
	"`line 'y = sin(x)' 'calculate' '1e22'`"
check "no wrong limit of exponential functions" 'take the limit because solve failed' \
	"`line 'y = e^x-e^(2*x)' 'limit x inf'`"
check "warning about the other factors of a product" 'solutions where another factor is zero were removed' \
	"`printf '%s\n' '(cos(x)-a)*(sin(x)-y) = 0' 'solve x' | "$MATHO" -q -c 2>&1`"
check "derivative of ln()" "1/x" \
	"`line 'y = ln(x)' 'derivative x'`"
check "derivative with the variable in the exponent" 'ln(a)' \
	"`line 'y = a^x' 'derivative x'`"
check "ln() and exp() cancel" 'y = x' \
	"`line 'y = ln(exp(x))'`"
check "sqrt(), cbrt(), abs()" 'y = (x^(1/2)) + (x^(1/3)) + ((x^2)^(1/2))' \
	"`line 'y = sqrt(x)+cbrt(x)+abs(x)'`"
check "log() and exp() in C" '(log(x) + exp(a*x))' \
	"`run 'y = ln(x)+exp(a*x)' 'code c'`"
check "log() and exp() in Python" '(math.log(x) + math.exp(a*x))' \
	"`run 'y = ln(x)+exp(a*x)' 'code python'`"

check "solve for a variable in the normal distribution" 'x = norminv(p) + b' \
	"`line 'p = normcdf(x-b)' 'solve x' 'list'`"
check "erf() and erfc()" 'y = 1' \
	"`line 'y = erf(x)+erfc(x)' 'simplify'`"
check "normal distribution in C" '((0.5*erfc(-0.70710678118654752*x)) + norminv(a*x))' \
	"`run 'y = normcdf(x)+norminv(a*x)' 'code c'`"
check "normal distribution in Python" '((0.5*math.erfc(-0.70710678118654752*x)) + statistics.NormalDist().inv_cdf(a*x))' \
	"`run 'y = normcdf(x)+norminv(a*x)' 'code python'`"

check "solve for a variable in two exponents" 'x = ln(-1*(1 + (((1 + (4*y))^(1/2))*sign))/2)' \
	"`line 'y = e^(2*x)+e^x' 'solve x' 'list'`"
check "solve for an angle" 'x = acos(y/a)*sign' \
	"`line 'y = a*cos(x)' 'solve x' 'list'`"
check "solve for an angle that occurs twice" 'x = atan(b/a)' \
	"`line 'a*sin(x) = b*cos(x)' 'solve x' 'list'`"
check "sine and cosine squared" 'y = 1' \
	"`line 'y = sin(x)^2+cos(x)^2'`"
check "derivative of cos()" '= -1*sin(x)' \
	"`line 'y = cos(x)' 'derivative x'`"
check "integration of sin() is refused" 'Integration failed' \
	"`line 'y = sin(x)' 'integrate x' 2>&1`"
check "trigonometric functions in C" '(sin(x) + atan(a*x))' \
	"`run 'y = sin(x)+atan(a*x)' 'code c'`"
check "asinh() in C" 'y = asinh(a*x);' \
	"`run 'y = asinh(a*x)' 'code c'`"
check "asinh() in Python" 'math.asinh(a*x)' \
	"`run 'y = asinh(a*x)' 'code python'`"
check "asinh() in Java" '(Math.signum(x)*Math.log1p(Math.abs(x)*(1.0 + Math.abs(x)/(1.0 + Math.hypot(1.0, x)))))' \
	"`run 'y = asinh(x)' 'code java'`"
check "asinh() of a large negative number" 'y = -21.41641301750' \
	"`line 'y = asinh(x)' 'calculate' '-1e9'`"
check "solve for a variable in sinh()" 'x = asinh(y/a)' \
	"`line 'y = a*sinh(x)' 'solve x' 'list'`"
check "trigonometric functions in Java" '(Math.cos(x) + Math.asin(a*x))' \
	"`run 'y = cos(x)+asin(a*x)' 'code java'`"
check "trigonometric functions in Python" '(math.tan(x) + math.acos(a*x))' \
	"`run 'y = tan(x)+acos(a*x)' 'code python'`"

## Textual checks of the emitted code.

check "square strength reduction" '(x*x)' \
	"`run 'y = x^2' 'code c'`"
check "fmod for double modulus, mode 0" 'fmod(a, b)' \
	"`run 'set modulus_mode 0' 'y = a % b' 'code c'`"
check "adjusted double modulus, mode 1" '(fmod(a, b) != 0 && (fmod(a, b) < 0) != (b < 0) ? fmod(a, b) + b : fmod(a, b))' \
	"`run 'set modulus_mode 1' 'y = a % b' 'code c'`"
check "adjusted double modulus, mode 2" '(fmod(a, b) < 0 ? fmod(a, b) + fabs(b) : fmod(a, b))' \
	"`run 'set modulus_mode 2' 'y = a % b' 'code c'`"
check "adjusted integer modulus, mode 2" '((a % b) < 0 ? (a % b) + labs(b) : (a % b))' \
	"`run 'y = a % b' 'code integer'`"
check "adjusted Java modulus, mode 2" '((a % b) < 0 ? (a % b) + Math.abs(b) : (a % b))' \
	"`run 'y = a % b' 'code java'`"
check "real cube root" 'cbrt(x)' \
	"`run 'y = x^(1/3)' 'code c'`"
check "real cube root, Java" 'Math.cbrt(x)' \
	"`run 'y = x^(1/3)' 'code java'`"
check "real fifth root" 'copysign(pow(fabs(x), (1.0/5.0)), x)' \
	"`run 'y = x^(1/5)' 'code c'`"
check "real fifth root, Java" 'Math.copySign(Math.pow(Math.abs(x), (1.0/5.0)), x)' \
	"`run 'y = x^(1/5)' 'code java'`"
check "real cube root, Python" 'math.copysign(abs(x)**(1.0/3.0), x)' \
	"`run 'y = x^(1/3)' 'code python'`"
check "integer division" '(trunc(a/b)*c)' \
	"`run 'y = a//b*c' 'code c'`"
check "integer division, Java" '(a/b < 0 ? Math.ceil(a/b) : Math.floor(a/b))' \
	"`run 'y = a//b' 'code java'`"
check "integer division, Python" 'math.trunc(a/b)' \
	"`run 'y = a//b' 'code python'`"
check "integer division of integers" '(a/b)' \
	"`run 'y = a//b' 'code integer c'`"
check "absolute value" 'fabs(x)' \
	"`run 'y = |x|' 'code c'`"
check "absolute value of expression" 'fabs((a + b))' \
	"`run 'y = |a+b|' 'code c'`"
check "odd power of absolute value" 'pow(fabs(x), 3.0)' \
	"`run 'y = |x|^3' 'code c'`"
check "odd power of absolute value, Java" 'Math.pow(Math.abs(x), 5.0)' \
	"`run 'y = |x|^5' 'code java'`"
check "factorial as true gamma" 'tgamma(x + 1.0)' \
	"`run 'y = x!' 'code c'`"
check "square root" 'sqrt(x)' \
	"`run 'y = x^(1/2)' 'code c'`"
check "square root of expression" 'sqrt((a + x))' \
	"`run 'y = (a+x)^(1/2)' 'code java'`"
check "real cube root, general" 'pow(cbrt(x), 2.0)' \
	"`run 'y = x^(2/3)' 'code c'`"
check "cube expansion" '(x*x*x)' \
	"`run 'y = x^3' 'code c'`"
check "fourth power expansion" '((a + b)*(a + b)*(a + b)*(a + b))' \
	"`run 'y = (a+b)^4' 'code c'`"
check "integer mode power uses pow" 'pow(x, n)' \
	"`run 'y = x^n' 'code integer'`"
check "fourth root stays pow" 'pow(x, (1.0/4.0))' \
	"`run 'y = x^(1/4)' 'code c'`"
check "three halves power stays pow" 'pow(x, (3.0/2.0))' \
	"`run 'y = x^(3/2)' 'code c'`"
check "complex number warning" 'complex number support' \
	"`printf '%s\n' 'y = 2*i*x' 'code c' | \"$MATHO\" -q -c 2>&1 | grep -i warning`"

## Numeric checks: compile the emitted modulus code and compare it
## against the reference semantics for many operand sign combinations.

for m in 0 1 2; do
	run "set modulus_mode $m" 'y = a % b' 'code c'
done | sed -e 's/^y = /return /' | awk '{ printf "case %d: %s\n", NR-1, $0 }' > "$TMP/modcases.inc"

for m in 1 2; do
	run "set modulus_mode $m" 'y = a % b' 'code integer'
done | sed -e 's/^y = /return /' | awk '{ printf "case %d: %s\n", NR, $0 }' > "$TMP/imodcases.inc"

cat > "$TMP/codegen_check.c" <<'EOF'
#include <stdio.h>
#include <math.h>
#include <stdlib.h>

static double emitted(int mode, double a, double b)
{
	switch (mode) {
#include "modcases.inc"
	}
	return NAN;
}

static long iemitted(int mode, long a, long b)
{
	switch (mode) {
#include "imodcases.inc"
	}
	return 0;
}

/* reference: the MODULUS semantics of Mathomatic's calc() in simplify.c */
static double reference(int mode, double a, double b)
{
	double r = fmod(a, b);
	if (mode && r < 0.0)
		r += fabs(b);
	if (mode == 1 && b < 0.0 && r > 0.0)
		r += b;
	return r;
}

int main(void)
{
	/* includes 0.001 % 1e9, which catches precision loss from unconditional adjustment */
	double vals[] = {7, -7, 3, -3, 2.5, -2.5, 0, 1e9, -1e9, 0.001};
	int n = sizeof(vals)/sizeof(vals[0]);
	int mode, i, j, bad = 0;
	long ia, ib;

	for (mode = 0; mode <= 2; mode++)
		for (i = 0; i < n; i++)
			for (j = 0; j < n; j++) {
				double a = vals[i], b = vals[j], e, r;
				if (b == 0) continue;
				e = emitted(mode, a, b);
				r = reference(mode, a, b);
				if (fabs(e - r) > 1e-9 * (fabs(r) + 1)) {
					printf("FAIL: double mode=%d a=%g b=%g emitted=%.17g reference=%.17g\n",
					    mode, a, b, e, r);
					bad++;
				}
			}
	for (mode = 1; mode <= 2; mode++)
		for (ia = -25; ia <= 25; ia++)
			for (ib = -25; ib <= 25; ib++) {
				if (ib == 0) continue;
				if ((double) iemitted(mode, ia, ib) != reference(mode, (double) ia, (double) ib)) {
					printf("FAIL: integer mode=%d a=%ld b=%ld emitted=%ld\n",
					    mode, ia, ib, iemitted(mode, ia, ib));
					bad++;
				}
			}
	if (cbrt(-8.0) != -2.0) { puts("FAIL: cbrt"); bad++; }
	if (pow(cbrt(-8.0), 2.0) != 4.0) { puts("FAIL: cbrt power"); bad++; }
	if (fabs(tgamma(5.0 + 1.0) - 120.0) > 1e-9) { puts("FAIL: tgamma"); bad++; }
	if (fabs(-1e200) != 1e200) { puts("FAIL: fabs overflow"); bad++; }
	if (bad == 0)
		puts("ok: emitted modulus code matches calc() semantics");
	return bad != 0;
}
EOF

if "$CC" -O2 -Wall -I"$TMP" -o "$TMP/codegen_check" "$TMP/codegen_check.c" -lm; then
	"$TMP/codegen_check" || fail=1
else
	echo "FAIL: emitted code does not compile"
	fail=1
fi

if [ $fail = 0 ]; then
	echo "All code generation tests passed."
else
	echo "Code generation tests FAILED."
fi
exit $fail
