# Mathomatic

**A small, portable computer algebra system in plain C — and the rare one
that hands you its solutions as compilable C code.**

> **The latest version is 18.3.0** — see [what changed](CHANGELOG.md).
>
> **Version 18 was written with Claude Fable 5.2**, the AI model of Anthropic,
> in an intensive collaboration: see [who wrote what](#who-wrote-what).
>
> **The call interface of the library of version 18 is totally incompatible
> with version 17 and everything before it.** No function of the old interface
> is left: programs written for `matho_process()` neither compile nor run with
> it and [have to be rewritten](#coming-from-version-17). Version 17 stays
> available in the branch
> [`17`](https://github.com/Captain-Dirk/mathomatic/tree/17) and gets bug
> fixes there.

Mathomatic was written by George Gesslein II between 1987 and 2012 and
released under the GNU LGPL. After the author's death the project site
vanished; his final release (16.0.5) is preserved unchanged in a read-only
[archive repository](https://github.com/mfillpot/mathomatic), which
recommends forking — this repository is such a fork, and it aims beyond
conservation at a new version. The symbolic math engine remains his work;
on top of it this fork modernizes the sources (ANSI C prototypes, C++ and
MSVC/MinGW compatibility, a shared-library build), replaces the library API
by one made for embedding a solver into other programs, adds functions
(`ln`, `exp`, the trigonometric and hyperbolic ones, the normal distribution,
the Lambert W function), solves many more kinds of equations, also several
together and numerically where there is no formula,
and improves the code generator so that the emitted C
compiles as-is and matches the engine's semantics exactly (modulus modes,
`sqrt`/`cbrt` and real roots of negative numbers, absolute values,
factorials, expanded small powers).

## Versions

| Version | Where | What it is |
|---|---|---|
| **18.3.0** | tag `18.3.0`, branch `master` | the latest version |
| 17.0.2 | tag `17.0.2`, branch [`17`](https://github.com/Captain-Dirk/mathomatic/tree/17) | the old library interface, bug fixes only |
| 16.0.5 | tag `mathomatic-16.0.5` | the last release of George Gesslein II, 2012 |

What is new in version 18, in short:

- **A library made for embedding**: relations and expressions instead of
  commands, every real root returned separately and checked numerically,
  no input or output, and a limit for the effort of each call.
- **Functions**: `ln`, `exp`, `sin`, `cos`, `tan` and their inverses, the
  hyperbolic functions, the normal distribution, the Lambert W function, and
  `digamma`.
- **Solving**: the variable may be in several exponentials, logarithms, or
  sines and cosines. Polynomials with numbers as coefficients are factored
  completely; cubics have formulas, also with variables in their
  coefficients, and so have quartics with numbers. Equations like
  `x*e^x = y` are solved with the Lambert W function. Variables can be
  declared positive, several relations are solved for several variables,
  and what has no formula is found by Newton's method, in the library and
  in the code it generates.
- **Simplifying**: an exact check recognizes expressions that are 0, also
  with several roots; logarithms are split where that is shorter.
- **Speed**: values of expressions are calculated by compiled steps.

All of it is in the [change log](CHANGELOG.md), and in full detail in
[changes.txt](changes.txt).

## Why Mathomatic

Most computer algebra systems are big: a Lisp image (Maxima), a Python stack
(SymPy), or a C++ library with bignum dependencies (GiNaC, SymEngine).
Mathomatic is a single small C library with no dependencies beyond `libc`
and `libm`, LGPL-licensed so it can be linked into closed-source software
(what this fork added is under 0BSD, see [below](#who-wrote-what)),
and driven entirely by text strings: you pass in a relation, you get back
the solution for any of its variables as a string.

Its distinguishing feature is the `code` command: any solved equation can be
emitted as a ready-to-compile **C** (or Java or Python) statement. That
turns Mathomatic into a formula compiler — derive a solution symbolically,
generate the C expression, paste (or generate) it into your program:

```
1-> v = 4/3*pi*r^3
1-> solve r

         3*v   1
#1: r = ------^-
        (4*pi) 3

1-> code c
r = cbrt((3.0*v/(4.0*M_PI)));
1-> variables c
double          v;
double          r;
```

## A five-minute tour

Solving a general quadratic, with verification of all solutions:

```
1-> y = a*x^2 + b*x + c
1-> solve verify x
Equation is a degree 2 polynomial equation in x.
Equation was solved with the quadratic formula.

                                 1
        ((((b^2 + (4*a*(y - c)))^-)*sign) - b)
                                 2
#1: x = --------------------------------------
                        (2*a)

All solutions verified.
1-> code c
x = (((sqrt(((b*b) + (4.0*a*(y - c))))*sign) - b)/(2.0*a));
```

`sign` is Mathomatic's explicit "±": both roots in one expression, and one
`double sign = 1.0;` (or `-1.0`) away from compiling. Constants like `pi`
map to `M_PI`; roots and powers map to `sqrt`/`cbrt`, plain multiplication,
or `pow()`, whichever is fastest and most exact; with `code integer`,
expressions are emitted using integer arithmetic instead.

Simplification and calculus:

```
1-> h = (t^2+2*t+1)/(t+1)
1-> simplify

#1: h = 1 + t

1-> derivative t

#2: h' = 1
```

Type `help examples` at the prompt, or read the
[command reference](doc/am.html) and [manual](doc/manual.html).

## Capabilities

- **Algebra** — `simplify` (with selectable aggressiveness), `factor`,
  `unfactor` (expand), `fraction` (combine over a common denominator),
  full symbolic complex-number arithmetic (`i` is built in).
- **Equation solving** — `solve` isolates any variable that can be reached
  by transposition, also in an exponent, a logarithm, or a trigonometric
  function, and applies the quadratic formula to quadratic and
  biquadratic (any-degree `x^2n/x^n`) polynomial equations. Other polynomials
  with numbers as coefficients are factored completely, and each factor up to
  a quartic is solved in closed form; cubics also with variables in their
  coefficients. Equations with the variable in several exponentials,
  logarithms, or sines and cosines are reduced to these cases, and those like
  `x*e^x = y` or `x+ln(x) = y` to the Lambert W function.
  `solve verify` checks every returned root by substitution; the library
  checks each root numerically and returns all of them. It also solves
  several relations for several variables, takes into account which
  variables are positive, and finds a root by Newton's method where there is
  no formula.
- **Calculus** — `derivative` of any expression; `integrate` and `laplace`
  (and inverse) for polynomials; `taylor` series expansion; `nintegrate`
  for numerical definite integrals (Simpson's rule).
- **Code generation** — `code c | java | python | integer` emits solved
  equations as source code; `optimize` splits common subexpressions into
  separate assignments (CSE); `variables c` generates the declarations.
- **Workspace** — 200 independent equation spaces that commands can operate
  across, substitute between, and compare (`compare`, `eliminate`, ...).
- **Extras** — the `primes/` directory builds `matho-primes`,
  `matho-mult`, `matho-sum` and friends for quick number-theory work.

## Limitations — read before choosing

Mathomatic is deliberately small. Know what it does *not* do:

- **Floating-point, not exact, arithmetic.** All numeric coefficients are
  IEEE doubles with epsilon-based rounding — not arbitrary-precision
  rationals. Results can carry round-off; it is not a bignum CAS. Only
  factoring polynomials and checking for 0 use exact integers, of 64 bits,
  and give up if a number gets larger.
- **Few transcendental functions.** There are `ln`, `exp`, `sin`, `cos`, `tan`,
  their inverses `asin`, `acos`, `atan`, the normal distribution `normcdf`
  with its inverse `norminv`, `asinh`, the Lambert W function `lambertw` with
  its lower branch `lambertwm1`, and `digamma`. The other hyperbolic functions,
  `normpdf`, `erf` and `erfc` are converted to these. Trigonometry is basic: angles are in radians, a
  solution is only given within one period, and few identities are used to
  simplify. Arguments are taken as real numbers. The interactive `rmath`
  wrapper still converts trig functions to complex exponentials with m4 macros (`m4/`).
- **Solving is in closed form**: by transposition, the quadratic and the
  cubic formula, the quartic formula for numbers as coefficients, the Lambert
  W function for equations like `x*e^x = 1`, and by factoring polynomials
  with numbers as coefficients. Not solved are polynomials of degree 5 and
  more that have no such factors, quartics with variables in their
  coefficients, and most mixes of different functions of the unknown. For
  these the library finds a root by Newton's method (`matho_root()`). The
  roots of a cubic with variables in its coefficients lose digits for some
  values. Several relations are solved together where one after the other
  can be solved for a variable (`matho_solve_system()`), which is no general
  solver for systems. The interactive program shows only one solution of an
  equation that was split into factors, with a warning, and reduces systems
  step by step with the `eliminate` command.
- **Polynomial-only symbolic integration** (`integrate`, `laplace`).
- **Not reentrant, not thread-safe.** Nearly all state is global. One
  engine per process; serialize access with a mutex if threads are involved.
- **Fixed capacities.** 200 equation spaces; expression size is bounded
  (~60,000 tokens by default, tunable at compile time).

## How it compares

| | Mathomatic | GiNaC | SymEngine | SymPy | Maxima |
|---|---|---|---|---|---|
| Language / embedding | C, links anywhere | C++ | C++ (C API) | Python | Lisp (subprocess) |
| License | LGPL | GPL | MIT | BSD | GPL |
| Arithmetic | double + epsilon | exact (CLN) | exact (GMP) | exact | exact |
| Solve for a variable | real roots, each checked; several relations by substitution; Newton's method without a formula | linear systems only | limited | extensive | extensive |
| Emit compilable C | yes (`code c`) | yes (csrc printing) | yes (ccode) | yes (`ccode`/codegen) | via `fortran` etc. |
| Footprint / deps | tiny, none | moderate + CLN | moderate + GMP | large Python stack | large |

Pick Mathomatic when you want the *smallest* embeddable engine that can
take `"solve this for x"` at runtime and give back one line of C — and your
math is a few relations between real numbers, and fine in double precision.
Pick one of the others when you need exact arithmetic, large or general
systems of equations, more than basic trigonometry, or heavier symbolic
machinery.

## The symbolic math library

The library (`lib/`) is a solver for relations between real variables, made to
be embedded: read a relation, solve it for any of its variables, and get the
roots as text, as source code, or as a number. It writes nothing to any file,
installs no signal handlers, works the same in any locale, never exits, and
the effort of each call is limited. The complete interface is described in
[mathomatic.h](lib/mathomatic.h) and [mathomatic(3)](lib/mathomatic.3):

| Function | Purpose |
|---|---|
| `matho_relation_new(text, variables, &error)` | read a relation, optionally with a list of the variables that may be used |
| `matho_variable_count()`, `matho_variable_name()`, `matho_variable_used()` | its variables, known by their number |
| `matho_solve(relation, variable, &error)`, `matho_next(root)` | the real roots, each checked numerically |
| `matho_conditional(root)`, `matho_inexact(root)` | whether a root is valid only for some values of the other variables; whether it loses digits for some |
| `matho_positive(relation, variable, 1)` | tell that a variable is positive, which makes roots simpler and fewer |
| `matho_solve_system()`, `matho_substitute()` | several relations for as many variables; one step of that |
| `matho_residual()`, `matho_derivative()`, `matho_root()` | the root by Newton's method, if there is no formula |
| `matho_implicit(relation, variable, by, &error)` | the derivative of a variable from the relation as it is, with or without a formula |
| `matho_text()`, `matho_code()`, `matho_value()` | an expression as text, as C, Java or Python code, or its value |
| `matho_function_code(name)`, `matho_function_name(index)` | the C source of what the code needs beyond `math.h`, and of Newton's method; the names there are |
| `matho_limit(limit)`, `matho_abort()` | limit the effort of each call, or abort it from another thread |
| `matho_relation_free(relation)` | free the relation and everything made from it |
| `matho_version()`, `matho_cleanup()` | version for cache keys; free the memory of the engine |

```c
#include <stdio.h>
#include "mathomatic.h"

int main(void)
{
    static const char *const names[] = { "F", "S", "R", "T", NULL };
    matho_error error;
    matho_relation *relation = matho_relation_new("F = S*exp(R*T)", names, &error);
    const matho_expression *root;

    if (relation == NULL) {
        printf("error at %d: %s\n", error.position, error.message);
        return 1;
    }
    for (root = matho_solve(relation, 2, &error); root; root = matho_next(root))
        printf("R = %s\n", matho_text(root));    /* R = ln(F/S)/T */
    matho_relation_free(relation);
    return 0;
}
```

There is one engine per process: only one thread at a time may call functions
with an `error` argument. Results can be used by any thread at any time.

### Coming from version 17

There is no compatibility layer. The two libraries have only the names
`matho_version()`, `matho_limit()`, and `matho_abort()` in common. What a program
did before, and what it does now:

| Version 17 | Version 18 |
|---|---|
| `matho_init()`, `matho_clear()`, `free_mem()` | nothing to initialize; `matho_relation_free()`, and `matho_cleanup()` at the end |
| `matho_parse("y = ...")` | `matho_relation_new("y = ...", names, &error)` |
| `matho_process("solve verifiable x")` | `matho_solve(relation, x, &error)` |
| one solution with `sign` variables | a list of roots, `matho_next(root)`, each marked if it is valid only for some values |
| `matho_process("code c")` | `matho_code(root, MATHO_C, ...)` |
| `matho_process("derivative x")` | `matho_derivative(root, x, &error)` |
| the output string, `free()` | `matho_text(root)`, freed with the relation |
| `matho_warning()`, error messages in the output string | `matho_error` with a status, a message, and a position |
| `matho_outfile()` | the library writes nothing |
| any other command | only in the interactive program |

- **Static library:** `cd lib && make` builds `libmathomatic.a`, the
  `testmain` exerciser, and installs the header and man page via `make install`.
- **Shared library:** compile with `-DSHARED_LIB=1` (all sources compiled
  with `-DLIBRARY`; a unity build that `#include`s the `.c` files works
  well). `mathomatic.h` resolves symbol visibility automatically:
  `dllexport`/`visibility("default")` while building, `dllimport` for
  Windows consumers.
- **Compiler options:** the library is tested with `-O2`, and with
  `-O3 -ffast-math -fno-finite-math-only`. It has to tell NaN and infinity
  from numbers, so with fast arithmetic `-fno-finite-math-only` is needed.

## Building

```sh
make            # the interactive program (add READLINE=1 for line editing)
make test       # run the regression test suite — should end 100% correct
cd lib && make  # the symbolic math library
```

Builds cleanly on Unix/Linux/macOS with gcc or clang, and — in this fork —
with MSVC and MinGW (cross-)compilers on or for Windows (`compile.mingw`,
CMake). See `INSTALL.txt` for the full upstream instructions and tunables
(`-DSECURE` for a sandboxed engine without file/shell access, m4 wrappers,
localization, ...).

## Documentation

- [`CHANGELOG.md`](CHANGELOG.md) — what changed in each version of this fork;
  [`changes.txt`](changes.txt) has every change
- [`TESTING.md`](TESTING.md) — what is tested and how, the comparison with
  version 17 and SymPy, what does not work yet, and where to start when
  adding a function or a way of solving
- [`doc/manual.html`](doc/manual.html) — user manual
- [`doc/am.html`](doc/am.html) — complete command reference
- [`doc/quickrefcard.html`](doc/quickrefcard.html) — printable quick reference
- `mathomatic.1`, `rmath.1`, `lib/mathomatic.3` — man pages
- `examples/`, `tests/` — annotated example scripts, doubling as the test suite
- `tests/codegen_test.sh`, `tests/lib_test.sh` — tests of the generated code and of
  the library; the latter keeps a score of how many relations are solved correctly
- `tests/compare/` — the relations and expressions of the comparison, and the
  program that runs them
- `help` / `help examples` — built into the program itself

## Who wrote what

**George Gesslein II** wrote Mathomatic from 1987 to 2012: the symbolic math
engine, the interactive program, and its documentation, up to version
16.0.5. Copyright © 1987–2012 George Gesslein II, licensed under the
[GNU Lesser General Public License v2.1](COPYING); the documentation is under
the GNU FDL.

**This fork** carries his work forward so that it remains available, usable,
and improving. Its first changes were made by hand in 2023: ANSI C
prototypes, the compilers for Windows, the shared library. Version 17 of
2026 has these, and code generation that compiles as it is.

**Version 18 was written with Claude Fable 5.2**, the AI model of Anthropic,
in December 2026, and Claude did most of the writing: the library interface
and its implementation, the functions from `ln` to the Lambert W function,
the ways of solving that version 18 added, the exact arithmetic with
polynomials (factoring, common divisors, the cubic and the quartic formula),
the numerical check of every root, the compiled evaluation, the tests with
their score of solved relations, and this documentation. The owner of the
fork set the goals, decided what the library is for and what it must not
become, and judged the results, which were measured against version 17 and
against SymPy, see the [change log](CHANGELOG.md).

Everything that this fork has added and changed since version 17.0 is under
the [Zero-Clause BSD license](COPYING.0BSD), which allows any use and asks
for nothing. Most source files have work of both in them: such a file, and
the library and the program as a whole, can only be used under the LGPL,
while the parts of this fork may be taken and used by themselves under 0BSD.
[COPYING.0BSD](COPYING.0BSD) says which files are entirely its own.
