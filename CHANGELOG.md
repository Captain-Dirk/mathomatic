# Changes

The latest version is **18.3.0**. This page sums up each version of this fork.
Every single change is in [changes.txt](changes.txt), which continues the
log of the original author; his changes before version 16 are in
[changes_series_15.txt](changes_series_15.txt).

| Version | Where | What it is |
|---|---|---|
| **18.3.0** | tag [`18.3.0`](https://github.com/Captain-Dirk/mathomatic/tree/18.3.0), branch `master` | the latest version |
| 18.2.0 | tag [`18.2.0`](https://github.com/Captain-Dirk/mathomatic/tree/18.2.0) | |
| 18.1.0 | tag [`18.1.0`](https://github.com/Captain-Dirk/mathomatic/tree/18.1.0) | |
| 18.0.0 | tag [`18.0.0`](https://github.com/Captain-Dirk/mathomatic/tree/18.0.0) | the first with the new library interface |
| 17.0.2 | tag [`17.0.2`](https://github.com/Captain-Dirk/mathomatic/tree/17.0.2), branch [`17`](https://github.com/Captain-Dirk/mathomatic/tree/17) | the old library interface, bug fixes only |
| 16.0.5 | tag [`mathomatic-16.0.5`](https://github.com/Captain-Dirk/mathomatic/tree/mathomatic-16.0.5) | the last release of George Gesslein II, 2012 |

Programs that use the library of version 17 have to be rewritten for version
18, see [Coming from version 17](README.md#coming-from-version-17).

## 18.3.0

26 December 2026. More relations are solved, also several of them for several
variables; what has no formula is found numerically by the library; and
values are calculated faster. The interface of 18.2 is as it was, with
new functions beside it; a program gets more roots than before, and some of
them marked as conditional.

Solving:

- Cubics with variables in their coefficients are solved, like
  `a*x^3+b*x^2+c*x+d = 0`, or the price of a bond with three coupons for its
  yield. Where it depends on the values which formula applies, the library
  returns the roots of both; those of the other one are not real then. The
  roots of such a cubic are conditional: they lose digits where one is close
  to another, or much smaller than the coefficients. `matho_inexact()` tells
  which roots these are; improve them with `matho_root()` where that matters.
- Quartics with numbers as coefficients are solved, like `x^4+x-1 = 0`.
  Where the formula of a cubic or quartic has numbers too large to write
  exactly, like for `13*x^3+4*x^2+7*x+9 = 0`, the roots are numbers; such a
  factor used to make the whole polynomial unsolved.
- There is the Lambert W function: `lambertw(x)` is the w from -1 on with
  `w*e^w = x`, and `lambertwm1(x)` the one up to -1. With these,
  `x*e^x = y`, `e^x+x = y`, `x+ln(x) = y`, `x*ln(x) = y`, `x^x = y` and
  `a^x = b*x+c` are solved for x.
- What is in a logarithm is positive, or the relation is not real. So
  `ln(x^2)` is `2*ln(x)` in a relation that has `ln(2*x)` too, and
  `y = (a+b)*ln(x^2)+a*ln(2*x)` is solved.
- `matho_positive()` tells that a variable is positive, like a price. Then
  the root of `x^2` is `x`, a solution that is never positive is no root, and
  the cubic of the bond has a single formula.
- `matho_solve_system()` solves several relations for as many variables, by
  solving one after the other and replacing its variable in the rest;
  `matho_substitute()` is one such step.
- `matho_root()` finds a root by Newton's method where there is no formula,
  from the residual and its derivative. `matho_implicit()` is the derivative
  of a variable with respect to another one from the relation as it is, which
  needs no formula either.

Functions and code:

- `digamma(x)` is new, and with it the derivative of `x!`, which is
  `x!*digamma(x+1)`.
- `matho_function_code()` returns the C source of the functions that the
  code uses and `math.h` does not have: `norminv`, `lambertw`, `lambertwm1`
  and `digamma`, and of `newton`, which is what `matho_root()` does. These
  are the very functions that the library calculates with, and they are
  right also if the code is compiled with `-ffast-math`.
  `matho_function_name()` lists their names.
- `matho_value()` is three times as fast: an expression is compiled to a
  list of steps when it is made.

Simplifying:

- Logarithms of products, quotients and powers are split if that makes an
  expression shorter, those of numbers into their prime factors:
  `ln(x^3)-3*ln(x)` is 0, `ln(2*x)-ln(2)` is `ln(x)`, `ln(8)/ln(2)` is 3,
  and `ln(12)-ln(3)` is `2*ln(2)`.
- `(x^4)^(1/4)` is `(x^2)^(1/2)`, and `9^(1/4)` is `3^(1/2)`.
- The library simplifies large fractions that it gave up on before, as the
  last simplification of a root may take longer.

Fixed:

- Compiled with `-O3 -ffast-math`, factoring an integer could end with
  "Internal error factoring integers": the compiler multiplies with the
  reciprocal instead of dividing, and 443/443 is not 1 then. A relation with
  the root of such a number, which is what the formulas for cubics often
  have, was not solved. Every version had this, the original too.

Tests:

- [TESTING.md](TESTING.md) says what is tested and how, and has the numbers
  of this version next to those of version 17 and of SymPy; `tests/compare/`
  has the relations, the expressions and the program for that. The library
  test checks the values of the new functions, random cubics, quartics and
  linear systems, and the functions for generated code compiled with
  `-ffast-math`. It runs once more with the library itself compiled with
  `-O3 -ffast-math -fno-finite-math-only`, which found the error above.

License:

- What this fork has added and changed since version 17.0 is under the
  [Zero-Clause BSD license](COPYING.0BSD). The work of George Gesslein II
  stays under the LGPL, and with it the library and the program as a whole.

## 18.2.0

25 December 2026. More equations are solved, and more expressions are
recognized as equal.

Solving:

- Polynomials with numbers as coefficients are factored completely. So
  `x^5+9*x^4-8*x^3-165*x^2-317*x-168 = 0` is solved, which is
  `(x+1)*(x+3)*(x+8)*(x^2-3*x-7)`.
- Cubics without rational roots are solved, with Cardano's formula if there
  is one real root, or with cosines if there are three, like `x^3+x = y`. A
  cubic is left unsolved if it depends on other variables which of the two
  applies.
- If the variable is only raised to constant fractions, like in
  `x+x^(1/3) = 2`, the equation is solved as a polynomial in a root of it.
- Logarithms are split when solving, where that is right for all values:
  `ln(2*x)` into `ln(2)+ln(x)`, `ln(1/x)` into `-ln(x)`, and `ln(x^3)` into
  `3*ln(x)`. So `y = b*ln(1/x)-3*ln(2*x)` is solved.
- The library no longer loses roots where a factor is 0 that both sides were
  divided by, like `x = 1` of `7-5*x^(1/2)-7*x+5*x^(3/2) = 0`.

Simplifying:

- An expression is first checked for being 0 with exact arithmetic, as a
  fraction of polynomials in its variables, functions, and roots. This knows
  that `((x+1)^(1/2))^2` is `x+1`, and finds what the transformations missed.
- `((p*q)^(1/2))*(p^(1/2))` is `p*(q^(1/2))`, and no longer
  `((p^2)*q)^(1/2)`, which lost that `p` is not negative.

## 18.1.0

25 December 2026.

- Polynomial equations that are not solved otherwise are split into factors:
  those without repeated factors, and a linear factor for each rational root.
  Each is solved by itself, like `x^3-6*x^2+11*x-6 = 0`. The library returns
  all roots, the program one of them, with a warning.

## 18.0.0

24 December 2026. The library has a new call interface, which is totally
incompatible with all versions before.

Library:

- There are relations, variables, and expressions now, instead of commands
  and equation numbers: see [mathomatic.h](lib/mathomatic.h). The library
  does no input or output at all.
- All real roots are returned separately. Each is checked numerically, and
  marked if it is valid only for some values of the other variables.
- If there is no formula, `matho_residual()`, `matho_derivative()`, and
  `matho_value()` give what Newton's method needs.
- The effort of each call is limited, so that it always returns.

Functions:

- `ln`, `exp`, `sqrt`, `cbrt`, and `abs`.
- `sin`, `cos`, `tan`, `asin`, `acos`, and `atan`, with angles in radians.
  Solutions are given within one period.
- `sinh`, `cosh`, `tanh`, `asinh`, `acosh`, and `atanh`. `asinh` is exact for
  large negative numbers; the others are converted to powers of e and
  logarithms.
- The normal distribution: `normcdf`, its inverse `norminv`, `normpdf`,
  `erf`, and `erfc`.

Solving:

- Equations with the variable in several exponents or logarithms, like
  `y = e^(2*x)+e^x`, `y = (e^x-e^-x)/2`, or `y = ln(x)+ln(x+a)`.
- Equations with the variable in several sines and cosines.
- Products that are 0 are solved for each factor by the library.

Simplifying:

- Numbers that differ from a fraction with a small denominator only by
  rounding errors are shown as that fraction, like 1/3 instead of
  0.33333333333334.

## 17.0.2

26 December 2026, in the branch `17`. The fix of 18.3.0 for factoring
integers in a library compiled with `-O3 -ffast-math`, see there.

## 17.0.1

23 December 2026. Bug fixes for use as an embedded solver.

- `solve verify` removes roots that do not satisfy the original equation.
- Several wrong results of simplifying, parsing, and of the generated code
  were fixed, see [changes.txt](changes.txt).
- The library has an effort limit, `matho_limit()` and `matho_abort()`, as
  some small equations take practically forever. Solving writes nothing to
  stdout any more.
- `tests/lib_test.sh` tests the library. It solves a fixed set of typical and
  random relations, checks every root and the generated code numerically,
  and fails if the score is worse than the last one recorded.

## 17.0.0

July 2026, the first version of this fork.

- All function definitions are ANSI C prototypes, so that the code also
  compiles as C++. It builds with Microsoft VC++ and MinGW for Windows, and
  as a shared library.
- The C code of the `code` command compiles as it is, and gives exactly what
  the engine calculates: `fmod()` for the modulus, `sqrt()` and `cbrt()` for
  roots, also of negative numbers, `fabs()` for absolute values, and
  `tgamma()` for factorials.
- `matho_version()` gives the version and the git hash, for cache keys.
