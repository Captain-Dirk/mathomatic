/*
 * Regression test of the Mathomatic symbolic math library.
 *
 * Checks what a program embedding the library relies on: exact results,
 * no silently misread input, no wrong roots, an undamaged equation after
 * a failure, a limit on the effort, and no side effects on the process.
 *
 * Usage: lib_test, exits 0 if all checks pass.
 * See lib_test.sh, which compiles and runs this.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <locale.h>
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

/* Run one library call and copy its output or error message to result[]. */
static int
run(int parse, const char *input)
{
	char	buf[1000];
	char	*output = NULL;
	int	rv;

	snprintf(buf, sizeof(buf), "%s", input);
	rv = parse ? matho_parse(buf, &output) : matho_process(buf, &output);
	snprintf(result, sizeof(result), "%s", output ? output : "");
	if (rv && output)
		free(output);
	return rv;
}

static int
parse(const char *input)
{
	matho_clear();
	return run(1, input);
}

/* Parse a relation, run up to two commands, and compare the last output. */
static void
expect(const char *relation, const char *command1, const char *command2, const char *expected)
{
	char	name[500];
	int	ok;

	snprintf(name, sizeof(name), "%s; %s; %s", relation, command1 ? command1 : "-", command2 ? command2 : "-");
	ok = parse(relation);
	if (ok && command1)
		ok = run(0, command1);
	if (ok && command2)
		ok = run(0, command2);
	check(name, ok && strcmp(result, expected) == 0);
}

static void
reject(const char *relation)
{
	check(relation, !parse(relation) && result[0]);
}

static void
host_handler(int sig)
{
	(void) sig;
}

int
main(void)
{
	static const char	*hang = "Y=(((B*365)*(S)^0.5)/((B-S)*(D/365)))";
	const char		*comma_locales[] = { "de_DE.UTF-8", "de_DE.utf8", "fr_FR.UTF-8", "de_DE", NULL };
	int			i;

	signal(SIGFPE, host_handler);
	if (!matho_init())
		return 2;
	check("signal handler of the program is kept", signal(SIGFPE, SIG_DFL) == host_handler);

	/* input that used to be misread */
	reject("P=1 234.50+A");
	reject("P=A*1.2.3");
	reject("P=A;B=C");
	reject("P=A\nB=C");
	reject("P=A*(+inflation)");
	expect("P=2A (B) 3\n", NULL, NULL, "P = 6*A*B");
	expect("P=3 -4;", NULL, NULL, "P = -1");

	/* exact numbers */
	expect("P=100000000000003-100000000000000", NULL, NULL, "P = 3");
	expect("P=0.1234567890123456*A", NULL, NULL, "P = 0.1234567890123456*A");
	expect("P=0.1234567890123456*A", "code c", NULL, "P = (0.1234567890123456*A);");
	expect("P=0.7*A", "code c", NULL, "P = (7.0*A/10.0);");

	/* roots */
	expect("P=(A^2-B^2)/(A-B)", "solve verifiable A", NULL, "A = P - B");
	expect("Y=((365*(D-A))^2-4)/(365*(D-A)-2)", "solve verifiable D", NULL, "D = A + (Y/365) - (2/365)");
	check("a root that is only valid for Y < 2*S is kept", parse("Y=((A/2+D^2)^2-S^2)/(A/2+D^2-S)")
	    && run(0, "solve verifiable D") && strstr(result, "*sign)") && strstr(result, "sign0"));
	check("two signs that are always opposite are tied together", parse("Y=((B^2-C^2)/(B-C))^2*C")
	    && run(0, "solve verifiable B") && strstr(result, "sign") && !strstr(result, "sign0"));
	check("both valid roots are kept despite cancellation", parse("Y=(A+D-365*365)*(D+B)*(S-365)")
	    && run(0, "solve verifiable D") && strstr(result, "sign"));
	expect("Y=(X-5)^2", "solve verifiable X", NULL, "X = ((Y^(1/2))*sign) + 5");
	expect("X^4=A*X", "solve verifiable X", NULL, "X = A^(1/3)");
	check("removed root is reported", matho_warning() != NULL);

	/* signs of roots */
	expect("Y=(A-B)/(B-A)^.5", "simplify", NULL, "Y = -1*((B - A)^(1/2))");
	expect("Y=(-((-X)^3))^1.5", "simplify", NULL, "Y = X^(9/2)");

	/* an integer to factor, which fails if a compiler multiplies with the reciprocal instead of dividing */
	expect("Y=443^(1/2)*X", "simplify", NULL, "Y = (443^(1/2))*X");
	expect("Y=(7*443^2)^(1/2)*X", "simplify", NULL, "Y = 443*(7^(1/2))*X");

	/* code */
	check("ten factorials in C", parse("P=A!+B!+C!+D!+F!+G!+H!+J!+K!+M!") && run(0, "code c")
	    && !strstr(result, "factorial") && strstr(result, "tgamma(M + 1.0)"));
	expect("P=A!", "code python", NULL, "P = math.gamma(A + 1.0)");
	expect("P=A^(2/3)", "code python", NULL, "P = (abs(A)**(2.0/3.0))");

	/* a failure leaves the equation as it was, whatever the reason */
	check("unsolvable", parse("A*X^2=B*X^7+X*C") && !run(0, "solve verifiable X"));
	check("equation kept when unsolvable", run(0, "list") && strcmp(result, "A*X^2 = (B*X^7) + (X*C)") == 0);
	check("unverifiable", parse("P=M+K*(Q/V)^.5") && !run(0, "solve verifiable Q"));
	check("equation kept when unverifiable", run(0, "list") && strcmp(result, "P = M + (K*((Q/V)^(1/2)))") == 0);

	/* effort limit */
	matho_limit(500000);
	check("effort limit", parse(hang) && !run(0, "solve verifiable S") && strcmp(result, "Effort limit exceeded.") == 0);
	check("equation kept at effort limit", run(0, "list") && strncmp(result, "Y = ", 4) == 0);
	check("previous effort limit", matho_limit(0) == 500000);
	matho_limit(1000000);
	check("effort limit while factoring", parse("P=(1+A)*(1+B)*(1+C)*(1+D)*(1+F)*(1+G)*(1+H)*(1+J)*(1+K)*(1+M)*(1+N)*(1+Q)")
	    && !run(0, "solve verifiable A") && strcmp(result, "Effort limit exceeded.") == 0);
	matho_limit(0);
	matho_abort();
	expect("P=A+B", "solve verifiable A", NULL, "A = P - B");

	/* the locale of the program doesn't matter */
	for (i = 0; comma_locales[i] && setlocale(LC_ALL, comma_locales[i]) == NULL; i++)
		;
	if (comma_locales[i]) {
		expect("P=2.5*A+1.25e-3", "code c", NULL, "P = ((5.0*A/2.0) + (1.0/800.0));");
		expect("P=0.1234567890123456*A", "code c", NULL, "P = (0.1234567890123456*A);");
		reject("P=A*2,5");
	} else {
		printf("skipped: no locale with a decimal comma installed\n");
	}

	matho_clear();
	free_mem();
	if (failures)
		printf("%d library tests FAILED.\n", failures);
	else
		printf("All library tests passed.\n");
	return failures != 0;
}
