/*
 * Regression test of the Mathomatic symbolic math library.
 *
 * Checks what a program embedding the library relies on: exact results, no silently
 * misread input, no wrong roots, clear errors, a limit on the effort, results that
 * stay valid, and no side effects on the process.
 *
 * Usage: lib_test, exits 0 if all checks pass.
 * See lib_test.sh, which compiles and runs this.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <signal.h>
#include <locale.h>
#ifndef	_WIN32
#include <sys/time.h>
#endif
#include "mathomatic.h"

static int	failures;
static char	result[10000];

static void
check(const char *name, int ok)
{
	printf("%s: ", ok ? "ok" : "FAIL");
	for (; *name; name++)
		printf(*name == '\n' ? "\\n" : "%c", *name);
	printf("\n");
	if (!ok) {
		printf("  got: %s\n", result);
		failures++;
	}
}

static void
add(const char *text)
{
	size_t	len = strlen(result);

	snprintf(result + len, sizeof(result) - len, "%s", text);
}

/* Return the number of a variable. */
static int
find(const matho_relation *r, const char *variable)
{
	int	i;

	for (i = 0; i < matho_variable_count(r) && strcmp(matho_variable_name(r, i), variable) != 0; i++)
		;
	return i;
}

static const char	*positive;	/* names of the variables that are positive, with a blank after each */

static matho_relation *
new_relation(const char *relation, matho_error *error)
{
	matho_relation	*r = matho_relation_new(relation, NULL, error);
	const char	*cp;
	char		name[100];
	int		i;

	for (i = 0; positive && i < matho_variable_count(r); i++) {
		snprintf(name, sizeof(name), "%s ", matho_variable_name(r, i));
		cp = strstr(positive, name);
		matho_positive(r, i, cp && (cp == positive || cp[-1] == ' '));
	}
	return r;
}

/*
 * Solve a relation, and set result[] to all roots or the error message.
 * Conditional roots get a "?".
 */
static matho_status
solve(const char *relation, const char *variable)
{
	matho_error		error;
	matho_relation		*r = new_relation(relation, &error);
	const matho_expression	*e;

	result[0] = '\0';
	if (r) {
		for (e = matho_solve(r, find(r, variable), &error); e; e = matho_next(e)) {
			if (result[0])
				add("; ");
			add(matho_text(e));
			if (matho_conditional(e))
				add(" ?");
		}
	}
	if (error.status)
		add(error.message);
	matho_relation_free(r);
	return error.status;
}

static const double	bond[] = { 102.77509103322713, 5.0, 0.0 };	/* price, coupon and yield of test_solving() */

static void
expect(const char *relation, const char *variable, const char *expected)
{
	char	name[500];

	snprintf(name, sizeof(name), "%s for %s", relation, variable);
	check(name, solve(relation, variable) == MATHO_OK && strcmp(result, expected) == 0);
}

static void
expect_status(const char *relation, const char *variable, matho_status status)
{
	char	name[500];

	snprintf(name, sizeof(name), "%s for %s is status %d", relation, variable, status);
	check(name, solve(relation, variable) == status && result[0]);
}

/* Check the code of the first root. */
static void
expect_code(const char *relation, const char *variable, matho_language language, const char *expected)
{
	matho_error		error;
	matho_relation		*r = matho_relation_new(relation, NULL, &error);
	const char		*code = matho_code(matho_solve(r, find(r, variable), &error), language, NULL, &error);
	char			name[500];

	snprintf(result, sizeof(result), "%s", code ? code : error.message);
	snprintf(name, sizeof(name), "code of %s for %s", relation, variable);
	check(name, code && strcmp(code, expected) == 0);
	matho_relation_free(r);
}

/* Check the derivative of the right side of "Y=...". */
static void
expect_derivative(const char *relation, const char *variable, const char *expected)
{
	matho_error		error;
	matho_relation		*r = matho_relation_new(relation, NULL, &error);
	const matho_expression	*e = matho_derivative(matho_solve(r, 0, &error), find(r, variable), &error);
	char			name[500];

	snprintf(result, sizeof(result), "%s", e ? matho_text(e) : error.message);
	snprintf(name, sizeof(name), "derivative of %s by %s", relation, variable);
	check(name, e && strcmp(result, expected) == 0);
	matho_relation_free(r);
}

/* Check the value of the first root, "x" are the values of all variables. */
static void
expect_value(const char *relation, const char *variable, const double *x, double expected)
{
	matho_error		error;
	matho_relation		*r = new_relation(relation, &error);
	const matho_expression	*e = matho_solve(r, find(r, variable), &error);
	double			d = matho_value(e, x);
	char			name[500];

	snprintf(result, sizeof(result), "%.17g from %s", d, e ? matho_text(e) : error.message);
	snprintf(name, sizeof(name), "%s for %s is %g", relation, variable, expected);
	check(name, e && (isnan(expected) ? isnan(d) : fabs(d - expected) <= 1e-12 * fabs(expected)));
	matho_relation_free(r);
}

/*
 * Solve relations with the same variables for some of these, which are the first ones in "names".
 * The result is all roots, or the error message.
 */
static matho_status
solve_system(const char *const *names, const char *const *relations, int n)
{
	matho_error		error;
	matho_relation		*r[16];
	const matho_expression	*roots[16];
	int			variables[16];
	int			i;

	result[0] = '\0';
	for (i = 0; i < n; i++) {
		r[i] = matho_relation_new(relations[i], names, &error);
		variables[i] = i;
	}
	if (matho_solve_system(r, variables, n, roots, &error)) {
		for (i = 0; i < n; i++) {
			if (i)
				add("; ");
			add(matho_text(roots[i]));
			if (matho_conditional(roots[i]))
				add(" ?");
		}
	} else {
		add(error.message);
	}
	for (i = 0; i < n; i++)
		matho_relation_free(r[i]);
	return error.status;
}

/*
 * A relation without a formula: the root by iteration, and how it changes with the other variable.
 */
static void
test_iteration(void)
{
	matho_error		error;
	matho_relation		*r = matho_relation_new("Y=X*exp(X)+X", NULL, &error);
	const matho_expression	*residual = matho_residual(r, &error), *slope = matho_derivative(residual, 1, &error), *e;
	double			x[2], root, d;

	x[0] = 2.0 * exp(2.0) + 2.0;
	x[1] = 0.5;
	root = matho_root(residual, slope, 1, x);
	snprintf(result, sizeof(result), "%.17g", root);
	check("root by iteration", fabs(root - 2.0) <= 1e-14 && x[1] == root);
	e = matho_implicit(r, 1, 0, &error);
	d = matho_value(e, x);
	snprintf(result, sizeof(result), "%.17g from %s", d, e ? matho_text(e) : error.message);
	check("derivative of a variable without a formula for it", e && fabs(d - 1.0 / (3.0 * exp(2.0) + 1.0)) <= 1e-15);
	x[0] = -5.0;
	x[1] = 0.5;
	root = matho_root(residual, slope, 1, x);
	snprintf(result, sizeof(result), "%.17g", root);
	check("root far from the start", fabs(root + 4.9653645598411495) <= 1e-14);
	check("root with wrong arguments", isnan(matho_root(residual, NULL, 1, x)) && isnan(matho_root(NULL, slope, 1, x))
	    && isnan(matho_root(residual, slope, 2, x)) && isnan(matho_root(residual, slope, 1, NULL))
	    && matho_implicit(r, 2, 0, &error) == NULL && error.status == MATHO_BAD_ARGUMENT
	    && matho_implicit(NULL, 1, 0, &error) == NULL && matho_implicit(r, 1, -1, &error) == NULL);
	matho_relation_free(r);
	r = matho_relation_new("Y=X^2+exp(X)", NULL, &error);		/* which is never below 0.8 */
	residual = matho_residual(r, &error);
	slope = matho_derivative(residual, 1, &error);
	x[0] = -5.0;
	x[1] = 0.5;
	root = matho_root(residual, slope, 1, x);
	snprintf(result, sizeof(result), "%.17g, start %.17g", root, x[1]);
	check("no root", isnan(root) && x[1] == 0.5);
	matho_relation_free(r);
	r = matho_relation_new("Y=X^2+A", NULL, &error);
	e = matho_implicit(r, 1, 2, &error);
	snprintf(result, sizeof(result), "%s", e ? matho_text(e) : error.message);
	check("derivative from the relation as it is", e && strcmp(result, "-1/(2*X)") == 0);
	check("source of the iteration", strstr(matho_function_code("newton"), "static double newton (double (*function)(const double *, void *)") != NULL);
	matho_relation_free(r);
}

/*
 * The functions that math.h does not have, against values that were calculated with 30 digits.
 */
