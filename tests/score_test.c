/*
 * Score of the Mathomatic symbolic math library as a solver of relations.
 *
 * Solves a list of typical trading relations and many random relations for
 * their variables. Each root is checked numerically against the relation
 * with the evaluator in this file, which shares no code with the library.
 * So are the results of matho_value(), and the marks of conditional roots.
 * Typical relations without a formula are solved with Newton's method instead.
 * Everything is reproducible, there is no dependence on time or rand(3).
 *
 * Usage: score_test score-file [code-file]
 *
 * The score file has one line for each recorded score, the last one counts.
 * Exits 0 if no number is worse than there. When a number got better, the
 * new line is displayed, append it to the score file to keep the progress.
 * After changing the relations here, the numbers can't be compared any more
 * and the test fails until a new line is appended.
 *
 * The code-file is set to a C program, which compares the output of matho_code()
 * with the solution. See lib_test.sh, which runs all this.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include "mathomatic.h"

#define	N_RANDOM	3000	/* number of random relations */
#define	N_POINTS	32	/* number of points at which roots are checked */
#define	MAX_NAMES	24
#define	MAX_ROOTS	64

typedef long double	real;	/* more precise than the library */

/* ---------------- variables and random numbers ---------------- */

static char	names[MAX_NAMES][32];
static real	values[MAX_NAMES];
static int	n_names;

static unsigned long	seed;

static unsigned long
rnd(unsigned long n)
{
	seed = (seed * 1103515245UL + 12345UL) & 0x7fffffffUL;
	return (seed >> 8) % n;
}

/* Return a value for a variable in point k: every other point is all positive, half of them have a wide range. */
static real
sample(int k)
{
	real	d = (real) (rnd(4000) + 200) / 1009;

	if (k % 4 >= 2)
		d = powl(10, (real) rnd(6000) / 1000 - 2);
	return k % 2 && rnd(2) ? -d : d;
}

/*
 * Start the random numbers for relation number n. Every relation has its own,
 * so that the relations are the same whatever the library did before.
 */
static void
start_random(unsigned long n)
{
	seed = (n * 2654435761UL + 12345UL) & 0x7fffffffUL;
	rnd(2);
	rnd(2);
}

static int
name_index(const char *name)
{
	int	i;

	for (i = 0; i < n_names; i++) {
		if (strcmp(names[i], name) == 0)
			return i;
	}
	if (n_names >= MAX_NAMES) {
		fprintf(stderr, "too many variables\n");
		exit(2);
	}
	snprintf(names[n_names], sizeof(names[0]), "%s", name);
	values[n_names] = 0;
	return n_names++;
}

/* ---------------- evaluator for Mathomatic expressions ---------------- */

static const char	*pos;

static real	sum(void);

static void
blanks(void)
{
	while (*pos == ' ')
		pos++;
}

/* Real power, odd roots of negative numbers are real. */
static real
power(real a, real b)
{
	int	q;
	real	p;

	if (a < 0 && b != floorl(b)) {
		for (q = 3; q < 100; q += 2) {
			p = b * q;
			if (fabsl(p - roundl(p)) < 1e-12L)
				return fmodl(roundl(p), 2) != 0 ? -powl(-a, b) : powl(-a, b);
		}
		return NAN;
	}
	return powl(a, b);
}

