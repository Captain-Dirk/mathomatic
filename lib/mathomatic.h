/*
 * Include file for programs using the Mathomatic symbolic math library,
 * a solver for relations between real variables.
 *
 *	const char	*names[] = { "F", "S", "R", "T", NULL };
 *	matho_error	error;
 *	matho_relation	*relation = matho_relation_new("F = S*exp(R*T)", names, &error);
 *	const matho_expression	*root;
 *
 *	for (root = matho_solve(relation, 2, &error); root; root = matho_next(root))
 *		puts(matho_text(root));			// ln(F/S)/T
 *	matho_relation_free(relation);
 *
 * The library writes nothing to any file, installs no signal handlers,
 * and works the same in any locale.
 *
 * It has one symbolic math engine per process: functions with a matho_error argument,
 * matho_limit() and matho_cleanup() use it, so only one thread at a time may call one of these.
 * All others may be called at any time.
 *
 * This file is under the Zero-Clause BSD license, see COPYING.0BSD. The library is under the
 * GNU Lesser General Public License, as its symbolic math engine is the work of George Gesslein II.
 */

#ifndef MATHOMATIC_LIB_H
#define MATHOMATIC_LIB_H

#ifdef __cplusplus
extern "C" {
#endif

#ifndef EXPORT	/* already defined (as dllexport) by includes.h when compiling the library itself */
# if SHARED_LIB && defined _WIN32
#  define EXPORT __declspec(dllimport)
# else
#  define EXPORT
# endif
#endif

typedef enum matho_status {
	MATHO_OK = 0,
	MATHO_SYNTAX,			/* the text is not a relation, see the position */
	MATHO_UNKNOWN_VARIABLE,		/* the text has a variable that is not in the list, see the position */
	MATHO_ANY_VALUE,		/* the relation holds for any value of the variable */
	MATHO_NO_SOLUTION,		/* no value of the variable satisfies the relation */
	MATHO_UNSOLVED,			/* no formula found, find the root of matho_residual() numerically */
	MATHO_LIMIT,			/* the effort limit was exceeded, see matho_limit() */
	MATHO_ABORTED,			/* matho_abort() was called */
	MATHO_TOO_LARGE,		/* the expressions got too large */
	MATHO_NO_MEMORY,
	MATHO_BAD_ARGUMENT,		/* mistake in the calling program */
	MATHO_INTERNAL			/* bug in the library */
} matho_status;

typedef struct matho_error {		/* set by every call that has it as an argument, which may be NULL */
	matho_status	status;
	int		position;	/* where in the text the error is, starting with 0, or -1 */
	char		message[200];	/* in English, empty if there is no error */
} matho_error;

typedef enum matho_language {
	MATHO_C = 1,			/* or C++ */
	MATHO_JAVA,
	MATHO_PYTHON
} matho_language;

typedef struct matho_relation matho_relation;		/* a relation, and all expressions made from it */
typedef struct matho_expression matho_expression;	/* belongs to its relation, never freed separately */

/*
 * Read a relation like "O = L1 - 2*L2 + L3".
 *
 * Known are the operators + - * / ^ (or **), // (truncating division), % (modulus), ! and |x|,
 * the functions sqrt, cbrt, abs, exp, ln, sin, cos, tan, asin, acos, atan, sinh, cosh, tanh, asinh, acosh, atanh,
 * normcdf, norminv, normpdf, erf, erfc, lambertw, lambertwm1 and digamma, and the constants e and pi.
 * Angles are in radians. The hyperbolic functions except asinh() are converted to powers of e and logarithms.
 * normcdf(x) is the probability that a normally distributed number is below x, norminv() the inverse of that,
 * and normpdf() the density. This, erf() and erfc() are converted, for example erf(x) to 2*normcdf(x*2^(1/2))-1.
 * lambertw(x) is the w >= -1 with w*e^w = x, and lambertwm1(x) the w <= -1, which there is for x from -1/e to 0.
 * digamma(x) is the derivative of ln((x-1)!).
 *
 * "variables" is a NULL terminated list with the names of all variables that may be used.
 * They have the numbers 0, 1, ... everywhere in this interface. Upper and lower case differ.
 * Without a list, all names in the text are variables, numbered in the order they appear.
 * There may be up to 1000 in a relation, and about 100 parentheses inside each other.
 *
 * Returns NULL if there is an error. Free the relation with matho_relation_free().
 */
EXPORT matho_relation *matho_relation_new(const char *text, const char *const *variables, matho_error *error);
EXPORT void matho_relation_free(matho_relation *relation);

EXPORT int matho_variable_count(const matho_relation *relation);
EXPORT const char *matho_variable_name(const matho_relation *relation, int variable);	/* NULL if out of range */
EXPORT int matho_variable_used(const matho_relation *relation, int variable);		/* true if it is in the relation */

/*
 * Tell that a variable is always positive, like a price or a volatility, or with 0 that it may have any sign,
 * which is how it starts. This applies to what is made from the relation afterwards.
 *
 * Then a solution for the variable that is never positive is no root, and one that is not always positive
 * is conditional. Roots are simpler where this is what they depend on: the root of X^2 is X then, ln(X^2)
 * is 2*ln(X), and a relation with ln(A*X) and ln(X/B) can be solved for X. They are only right for positive
 * values of the variable. What is in a logarithm of the relation is known to be positive without this.
 */
EXPORT void matho_positive(matho_relation *relation, int variable, int positive);

/*
 * Solve the relation for a variable. The result is the first root, get others with matho_next().
 *
 * There are only real roots, which were checked at many points with rounding errors in mind.
 * A root is conditional, if it does not satisfy the relation for some values of the other variables,
 * like X = Y^2 for Y = sqrt(X) with negative Y. Then the caller has to check the residual.
 * This includes the roots of a cubic with variables in its coefficients: for some values, they are not real
 * or not accurate, which is where a root is close to another one or much smaller than the coefficients.
 * The first root is the one that is right most often if all variables are positive.
 * If the variable is in an angle, only the roots within one period are returned, like asin(Y) and pi - asin(Y).
 *
 * Returns NULL if there are no roots, the status is the reason.
 */
EXPORT const matho_expression *matho_solve(matho_relation *relation, int variable, matho_error *error);
EXPORT const matho_expression *matho_next(const matho_expression *root);		/* NULL if there are no more */
EXPORT int matho_conditional(const matho_expression *root);

/*
 * True for a root that is right but loses digits for some values, like those of a cubic with variables in its
 * coefficients. Such a root is conditional too. To get all digits, take it as the start of matho_root().
 */
EXPORT int matho_inexact(const matho_expression *root);

/*
 * Solve n relations with the same list of variables for n of these, which works where one relation after the
 * other can be solved for a variable that is then replaced in the remaining ones. There may be up to 16.
 * roots[i] gets the root for variables[i], with none of the variables that were solved for in it.
 * It belongs to the first relation.
 *
 * Where a relation has several roots, only the first one is used. Then all roots are conditional,
 * and so they are if one of those used is.
 *
 * Returns false if the relations cannot be solved this way, and the status MATHO_UNSOLVED.
 */
EXPORT int matho_solve_system(matho_relation *const *relations, const int *variables, int n,
    const matho_expression **roots, matho_error *error);

/*
 * Replace a variable of a relation with an expression, like a root of another relation with the same list
 * of variables. This is one step of the above, for programs that choose the roots themselves.
 *
 * Returns a new relation, NULL if there is an error. Free it with matho_relation_free().
 */
EXPORT matho_relation *matho_substitute(const matho_relation *relation, int variable,
    const matho_expression *expression, matho_error *error);

/*
 * The left minus the right side of the relation, which is 0 if the relation is satisfied.
 * Together with its derivative, this is what Newton's method needs, if there is no formula.
 */
EXPORT const matho_expression *matho_residual(matho_relation *relation, matho_error *error);

/* The derivative of any expression with respect to a variable. */
EXPORT const matho_expression *matho_derivative(const matho_expression *expression, int variable, matho_error *error);

/*
 * The derivative of a variable of the relation with respect to another one, from the relation as it is:
 * with f for its residual, this is -(df/d"by")/(df/d"variable"). It needs no formula for the variable,
 * the variable itself is in this expression. So "values" must have its value when this is calculated.
 * This is usually shorter than the derivative of a root. "by" has to be another variable.
 */
EXPORT const matho_expression *matho_implicit(matho_relation *relation, int variable, int by, matho_error *error);

/* The expression as text that matho_relation_new() understands. */
EXPORT const char *matho_text(const matho_expression *expression);

/*
 * The expression in a programming language.
 * "names" is what to call the variables there, like { "X[0]", "X[1]" }, or NULL for their own names.
 * The string is valid until the next call of this function for the same expression.
 *
 * C needs math.h, and Python "import math". Java has no function for factorials and the normal distribution,
 * so these are an error there, and lambertw(), lambertwm1() and digamma() are an error in Java and Python.
 * math.h does not have them either, and no norminv(): get these functions from matho_function_code().
 * For norminv(), Python needs "import statistics".
 * Where the result is not real, it is NaN in C and Java, but may be a complex number or an exception in Python.
 */
EXPORT const char *matho_code(const matho_expression *expression, matho_language language,
    const char *const *names, matho_error *error);

/*
 * The C source of a function that the code may use and math.h does not have: "norminv", "lambertw", "lambertwm1"
 * or "digamma". It is a static function of one line, which needs math.h and has to come before the code.
 * These are the same functions that matho_value() uses. Returns NULL for any other name.
 *
 * "newton" is the source of what matho_root() does:
 *	double newton(double (*function)(const double *, void *), double (*slope)(const double *, void *),
 *	    void *context, double *x, int k)
 * finds the x[k] for which the function is 0, starting at the given x[k], and returns it, or NaN if there is none.
 * The function and its derivative by x[k] get x and the context. For a relation without a formula, these calculate
 * the code of matho_residual() and of its matho_derivative().
 */
EXPORT const char *matho_function_code(const char *name);

/* The names that matho_function_code() knows, one after the other for the numbers from 0 on, then NULL. */
EXPORT const char *matho_function_name(int index);

/*
 * Calculate the expression, "values" are those of all variables of the relation. The same as the code does in C.
 * The result is NaN if it is not real, and also for negative numbers to the power of 2/5 and the like,
 * because these are usually the inverse of an even root. Only cube roots are calculated to any power.
 */
EXPORT double matho_value(const matho_expression *expression, const double *values);

/*
 * Find the value of a variable for which the relation holds by Newton's method, if there is no formula:
 * "residual" is that of the relation, and "slope" its derivative with respect to the variable.
 * "values" are those of all variables. The search starts at values[variable], and the root is stored there.
 * A step that does not get closer is halved, so this finds a root that the residual falls to from the start,
 * which is not always the nearest one.
 *
 * Returns the root. If none is found, it is NaN and values[variable] is as it was.
 * The same in C is matho_function_code("newton"), see there.
 */
EXPORT double matho_root(const matho_expression *residual, const matho_expression *slope, int variable, double *values);

/*
 * Set how much work a single call may do, and return the previous limit. 0 is no limit.
 *
 * The unit is one expression element going through one simplification step,
 * a million of them take less than a second, often much less. The default is 40 million.
 * As this is not measured in time, the same input always has the same outcome.
 */
EXPORT unsigned long matho_limit(unsigned long limit);

/* Make the call in progress in another thread, or interrupted by a signal, return soon. */
EXPORT void matho_abort(void);

/* The version and source git hash if known, like "18.0.0 430b037". Use it in keys of cached results. */
EXPORT const char *matho_version(void);

/* Free the memory of the engine, it is allocated again when needed. Relations are not affected. */
EXPORT void matho_cleanup(void);

#ifdef __cplusplus
}
#endif

#endif/*ndef MATHOMATIC_LIB_H*/