static void
test_functions(void)
{
	static const struct {
		const char	*function;
		double		x, expected;
	} values[] = {
		{ "lambertw", -0.36, -0.806084315970817624 },
		{ "lambertw", -0.25, -0.357402956181388903 },
		{ "lambertw", -0.1, -0.111832559158962972 },
		{ "lambertw", 0.5, 0.351733711249195826 },
		{ "lambertw", 1.0, 0.567143290409783873 },
		{ "lambertw", 10.0, 1.74552800274069938 },
		{ "lambertw", 100000.0, 9.28457142862210898 },
		{ "lambertwm1", -0.36, -1.22277013397850616 },
		{ "lambertwm1", -0.25, -2.15329236411034965 },
		{ "lambertwm1", -0.1, -3.57715206395729714 },
		{ "lambertwm1", -0.01, -6.47277512439400467 },
		{ "lambertwm1", -1e-05, -14.1636008158101829 },
		{ "digamma", 0.1, -10.4237549404110762 },
		{ "digamma", 0.5, -1.96351002602142348 },
		{ "digamma", 1.0, -0.577215664901532861 },
		{ "digamma", 1.5, 0.0364899739785765206 },
		{ "digamma", 2.0, 0.422784335098467139 },
		{ "digamma", 10.5, 2.30300103429768638 },
		{ "digamma", 100.0, 4.6001618527380874 },
		{ "digamma", -0.5, 0.0364899739785765206 },
		{ "digamma", -2.5, 1.10315664064524319 },
		{ "norminv", 1e-10, -6.3613409024040562 },
		{ "norminv", 0.001, -3.09023230616781354 },
		{ "norminv", 0.025, -1.95996398454005421 },
		{ "norminv", 0.3, -0.524400512708040816 },
		{ "norminv", 0.9, 1.28155156554460059 },
		{ "norminv", 0.999, 3.09023230616781328 }
	};
	static const double	nowhere[] = { -1.0, 0.5, 0.0, -3.0, 2.0 };	/* where these four are not real, or infinite */
	matho_error		error;
	matho_relation		*r;
	const matho_expression	*e;
	char			relation[100];
	double			x[2], d;
	int			i, bad = 0;

	result[0] = '\0';
	x[0] = 0.0;
	for (i = 0; i < (int) (sizeof(values) / sizeof(values[0])); i++) {
		snprintf(relation, sizeof(relation), "Y=%s(X)", values[i].function);
		r = matho_relation_new(relation, NULL, &error);
		e = matho_solve(r, 0, &error);
		x[1] = values[i].x;
		d = matho_value(e, x);
		if (!(fabs(d - values[i].expected) <= 1e-14 * (fabs(values[i].expected) + 0.1))) {
			snprintf(relation, sizeof(relation), "%s(%g) = %.17g, not %.17g; ", values[i].function, values[i].x, d, values[i].expected);
			add(relation);
			bad++;
		}
		matho_relation_free(r);
	}
	check("values of lambertw(), lambertwm1(), digamma() and norminv()", bad == 0);
	r = matho_relation_new("Y=lambertw(A)+lambertwm1(B)+lambertwm1(C)+digamma(D)+norminv(E)", NULL, &error);
	e = matho_derivative(matho_residual(r, &error), 0, &error);	/* 1, only to have the variables */
	for (i = 1; i <= 5; i++) {
		e = matho_solve(r, i, &error);		/* never used: the point is what each function is alone */
	}
	matho_relation_free(r);
	bad = 0;
	for (i = 0; i < 5; i++) {
		static const char	*const functions[] = { "lambertw", "lambertwm1", "lambertwm1", "digamma", "norminv" };

		snprintf(relation, sizeof(relation), "Y=%s(X)", functions[i]);
		r = matho_relation_new(relation, NULL, &error);
		x[1] = nowhere[i];
		d = matho_value(matho_solve(r, 0, &error), x);
		bad += (isfinite(d) != 0);
		matho_relation_free(r);
	}
	snprintf(result, sizeof(result), "%d are finite", bad);
	check("where these functions have no value", bad == 0);
}

/*
 * Polynomials of degree 3 or 4 with random numbers as coefficients: each root has to be one, and where the
 * polynomial changes its sign there has to be a root. With "large", the first coefficient is one that makes
 * the numbers in the formulas too large to write, so that the roots are numbers.
 */
static void
test_polynomials(const char *what, int degree, int large)
{
	static const int	leads[] = { 11, 13, 17, 23, 47, 97 };
	matho_error		error;
	matho_relation		*r;
	const matho_expression	*e;
	char			relation[200], *cp;
	unsigned long		seed = 7;
	double			roots[8], x, y, before, size, bound, step;
	int			c[5], i, k, n, solved = 0, wrong = 0, missing = 0, given_up = 0, changes;

	result[0] = '\0';
	for (k = 0; k < 300; k++) {
		for (i = 0; i <= degree; i++) {
			seed = (seed * 1103515245UL + 12345UL) & 0x7fffffffUL;
			c[i] = (int) ((seed >> 8) % 19) - 9;
		}
		if (c[0] == 0 || c[degree] == 0)
			continue;
		if (large)
			c[degree] = (c[degree] < 0 ? -1 : 1) * leads[(seed >> 16) % 6];
		for (i = degree, cp = relation; i > 0; i--)
			cp += sprintf(cp, "(%d)*X^%d+", c[i], i);
		sprintf(cp, "(%d)=0", c[0]);
		r = matho_relation_new(relation, NULL, &error);
		for (n = 0, e = matho_solve(r, 0, &error); e && n < 8; e = matho_next(e)) {
			x = roots[n++] = matho_value(e, NULL);
			for (i = degree, y = size = 0.0; i >= 0; i--) {
				y = y * x + c[i];
				size = size * fabs(x) + abs(c[i]);
			}
			if (!(fabs(y) <= 1e-9 * size)) {
				wrong++;
				add(relation);
				add(" has a wrong root; ");
			}
		}
		solved += (n > 0);
		bound = 10.0 / abs(c[degree]) + 1.0;	/* all roots are within this */
		step = bound / 4000.0;
		for (x = -bound, before = 0.0, changes = 0; x <= bound; x += step) {
			for (i = degree, y = 0.0; i >= 0; i--)
				y = y * x + c[i];
			if (y != 0.0 && before != 0.0 && (y < 0.0) != (before < 0.0)) {
				changes++;
				for (i = 0; i < n && !(roots[i] >= x - 2.0 * step && roots[i] <= x + step); i++)
					;
				if (n > 0 && i >= n) {
					missing++;
					add(relation);
					add(" lacks a root; ");
				}
			}
			if (y != 0.0)
				before = y;
		}
		if (n == 0 && changes > 0) {
			given_up++;
			add(relation);
			add(" is not solved; ");
		}
		matho_relation_free(r);
	}
	if (result[0] == '\0')
		snprintf(result, sizeof(result), "%d solved", solved);
	check(what, wrong == 0 && missing == 0 && given_up == 0 && solved >= 100);
}

/*
 * Three linear relations with random numbers, for three variables.
 */
static void
test_linear_systems(void)
{
	static const char	*const names[] = { "X", "Y", "Z", NULL };
	static const int	variables[] = { 0, 1, 2 };
	matho_error		error;
	matho_relation		*r[3];
	const matho_expression	*roots[3];
	char			relation[200];
	unsigned long		seed = 11;
	double			a[3][4], v[3], det;
	int			i, j, k, n = 0, bad = 0;

	for (k = 0; k < 60; k++) {
		for (i = 0; i < 3; i++) {
			for (j = 0; j < 4; j++) {
				seed = (seed * 1103515245UL + 12345UL) & 0x7fffffffUL;
				a[i][j] = (double) ((int) ((seed >> 8) % 11) - 5);
			}
		}
		det = a[0][0] * (a[1][1] * a[2][2] - a[1][2] * a[2][1]) - a[0][1] * (a[1][0] * a[2][2] - a[1][2] * a[2][0])
		    + a[0][2] * (a[1][0] * a[2][1] - a[1][1] * a[2][0]);
		if (det == 0.0)
			continue;
		for (i = 0; i < 3; i++) {
			snprintf(relation, sizeof(relation), "(%g)*X+(%g)*Y+(%g)*Z=%g", a[i][0], a[i][1], a[i][2], a[i][3]);
			r[i] = matho_relation_new(relation, names, &error);
		}
		n++;
		if (matho_solve_system(r, variables, 3, roots, &error)) {
			for (i = 0; i < 3; i++)
				v[i] = matho_value(roots[i], v);
			for (i = 0; i < 3; i++) {
				if (!(fabs(a[i][0] * v[0] + a[i][1] * v[1] + a[i][2] * v[2] - a[i][3]) <= 1e-9))
					break;
			}
			bad += (i < 3);
		} else {
			bad++;
		}
		for (i = 0; i < 3; i++)
			matho_relation_free(r[i]);
	}
	snprintf(result, sizeof(result), "%d of %d", bad, n);
	check("three linear relations with random numbers", bad == 0 && n >= 40);
}

/*
 * Relations without a formula for a variable: matho_root() finds it from a start that is 30 % off.
 * The first variable is on the left side and is calculated from the others.
 */
static void
test_roots(void)
{
	static const struct {
		const char	*relation;
		int		variable;
		double		x[5];
	} all[] = {
		{ "Y=sin(X)+X", 1, { 0.0, 0.7 } },
		{ "Y=X^5+X+A", 1, { 0.0, 1.2, 0.5 } },
		{ "PV=C*(1-(1+R)^(-N))/R", 2, { 0.0, 100.0, 0.05, 10.0 } },
		{ "Y=exp(X)+X^2", 1, { 0.0, 0.8 } },
		{ "Y=X*ln(X)+X^2", 1, { 0.0, 2.0 } },
		{ "P=C/(1+Y)+C/(1+Y)^2+C/(1+Y)^3+C/(1+Y)^4+(100+C)/(1+Y)^5", 2, { 0.0, 2.5, 0.024 } },
		{ "Y=normcdf(X)+X/10", 1, { 0.0, 0.3 } }
	};
	matho_error		error;
	matho_relation		*r;
	const matho_expression	*residual, *slope;
	double			x[5], wanted, root;
	int			i, bad = 0;

	result[0] = '\0';
	for (i = 0; i < (int) (sizeof(all) / sizeof(all[0])); i++) {
		r = matho_relation_new(all[i].relation, NULL, &error);
		residual = matho_residual(r, &error);
		slope = matho_derivative(residual, all[i].variable, &error);
		memcpy(x, all[i].x, sizeof(x));
		x[0] = -matho_value(residual, x);
		wanted = x[all[i].variable];
		x[all[i].variable] = 1.3 * wanted;
		root = matho_root(residual, slope, all[i].variable, x);
		if (matho_solve(r, all[i].variable, &error) || !(fabs(root - wanted) <= 1e-12 * fabs(wanted))) {
			bad++;
			add(all[i].relation);
			add("; ");
		}
		matho_relation_free(r);
	}
	check("roots of relations without a formula", bad == 0);
}