static real
operand(void)
{
	char	name[32], *end;
	real	r;
	int	n = 0;

	blanks();
	if (*pos == '-') {
		pos++;
		return -operand();
	}
	if (*pos == '(') {
		pos++;
		r = sum();
		blanks();
		if (*pos == ')')
			pos++;
		return r;
	}
	if (*pos == '|') {
		pos++;
		r = fabsl(sum());
		if (*pos == '|')
			pos++;
		return r;
	}
	if (isdigit((unsigned char) *pos) || *pos == '.') {
		r = strtold(pos, &end);
		pos = end;
		return r;
	}
	while ((isalnum((unsigned char) *pos) || *pos == '_') && n < (int) sizeof(name) - 1)
		name[n++] = *pos++;
	name[n] = '\0';
	if (n == 0) {
		fprintf(stderr, "can't evaluate: %s\n", pos);
		exit(2);
	}
	if (*pos == '(') {
		r = operand();
		if (strcmp(name, "ln") == 0)
			return logl(r);
		if (strcmp(name, "exp") == 0)
			return expl(r);
		if (strcmp(name, "cos") == 0)		/* these two are in the roots of a cubic */
			return cosl(r);
		if (strcmp(name, "acos") == 0)
			return acosl(r);
		fprintf(stderr, "can't evaluate function: %s\n", name);
		exit(2);
	}
	if (strcmp(name, "e") == 0)
		return expl(1);
	if (strcmp(name, "pi") == 0)
		return acosl(-1);
	return values[name_index(name)];
}

static real
factor(void)
{
	real	r = operand();

	for (;;) {
		blanks();
		if (*pos == '^') {
			pos++;
			r = power(r, operand());
		} else if (*pos == '!') {
			pos++;
			r = tgammal(r + 1);
		} else {
			return r;
		}
	}
}

static real
product(void)
{
	real	r = factor(), d;

	for (;;) {
		blanks();
		if (*pos == '*') {
			pos++;
			r *= factor();
		} else if (pos[0] == '/' && pos[1] == '/') {
			pos += 2;
			r = truncl(r / factor());
		} else if (*pos == '/') {
			pos++;
			r /= factor();
		} else if (*pos == '%') {
			pos++;
			d = factor();
			r = fmodl(r, d);
			if (r < 0)
				r += fabsl(d);
		} else {
			return r;
		}
	}
}

static real
sum(void)
{
	real	r = product();

	for (;;) {
		blanks();
		if (*pos == '+') {
			pos++;
			r += product();
		} else if (*pos == '-') {
			pos++;
			r -= product();
		} else {
			return r;
		}
	}
}

static real
evaluate(const char *text)
{
	pos = text;
	return sum();
}

/* Left minus right side of a relation, and the size of both. */
static real
difference(const char *relation, real *size)
{
	real	left = evaluate(relation), right;

	blanks();
	right = evaluate(pos + 1);	/* skip '=' */
	*size = fabsl(left) + fabsl(right);
	return left - right;
}

/* Return true if the current values, with variable v set to "root", satisfy the relation, 0/0 by its limit. */
static int
satisfied(const char *relation, int v, real root)
{
	real	size, d1, d2;
	int	side;

	values[v] = root;
	d1 = difference(relation, &size);
	if (fabsl(d1) <= 1e-9L * size)
		return 1;
	for (side = -1; side <= 1; side += 2) {
		values[v] = root + side * 1e-5L * (fabsl(root) + 1e-3L);
		d1 = difference(relation, &size);
		values[v] = root + side * 1e-7L * (fabsl(root) + 1e-3L);
		d2 = difference(relation, &size);
		if (fabsl(d2) < .2L * fabsl(d1))
			return 1;
	}
	return 0;
}

/* ---------------- solving and scoring ---------------- */

enum { REFUSED, SOLVED, FALSE_ROOT, MISSED_ROOT };

static FILE	*code_file;
static int	n_code;
static int	n_unmarked;		/* number of conditional roots that are not marked as such */
static int	n_wrong_values;		/* number of roots where matho_value() is wrong */
static int	verbose;

static char	solution[100000];	/* all roots, for display */

/* Set list[] to the current values in the order of the variables of the relation. */
static void
get_values(const matho_relation *r, double *list)
{
	int	i;

	for (i = 0; i < matho_variable_count(r); i++)
		list[i] = (double) values[name_index(matho_variable_name(r, i))];
}

