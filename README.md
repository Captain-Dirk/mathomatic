# Mathomatic

**A small, portable computer algebra system in plain C — and the rare one
that hands you its solutions as compilable C code.**

> **This is version 18.1.0. The call interface of its library is totally
> incompatible with version 17 and everything before it.** No function of the
> old interface is left: programs written for `matho_process()` neither compile
> nor run with it and [have to be rewritten](#coming-from-version-17). Version 17
> stays available in the branch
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
by one made for embedding a solver into other programs, adds `ln`, `exp` and the normal distribution,
and improves the code generator so that the emitted C
compiles as-is and matches the engine's semantics exactly (modulus modes,
`sqrt`/`cbrt` and real roots of negative numbers, absolute values,
factorials, expanded small powers).

## Why Mathomatic

Most computer algebra systems are big: a Lisp image (Maxima), a Python stack
(SymPy), or a C++ library with bignum dependencies (GiNaC, SymEngine).
Mathomatic is a single small C library with no dependencies beyond `libc`
and `libm`, LGPL-licensed so it can be linked into closed-source software,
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
  by transposition, and applies the quadratic formula to quadratic and
  biquadratic (any-degree `x^2n/x^n`) polynomial equations. `solve verify`
  checks every returned root by substitution.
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
  rationals. Results can carry round-off; it is not a bignum CAS.
- **Few transcendental functions.** There are `ln`, `exp`, `sin`, `cos`, `tan`,
  their inverses `asin`, `acos`, `atan`, and the normal distribution `normcdf`
  with its inverse `norminv`. The hyperbolic functions, `normpdf`, `erf` and
  `erfc` are converted to these. Trigonometry is basic: angles are in radians, a
  solution is only given within one period, and few identities are used to
  simplify. Arguments are taken as real numbers. The interactive `rmath`
  wrapper still converts trig functions to complex exponentials with m4 macros (`m4/`).
- **Solving is transposition + quadratic formula**, also for a power or a function of the
  variable, like `e^x` or `sin(x)`. No cubic/quartic
  radical formulas and no polynomial root radicals beyond biquadratic.
  There is no one-shot simultaneous-equation solver; systems are reduced
  step by step with the `eliminate` command (solve-and-substitute).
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
| Solve for a variable | transposition + quadratic | linear systems only | limited | extensive | extensive |
| Emit compilable C | yes (`code c`) | yes (csrc printing) | yes (ccode) | yes (`ccode`/codegen) | via `fortran` etc. |
| Footprint / deps | tiny, none | moderate + CLN | moderate + GMP | large Python stack | large |

Pick Mathomatic when you want the *smallest* embeddable engine that can
take `"solve this for x"` at runtime and give back one line of C — and your
math is algebraic, single-equation, and fine in double precision. Pick one
of the others when you need exact arithmetic, more than basic trigonometry, or
heavier symbolic machinery.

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
| `matho_conditional(root)` | whether a root is valid only for some values of the other variables |
| `matho_residual()`, `matho_derivative()` | what Newton's method needs, if there is no formula |
| `matho_text()`, `matho_code()`, `matho_value()` | an expression as text, as C, Java or Python code, or its value |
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

- [`doc/manual.html`](doc/manual.html) — user manual
- [`doc/am.html`](doc/am.html) — complete command reference
- [`doc/quickrefcard.html`](doc/quickrefcard.html) — printable quick reference
- `mathomatic.1`, `rmath.1`, `lib/mathomatic.3` — man pages
- `examples/`, `tests/` — annotated example scripts, doubling as the test suite
- `tests/codegen_test.sh`, `tests/lib_test.sh` — tests of the generated code and of
  the library; the latter keeps a score of how many relations are solved correctly
- `help` / `help examples` — built into the program itself

## License and provenance

Copyright © 1987–2012 George Gesslein II. Licensed under the
[GNU Lesser General Public License v2.1](COPYING); the documentation is
under the GNU FDL. This fork carries his work forward so that it remains
available, usable, and improving.