static void
test_systems(void)
{
	static const char	*const names[] = { "X", "Y", "Z", "A", "B", "C", NULL };
	static const char	*const sum[] = { "X+Y=A", "X-Y=B" };
	static const char	*const three[] = { "X+Y+Z=A", "X-Y=B", "Z=C*X" };
	static const char	*const product[] = { "X*Y=A", "X=2*Y" };
	static const char	*const logarithms[] = { "ln(X)+ln(Y)=A", "ln(X)-ln(Y)=B" };
	static const char	*const forward[] = { "X=A*exp(Y*B)", "C=X-Z" };		/* the rate from the price of a call */
	static const char	*const same[] = { "X+Y=A", "X+Y=B" };
	static const char	*const mixed[] = { "sin(X)+Y=A", "X*exp(Y)+Y^3=B" };
	matho_error		error;
	matho_relation		*r, *r2, *r3, *twice[2];
	const matho_expression	*e, *two[2];
	int			variables[] = { 0, 0 };

	check("two linear relations", solve_system(names, sum, 2) == MATHO_OK && strcmp(result, "(A + B)/2; (A - B)/2") == 0);
	check("three linear relations", solve_system(names, three, 3) == MATHO_OK
	    && strcmp(result, "(A + B)/(2 + C); ((A + B)/(2 + C)) - B; C*(A + B)/(2 + C)") == 0);
	check("two roots, the first is used", solve_system(names, product, 2) == MATHO_OK
	    && strcmp(result, "(2*A)^(1/2) ?; (A/2)^(1/2) ?") == 0);
	check("relations with logarithms", solve_system(names, logarithms, 2) == MATHO_OK
	    && strcmp(result, "e^((A + B)/2); e^((A - B)/2)") == 0);
	check("each relation for the variable it has", solve_system(names, forward, 2) == MATHO_OK
	    && strcmp(result, "Z + C; ln((Z + C)/A)/B") == 0);
	check("relations that contradict each other", solve_system(names, same, 2) == MATHO_UNSOLVED && result[0]);
	check("relations without formulas", solve_system(names, mixed, 2) == MATHO_UNSOLVED && result[0]);
	check("a single relation", solve_system(names, sum, 1) == MATHO_OK && strcmp(result, "A - Y") == 0);

	r = matho_relation_new("X+Y=A", names, &error);
	r2 = matho_relation_new("X-Y=B", names, &error);
	e = matho_solve(r2, 0, &error);
	r3 = matho_substitute(r, 0, e, &error);
	e = matho_solve(r3, 1, &error);
	snprintf(result, sizeof(result), "%s", e ? matho_text(e) : error.message);
	check("a variable replaced with a root of another relation", r3 && e && strcmp(result, "(A - B)/2") == 0);
	matho_relation_free(r3);
	matho_relation_free(r2);
	r2 = matho_relation_new("X-Y=B", NULL, &error);
	e = matho_solve(r2, 0, &error);
	check("relations with other variables", matho_substitute(r, 0, e, &error) == NULL && error.status == MATHO_BAD_ARGUMENT
	    && matho_solve_system(&r2, variables, 1, &e, &error) && matho_substitute(r, 9, matho_solve(r, 0, &error), &error) == NULL
	    && matho_substitute(NULL, 0, e, &error) == NULL && matho_substitute(r, 0, NULL, &error) == NULL);
	twice[0] = twice[1] = r;
	check("the same variable twice", !matho_solve_system(twice, variables, 2, two, &error) && error.status == MATHO_BAD_ARGUMENT
	    && !matho_solve_system(&r, variables, 0, &e, &error) && !matho_solve_system(NULL, variables, 1, &e, &error)
	    && matho_solve_system(&r, variables, 1, &e, NULL) && matho_implicit(r, 0, 0, &error) == NULL
	    && error.status == MATHO_BAD_ARGUMENT);
	matho_relation_free(r);
	matho_relation_free(r2);
}

/*
 * The normal distribution, and what it is good for: Black's formula for the price of an option,
 * all derivatives compared with their formulas, and the volatility from the price by iteration.
 */
static void
test_normal_distribution(void)
{
	static const char	*names[] = { "C", "F", "K", "V", "T", "R", NULL };
	static const double	pi = 3.14159265358979323846;
	matho_error		error;
	matho_relation		*r;
	const matho_expression	*price, *delta, *vega, *gamma, *residual, *slope;
	double			x[6], v, s, d1, d2, density, discount, worst = 0.0, vol_worst = 0.0, value;
	int			i;

	expect("P=normcdf(X)", "X", "norminv(P)");
	expect("X=2*norminv(P)", "P", "normcdf(X/2)");
	expect("V=M-S*norminv(A)", "A", "normcdf((M - V)/S)");
	expect("Y=norminv(normcdf(X+A))", "X", "Y - A");
	expect("Y=normcdf(X-B)+normcdf(B-X)", "Y", "1");
	expect("Y=normcdf(0)+norminv(1/2)", "Y", "1/2");
	expect("Y=erf(X)", "X", "norminv((1 + Y)/2)/(2^(1/2))");
	expect("Y=erf(X)+erfc(X)", "Y", "1");
	expect("C-P=D*(F*normcdf(X)-K*normcdf(Y))-D*(K*normcdf(-Y)-F*normcdf(-X))", "C", "(D*(F - K)) + P");
	expect("E=normcdf(ln(F/K)/S+S/2)", "K", "F/(e^((norminv(E) - (S/2))*S))");
	expect("Y=normcdf*X", "normcdf", "Y/X");
	expect_status("P=normcdf(X)+X", "X", MATHO_UNSOLVED);
	expect_status("P=normcdf()", "P", MATHO_SYNTAX);
	expect_code("Y=normcdf(X)", "Y", MATHO_C, "(0.5*erfc(-0.70710678118654752*X))");
	expect_code("Y=normcdf(X)", "X", MATHO_C, "norminv(Y)");
	expect_code("Y=normcdf(X)", "X", MATHO_PYTHON, "statistics.NormalDist().inv_cdf(Y)");
	r = matho_relation_new("Y=normcdf(X)", NULL, &error);
	check("no normal distribution in Java", matho_code(matho_solve(r, 0, &error), MATHO_JAVA, NULL, &error) == NULL && error.status == MATHO_BAD_ARGUMENT);
	matho_relation_free(r);
	expect_derivative("Y=normcdf(A*X)", "X", "A/((2*(e^((A*X)^2))*pi)^(1/2))");
	expect_derivative("Y=norminv(X)", "X", "(2*pi*(e^(norminv(X)^2)))^(1/2)");
	expect_derivative("Y=erf(X)", "X", "2/((e^(X^2))*(pi^(1/2)))");
	x[0] = 0.0;
	x[1] = -10.0;
	expect_value("Y=normcdf(X)", "Y", x, 7.619853024160526e-24);
	x[1] = 0.975;
	expect_value("Y=norminv(X)", "Y", x, 1.959963984540054);
	x[1] = 1.0e-20;
	expect_value("Y=norminv(X)", "Y", x, -9.262340089798408);
	x[1] = 1.5;
	expect_value("Y=norminv(X)", "Y", x, NAN);
	x[1] = 0.5;
	expect_value("Y=erf(X)", "Y", x, 0.5204998778130465);
	expect_value("Y=normpdf(2*X)", "Y", x, 0.24197072451914337);
	x[1] = -1.0e9;
	expect_value("Y=asinh(X)", "Y", x, -21.416413017506354);
	expect_value("Y=exp(asinh(X))", "Y", x, 5.0e-10);
	expect_value("Y=ln(-X)+asinh(X)", "Y", x, -0.6931471805599453);
	x[0] = -1.0e9;
	expect_value("Y=sinh(X)", "X", x, -21.416413017506354);
	x[1] = 5.0;
	expect_value("Y=erfc(X)", "Y", x, 1.5374597944280349e-12);

	r = matho_relation_new("C^2 = F*K + T*R", names, &error);
	slope = matho_derivative(matho_solve(r, 2, &error), 3, &error);
	check("the derivative by a variable that is not used is 0, not -0", slope && !signbit(matho_value(slope, x))
	    && strcmp(matho_code(slope, MATHO_C, NULL, &error), "0.0") == 0);
	matho_relation_free(r);
	r = matho_relation_new("C = exp(-R*T)*(F*normcdf((ln(F/K)+V^2*T/2)/(V*T^.5)) - K*normcdf((ln(F/K)-V^2*T/2)/(V*T^.5)))", names, &error);
	price = matho_solve(r, 0, &error);
	delta = matho_derivative(price, 1, &error);
	vega = matho_derivative(price, 3, &error);
	gamma = matho_derivative(delta, 1, &error);
	residual = matho_residual(r, &error);
	slope = matho_derivative(residual, 3, &error);
	check("option price is not solved for the volatility", matho_solve(r, 3, &error) == NULL && error.status == MATHO_UNSOLVED);
	x[1] = 100.0;
	x[4] = 0.5;
	x[5] = 0.03;
	for (x[2] = 80.0; x[2] <= 125.0; x[2] += 5.0) {
		for (v = 0.15; v < 0.9; v += 0.1) {
			s = v * sqrt(x[4]);
			d1 = log(x[1] / x[2]) / s + s / 2.0;
			d2 = d1 - s;
			discount = exp(-x[5] * x[4]);
			density = exp(-d1 * d1 / 2.0) / sqrt(2.0 * pi);
			x[3] = v;
			x[0] = discount * (x[1] * 0.5 * erfc(-d1 / sqrt(2.0)) - x[2] * 0.5 * erfc(-d2 / sqrt(2.0)));
			worst = fmax(worst, fabs(matho_value(price, x) - x[0]) / x[1]);
			worst = fmax(worst, fabs(matho_value(delta, x) - discount * 0.5 * erfc(-d1 / sqrt(2.0))));
			worst = fmax(worst, fabs(matho_value(vega, x) - discount * x[1] * density * sqrt(x[4])) / x[1]);
			worst = fmax(worst, fabs(matho_value(gamma, x) - discount * density / (x[1] * s)) * x[1]);
			x[3] = 0.4;
			for (i = 0; i < 50; i++) {
				value = matho_value(residual, x) / matho_value(slope, x);
				x[3] = fmax(x[3] - value, x[3] / 4.0);
				if (fabs(value) < 1.0e-14)
					break;
			}
			vol_worst = fmax(vol_worst, fabs(x[3] - v));
		}
	}
	snprintf(result, sizeof(result), "%g and %g", worst, vol_worst);
	check("option price, delta, vega, and gamma", worst < 1.0e-13);
	check("volatility from the option price by iteration", vol_worst < 1.0e-10);
	matho_relation_free(r);
}