/*
 * Add a comparison of the generated code with matho_value() to the code file.
 * They have to agree everywhere, also about where there is no real value. The exception is a point where
 * a root loses so many digits that matho_value() is not what the evaluator of this file gets with more of them:
 * the code loses others there. "known" is false if the root has functions that this evaluator does not have.
 */
static void
emit(const matho_relation *relation, const char *text, const char *variable, const matho_expression *root, int known)
{
	double		list[MAX_NAMES], value;
	real		x;
	int		i, k;
	matho_error	error;
	const char	*code = matho_code(root, MATHO_C, NULL, &error);

	if (code == NULL) {
		printf("FAIL: no code: %s for %s: %s\n", text, variable, error.message);
		n_wrong_values++;
		return;
	}
	if (code_file == NULL)
		return;
	fprintf(code_file, "static void t%d(void) {\n", n_code++);
	for (k = 0; k < 4; k++) {
		for (i = 0; i < n_names; i++)
			values[i] = (real) (double) sample(k);
		get_values(relation, list);
		value = matho_value(root, list);
		if (known && isfinite(value)) {
			x = evaluate(matho_text(root));
			if (!(fabsl(value - x) <= 1e-9L * (1 + fabsl(x))))
				continue;
		}
		fprintf(code_file, " {");
		for (i = 0; i < n_names; i++)
			fprintf(code_file, " double %s = %.17g;", names[i], (double) values[i]);
		for (i = 0; i < n_names; i++)
			fprintf(code_file, " (void) %s;", names[i]);
		fprintf(code_file, "\n check(\"%s for %s\", %.17g, %s, 1e-9); }\n", text, variable, value, code);
	}
	fprintf(code_file, "}\n");
}

/*
 * Solve a relation for a variable and check the result.
 * "left" is the name on the left side if that is a single variable, otherwise NULL.
 */
