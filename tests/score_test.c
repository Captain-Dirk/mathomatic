/*
 * Score of the Mathomatic symbolic math library as a solver of relations.
 *
 * Solves a list of typical trading relations and many random relations for
 * their variables. Each root is checked numerically against the relation
 * with the evaluator in this file, which shares no code with the library.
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
 * The code-file is set to a C program, which compares the output of the
 * "code c" command with the solution. See lib_test.sh, which runs all this.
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
#define	MAX_TEXT	20000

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

static int
is_sign(const char *name)
{
	return strncmp(name, "sign", 4) == 0;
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
	if (strcmp(name, "e") == 0)
		return expl(1);
	if (strcmp(name, "pi") == 0)
		return acosl(-1);
	if (strcmp(name, "i") == 0 || strcmp(name, "inf") == 0 || strcmp(name, "nan") == 0)
		return NAN;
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

static char	solution[MAX_TEXT], code[MAX_TEXT];

static int
run(int parse, const char *input, char *output, size_t size)
{
	char	buf[500], *cp = NULL;
	int	rv;

	snprintf(buf, sizeof(buf), "%s", input);
	rv = parse ? matho_parse(buf, &cp) : matho_process(buf, &cp);
	if (output)
		snprintf(output, size, "%s", cp ? cp : "");
	if (rv && cp)
		free(cp);
	return rv;
}

enum { REFUSED, SOLVED, FALSE_ROOT, MISSED_ROOT };

static FILE	*code_file;
static int	n_code;

/* Add a comparison of the generated code with the solution to the code file. */
static void
emit(const char *relation, const char *variable, int v, const char *right)
{
	int	i, k, n = 0;
	real	r;
	const char	*cp = strchr(code, '=');

	if (code_file == NULL || cp == NULL)
		return;
	for (k = 0; k < 40 && n < 3; k++) {
		for (i = 0; i < n_names; i++)
			values[i] = is_sign(names[i]) ? 1 : (real) (double) sample(k % 2);
		r = evaluate(right);
		if (!isfinite(r) || !satisfied(relation, v, r))
			continue;		/* not a root here, the code may return NaN */
		if (n++ == 0)
			fprintf(code_file, "static void t%d(void) {\n", n_code);
		fprintf(code_file, " {");
		for (i = 0; i < n_names; i++)
			fprintf(code_file, " double %s = %.17g;", names[i], (double) values[i]);
		for (i = 0; i < n_names; i++)
			fprintf(code_file, " (void) %s;", names[i]);
		fprintf(code_file, "\n check(\"%s for %s\", %.17g, %s }\n", relation, variable, (double) r, cp + 1);
		fseek(code_file, -4, SEEK_CUR);		/* replace ";" with the end of the call */
		fprintf(code_file, "); }\n");
	}
	if (n) {
		fprintf(code_file, "}\n");
		n_code++;
	}
}

/*
 * Solve a relation for a variable and check the result.
 * "left" is the name on the left side if that is a single variable, otherwise NULL.
 */
static int
solve(const char *relation, const char *variable, const char *left)
{
	char		command[100];
	const char	*right;
	int		signs[MAX_NAMES], good[16], bad[16];
	int		n_signs = 0, hits, tries, i, j, k, v;
	real		root, wanted, size;

	matho_clear();
	snprintf(command, sizeof(command), "solve verifiable %s", variable);
	if (!run(1, relation, NULL, 0) || !run(0, command, solution, sizeof(solution)))
		return REFUSED;
	if (!run(0, "code c", code, sizeof(code)) || strlen(solution) >= sizeof(solution) - 1)
		return REFUSED;
	n_names = 0;
	v = name_index(variable);
	difference(relation, &size);			/* this makes the variables known */
	right = strstr(solution, " = ") + 3;
	evaluate(right);
	for (i = 0; i < n_names; i++) {
		if (is_sign(names[i]) && n_signs < 4)
			signs[n_signs++] = i;
	}
	memset(good, 0, sizeof(good));
	memset(bad, 0, sizeof(bad));
/* Every combination of signs has to give a root somewhere: */
	for (k = 0; k < N_POINTS; k++) {
		for (i = 0; i < n_names; i++)
			values[i] = sample(k);
		for (j = 0; j < 1 << n_signs; j++) {
			for (i = 0; i < n_signs; i++)
				values[signs[i]] = (j >> i & 1) ? 1 : -1;
			root = evaluate(right);
			if (!isfinite(root))
				continue;
			if (satisfied(relation, v, root))
				good[j]++;
			else
				bad[j]++;
		}
	}
	for (j = 0; j < 1 << n_signs; j++) {
		if (good[j] == 0 && bad[j] >= 4)
			return FALSE_ROOT;
	}
/* Any value of the variable has to be among the roots: */
	if (left && strcmp(left, variable) != 0) {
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
			for (j = 0; j < 1 << n_signs; j++) {
				for (i = 0; i < n_signs; i++)
					values[signs[i]] = (j >> i & 1) ? 1 : -1;
				values[v] = 0;
				root = evaluate(right);
				if (fabsl(root - wanted) <= 1e-6L * (1 + fabsl(wanted))) {
					hits++;
					break;
				}
			}
		}
		if (hits < tries)
			return MISSED_ROOT;
	}
	emit(relation, variable, v, right);
	return SOLVED;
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

enum { N_SCORES = 7 };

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
	{ "with missing root", -1 }
};

int
main(int argc, char **argv)
{
	int		score[N_SCORES], old[N_SCORES], s[N_SCORES];
	int		i, j, n, rv, complete, worse = 0, better = 0, found = 0, other = 0;
	char		relation[1000], expression[900], list[MAX_NAMES][32], line[500];
	const char	*version, *left;
	FILE		*fp;
	real		size;
	unsigned long	n_relation = 0;

	if (argc < 2 || !matho_init())
		return 2;
	if (argc > 2) {
		if ((code_file = fopen(argv[2], "w+")) == NULL)
			return 2;
		fprintf(code_file, "#include <stdio.h>\n#include <math.h>\nstatic int bad;\n"
		    "static void check(const char *what, double expected, double d) {\n"
		    " if (!(fabs(d - expected) <= 1e-6 * (1 + fabs(expected)))) {\n"
		    "  printf(\"FAIL: code: %%s: %%.17g instead of %%.17g\\n\", what, d, expected); bad++; } }\n");
	}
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
			if (argc > 3)
				printf("false root: %s for %s: %s\n", relation, line, solution);
			break;
		case MISSED_ROOT:
			score[6]++;
			if (argc > 3)
				printf("missing root: %s for %s: %s\n", relation, line, solution);
			break;
		}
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
			if (line[0] != '#' && sscanf(line, "%d %d %d %d %d %d %d", &s[0], &s[1], &s[2], &s[3], &s[4], &s[5], &s[6]) == N_SCORES) {
				memcpy(old, s, sizeof(old));
				found = 1;
			}
		}
		fclose(fp);
	}
	for (i = 0; i < N_SCORES; i++) {
		printf("score: %5d %s", score[i], score_info[i].name);
		if (found && score[i] != old[i]) {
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
	} else if (better || !found) {
		printf("ok: score is better than recorded, append this line to the score file:\n");
	} else {
		printf("ok: score is as recorded\n");
	}
	if (other || worse || better || !found) {
		printf("score line:");
		for (i = 0; i < N_SCORES; i++)
			printf(" %d", score[i]);
		printf(" %s\n", version);
	}
	matho_clear();
	free_mem();
	return other || worse;
}