/* Check that all roots are marked as conditional. */
static void
expect_conditional(const char *relation, const char *variable)
{
	char	name[500], *cp;
	int	ok = (solve(relation, variable) == MATHO_OK);

	for (cp = result; ok && (cp = strstr(cp, "; ")); cp++)
		ok = (cp[-1] == '?');
	snprintf(name, sizeof(name), "%s for %s is conditional", relation, variable);
	check(name, ok && result[strlen(result)-1] == '?');
}

static int
is_near(double a, double b, double tolerance)
{
	return fabs(a - b) <= tolerance * (1.0 + fabs(a));
}

/*
 * Check a relation "Y=..." numerically with positive and negative values, wherever its right side is real:
 * the solution for Y, one of the roots for each other variable, and all derivatives must be right.
 * Variables without a formula are left out. The values of the others are up to "limit".
 */
static void
expect_values(const char *relation, double limit)
{
	matho_error		error;
	matho_relation		*r = matho_relation_new(relation, NULL, &error);
	const matho_expression	*residual = matho_residual(r, &error), *solution = matho_solve(r, 0, &error);
	const matho_expression	*root, *roots[10], *derivative[10];
	double			x[10], y, d, step;
	unsigned long		seed = 1;
	int			i, j, k, n = matho_variable_count(r), points = 0, ok = (solution != NULL && n <= 10);

	for (i = 1; ok && i < n; i++) {
		roots[i] = matho_solve(r, i, &error);
		derivative[i] = matho_derivative(solution, i, &error);
		snprintf(result, sizeof(result), "derivative by %s: %s", matho_variable_name(r, i), error.message);
		ok = (derivative[i] != NULL);
	}
	for (k = 0; ok && k < 400; k++) {
		for (j = 1; j < n; j++) {
			seed = (seed * 1103515245UL + 12345UL) & 0x7fffffffUL;
			x[j] = (double) ((seed >> 8) % 4000 + 1) * limit / 4000.0;
			if ((k & 1) && ((seed >> 24) & 1))
				x[j] = -x[j];
		}
		x[0] = 0.0;
		y = -matho_value(residual, x);
		if (!(fabs(y) > 1e-6 && fabs(y) < 1e6))
			continue;
		points++;
		x[0] = y;
		snprintf(result, sizeof(result), "Y = %s is %g instead of %g", matho_text(solution), matho_value(solution, x), y);
		ok = is_near(y, matho_value(solution, x), 1e-6);
		for (i = 1; ok && i < n; i++) {
			for (root = roots[i]; root && !is_near(x[i], matho_value(root, x), 1e-6); root = matho_next(root))
				;
			if (root == NULL && roots[i]) {
				snprintf(result, sizeof(result), "no root is %s = %g at Y = %g, the first is %s",
				    matho_variable_name(r, i), x[i], y, matho_text(roots[i]));
				ok = 0;
				break;
			}
			d = x[i];
			step = 1e-5 * fabs(d);
			x[i] = d + step;
			y = matho_value(solution, x);
			x[i] = d - step;
			y = (y - matho_value(solution, x)) / (2.0 * step);
			x[i] = d;
			d = matho_value(derivative[i], x);
			if (fabs(y) < 1e4 && !is_near(y, d, 1e-2)) {	/* NaN if too near to the edge */
				snprintf(result, sizeof(result), "derivative by %s: %s is %g instead of %g",
				    matho_variable_name(r, i), matho_text(derivative[i]), d, y);
				ok = 0;
			}
			y = x[0];
		}
	}
	if (ok && points < 20) {
		snprintf(result, sizeof(result), "only %d points", points);
		ok = 0;
	}
	check(relation, ok);
	matho_relation_free(r);
}

/* Check that a text is refused with this status and position. */
static void
reject(const char *relation, matho_status status, int position)
{
	static const char	*const names[] = { "P", "A", "B", "C", NULL };
	matho_error		error;
	matho_relation		*r = matho_relation_new(relation, names, &error);

	snprintf(result, sizeof(result), "status %d, position %d, %s", error.status, error.position, error.message);
	check(relation, r == NULL && error.status == status && error.position == position && error.message[0]);
	matho_relation_free(r);
}

static void
host_handler(int sig)
{
	(void) sig;
}

static void
abort_handler(int sig)
{
	(void) sig;
	matho_abort();
}