static int
solve(const char *relation, const char *variable, const char *left)
{
	matho_relation		*r;
	matho_error		error;
	const matho_expression	*root[MAX_ROOTS], *e, *residual;
	int			good[MAX_ROOTS], bad[MAX_ROOTS], wrong[MAX_ROOTS], n_nan[MAX_ROOTS];
	int			n_roots = 0, n_residual = 0, result = SOLVED, hits, tries, i, j, k, v;
	double			list[MAX_NAMES], value;
	real			x, wanted, size;

	r = matho_relation_new(relation, NULL, &error);
	if (r == NULL) {
		printf("FAIL: can't read %s: %s\n", relation, error.message);
		exit(1);
	}
	for (i = 0; strcmp(matho_variable_name(r, i), variable) != 0; i++)
		;
	solution[0] = '\0';
	for (e = matho_solve(r, i, &error); e && n_roots < MAX_ROOTS; e = matho_next(e)) {
		root[n_roots++] = e;
		i = strlen(solution);
		snprintf(solution + i, sizeof(solution) - i, "%s%s%s", i ? "; " : "", matho_text(e), matho_conditional(e) ? " ?" : "");
	}
	if (n_roots == 0) {
		matho_relation_free(r);
		return REFUSED;
	}
	n_names = 0;
	v = name_index(variable);
	difference(relation, &size);			/* this makes the variables known */
	memset(good, 0, sizeof(good));
	memset(bad, 0, sizeof(bad));
	memset(wrong, 0, sizeof(wrong));
	memset(n_nan, 0, sizeof(n_nan));
	residual = matho_residual(r, &error);
/* Every root has to be right somewhere: */
	for (k = 0; k < N_POINTS; k++) {
		for (i = 0; i < n_names; i++)
			values[i] = (real) (double) sample(k);
		get_values(r, list);
		x = difference(relation, &size);
		value = matho_value(residual, list);
		if ((isnan(value) ? !isnan((double) x) : !(fabsl(value - x) <= 1e-6L * size || value == (double) x))
		    && ++n_residual == 3) {		/* less may be due to cancellation */
			n_wrong_values++;
			printf("FAIL: wrong residual: %s: %.17g instead of %.17Lg\n", relation, value, x);
		}
		for (j = 0; j < n_roots; j++) {
			x = evaluate(matho_text(root[j]));
			if (!isfinite(x))
				continue;
			if (satisfied(relation, v, x)) {
				good[j]++;
				value = matho_value(root[j], list);
				if (isnan(value))
					n_nan[j]++;	/* right for even powers of odd roots of negative numbers */
				else if (!(fabsl(value - x) <= 1e-6L * (1 + fabsl(x))))
					wrong[j]++;
			} else {
				bad[j]++;
			}
		}
	}
	for (j = 0; j < n_roots; j++) {
/* Some are right only in a small range, or for few of the signs that the variables can have, */
/* look for it at points with the wanted root known: */
		for (k = 0; k < 20000 && good[j] == 0 && bad[j] >= 4 && left; k++) {
			for (i = 0; i < n_names; i++)
				values[i] = (real) (double) sample(k);
			wanted = values[v];
			i = name_index(left);
			values[i] = 0;
			values[i] = -difference(relation, &size);
			x = evaluate(matho_text(root[j]));
			if (fabsl(x - wanted) <= 1e-6L * fabsl(wanted) && satisfied(relation, v, x))
				good[j]++;
		}
		if (good[j] == 0 && bad[j] >= 4)
			result = FALSE_ROOT;
		else if (bad[j] >= 4 && !matho_conditional(root[j])) {	/* less may be due to cancellation */
			n_unmarked++;
			if (verbose)
				printf("not marked as conditional: %s for %s: %s\n", relation, variable, matho_text(root[j]));
		}
		if (wrong[j] > good[j] / 4 || (n_nan[j] == good[j] && good[j] >= 4)) {		/* some may be due to cancellation */
			n_wrong_values++;
			printf("FAIL: wrong value: %s for %s: %s\n", relation, variable, matho_text(root[j]));
		}
	}
/* Any value of the variable has to be among the roots: */
	if (result == SOLVED && left && strcmp(left, variable) != 0) {
		for (k = tries = hits = 0; k < N_POINTS; k++) {
			for (i = 0; i < n_names; i++)
				values[i] = (real) (rnd(4000) + 200) / 1009 + i * 1e-4L;	/* all different */
			wanted = values[v];
			i = name_index(left);
			values[i] = 0;
			values[i] = -difference(relation, &size);
			if (!isfinite(values[i]) || fabsl(values[i]) > 1e8L || fabsl(values[i]) < 1e-6L)
				continue;
			tries++;
			values[v] = 0;
			for (j = 0; j < n_roots; j++) {
				x = evaluate(matho_text(root[j]));
				if (fabsl(x - wanted) <= 1e-6L * (1 + fabsl(wanted))) {
					hits++;
					break;
				}
			}
		}
		if (hits < tries)
			result = MISSED_ROOT;
	}
	if (result == SOLVED) {
		for (j = 0; j < n_roots; j++)
			emit(r, relation, variable, root[j], 1);
	}
	matho_relation_free(r);
	return result;
}

/*
 * Solve a relation numerically, for the case that there is no formula: with matho_root(),
 * and with the same as generated code, which gets a test in the code file.
 *
 * Return true if this finds the root at several points.
 */
