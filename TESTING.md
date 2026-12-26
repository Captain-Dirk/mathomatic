# Testing

What checks this code, how to run it, what the numbers were at version 18.3.0,
and where to start when changing something. Written for whoever works on
Mathomatic next.

## What to run

| Command | Checks | Needs | Takes |
|---|---|---|---|
| `make check` | the interactive program: runs `tests/all.in` and compares with `tests/all.out` | a C compiler | a second |
| `tests/lib_test.sh` | the library: everything in the next section | a C compiler; a C++ compiler for one check | half a minute |
| `tests/codegen_test.sh PROGRAM` | the `code` command of the program: the text it writes for C, Java and integers, and its modulus code, compiled, against reference implementations | a C compiler | seconds |
| `tests/compare/run.sh` | nothing by itself: it counts what is solved and simplified, see [Comparison](#comparison-with-version-17-and-sympy) | Python 3 with numpy and mpmath | 20 seconds |
| `tests/compare/run.sh --sympy --old PROGRAM` | the same next to SymPy and to the program of version 17 | also SymPy | minutes |

`tests/lib_test.sh` and `make check` have to pass before a change goes in.
(`make test` is `make check` with the time, and `make` alone also builds the
HTML documentation, which needs `rman`.)

To look for wrong use of memory, compile everything but `main.c` with
`-DLIBRARY=1 -DSECURE=1 -DHELP=0 -fsanitize=address,undefined`, link
`tests/lib_test.c` with it and run that. At 18.3.0 this reports nothing, with
the leak check on. On the way there it found a test that wrote beyond an
array.

## What the library tests do

`tests/lib_test.sh` compiles the library into a temporary directory and runs:

- **`tests/lib_test.c`**, about 380 checks with fixed expectations: what
  each kind of relation is solved to, as text; errors and where they are in
  the input; limits of effort; that results stay valid; that nothing is
  written anywhere. Since 18.3 also: the values of `lambertw`, `lambertwm1`,
  `digamma` and `norminv` against values calculated with 30 digits; cubics
  and quartics with random numbers, 300 each with small ones and with ones
  too large for the formulas, where every root has to be one and none may be
  missing; random linear systems; roots by `matho_root()` of relations
  without a formula.
- **`tests/score_test.c`**, which solves 24 typical relations for all of
  their 104 variables and 3000 random relations, and checks every root at
  random points against the relation, with an evaluator of its own in
  `long double` that shares no code with the library. It counts solved
  relations, false roots, missing roots, and conditional roots that are not
  marked. The counts are compared with the last line of
  **`tests/lib_score.txt`**: any number that got worse fails the test. If
  one got better, the test says so, and the new line is appended to that
  file with a word on what did it. So the file is the history of what the
  solver can do, and a change that loses a relation does not go unnoticed.
- **The generated code.** `score_test` writes a C program with the code of
  all roots it found (about 3400) and their values from `matho_value()` at
  four points each; the program is compiled and has to give the same
  numbers, to 1e-9. A point is left out if the root loses so many digits
  there that `matho_value()` differs from the `long double` value. The same
  file has the functions of `matho_function_code()`, and Newton's method as
  code, which has to find the same root as `matho_root()`.
- **The same functions compiled with `-ffast-math`**, where they have no
  value: such a compiler may leave out what a function does for NaN and
  infinity. They test for these with the bits of the number, and this test
  is why.
- **The library compiled with `-O3 -ffast-math -fno-finite-math-only`**,
  as a program with fast arithmetic compiles it, with `lib_test.c` once
  more. This found that such a compiler multiplies with the reciprocal where
  the factoring of integers divides, so that 443/443 was not 1, and any
  relation with the root of such a number ended in an internal error. Plain
  `-ffast-math` does not work, 35 of the checks fail with it: the library
  has to tell NaN and infinity from numbers.
- **The surroundings**: as a shared library it exports nothing but
  `matho_...` and uses none of `printf`, `exit`, `signal` and the like; the
  header compiles as C99 and as C++ with all warnings as errors, and every
  source file compiles as C++.

## How the library itself checks a root

A root is not returned because a derivation led to it. `check_roots()` in
`solve.c` calculates every candidate at a hundred points or more, chosen so
that the relation has a root there, and puts it into the relation. All of
this is done with a bound of the rounding error (`eval_operator()`), so that
"does not hold" and "cannot tell, the numbers are too large" are different
outcomes. A root that holds nowhere is dropped; one that fails at some
points is *conditional*; the first root is the one that is right most often
for positive values. Since 18.3 a root can also be *inexact*: right, but
losing digits for some values, which the roots of a cubic with variables in
its coefficients do.

This is the main net under every change of the solver: a new way of solving
may produce wrong candidates, and they do not get out. What it cannot see is
a root that is missing; `score_test.c` and the comparison below look for
these.

## Comparison with version 17 and SymPy

`tests/compare/` has what the numbers in the change log come from:

- `relations.txt`: 464 relations, each with the variable to solve for. 104
  are the typical ones; 72 each are polynomials with numbers, polynomials in
  a root, and random sums and quotients of logarithms, of exponentials and
  hyperbolic functions, and of trigonometric functions.
- `expressions.txt`: 368 expressions with the simple form that they have:
  fractions to cancel, polynomials to factor, differences that are 0, and
  identities of powers, logarithms, trigonometric and hyperbolic functions
  and roots.
- `compare.py` gives them to the library, and with `--old` to the program of
  version 17, with `--sympy` to SymPy. Nobody's answer is taken on trust:
  every root is put into its relation at random points, and every simplified
  expression is compared with the original there. A relation counts as
  *solved* if all roots are right and none is missing at these points; an
  expression as *simplified* if the result is equal and at most one operator
  longer than the simple form.
- `run.sh` builds what is needed and runs both.

At 18.3.0, with SymPy 1.13.3 (8 seconds for each relation, 10 for each
expression) and the program of version 17.0.1:

| Solved | Relations | 17.0.1 | 18.2.0 | 18.3.0 | SymPy | Neither 18.3.0 nor SymPy |
|---|---|---|---|---|---|---|
| Typical formulas | 104 | 95 | 102 | 103 | 103 | 1 |
| Polynomials | 72 | 11 | 72 | 72 | 72 | 0 |
| Polynomials in a root | 72 | 7 | 72 | 72 | 43 | 0 |
| Logarithms | 72 | 0 | 32 | 41 | 29 | 30 |
| Exponentials | 72 | 0 | 23 | 23 | 21 | 49 |
| Trigonometry | 72 | 0 | 27 | 27 | 18 | 45 |
| All | 464 | 113 | 328 | 338 | 286 | 125 |

Of what is not solved, the library has one relation with a missing root and
no wrong one; SymPy has 54 with a missing root and 5 with a wrong one, and
version 17 has 4 wrong ones and cannot read 167, which have functions it
does not know. One relation is solved by SymPy and not by 18.3.0:
`y = (a+b)*ln(x-b) + (a+b)*ln(1/x) + c`.

| Simplified | Expressions | 17.0.1 | 18.2.0 | 18.3.0 | SymPy |
|---|---|---|---|---|---|
| Fractions in one variable | 40 | 36 | 36 | 36 | 34 |
| Fractions in three variables | 40 | 26 | 22 | 26 | 26 |
| Polynomials to factor | 40 | 34 | 34 | 34 | 0 |
| Zero: polynomials | 40 | 40 | 40 | 40 | 40 |
| Zero: fractions | 40 | 40 | 40 | 40 | 40 |
| Zero: with roots | 40 | 14 | 40 | 40 | 40 |
| Zero: with exponentials | 40 | 40 | 40 | 40 | 40 |
| Powers | 20 | 19 | 20 | 20 | 20 |
| Logarithms | 16 | 0 | 11 | 16 | 12 |
| Trigonometry | 20 | 0 | 14 | 14 | 18 |
| Roots | 20 | 18 | 18 | 19 | 15 |
| Hyperbolic functions | 12 | 3 | 6 | 6 | 11 |
| All | 368 | 270 | 321 | 331 | 296 |

The columns 18.2.0 and 18.3.0 are the library; the interactive program of
18.3.0 has the same 331. Nobody returned an expression that is not equal to
what it was given. SymPy is asked with `simplify()`, which does not factor,
hence its 0; `factor()` would. The verdict of every single case is in
`tests/compare/results-18.3.0-solve.txt` and `results-18.3.0-simplify.txt`,
so that a later run can be compared with it line by line.

The relations that neither solves are almost all sums of different
functions of the unknown, like `y = cosh(x+b) + b*asinh(x/2) + exp(x-b)`,
for which there is no formula. `matho_root()` is for these.

Reading the tables: SymPy solves in the complex numbers and with exact
arithmetic, and can do far more than is asked here. The comparison is on
this library's home ground, one relation between real numbers. The typical
relations were written first, and the others, like the fractions and
polynomials to simplify, come from a random program. The identities of
powers, logarithms, roots, trigonometric and hyperbolic functions were
written by hand, and they are what this version was worked on with.

## Other measurements at 18.3.0

Done once, with programs that are not in the tree; the method is said so that
it can be repeated.

| What | Result | How |
|---|---|---|
| `matho_value()` against the evaluation it replaced | the same bits at 46,056 points of 1,919 expressions; 4 times as fast, 38 instead of 153 ns a call | both functions of `lib/lib.c` called for the residual, all roots and their derivatives of `relations.txt` |
| `lambertw`, `lambertwm1`, `norminv`, `digamma` | relative error at most 4.4e-15, 7e-16, 6.3e-16 (for probabilities down to 1e-300) and 1.3e-12 (next to a zero of digamma, where that is 5e-13 of the size of its terms) | 16,500 random arguments against mpmath with 40 digits |
| Cubics and quartics with numbers | 1,500 random quartics, and quintics with a rational root; 3,000 cubics and 3,000 quartics with a first coefficient up to 97, where the formulas have numbers too large to write: no wrong root, none missing, none given up | against `numpy.roots` |
| `matho_root()` | for the 136 relations without a formula, from a start 30 % off a root: a root in 87.5 % of 4,546 starts, in 78.1 % the one it came from; 1.4 microseconds a call | points made from `relations.txt` |
| `matho_implicit()` | equal to the quotient of numerical derivatives of the residual at 8,056 of 8,076 points; the other 20 are at steep points of an exponential of a tangent | the same points |
| Coefficients of 128 bits in `poly.c` | no gain: what overflows 64 bits overflowed these too, or filled the memory of a call earlier, and two relations got worse. Not kept | all inputs above, with a count at each place that gives up |

## What does not work

Known, and not hidden by the tests. A good place to start.

- **Solving.** Sums of different functions of the unknown have no formula.
  Quartics are solved for numbers as coefficients only, polynomials of
  degree 5 and more only where they have factors. The roots of a cubic with
  variables in its coefficients lose digits where two roots are close to
  each other or a root is much smaller than the coefficients; they are
  marked as inexact, and `matho_root()` from such a root gets the digits
  back. The formula with `sinh` and `asinh` for the case of one real root
  has no such cancellation, but needs hyperbolic functions that stay what
  they are.
- **Simplifying.** Hyperbolic functions are converted to powers of e when
  read, and nothing makes `tanh(x)` of `1 - 2/(e^(2*x) + 1)` again: 6 of 12
  in the table above. Trigonometric identities stop at the basic ones: no
  double angles, no sum of angles. A polynomial in several variables is not
  factored if it is a quadratic in one of them with a square as its
  discriminant, like `2*a^2 + 3*a*x + 6*a + x^2 + 4*x + 4`. Nested roots are
  not always denested. `expressions.txt` has an example of each; `simplify()`
  of SymPy does the hyperbolic and most of the trigonometric ones.
- **Exact arithmetic** is in 64 bits. Where the greatest common divisor of
  polynomials in several variables overflows, a method that calculates
  modulo primes would help, more bits do not.
- **`matho_value()`** has two switches for each step; a review estimated
  that one, with a code for each pair of operation and kind of operand,
  saves 20 to 30 % for formulas that are mostly arithmetic. An expression
  that occurs several times in a formula is calculated each time.
- **`matho_solve_system()`** is a sequence of separate calls of the solver,
  so the limit of effort applies to each of them and not to the whole.
- **The interactive program** has no way to tell that a variable is
  positive, and gives only the upper branch of the Lambert W function, with
  a warning that there may be another solution.

## Where things are

To add **a function** such as `digamma`, it needs an operator in `am.h`
(before `SINE`, the trigonometric ones are tested by range), and then:

| Place | What |
|---|---|
| `parse.c`, `functions[]` | its name |
| `simplify.c`, `function_value()` | its value |
| `simplify.c`, the `switch` in `calc()` that has `ARCSINH` | for which constant arguments it is calculated at once |
| `simplify.c`, `simp_function()` | what is not true for it: most rules there assume an odd function |
| `diff.c`, `d_recurse()` | its derivative |
| `solve.c`, `eval_operator()` | its value with a bound of the rounding error, for the checks of roots |
| `solve.c`, `g_of_f()` | its inverse, if it has one |
| `list.c`, `list_code()` | its name in C, Java and Python |
| `am.c`, a `..._SOURCE` macro, `function_source()` and `function_source_name()` | if `math.h` does not have it: the function itself, written once and used as code and as text |
| `lib/lib.c`, `code_task()` | languages that do not have it |
| `lib/mathomatic.h`, `lib/mathomatic.3`, `README.md` | that it exists |
| `tests/lib_test.c` | its values, a relation solved with it, its derivative |

**A way of solving** is a case in `solve_by_method()` in `solve.c`, tried
when plain transposition fails: it gets the two sides and the variable and
replaces them with an equation that the others can go on with, or with the
solution, like `solve_lambert()`. More solutions than one are added with
`add_solution()`. Whatever it produces is checked afterwards, so the thing to
get right is that no root is lost.

**A rule of simplification** that is not always an improvement follows the
pattern of `shorter_normal_form()` and `shorter_logarithms()`, called at the
end of `simpa_repeat_side()`: transform a copy, simplify, keep it if it is
shorter. What is known about signs is in `is_positive()`; a transformation
that holds for positive values only asks there.

**A function of the library** is a task in `lib/lib.c`: the exported
function fills a `task_arguments` and calls `run()`, which starts the engine
from scratch and catches every way a task can end. Results are made with
`new_expression()` and belong to their relation. `lib/mathomatic.h` is the
reference; the man page, the table in `README.md` and `CHANGELOG.md` follow.

The source files are listed in `makefile`, `lib/makefile` and
`CMakeLists.txt`, and programs that embed the library as a single
compilation unit list them once more. A new file has to be added in all of
these, which is a reason to put new code into the file it belongs to.