int
main(void)
{
	static const char	*const signs[] = {
		"Y=(A-B)/(B-A)^.5", "Y=(A-B)^3*(B-A)^1.5", "Y=(A-B)^2*(B-A)^P", "Y=(A-B)^-1*(B-A)^P",
		"Y=(-(-A)^3)^1.5", "Y=(-(1.25-A)*(-B)^3)^.5", "Y=(-(-A)^5*A^2)^2.5", "Y=(-2*(-3*A)^3)^1.5",
		"Y=(-A)^4*A^.5*B", "Y=(-A)^3*A^.5*B", "Y=A^2*(-A)^.5*B", "Y=(-A*B)^2*(A*B)^.5",
		"Y=(C-2+0.1/A)^1.5", "Y=(1.25*A/(C+A)-1/C)^1.5", "Y=(D*A-2*A)^.5/((B-C)*3/A)",
		"Y=(A*B)^.5", "Y=(A/B)^.5", "Y=(A*A)^.5", "Y=-exp((A*B)^.5)", "Y=(-A*(B-.5))^.5", "Y=(A*B)^-1*(-(A*B))^.5",
		"Y=A^2.5+2+S", "Y=S-A^2.5", "Y=2-A^2.5*S", "Y=S/(1-A^3.5)", "Y=-A^2.5", "Y=S*(-A)^2.5", "Y=(S-A)^1.75*(2-S)",
		"Y=(1-A)^(5/6)-S", "Y=A^1.5*(S-1)", "Y=(B/A+B+A)*(A^3*(-A)^(2/3)+C)",
		"Y=(A^(1/3))^(1/3)", "Y=(A-B)^.5/(B-A)^(1/3)", "Y=B*(A-3)^(-1/5)", NULL
	};
	static const char	*const exponentials[] = {
		"Y=A*exp(X)+B*exp(-X)", "Y=exp(2*X)+A*exp(X)", "Y=2^X+4^X-B", "Y=exp(X-A)/(1+exp(X))", "Y=1/(1+exp(-A*X))",
		"Y=ln(X)+ln(X+A)", "Y=ln(1+exp(X))-A", "Y=exp(exp(X))+exp(-exp(X))",
		"Y=sinh(X)+A", "Y=A*cosh(X)", "Y=tanh(A*X)", "Y=asinh(X/A)", "Y=A*sinh(X)-B", "Y=asinh(X)+ln(X)", "Y=acosh(X)", "Y=atanh(X/2)", NULL
	};
	static const char	*const angles[] = {		/* with values within one period */
		"Y=sin(X)", "Y=A*cos(X)+B", "Y=A*tan(X/2)", "Y=asin(X*.6)", "Y=A*acos(X/2)", "Y=atan(X/A)",
		"Y=A*sin(X)+B*cos(X)", "Y=sin(X)*cos(X)", "Y=cos(2*X)+sin(X)", "Y=sin(X+A)+sin(X)", "Y=sin(X)^2-cos(X)^2",
		"Y=sin(X)^2+A*cos(X)", "Y=(A+B)/cos(X)+(A+B)*tan(X)", "Y=sin(X)/(1+cos(X))", "Y=tan(X)+1/tan(X)",
		"Y=exp(sin(X))", "Y=sin(exp(X))", "Y=sin(sin(X))+cos(sin(X))", "Y=(A^2+B^2-2*A*B*cos(X))^.5",
		"Y=A*tan(X)-B*A^2/cos(X)^2", "Y=A*sin(X)^2+B*sin(X)*cos(X)", "Y=cos(asin(X/2))", "Y=tan(acos(X/2))*A", "Y=sin(X-pi/2)*cos(A+pi)", NULL
	};
#ifndef	_WIN32
	static const struct itimerval	every_millisecond = { { 0, 1000 }, { 0, 1000 } }, never = { { 0, 0 }, { 0, 0 } };
#endif
	static const char	*const large = "Y=(((B*365)*(S)^0.5)/((B-S)*(D/365)))";
	static const char	*const comma_locales[] = { "de_DE.UTF-8", "de_DE.utf8", "fr_FR.UTF-8", "de_DE", NULL };
	static const char	*const odd_names[] = { "E", "ALL", "INF", "sign", "i", "e", "Pi", "A_1", NULL };
	static const char	*const odd_code[] = { "x[0]", "x[1]", "x[2]", "x[3]", "x[4]", "x[5]", "x[6]", "x[7]", NULL };
	static const char	*const twice[] = { "A", "B", "A", NULL };
	static const char	*const invalid[] = { "A", "2B", NULL };
	static const char	*const e_names[] = { "O", "e", "x", NULL };
	const char		*long_names[3] = { NULL };
	static char		text[8000];
	double			x[8];
	matho_error		error;
	matho_relation		*r, *r2;
	const matho_expression	*e, *e2;
	const char		*code;
	int			i;

	signal(SIGFPE, host_handler);

	/* input that must not be misread */
	reject("P=1 234.50+A", MATHO_SYNTAX, 4);
	reject("P=A*1.2.3", MATHO_SYNTAX, 7);
	reject("P=A;B=C", MATHO_SYNTAX, 4);
	reject("P=A\nB=C", MATHO_SYNTAX, 4);
	reject("P=A=B", MATHO_SYNTAX, 3);
	reject("P= ", MATHO_SYNTAX, 3);
	reject("A+B", MATHO_SYNTAX, 3);
	reject("", MATHO_SYNTAX, 0);
	reject("P=(A+B", MATHO_SYNTAX, 6);
	reject("P=A+B)", MATHO_SYNTAX, 5);
	reject("P=A+*B", MATHO_SYNTAX, 4);
	reject("P=A+/-B", MATHO_SYNTAX, 4);
	reject("P=#1", MATHO_SYNTAX, 2);
	reject("P=A+log(B)", MATHO_SYNTAX, 4);
	reject("P=A+foo(B)", MATHO_SYNTAX, 4);
	reject("P=A+BC*2", MATHO_UNKNOWN_VARIABLE, 4);
	reject("P=A+b", MATHO_UNKNOWN_VARIABLE, 4);
	reject("P=A+inf", MATHO_UNKNOWN_VARIABLE, 4);
	expect("P=2A (B) 3\n", "P", "6*A*B");
	expect("P=3 -4;", "P", "-1");
	expect("P==A", "P", "A");
	r = matho_relation_new("A=B", twice, &error);
	check("variable twice in the list", r == NULL && error.status == MATHO_BAD_ARGUMENT);
	r = matho_relation_new("A=1", invalid, &error);
	check("invalid variable name", r == NULL && error.status == MATHO_BAD_ARGUMENT);
	check("missing text", matho_relation_new(NULL, NULL, &error) == NULL && error.status == MATHO_BAD_ARGUMENT);

	/* any name can be a variable, and any name can be used in the code */
	r = matho_relation_new("E=ALL*INF+sign*i-e/Pi+A_1", odd_names, &error);
	snprintf(result, sizeof(result), "%s", error.message);
	check("odd names", r != NULL && matho_variable_count(r) == 8 && matho_variable_used(r, 7));
	code = matho_code(matho_solve(r, 5, &error), MATHO_C, odd_code, &error);
	snprintf(result, sizeof(result), "%s", code ? code : error.message);
	check("names for the code", code && strcmp(code, "(x[6]*((x[1]*x[2]) + (x[3]*x[4]) + x[7] - x[0]))") == 0);
	matho_relation_free(r);

	/* exact numbers */
	expect("P=100000000000003-100000000000000", "P", "3");
	expect("P=0.1234567890123456*A", "P", "0.1234567890123456*A");
	expect_code("P=0.1234567890123456*A", "P", MATHO_C, "(0.1234567890123456*A)");
	expect_code("P=0.7*A", "P", MATHO_C, "(7.0*A/10.0)");

	/* roots */
	expect("P=(A^2-B^2)/(A-B)", "A", "P - B");
	expect("Y=((365*(D-A))^2-4)/(365*(D-A)-2)", "D", "A + (Y/365) - (2/365)");
	expect("Y=(X-A)^2", "X", "(Y^(1/2)) + A; A - (Y^(1/2))");
	expect("X^2=A", "X", "A^(1/2); -1*(A^(1/2))");
	expect("X^4=A*X", "X", "A^(1/3); 0");
	expect("P=M+K*(Q/V)^.5", "Q", "(((M - P)/K)^2)*V ?");
	expect("Y=|X|", "X", "Y ?; -1*Y ?");
	check("both roots that are only valid for Y < 2*S are kept", solve("Y=((A/2+D^2)^2-S^2)/(A/2+D^2-S)", "D") == MATHO_OK
	    && strstr(result, "; ") != NULL);
	expect_status("Y=(X^.5+1)*0+2", "X", MATHO_NO_SOLUTION);
	expect_status("X=X", "X", MATHO_ANY_VALUE);
	expect_status("X=X+1", "X", MATHO_NO_SOLUTION);
	expect_status("X^2=-4", "X", MATHO_UNSOLVED);
	expect_status("A*X^2=B*X^7+X*C", "X", MATHO_UNSOLVED);
	expect_status("Y=X%3", "X", MATHO_UNSOLVED);

	/* functions */
	expect("F=S*(1+R)^T", "T", "ln(F/S)/ln(1 + R)");
	expect("F=S*exp((R-Q)*T)", "R", "(ln(F/S)/T) + Q");
	expect("Y=ln(X)", "X", "e^Y");
	expect("Y=LN(EXP(X))", "X", "Y");
	expect("Y=ln (X)*exp  (2)", "X", "e^(Y/e^2)");
	expect("Y=ln*exp (X)+exp", "ln", "(Y - exp)/e^X");
	expect("Y=exp(2*ln(X))", "Y", "X^2");		/* X is positive, or this is not real */
	expect("Y=CBRT(X)", "X", "Y^3");
	expect("Y=sqrt(X)", "X", "Y^2 ?");
	expect("Y=abs(X)*ln(1)", "Y", "0");
	expect_code("Y=A^B*exp(C)", "B", MATHO_C, "((log(Y) - C)/log(A))");
	expect_code("Y=X^5", "X", MATHO_C, "copysign(pow(fabs(Y), (1.0/5.0)), Y)");
	expect_code("Y=ln(X)", "Y", MATHO_PYTHON, "math.log(X)");
	expect_code("Y=exp(X)", "Y", MATHO_JAVA, "Math.exp(X)");
	expect_derivative("Y=A^X", "X", "A^X*ln(A)");
	expect_derivative("Y=X^X", "X", "X^X*(ln(X) + 1)");
	expect_derivative("Y=A*ln(B*X)", "X", "A/X");
	expect_derivative("Y=exp(-X^2)", "X", "-2*X/(e^(X^2))");
	expect_derivative("Y=X^2+(2-2)^.5", "X", "2*X");
	expect_derivative("Y=(A*B)^.5*X", "X", "(A*B)^(1/2)");
	solve("Y=ln(B-2)/(D-D)^-1", "B");
	check("no NaN in results", strstr(result, "nan") == NULL);

	test_normal_distribution();

	/* the sign of a root is easily lost if factors are negative */
	for (i = 0; signs[i]; i++)
		expect_values(signs[i], 5.0);
	expect("Y=A^2.5+S", "A", "(Y - S)^(2/5)");

	/* one side is zero */
	expect("X^2-2=0", "X", "2^(1/2); -1*(2^(1/2))");
	expect("exp(X)-2=0", "X", "0.6931471805599453");
	expect("0=normcdf(X)-1/3", "X", "norminv(1/3)");
	expect("cos(X)=0", "X", "pi/2; -1*pi/2");
	expect("X^.5-A-B=0", "X", "(A + B)^2 ?");
	expect("X^2-A*X-B=0", "X", "(A + ((A^2 + (4*B))^(1/2)))/2; (A - ((A^2 + (4*B))^(1/2)))/2");

	/* the variable is in several exponents or logarithms */
	expect("A*exp(K*X)=B*exp(L*X)", "X", "ln(B/A)/(K - L)");
	expect("Y=(exp(X)-exp(-X))/2", "X", "asinh(Y)");
	expect("Y=A*sinh(X)+B", "X", "asinh((Y - B)/A)");		/* for any sign of A */
	expect("Y=sinh(2*X+A)-B", "X", "(asinh(B + Y) - A)/2");
	expect("Y=B*sinh(X-A)", "X", "asinh(Y/B) + A");
	expect("Y=2^X-2^-X", "X", "asinh(Y/2)/ln(2)");
	expect("Y=ln(e)*X", "Y", "X");
	expect("asinh(X)=asinh(2*X)", "X", "0");
	expect("X^3-6*X^2+11*X-6=0", "X", "3; 2; 1");
	expect("Y=B*ln(1/X)-3*ln(2*X)", "X", "1/(e^((Y + (3*ln(2)))/(B + 3)))");
	expect("Y=ln(2*X)+B*ln(X)+C", "X", "e^((Y - ln(2) - C)/(1 + B))");
	expect("Y=ln(-2*X)+B*ln(-X)", "X", "-1*(e^((Y - ln(2))/(1 + B)))");
	expect("Y=ln(X^3)+A*ln(X)", "X", "e^(Y/(3 + A))");
	expect("Y=2*ln(X*B)+ln(X^2)+C", "X", "((e^(Y - C))/B^2)^(1/4) ?; -1*(((e^(Y - C))/B^2)^(1/4)) ?");
	expect("X^4-10*X^3+35*X^2-50*X+24=Y-Y", "X", "4; 3; 2; 1");
	expect("X^3-(2*A-1)*X^2+(A^2-2*A)*X+A^2=0", "X", "A; -1");
	expect("6*X^3-7*X^2-X+2=0", "X", "1; 2/3; -1/2");
	expect("(X-1)*(X^3-2*X-5)=0", "X", "(((5/2) + ((643/108)^(1/2)))^(1/3)) + (((5/2) - ((643/108)^(1/2)))^(1/3)); 1");
	expect("X^3+X=Y", "X", "(((Y/2) + (((Y^2/4) + (1/27))^(1/2)))^(1/3)) + (((Y/2) - (((Y^2/4) + (1/27))^(1/2)))^(1/3)) ?");	/* inaccurate for a small Y */
	expect("X^3-3*X+1=0", "X", "2*cos(4*pi/9); 2*cos(2*pi/9); 2*cos(10*pi/9)");
	expect("X^5+9*X^4-8*X^3-165*X^2-317*X-168=0", "X", "(3 + (37^(1/2)))/2; (3 - (37^(1/2)))/2; -1; -3; -8");
	expect("2*X^5-8*X^4-37*X^3+40*X^2+6*X+27=0", "X",
	    "(((23/2) + ((3307/108)^(1/2)))^(1/3)) + 2 + (((23/2) - ((3307/108)^(1/2)))^(1/3)); ((22^(1/2))/2) - 1; -1*(1 + ((22^(1/2))/2))");
	expect("X^7-3*X^6-X^5+11*X^4-8*X^3-8*X^2+12*X-4=0", "X", "1; 2^(1/2); -1*(2^(1/2))");
	expect_status("X^5-X-1=0", "X", MATHO_UNSOLVED);
	/* recognized as 0 by exact arithmetic with polynomials, fractions and roots */
	expect("Y=(2*X*((1 - B)^2 - 2)*((-B - 3*X)^2 - 2) + ((3 - 2*B)^2 - 2)*((-3*B - X - 1)^2 - 3))-(2*B^4*X + 36*B^4 + 12*B^3*X^2 + 20*B^3*X - 84*B^3 + 18*B^2*X^3 - 20*B^2*X^2 - 70*B^2*X - 17*B^2 - 36*B*X^3 - 24*B*X^2 + 26*B*X + 66*B - 18*X^3 + 7*X^2 + 18*X - 14)",
	    "Y", "0");
	expect("Y=((3*X + ((X^2+A+1)^(1/2)))*(-3*((X^2+A+1)^(1/2)) + ((X+B)^(1/2)))/(((X^2+A+1)^(1/2)) + 2) + (2*B - 1)/((X+B)^(1/2)))-((2*B*(((X^2+A+1)^(1/2)) + 2) - 9*X*((X^2+A+1)^(1/2))*((X+B)^(1/2)) + 3*X*((X+B)^(1/2))^2 - 3*((X^2+A+1)^(1/2))^2*((X+B)^(1/2)) + ((X^2+A+1)^(1/2))*((X+B)^(1/2))^2 - ((X^2+A+1)^(1/2)) - 2)/(((X+B)^(1/2))*(((X^2+A+1)^(1/2)) + 2)))",
	    "Y", "0 ?");
	expect("Y=((-3*A - 1)/(-3*A + 3*X + 1) + (2*B + 1)*((X + 3)^2 - 3)/(3*B*(-3*B + 3*X + 1)))-((27*A*B^2 - 6*A*B*X^2 - 63*A*B*X - 45*A*B - 3*A*X^2 - 18*A*X - 18*A + 9*B^2 + 6*B*X^3 + 38*B*X^2 + 39*B*X + 9*B + 3*X^3 + 19*X^2 + 24*X + 6)/(3*B*(3*A - 3*X - 1)*(3*B - 3*X - 1)))",
	    "Y", "0");
	expect("Y=(X*A)^(1/2)*X^(1/2)", "Y", "X*(A^(1/2)) ?");	/* the root is not real for some values where the result is */
	expect("X+X^(1/3)=2", "X", "1");
	expect("X-5*X^(1/2)+6=0", "X", "9; 4");
	expect("7-5*X^(1/2)-7*X+5*X^(3/2)=0", "X", "49/25; 1");
	expect("98-98*X^(1/2)-2*X+2*X^(3/2)=0", "X", "1; 49");
/* One real root or three, depending on A: the roots of the formula that does not apply are not real. */
/* With variables in its coefficients, the roots of a cubic are always conditional: they lose digits for some values. */
	expect("X^3+A*X+1=0", "X", "2*((-1*A/3)^(1/2))*cos((acos(-3*(3^(1/2))/(2*((A^2)^(3/4)))) - (4*pi))/3) ?; "
	    "2*((-1*A/3)^(1/2))*cos((acos(-3*(3^(1/2))/(2*((A^2)^(3/4)))) - (2*pi))/3) ?; "
	    "2*((-1*A/3)^(1/2))*cos(acos(-3*(3^(1/2))/(2*((A^2)^(3/4))))/3) ?; "
	    "(((((1/4) + (A^3/27))^(1/2)) - (1/2))^(1/3)) + ((-1*((1/2) + (((1/4) + (A^3/27))^(1/2))))^(1/3)) ?");
	{
		static const double	one_root[] = { 0.0, 3.0 }, three_roots[] = { 0.0, -3.0 };
		matho_error		error;
		matho_relation		*r = matho_relation_new("X^3+A*X+1=0", NULL, &error);
		const matho_expression	*e = matho_solve(r, 0, &error);

		snprintf(result, sizeof(result), "%g %g", matho_value(e, one_root), matho_value(e, three_roots));
		check("where the cosine formula does not apply, it is not real", isnan(matho_value(e, one_root))
		    && fabs(matho_value(e, three_roots) + 1.8793852415718169) <= 1e-12);
		matho_relation_free(r);
	}
	{
		matho_error		error;
		matho_relation		*r = matho_relation_new("(X-2)*(X^3+X-Y)=0", NULL, &error);
		const matho_expression	*e = matho_solve(r, 0, &error);

		snprintf(result, sizeof(result), "%d %d, %d %d", matho_inexact(e), matho_conditional(e),
		    matho_inexact(matho_next(e)), matho_conditional(matho_next(e)));
		check("only the root of the cubic is inexact", strcmp(result, "1 1, 0 0") == 0 && !matho_inexact(NULL));
		matho_relation_free(r);
	}
	expect("(X-2)*(X^3+X-Y)=0", "X", "(((Y/2) + (((Y^2/4) + (1/27))^(1/2)))^(1/3)) + (((Y/2) - (((Y^2/4) + (1/27))^(1/2)))^(1/3)) ?; 2");
	expect("X^4+2*A*X^3+(A^2+2*B)*X^2+2*A*B*X+B^2=0", "X", "(((A^2 - (4*B))^(1/2)) - A)/2; -1*(((A^2 - (4*B))^(1/2)) + A)/2");	/* a square */
	expect("Y=X^3+A*X^2", "X", "(((Y/2) - (A^3/27) + ((((729*Y^2) - (108*Y*A^3))^(1/2))/54))^(1/3)) + (((Y/2) - (A^3/27) - ((((729*Y^2) - (108*Y*A^3))^(1/2))/54))^(1/3)) - (A/3) ?; "
	    "((2*((A^2)^(1/2))*cos(acos(((27*Y/(2*A^2)) - A)/((A^2)^(1/2)))/3)) - A)/3 ?; "
	    "((2*((A^2)^(1/2))*cos((acos(((27*Y/(2*A^2)) - A)/((A^2)^(1/2))) - (4*pi))/3)) - A)/3 ?; "
	    "((2*((A^2)^(1/2))*cos((acos(((27*Y/(2*A^2)) - A)/((A^2)^(1/2))) - (2*pi))/3)) - A)/3 ?");
/* Variables that are known to be positive: */
	positive = "X ";
	expect("X^2=A", "X", "A^(1/2)");
	expect("Y=(X^2)^(1/2)+(X^4)^(1/4)", "Y", "2*X");
	expect("Y=A*ln(X^2)-3*ln(X*B)", "X", "1/(e^((Y + (3*ln(B)))/(3 - (2*A)))) ?");	/* B is positive, too, or this is not real */
	expect("Y=X-A", "X", "A + Y ?");
	expect_status("X=-A^2-1", "X", MATHO_UNSOLVED);		/* never positive */
	expect_status("X^2=-4", "X", MATHO_UNSOLVED);
	positive = "A ";
	expect("Y=(A^2*X)^(1/2)", "Y", "A*(X^(1/2))");
	expect("X^3+A*X+1=0", "X", "(((((1/4) + (A^3/27))^(1/2)) - (1/2))^(1/3)) - (((1/2) + (((1/4) + (A^3/27))^(1/2)))^(1/3)) ?");
	positive = "C P ";			/* then there is one yield for the price of a bond */
	expect("P=C/(1+Y)+C/(1+Y)^2+(100+C)/(1+Y)^3", "Y", "(((((P^2*((C/2) + 50)) + (P*((9*C^2) + (((729*((P*(100 + C))^2)) + (P*((378*C^3) + (48600*C^2))) + (81*C^4) + (10800*C^3))^(1/2)))/54) + (C^3/27))^(1/3)) "
	    "+ (((P^2*((C/2) + 50)) + (P*((9*C^2) - (((729*((P*(100 + C))^2)) + (P*((378*C^3) + (48600*C^2))) + (81*C^4) + (10800*C^3))^(1/2)))/54) + (C^3/27))^(1/3)) + (C/3))/P) - 1 ?");
	{
		matho_error	error;
		matho_relation	*r = new_relation("P=C/(1+Y)+C/(1+Y)^2+(100+C)/(1+Y)^3", &error);
		double		d = matho_value(matho_solve(r, 2, &error), bond);

		snprintf(result, sizeof(result), "%.17g", d);
		check("the yield of a bond with a price of 102.775 and a coupon of 5 is 0.04", fabs(d - 0.04) <= 1e-10);
		matho_relation_free(r);
	}
	positive = NULL;
	expect("X^2=A", "X", "A^(1/2); -1*(A^(1/2))");
/* What is in a logarithm is positive anyway: */
	expect("Y=ln(X^2)+A*ln(2*X)", "X", "e^((Y - (A*ln(2)))/(2 + A))");
	expect("Y=(A+B)*ln(X^2)+B*ln(1/X)", "X", "e^(Y/((2*A) + B))");
	expect("Y=ln(X)+(X^2)^(1/2)", "Y", "ln(X) + X");
/* The quartic formula, for numbers as coefficients: */
	expect("X^4+4*X^3+2*X^2-4*X-2=0", "X",
	    "((2 + (3^(1/2)))^(1/2)) - 1; -1*(((2 - (3^(1/2)))^(1/2)) + 1); ((2 - (3^(1/2)))^(1/2)) - 1; -1*(((2 + (3^(1/2)))^(1/2)) + 1)");
	expect_value("X^4+X-1=0", "X", NULL, 0.72449195900051561);
	expect("X^4+6*X^3+3*X^2-X-2=0", "X", "0.6093520950452816; -5.42561954054158");	/* numbers too large for a formula */
	expect("X^5-X^4-X^2+2*X-1=0", "X", "1");					/* (X-1)*(X^4-X+1) */
	expect_status("X^4+X+1=0", "X", MATHO_UNSOLVED);
	expect_status("Y=X^4+X", "X", MATHO_UNSOLVED);		/* two real roots or none, depending on Y */
	expect_status("X-(X^2+1)^(1/2)=(4*X^2+1)^(1/2)", "X", MATHO_NO_SOLUTION);
	expect("Y=exp(asinh(X))", "Y", "e^asinh(X)");
	expect("Y=3*sinh(-asinh(X))+A", "Y", "A - (3*X)");
	expect("Y=X+exp(asinh(X))", "X", "((2*Y) - ((Y^2 + 3)^(1/2)))/3");
	expect("Y=(A+B+C)*(D+E+F)*exp(X)-(G+H+I)*(K+L+M)*(N+O+P)*exp(-X)", "X",
	    "ln((((Y^2 + (4*(N + O + P)*(K + L + M)*(G + H + I)*(D + E + F)*(A + B + C)))^(1/2)) + Y)/(2*(D + E + F)*(A + B + C))); "
	    "ln((Y - ((Y^2 + (4*(N + O + P)*(K + L + M)*(G + H + I)*(D + E + F)*(A + B + C)))^(1/2)))/(2*(D + E + F)*(A + B + C)))");
	expect("(X^2+1)^(1/2)-X=(4*X^2+1)^(1/2)", "X", "0");
	expect("Y=asinh(X)", "X", "(e^Y - (1/e^Y))/2");
	expect("Y=sinh(asinh(X))+asinh(sinh(2*X))", "Y", "3*X");
	expect("Y=asinh(A-B)+asinh(B-A)", "Y", "0");
	expect("Y=asinh(X)+ln(X)", "X", "e^Y/(((2*e^Y) + 1)^(1/2))");	/* combined as logarithms */
	expect("asinh(X)=ln(X+A)", "X", "(A^2 - 1)^(1/2) ?; -1*((A^2 - 1)^(1/2)) ?");
	expect_code("Y=sinh(X)", "X", MATHO_C, "asinh(Y)");
	expect_derivative("Y=asinh(2*X)", "X", "2/((1 + (4*X^2))^(1/2))");
	expect("Y=exp(2*X)+exp(X)", "X", "ln((((1 + (4*Y))^(1/2)) - 1)/2)");
	expect("2^X=3^(X-1)", "X", "ln(1/3)/(ln(2) - ln(3))");
	expect_status("Y=X*exp(X)+X", "X", MATHO_UNSOLVED);
	expect_status("Y=exp(X)+X^2", "X", MATHO_UNSOLVED);
/* The Lambert W function, with both of its branches where the lower one is real: */
	expect("Y=X*exp(X)", "X", "lambertw(Y); lambertwm1(Y)");
	expect("Y=exp(X)+X", "X", "Y - lambertw(e^Y)");
	expect("Y=(X+A)*exp(X)", "X", "lambertw(Y*e^A) - A; lambertwm1(Y*e^A) - A");
	expect("Y=X+ln(X)", "X", "e^(Y - lambertw(e^Y))");
	expect("Y=X*ln(X)", "X", "e^lambertw(Y); e^lambertwm1(Y)");
	expect("Y=X^X", "X", "e^lambertw(ln(Y)); e^lambertwm1(ln(Y))");
	expect("Y=2^X+3*X", "X", "(Y/3) - (lambertw(ln(2)*(2^(Y/3))/3)/ln(2))");
	expect("Y=lambertw(X)", "X", "Y*e^Y ?");
	expect_derivative("Y=lambertw(X)", "X", "1/(X + (e^lambertw(X)))");
	expect_derivative("Y=X!", "X", "X!*digamma(X + 1)");
	expect_code("Y=lambertwm1(X)+digamma(X)", "Y", MATHO_C, "(lambertwm1(X) + digamma(X))");
	check("source of the functions that math.h does not have", strstr(matho_function_code("norminv"), "static double norminv (double p)")
	    && strstr(matho_function_code("lambertw"), "static double lambertw (double x)")
	    && strstr(matho_function_code("lambertwm1"), "static double lambertwm1 (double x)")
	    && strstr(matho_function_code("digamma"), "static double digamma (double x)")
	    && matho_function_code("sin") == NULL && matho_function_code(NULL) == NULL
	    && strcmp(matho_function_name(0), "norminv") == 0 && strcmp(matho_function_name(4), "newton") == 0
	    && matho_function_name(5) == NULL && matho_function_name(-1) == NULL);
	for (i = 0; exponentials[i]; i++)
		expect_values(exponentials[i], 1.9);

	/* trigonometric functions */
	expect("Y=sin(X)", "X", "asin(Y); pi - asin(Y)");
	expect("Y=cos(X)", "X", "acos(Y); -1*acos(Y)");
	expect("Y=tan(X)", "X", "atan(Y)");
	expect("Y=asin(X)", "X", "sin(Y) ?");
	expect("Y=sin(pi/6)+cos(pi)+tan(pi/4)", "Y", "1/2");
	expect("Y=cos(X+2*pi)-sin(pi/2-X)", "Y", "0");
	expect("Y=sin(X)^2+cos(X)^2", "Y", "1");
	expect("Y=A-A*sin(X)^2", "Y", "A*(cos(X)^2)");
	expect("Y=sin(X)/cos(X)", "Y", "tan(X)");
	expect("Y=sin(1)", "Y", "sin(1)");
	expect("Y=sin*cos(X)", "sin", "Y/cos(X)");
	expect("A*sin(X)=B*cos(X)", "X", "atan(B/A)");
	expect("C^2=A^2+B^2-2*A*B*cos(X)", "X", "acos((((B - (C^2/B))/A) + (A/B))/2); -1*acos((((B - (C^2/B))/A) + (A/B))/2)");
	expect("Y=(A+B)/cos(X)+(A+B)*tan(X)", "X", "2*atan((Y - A - B)/(Y + A + B))");
	expect("sin(2*X)=A*sin(X)", "X", "acos(A/2); -1*acos(A/2); 0; pi");	/* a common factor is no reason to lose roots */
	expect("sin(X)*cos(X)=0", "X", "pi/2; -1*pi/2; 0; pi");
	expect("tan(X)^3=sin(2*X)/2", "X", "asin(((3 - (5^(1/2)))/2)^(1/2)); pi - asin(((3 - (5^(1/2)))/2)^(1/2)); "
	    "pi + asin(((3 - (5^(1/2)))/2)^(1/2)); 0; pi; -1*asin(((3 - (5^(1/2)))/2)^(1/2))");
	expect("sin(X)-cos(X)=1", "X", "pi/2; pi");		/* where tan(X/2) is infinite */
	expect("A*sin(X)-B*cos(X)=B", "X", "2*atan(B/A); pi");
	expect("sin(X)^2+sin(X)*cos(X)=1", "X", "pi/4; pi/2; -1*pi/2");
	expect("(cos(X)+2)*(sin(X)-Y)=0", "X", "asin(Y); pi - asin(Y)");
	expect("(cos(X)-A)*(sin(X)-Y)=0", "X", "asin(Y); pi - asin(Y); acos(A); -1*acos(A)");	/* each factor might be zero */
	expect("2*sin(X)*cos(X)-sin(X)-2*cos(X)+1=0", "X", "pi/3; pi/2; -1*pi/3");
	expect("sin(2*X)^2=A*cos(X)^2", "X",
	    "asin((A^(1/2))/2); pi - asin((A^(1/2))/2); pi + asin((A^(1/2))/2); -1*asin((A^(1/2))/2); pi/2; -1*pi/2");
	expect("(exp(X)-2)*(X-3)=0", "X", "3; 0.6931471805599453");
	expect("2*tan(X)+3*sin(X-pi/4)=2", "X", "acos(-2*(2^(1/2))/3); pi/4; -1*acos(-2*(2^(1/2))/3)");
	expect("cos(X)*sin(X-pi/4)=sin(2*X)", "X", "pi/2; -1*pi/2; -1*atan(((2^(3/2)) + 1)/7)");
	expect("(sin(X)+2*sin(X+pi/3))*(cos(3*X)/3+cos(X))=0", "X", "pi/2; -1*pi/2; -1*atan((3^(1/2))/2)");
	expect("X*exp(X)=2*X", "X", "0.6931471805599453; 0");
	expect("Y=(sin(X)+cos(X))^3", "X",
	    "2*atan((((2 - (Y^(2/3)))^(1/2)) + 1)/(1 + (Y^(1/3)))); 2*atan((1 - ((2 - (Y^(2/3)))^(1/2)))/(1 + (Y^(1/3))))");
	expect("cos(X)/sin(X)=0", "X", "pi/2; -1*pi/2");		/* this is no 1/tan(X) */
	expect("cos(X)/sin(X)=A*cos(X)", "X", "asin(1/A); pi - asin(1/A); pi/2; -1*pi/2");
	expect("cos(2*acos(X))=A", "X", "cos(acos(A)/2); -1*cos(acos(A)/2)");	/* more than one period of the cosine */
	expect("sin(2*asin(X))=1/2", "X", "sin(pi/12); sin(5*pi/12)");
	expect("tan(3*atan(X))=A", "X", "tan((atan(A) + pi)/3); tan(atan(A)/3); tan((atan(A) - pi)/3)");
	expect("10^16*sin(X)=1", "X", "asin(1e-16); pi - asin(1e-16)");	/* small, but not zero */
	expect("Y=X+sin(2)%1", "Y", "X + (sin(2) % 1)");		/* a function is no integer */
	expect_status("sin(X)=2", "X", MATHO_UNSOLVED);
	expect_status("Y=sin(X)+X", "X", MATHO_UNSOLVED);
	expect_derivative("Y=A*sin(B*X)", "X", "A*cos(B*X)*B");
	expect_derivative("Y=tan(X)", "X", "1 + (tan(X)^2)");
	expect_derivative("Y=atan(X)", "X", "1/(1 + X^2)");
	expect_code("Y=sin(A)+cos(A*B)+tan(B)", "Y", MATHO_C, "(sin(A) + cos(A*B) + tan(B))");
	expect_code("Y=asin(A)+acos(A*B)+atan(B)", "Y", MATHO_JAVA, "(Math.asin(A) + Math.acos(A*B) + Math.atan(B))");
	expect_code("Y=sin(A)*atan(B)", "Y", MATHO_PYTHON, "(math.sin(A)*math.atan(B))");
	for (i = 0; angles[i]; i++)
		expect_values(angles[i], .75);

	/* what is displayed, coded or calculated is what was checked, not something simplified further */
	x[0] = 0.0;
	x[1] = 1.0;
	x[2] = -32.0;
	expect_value("O=K*abs(Q)^0.8", "O", x, 16.0);
	expect_value("O=K*(Q^2)^(1/5)", "O", x, 4.0);
	expect_code("O=K*abs(Q)^0.8", "O", MATHO_C, "(K*pow(fabs(Q), (4.0/5.0)))");
	x[1] = -8.0;
	expect_value("O=(A^(4/3))^(1/3)", "O", x, pow(16.0, 1.0 / 3.0));
	expect_value("O=sqrt(1.25-3)-X", "O", x, NAN);
	solve("O=A+(1-5)^0.25", "O");
	check("no imaginary numbers in results", strchr(result, 'i') == NULL);
	r = matho_relation_new("O=exp(ln(X))", NULL, &error);
	check("residual where the relation is not real", isnan(matho_value(matho_residual(r, &error), x)));
	matho_relation_free(r);

	/* roots that are false only in some places */
	expect_conditional("O=sqrt(X)-100//10", "X");
	expect_conditional("O=abs(X)+100//10", "X");
	expect_conditional("O=abs(X)+Y//Y", "X");
	expect_conditional("O=sqrt(5000*X)+X+5000", "X");
	expect_conditional("O=X+sqrt(X)-100", "X");
	expect_conditional("sqrt(X)=A+50000", "X");
	expect("O=X^2-Y//Y", "X", "((Y//Y) + O)^(1/2); -1*(((Y//Y) + O)^(1/2))");
	expect("O=X-sqrt(X*X)", "X", "O/2 ?");
	expect_status("abs(X)=X", "X", MATHO_UNSOLVED);
	expect("O=(integers%1)+A", "O", "(integers % 1) + A");

	/* large input */
	strcpy(text, "O=(1+R1)");
	for (i = 2; i <= 16; i++)
		sprintf(text + strlen(text), "*(1+R%d)", i);
	check("product of 16 factors", solve(text, "O") == MATHO_OK && strcmp(result, "(1 + R1)*(1 + R2)*") > 0);
	check("one of 16 factors", solve(text, "R1") == MATHO_OK && result[strlen(result)-1] != '?');
	strcpy(text, "O=A0");
	for (i = 1; i < 200; i++)
		sprintf(text + strlen(text), "+A%d", i);
	check("200 variables", solve(text, "A7") == MATHO_OK);
	strcpy(text, "Y=sin(X*(A0");
	for (i = 1; i < 98; i++)
		sprintf(text + strlen(text), "+A%d", i);
	strcat(text, "))+cos(X*(A0");
	for (i = 1; i < 98; i++)
		sprintf(text + strlen(text), "+A%d", i);
	strcat(text, "))");
	check("large angle", solve(text, "X") == MATHO_OK);
	memset(text, '(', 99);
	strcpy(text + 99, "A");
	for (i = 0; i < 99; i++)
		strcat(text, "+B)*C");
	strcat(text, "=O");
	check("99 nested parentheses", solve(text, "O") == MATHO_OK);
	memset(text, '(', 1000);
	text[1000] = 'A';
	text[1001] = '\0';
	for (i = 0; i < 1000; i++)
		strcat(text, "+B)*C");
	strcat(text, "=O");
	check("1000 nested parentheses", solve(text, "O") == MATHO_TOO_LARGE);
	expect_status("O=+inf", "O", MATHO_SYNTAX);

	/* code */
	expect_code("O=A!+B!+C!+D!+E!+F!+G!+H!+I!", "O", MATHO_C, "(tgamma(A + 1.0) + tgamma(B + 1.0) + tgamma(C + 1.0)"
	    " + tgamma(D + 1.0) + tgamma(E + 1.0) + tgamma(F + 1.0) + tgamma(G + 1.0) + tgamma(H + 1.0) + tgamma(I + 1.0))");
	expect_code("O=A!", "O", MATHO_PYTHON, "math.gamma(A + 1.0)");
	expect_code("O=A^(2/3)", "O", MATHO_PYTHON, "(abs(A)**(2.0/3.0))");
	r = matho_relation_new("O=A!", NULL, &error);
	check("no factorial in Java", matho_code(matho_solve(r, 0, &error), MATHO_JAVA, NULL, &error) == NULL
	    && error.status == MATHO_BAD_ARGUMENT);
	memset(text, 'n', 500);
	text[500] = '\0';
	long_names[0] = "o";
	long_names[1] = text;
	code = matho_code(matho_solve(r, 0, &error), MATHO_C, long_names, &error);
	check("long names in the code", code && strlen(code) == strlen("tgamma( + 1.0)") + 500);
	matho_relation_free(r);
	r = matho_relation_new("O=exp(x)*e", e_names, &error);
	snprintf(text, sizeof(text), "O=%s", matho_text(matho_solve(r, 0, &error)));
	matho_relation_free(r);
	r = matho_relation_new(text, e_names, &error);
	x[1] = 10.0;
	x[2] = 2.0;
	snprintf(result, sizeof(result), "%s", text);
	check("text with a variable called e", is_near(matho_value(matho_solve(r, 0, &error), x), 10.0 * exp(2.0), 1e-12));
	matho_relation_free(r);

	/* several relations at the same time, results stay valid */
	r = matho_relation_new("P=A*B", NULL, &error);
	r2 = matho_relation_new("X=(Y-Z)/2", NULL, &error);
	e = matho_solve(r, 1, &error);
	e2 = matho_solve(r2, 2, &error);
	matho_cleanup();
	snprintf(result, sizeof(result), "%s, %s", matho_text(e), matho_text(e2));
	check("results are kept", strcmp(result, "P/B, Y - (2*X)") == 0);
	x[0] = 12.0;
	x[2] = 3.0;
	check("value", matho_value(e, x) == 4.0);
	e = matho_residual(r, &error);
	x[1] = 5.0;
	snprintf(result, sizeof(result), "%s = %g", matho_text(e), matho_value(e, x));
	check("residual", strcmp(result, "P - (A*B) = -3") == 0);
	e = matho_derivative(e, 1, &error);
	check("derivative of the residual", e && matho_value(e, x) == -3.0);
	check("invalid variable number", matho_solve(r, 3, &error) == NULL && error.status == MATHO_BAD_ARGUMENT
	    && matho_solve(r, -1, &error) == NULL && matho_variable_name(r, 3) == NULL && !matho_variable_used(r, -1));
	check("no relation", matho_solve(NULL, 0, &error) == NULL && matho_residual(NULL, NULL) == NULL
	    && matho_derivative(NULL, 0, NULL) == NULL && matho_code(NULL, MATHO_C, NULL, NULL) == NULL && isnan(matho_value(NULL, x)));
	matho_relation_free(r);
	check("other relation is not affected", matho_solve(r2, 1, &error) && error.status == MATHO_OK && error.message[0] == '\0');

	/* effort limit and abort */
	matho_limit(3000);
	expect_status(large, "S", MATHO_LIMIT);
	check("previous effort limit", matho_limit(0) == 3000);
#ifndef	_WIN32
	signal(SIGALRM, abort_handler);
	setitimer(ITIMER_REAL, &every_millisecond, NULL);
	r = matho_relation_new(large, NULL, &error);
	for (i = 0; i < 1000; i++) {
		if (matho_solve(r, find(r, "S"), &error) == NULL)
			break;
	}
	setitimer(ITIMER_REAL, &never, NULL);
	snprintf(result, sizeof(result), "status %d after %d calls", error.status, i);
	check("abort", error.status == MATHO_ABORTED);
	matho_relation_free(r);
#endif
	matho_abort();
	expect("P=A+B", "A", "P - B");
	matho_limit(40000000);

	/* the locale of the program doesn't matter */
	for (i = 0; comma_locales[i] && setlocale(LC_ALL, comma_locales[i]) == NULL; i++)
		;
	if (comma_locales[i]) {
		expect_code("P=2.5*A+1.25e-3", "P", MATHO_C, "((5.0*A/2.0) + (1.0/800.0))");
		expect("P=0.1234567890123456*A", "P", "0.1234567890123456*A");
		reject("P=A*2,5", MATHO_SYNTAX, 5);
	} else {
		printf("skipped: no locale with a decimal comma installed\n");
	}

	check("version", strncmp(matho_version(), "18.", 3) == 0);
	check("signal handler of the program is kept", signal(SIGFPE, SIG_DFL) == host_handler);
	matho_relation_free(r2);
	matho_relation_free(NULL);
	test_functions();
	test_polynomials("cubics with numbers as coefficients", 3, 0);
	test_polynomials("cubics with large numbers as coefficients", 3, 1);
	test_polynomials("quartics with numbers as coefficients", 4, 0);
	test_polynomials("quartics with large numbers as coefficients", 4, 1);
	test_systems();
	test_linear_systems();
	test_iteration();
	test_roots();
	matho_cleanup();
	matho_cleanup();
	if (failures)
		printf("%d library tests FAILED.\n", failures);
	else
		printf("All library tests passed.\n");
	return failures != 0;
}