static int
iterate(const char *relation, const char *variable, const char *left)
{
	static int		n_iterated;
	matho_relation		*r;
	matho_error		error;
	const matho_expression	*residual, *derivative;
	const char		*code;
	int			i, k, v, w, found = 0;
	double			list[MAX_NAMES], x, wanted;
	real			size;

	r = matho_relation_new(relation, NULL, &error);
	for (v = 0; strcmp(matho_variable_name(r, v), variable) != 0; v++)
		;
	residual = matho_residual(r, &error);
	derivative = matho_derivative(residual, v, &error);
	if (derivative) {
		n_names = 0;
		difference(relation, &size);
		for (k = 0; code_file && k < 2; k++) {		/* the residual and its derivative as functions */
			fprintf(code_file, "static double %c%d(const double *x, void *context) {", "fg"[k], n_iterated);
			for (i = 0; i < n_names; i++)
				fprintf(code_file, " double %s = x[%d];", matho_variable_name(r, i), i);
			for (i = 0; i < n_names; i++)
				fprintf(code_file, " (void) %s;", matho_variable_name(r, i));
			code = matho_code(k ? derivative : residual, MATHO_C, NULL, &error);
			fprintf(code_file, " return %s; }\n", code);
		}
		if (code_file)
			fprintf(code_file, "static void t%d(void) {\n", n_code++);
		for (k = 0; k < 10; k++) {
			for (i = 0; i < n_names; i++)
				values[i] = (real) (rnd(400) + 20) / 1009;
			w = name_index(left);
			values[w] = 0;
			values[w] = -difference(relation, &size);
			get_values(r, list);
			wanted = list[v];
			list[v] = 1.3 * wanted;		/* some guess */
			if (code_file) {
				fprintf(code_file, " { double x[] = {");
				for (i = 0; i < matho_variable_count(r); i++)
					fprintf(code_file, " %.17g,", list[i]);
			}
			x = matho_root(residual, derivative, v, list);
			if (fabs(x - wanted) <= 1e-9 * fabs(wanted) && list[v] == x)
				found++;
			if (code_file)
				fprintf(code_file, " };\n check(\"%s for %s by iteration\", %.17g, newton(f%d, g%d, NULL, x, %d), 1e-12); }\n",
				    relation, variable, x, n_iterated, n_iterated, v);
		}
		if (code_file)
			fprintf(code_file, "}\n");
		n_iterated++;
	}
	matho_relation_free(r);
	return found == 10;
}

/*
 * Write a program that tests the functions of matho_function_code() where they have no value, or get none.
 * It is to be compiled with -ffast-math, which makes a compiler leave out what a function does for NaN and
 * infinity, unless that is done with the bits of the number, as these functions do.
 */
static void
write_fast_test(const char *code_path)
{
	char	path[1000];
	FILE	*fp;
	int	i;

	snprintf(path, sizeof(path), "%s.fast.c", code_path);
	if ((fp = fopen(path, "w")) == NULL)
		return;
	fprintf(fp, "#include <stdio.h>\n#include <math.h>\n");
	for (i = 0; matho_function_name(i); i++)
		fputs(matho_function_code(matho_function_name(i)), fp);
	fprintf(fp, "static int not_finite(double d) { union { double d; unsigned long long u; } b; b.d = d;"
	    " return ((b.u >> 52) & 0x7ff) == 0x7ff; }\n"
	    "static int is_nan(double d) { union { double d; unsigned long long u; } b; b.d = d;"
	    " return not_finite(d) && (b.u & 0xfffffffffffffULL) != 0; }\n"
	    "static double square(const double *x, void *c) { return x[0] * x[0] - 2.0; }\n"
	    "static double twice(const double *x, void *c) { return 2.0 * x[0]; }\n"
	    "static double above(const double *x, void *c) { return x[0] * x[0] + 1.0; }\n"
	    "static int bad;\n"
	    "static void check(const char *what, int ok) { if (!ok) { printf(\"FAIL: with -ffast-math: %%s\\n\", what); bad++; } }\n"
	    "int main(void) {\n"
	    " volatile double zero = 0.0, one = 1.0;\n"
	    " double nan = zero / zero, inf = one / zero, x[1], r;\n"
	    " check(\"norminv(NaN)\", is_nan(norminv(nan)));\n"
	    " check(\"norminv(2)\", is_nan(norminv(2.0 * one)));\n"
	    " check(\"norminv(0)\", not_finite(norminv(zero)) && !is_nan(norminv(zero)));\n"
	    " check(\"norminv(0.3)\", fabs(norminv(0.3 * one) + 0.524400512708040816) < 1e-14);\n"
	    " check(\"lambertw(NaN)\", is_nan(lambertw(nan)));\n"
	    " check(\"lambertw(infinity)\", not_finite(lambertw(inf)) && !is_nan(lambertw(inf)));\n"
	    " check(\"lambertw(-1)\", is_nan(lambertw(-one)));\n"
	    " check(\"lambertw(1)\", fabs(lambertw(one) - 0.567143290409783873) < 1e-14);\n"
	    " check(\"lambertwm1(1)\", is_nan(lambertwm1(one)));\n"
	    " check(\"lambertwm1(NaN)\", is_nan(lambertwm1(nan)));\n"
	    " check(\"lambertwm1(-0.1)\", fabs(lambertwm1(-0.1 * one) + 3.57715206395729714) < 1e-14);\n"
	    " check(\"digamma(NaN)\", is_nan(digamma(nan)));\n"
	    " check(\"digamma(0)\", is_nan(digamma(zero)));\n"
	    " check(\"digamma(1)\", fabs(digamma(one) + 0.577215664901532861) < 1e-14);\n"
	    " x[0] = 1.0; r = newton(square, twice, 0, x, 0);\n"
	    " check(\"newton() for the root of 2\", fabs(r - 1.41421356237309505) < 1e-15 && x[0] == r);\n"
	    " x[0] = 1.0; r = newton(above, twice, 0, x, 0);\n"
	    " check(\"newton() without a root\", is_nan(r) && x[0] == 1.0);\n"
	    " x[0] = nan; r = newton(square, twice, 0, x, 0);\n"
	    " check(\"newton() from NaN\", is_nan(r));\n"
	    " x[0] = inf; r = newton(square, twice, 0, x, 0);\n"
	    " check(\"newton() from infinity\", is_nan(r));\n"
	    " if (!bad) printf(\"ok: functions for generated code with -ffast-math\\n\");\n"
	    " return bad != 0;\n}\n");
	fclose(fp);
}

/* ---------------- the relations ---------------- */

/* Typical relations, all variables are solved for. Not all of them can be solved yet, that is the point. */
static const char	*const typical[] = {
	"O=L1-2*L2+L3",					/* calendar butterfly */
	"O=L1-L2-L3+L4",				/* box */
	"R=A/B",					/* ratio */
	"O=(2*G*42+H*42-3*C)/3",			/* crack spread */
	"EJ=EU*UJ*(1+M/10000)",				/* cross rate with margin */
	"F=S*(1+R*T/360)-D",				/* forward, simple rate */
	"F=S*(1+R)^T",					/* forward, compounded */
	"F=S*e^((R-Q)*T)",				/* forward, continuous rate */
	"(1+R2*T2)=(1+R1*T1)*(1+FR*(T2-T1))",		/* forward rate */
	"P=100*(1-D*T/360)",				/* bill price */
	"Y=D/(1-D*T/360)",				/* bill yield */
	"PV=C*(1-(1+R)^(-N))/R",			/* annuity */
	"P=C/(1+Y)+C/(1+Y)^2+(100+C)/(1+Y)^3",		/* bond */
	"CA-PU=S-K*e^(-R*T)",				/* put-call parity */
	"V=(W1^2*V1^2+W2^2*V2^2+2*W1*W2*RHO*V1*V2)^.5",	/* portfolio volatility */
	"P=M+K*Q^2+L*Q",				/* quadratic impact */
	"P=M+K*(Q/V)^.5",				/* square root impact */
	"H=RHO*V1/V2",					/* hedge ratio */
	"A=(P1*Q1+P2*Q2)/(Q1+Q2)",			/* average price */
	"X=(A*B*C)^(1/3)",				/* geometric index */
	"M=(B+A)/2",					/* mid price */
	"W=(B*QA+A*QB)/(QA+QB)",			/* micro price */
	"B=P*F-A",					/* bond basis */
	"L=N*(P-C*(1-G))",				/* margin */
	NULL
};

static void
random_expression(char *cp, size_t size, int depth)
{
	static const char	*const constants[] = { "2", "3", "0.5", "100", "365", "1.25", "0.01" };
	static const char	*const powers[] = { "2", "3", "(-1)", "2", "0.5", "0.5", "(1/3)" };
	char			a[400], b[400];
	int			len;

	if (depth == 0 || rnd(7) == 0) {
		if (rnd(4))
			snprintf(cp, size, "%c", "ABCDS"[rnd(5)]);
		else
			snprintf(cp, size, "%s", constants[rnd(7)]);
		return;
	}
	random_expression(a, sizeof(a), depth - 1);
	switch (rnd(11)) {
	case 0:
		len = snprintf(cp, size, "(%s)^%s", a, powers[rnd(7)]);
		break;
	case 1:					/* 0/0 at a=b, tempts to false roots */
		random_expression(b, sizeof(b), 0);
		len = snprintf(cp, size, "(((%s)^2-(%s)^2)/((%s)-(%s)))", a, b, a, b);
		break;
	default:
		random_expression(b, sizeof(b), depth - 1);
		len = snprintf(cp, size, "(%s%c%s)", a, "++--***//"[rnd(9)], b);
		break;
	}
	if (len >= (int) size)
		exit(2);	/* too long */
}

/* ---------------- main ---------------- */

enum { N_SCORES = 9 };

static const struct {
	const char	*name;
	int		better;		/* 1 if more is better, -1 if less is better, 0 for fixed */
} score_info[N_SCORES] = {
	{ "typical unknowns", 0 },
	{ "solved", 1 },
	{ "relations solved for all", 1 },
	{ "random", 0 },
	{ "solved", 1 },
	{ "with false root", -1 },
	{ "with missing root", -1 },
	{ "conditional roots not marked", -1 },
	{ "typical unknowns solved by iteration", 1 }
};

int
main(int argc, char **argv)
{
	int		score[N_SCORES], old[N_SCORES], s[N_SCORES];
	int		i, j, n, rv, complete, worse = 0, better = 0, found = 0, other = 0;
	char		*cp, *end;
	char		relation[1000], expression[900], list[MAX_NAMES][32], line[500];
	const char	*version, *left;
	FILE		*fp;
	real		size;
	unsigned long	n_relation = 0;

	if (argc < 2)
		return 2;
	if (argc > 2) {
		if ((code_file = fopen(argv[2], "w+")) == NULL)
			return 2;
		fprintf(code_file, "#include <stdio.h>\n#include <math.h>\nstatic int bad;\n"
		    "#define nan NAN\n#define inf INFINITY\n"
		    "%s"
		    "static void check(const char *what, double expected, double d, double tolerance) {\n"
		    " if (d != expected && !(isnan(d) && isnan(expected)) && !(fabs(d - expected) <= tolerance * (1 + fabs(expected)))) {\n"
		    "  printf(\"FAIL: code: %%s: %%.17g instead of %%.17g\\n\", what, d, expected); bad++; } }\n", "");
		for (i = 0; matho_function_name(i); i++)
			fputs(matho_function_code(matho_function_name(i)), code_file);
		write_fast_test(argv[2]);
	}
	verbose = (argc > 3);
	memset(score, 0, sizeof(score));
	matho_limit(2000000);
	for (i = 0; typical[i]; i++) {
		n_names = 0;
		difference(typical[i], &size);
		n = n_names;
		memcpy(list, names, sizeof(list));
		left = NULL;
		if (typical[i][strlen(list[0])] == '=')
			left = list[0];
		complete = 1;
		for (j = 0; j < n; j++) {
			start_random(++n_relation);
			score[0]++;
			rv = solve(typical[i], list[j], left);
			if (rv == SOLVED) {
				score[1]++;
			} else {
				if (rv == REFUSED && iterate(typical[i], list[j], left ? left : list[0])) {
					score[8]++;
					printf("no formula, but can be iterated: %s for %s\n", typical[i], list[j]);
					continue;
				}
				complete = 0;
				printf("todo: %s for %s: %s\n", typical[i], list[j],
				    rv == REFUSED ? "refused" : rv == FALSE_ROOT ? "false root" : "missing root");
			}
		}
		score[2] += complete;
	}
	matho_limit(200000);				/* saves time, few need more */
	n_relation = 1000;
	while (score[3] < N_RANDOM) {
		start_random(++n_relation);
		random_expression(expression, sizeof(expression), 3);
		snprintf(relation, sizeof(relation), "Y=%s", expression);
		n_names = 0;
		difference(relation, &size);
		if (n_names < 2)
			continue;
		n = 1 + (int) rnd(n_names - 1);
		snprintf(line, sizeof(line), "%s", names[n]);
		score[3]++;
		switch (solve(relation, line, "Y")) {
		case SOLVED:
			score[4]++;
			break;
		case FALSE_ROOT:
			score[5]++;
			if (verbose)
				printf("false root: %s for %s: %s\n", relation, line, solution);
			break;
		case MISSED_ROOT:
			score[6]++;
			if (verbose)
				printf("missing root: %s for %s: %s\n", relation, line, solution);
			break;
		}
	}
	score[7] = n_unmarked;
/* Functions that the code needs from matho_function_code(): the two branches of the Lambert W function. */
	n_names = 0;
	difference("Y=X*e^X", &size);
	{
		matho_error		error;
		matho_relation		*r = matho_relation_new("Y=X*e^X", NULL, &error);
		const matho_expression	*e;

		for (e = matho_solve(r, 1, &error); e; e = matho_next(e))
			emit(r, "Y=X*e^X", "X", e, 0);
		matho_relation_free(r);
	}
	if (code_file) {
		fprintf(code_file, "int main(void) {\n");
		for (i = 0; i < n_code; i++)
			fprintf(code_file, " t%d();\n", i);
		fprintf(code_file, " if (!bad) printf(\"ok: generated code of %d solutions\\n\");\n return bad != 0;\n}\n", n_code);
		if (fclose(code_file) != 0)
			return 2;
	}
/* compare with the last recorded score */
	if ((fp = fopen(argv[1], "r")) != NULL) {
		while (fgets(line, sizeof(line), fp)) {
			for (i = 0, cp = line; i < N_SCORES; i++, cp = end) {
				s[i] = strtol(cp, &end, 10);
				if (end == cp || !isspace((unsigned char) *end))
					break;
			}
			if (i) {		/* old lines have fewer numbers */
				memcpy(old, s, sizeof(old));
				found = i;
			}
		}
		fclose(fp);
	}
	for (i = 0; i < N_SCORES; i++) {
		printf("score: %5d %s", score[i], score_info[i].name);
		if (i < found && score[i] != old[i]) {
			printf(" (was %d)", old[i]);
			if (score_info[i].better == 0)
				other++;
			else if ((score[i] - old[i]) * score_info[i].better > 0)
				better++;
			else
				worse++;
		}
		printf("\n");
	}
	version = matho_version();
	if (other) {
		printf("FAIL: the relations are not the recorded ones, append this line to the score file:\n");
	} else if (worse) {
		printf("FAIL: score is worse than recorded\n");
	} else if (better || found < N_SCORES) {
		printf("ok: score is better than recorded, append this line to the score file:\n");
	} else {
		printf("ok: score is as recorded\n");
	}
	if (other || worse || better || found < N_SCORES) {
		printf("score line:");
		for (i = 0; i < N_SCORES; i++)
			printf(" %d", score[i]);
		printf(" %s\n", version);
	}
	matho_cleanup();
	return other || worse || n_wrong_values;
}
