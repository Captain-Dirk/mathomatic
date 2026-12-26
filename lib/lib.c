/*
 * Interface of the Mathomatic symbolic math library, see mathomatic.h.
 *
 * This file was written for version 18 and is under the Zero-Clause BSD license, see COPYING.0BSD.
 * The symbolic math engine that it calls is the work of George Gesslein II, Copyright (C) 1987-2012,
 * under the GNU Lesser General Public License, see license.h: so is a library made of both.
 *
 * Every call that needs the symbolic math engine starts it from scratch and
 * leaves nothing behind there. What is kept is stored with the relation.
 */

#include "../includes.h"
#include "mathomatic.h"

#define	MAX_NESTING	200	/* maximum depth of parentheses, many functions of the engine are recursive */

struct matho_expression {
	matho_relation		*relation;
	matho_expression	*next;		/* next root */
	matho_expression	*older;		/* next in the list of all expressions of the relation */
	int			conditional;
	int			inexact;
	token_type		*tokens;	/* as the engine left it, for further calculations */
	int			n_tokens;
	token_type		*shown;		/* the same with fractions, this is what the user gets in any form */
	int			n_shown;
	char			*text;
	char			*code;		/* result of the last call of matho_code() */
	struct step		*steps;		/* how to calculate it, see compile() */
	int			n_steps;	/* 0 if value_of() has to do it */
};

struct matho_relation {
	int			n_names;
	char			**names;	/* variable i is the Mathomatic variable VAR_OFFSET + i */
	char			*positive;	/* true for those that are, see matho_positive() */
	token_type		*left, *right;
	int			n_left, n_right;
	matho_expression	*newest;	/* list of all expressions made from this */
};

static void	compile_expression(matho_expression *e);

static int		engine_ready;		/* true if the memory of the engine is allocated */
static volatile int	abort_requested;
static matho_status	failure;		/* reason for the longjmp() of fail() */
static char		failure_message[sizeof(((matho_error *) 0)->message)];

/*
 * Leave the current task with an error.
 */
static void NORETURN
fail (matho_status status, const char *message)
{
	failure = status;
	error(message);
	longjmp(jmp_save, 2);
}

/*
 * Same as fail(), with a name in the message.
 */
static void NORETURN
fail_name (matho_status status, const char *message, const char *name, int len)
{
	snprintf(failure_message, sizeof(failure_message), "%s \"%.*s\".", message, len, name);
	fail(status, failure_message);
}

static void
set_error (matho_error *result, matho_status status, int position, const char *message)
{
	if (result) {
		result->status = status;
		result->position = position;
		snprintf(result->message, sizeof(result->message), "%s", message);
	}
}

/*
 * Run a task that needs the engine. This is the only place where errors arrive.
 *
 * Return true if successful.
 */
static int
run (void (*task)(void *), void *argument, matho_error *result)
{
	int		code;
	matho_status	status = MATHO_OK;
	const char	*message = "";

	error_str = NULL;
	warning_str = NULL;
	error_position = -1;
	input_column = 0;
	fixed_variables = false;
	exact_names = false;
	failure = MATHO_OK;
	work_done = 0;
	abort_requested = false;
	abort_flag = false;
	if (!engine_ready) {
		init_gvars();
		if (!init_mem()) {
			free_mem();
			set_error(result, MATHO_NO_MEMORY, -1, "Out of memory.");
			return false;
		}
		engine_ready = true;
	}
	clear_all();
	if ((code = setjmp(jmp_save)) == 0) {
		(*task)(argument);
	} else {
		message = error_str ? error_str : "Unknown error.";
		switch (code) {
		case 2:
			status = failure ? failure : MATHO_UNSOLVED;
			break;
		case 15:
			status = MATHO_NO_MEMORY;
			message = "Out of memory.";
			break;
		case 3:
		case 14:
			status = MATHO_TOO_LARGE;
			message = "The expressions got too large.";
			break;
		default:
			status = MATHO_INTERNAL;
			if (abort_requested) {
				status = MATHO_ABORTED;
				message = "Aborted.";
			} else if (work_limit && work_done > work_limit) {
				status = MATHO_LIMIT;
				message = "Effort limit exceeded.";
			}
			break;
		}
	}
	set_error(result, status, status ? error_position : -1, message);
	clear_all();
	return status == MATHO_OK;
}

static void *
allocate (size_t size)
{
	void	*p = calloc(1, size);

	if (p == NULL)
		fail(MATHO_NO_MEMORY, "Out of memory.");
	return p;
}

static char *
copy_string (const char *s, int len)
{
	char	*copy = (char *) allocate(len + 1);

	memcpy(copy, s, len);
	return copy;
}

/*
 * Make the names of the variables known to the engine.
 */
static void
load_names (const char *const *names, int n)
{
	int	i;

	if (n >= MAX_VAR_NAMES - 1)
		fail(MATHO_TOO_LARGE, "Too many variables.");
	for (i = 0; i < n; i++) {
		if (names[i] == NULL)
			fail(MATHO_BAD_ARGUMENT, "Variable name missing.");
		var_names[i] = copy_string(names[i], strlen(names[i]));
	}
}

/*
 * Copy an expression to a side of an equation space.
 */
static void
load_side (token_type *side, int *np, const token_type *tokens, int n)
{
	if (n > n_tokens)
		error_huge();
	blt(side, tokens, n * sizeof(token_type));
	*np = n;
}

/*
 * Keep an expression with the relation.
 */
static matho_expression *
new_expression (matho_relation *relation, const token_type *tokens, int n)
{
	matho_expression	*e;
	int			i, en, len;

	e = (matho_expression *) allocate(sizeof(*e));
	e->relation = relation;
	e->older = relation->newest;
	relation->newest = e;
	e->tokens = (token_type *) allocate(n * sizeof(token_type));
	memcpy(e->tokens, tokens, n * sizeof(token_type));
/* No negative zero, which is -0.0 in code. Assigning 0.0 is removed by a compiler that is told to ignore the sign of zero. */
	for (i = 0; i < n; i += 2) {
		if (e->tokens[i].kind == CONSTANT && e->tokens[i].token.constant == 0.0)
			memset(&e->tokens[i].token.constant, 0, sizeof(e->tokens[i].token.constant));
	}
	e->n_tokens = n;
	en = next_espace();
	load_side(lhs[en], &n_lhs[en], e->tokens, n);
	fractions_and_group(lhs[en], &n_lhs[en]);
	e->shown = (token_type *) allocate(n_lhs[en] * sizeof(token_type));
	memcpy(e->shown, lhs[en], n_lhs[en] * sizeof(token_type));
	e->n_shown = n_lhs[en];
	len = list_string(lhs[en], n_lhs[en], NULL, false);
	e->text = (char *) allocate(len + 1);
	list_string(lhs[en], n_lhs[en], e->text, false);
	n_lhs[en] = 0;
	compile_expression(e);
	return e;
}

/* ---------------- reading relations ---------------- */

typedef struct {
	char			*text;		/* copy that can be modified */
	const char *const	*variables;
	matho_relation		*relation;
} parse_arguments;

static int
valid_name (const char *name)
{
	int	i;

	for (i = 0; name[i]; i++) {
		if (!isvarchar((unsigned char) name[i]) && (i == 0 || !isdigit((unsigned char) name[i])))
			return false;
	}
	return i > 0 && i <= MAX_VAR_LEN;
}

static void NORETURN
syntax_error (int position, const char *message)
{
	error_position = position;
	fail(MATHO_SYNTAX, message);
}

/*
 * Parse one side of a relation. Return the position after it.
 */
static char *
parse_side (parse_arguments *a, token_type *side, int *np, char *cp)
{
	char	*start = cp;
	int	len;

	cp = parse_expr(side, np, cp, true);
	if (cp == NULL) {
		if (error_position >= 0 && error_str && strcmp(error_str, "Unknown variable.") == 0) {
			start = &a->text[error_position];
			for (len = 0; isvarchar((unsigned char) start[len]) || isdigit((unsigned char) start[len]); len++)
				;
			fail_name(MATHO_UNKNOWN_VARIABLE, "Unknown variable", start, len);
		}
		fail(MATHO_SYNTAX, error_str ? error_str : "Syntax error.");
	}
	if (*np <= 0) {
		while (isspace((unsigned char) *start))
			start++;
		syntax_error(start - a->text, "Expression expected.");
	}
	organize(side, np);
	for (len = 0; len < *np; len++) {
		if (side[len].level > MAX_NESTING)
			fail(MATHO_TOO_LARGE, "Too many nested parentheses.");
	}
	return cp;
}

/*
 * Make an equation space the relation, with these variables.
 */
static void
store_relation (matho_relation *r, char **names, const char *positive, int n, int en)
{
	int	i;

	r->names = (char **) allocate((n + 1) * sizeof(char *));
	r->positive = (char *) allocate(n + 1);
	for (i = 0; i < n; i++) {
		r->names[i] = copy_string(names[i], strlen(names[i]));
		r->positive[i] = (positive && positive[i]);
		r->n_names++;
	}
	r->left = (token_type *) allocate(n_lhs[en] * sizeof(token_type));
	memcpy(r->left, lhs[en], n_lhs[en] * sizeof(token_type));
	r->n_left = n_lhs[en];
	r->right = (token_type *) allocate(n_rhs[en] * sizeof(token_type));
	memcpy(r->right, rhs[en], n_rhs[en] * sizeof(token_type));
	r->n_right = n_rhs[en];
}

static void
parse_task (void *argument)
{
	parse_arguments	*a = (parse_arguments *) argument;
	int		j, n, en;
	char		*cp;

	if (a->variables) {
		for (n = 0; a->variables[n]; n++) {
			if (!valid_name(a->variables[n]))
				fail_name(MATHO_BAD_ARGUMENT, "Not a valid variable name:", a->variables[n], strlen(a->variables[n]));
			for (j = 0; j < n; j++) {
				if (strcmp(a->variables[j], a->variables[n]) == 0)
					fail_name(MATHO_BAD_ARGUMENT, "Variable is twice in the list:", a->variables[n], strlen(a->variables[n]));
			}
		}
		load_names(a->variables, n);
		fixed_variables = true;
	}
	en = next_espace();
	cp = parse_side(a, lhs[en], &n_lhs[en], a->text);
	if (cp[-1] != '=')
		syntax_error(cp - a->text, "\"=\" expected.");
	cp = parse_side(a, rhs[en], &n_rhs[en], cp);
	if (cp[-1] == '=')
		syntax_error(cp - 1 - a->text, "Only one \"=\" is allowed.");
	cp += strspn(cp, "; \t\f\r\n");
	if (*cp)
		syntax_error(cp - a->text, "Only one relation is allowed.");
	for (n = 0; var_names[n]; n++)
		;
	store_relation(a->relation, var_names, NULL, n, en);
}

EXPORT matho_relation *
matho_relation_new (const char *text, const char *const *variables, matho_error *error)
{
	parse_arguments	a;
	int		ok;

	if (text == NULL) {
		set_error(error, MATHO_BAD_ARGUMENT, -1, "Text missing.");
		return NULL;
	}
	a.variables = variables;
	a.relation = (matho_relation *) calloc(1, sizeof(*a.relation));
	a.text = (char *) malloc(strlen(text) + 1);
	if (a.relation == NULL || a.text == NULL) {
		free(a.relation);
		free(a.text);
		set_error(error, MATHO_NO_MEMORY, -1, "Out of memory.");
		return NULL;
	}
	strcpy(a.text, text);
	ok = run(parse_task, &a, error);
	free(a.text);
	if (!ok) {
		matho_relation_free(a.relation);
		return NULL;
	}
	return a.relation;
}

EXPORT void
matho_relation_free (matho_relation *relation)
{
	matho_expression	*e;
	int			i;

	if (relation == NULL)
		return;
	while ((e = relation->newest)) {
		relation->newest = e->older;
		free(e->tokens);
		free(e->shown);
		free(e->text);
		free(e->code);
		free(e->steps);
		free(e);
	}
	for (i = 0; i < relation->n_names; i++)
		free(relation->names[i]);
	free(relation->names);
	free(relation->positive);
	free(relation->left);
	free(relation->right);
	free(relation);
}

EXPORT int
matho_variable_count (const matho_relation *relation)
{
	return relation ? relation->n_names : 0;
}

EXPORT const char *
matho_variable_name (const matho_relation *relation, int variable)
{
	if (variable < 0 || variable >= matho_variable_count(relation))
		return NULL;
	return relation->names[variable];
}

EXPORT void
matho_positive (matho_relation *relation, int variable, int positive)
{
	if (variable >= 0 && variable < matho_variable_count(relation))
		relation->positive[variable] = (positive != 0);
}

EXPORT int
matho_variable_used (const matho_relation *relation, int variable)
{
	if (variable < 0 || variable >= matho_variable_count(relation))
		return false;
	return found_var(relation->left, relation->n_left, VAR_OFFSET + variable)
	    || found_var(relation->right, relation->n_right, VAR_OFFSET + variable);
}

/* ---------------- making expressions ---------------- */

typedef struct {
	matho_relation		*relation;
	const matho_expression	*expression;	/* the operand, if any */
	int			variable;
	int			by;		/* the variable to differentiate by */
	matho_relation		*made;		/* a new relation */
	matho_language		language;
	const char *const	*names;
	matho_expression	*result;
} task_arguments;

/*
 * Make the variables of a relation known to the engine, and which of them are positive.
 */
static void
load_variables (const matho_relation *relation)
{
	int	i;

	load_names((const char *const *) relation->names, relation->n_names);
	for (i = 0; i < relation->n_names; i++)
		set_positive_var(VAR_OFFSET + i, relation->positive[i]);
}

/*
 * Copy the relation to a new equation space and return its number.
 */
static int
load_relation (const matho_relation *relation)
{
	int	en;

	load_variables(relation);
	en = next_espace();
	load_side(lhs[en], &n_lhs[en], relation->left, relation->n_left);
	load_side(rhs[en], &n_rhs[en], relation->right, relation->n_right);
	return en;
}

static void
solve_task (void *argument)
{
	task_arguments		*a = (task_arguments *) argument;
	root_type		roots[MAX_ROOTS];
	int			i, n;
	matho_expression	*e, *last = NULL;

	if (!matho_variable_used(a->relation, a->variable))
		fail(MATHO_BAD_ARGUMENT, "The variable is not in the relation.");
	n = find_roots(load_relation(a->relation), VAR_OFFSET + a->variable, roots);
	switch (n) {
	case ROOTS_ANY:
		fail(MATHO_ANY_VALUE, "The relation holds for any value of the variable.");
	case ROOTS_NONE:
		fail(MATHO_NO_SOLUTION, "There is no solution for the variable.");
	case ROOTS_FALSE:
		fail(MATHO_UNSOLVED, "The solutions found are not real or do not satisfy the relation.");
	case ROOTS_UNSOLVED:
		fail(MATHO_UNSOLVED, "Unable to solve for the variable.");
	}
	for (i = 0; i < n; i++) {
		e = new_expression(a->relation, rhs[roots[i].en], n_rhs[roots[i].en]);
		e->conditional = roots[i].conditional;
		e->inexact = roots[i].inexact;
		if (last)
			last->next = e;
		else
			a->result = e;
		last = e;
	}
}

EXPORT const matho_expression *
matho_solve (matho_relation *relation, int variable, matho_error *error)
{
	task_arguments	a;

	memset(&a, 0, sizeof(a));
	a.relation = relation;
	a.variable = variable;
	return run(solve_task, &a, error) ? a.result : NULL;
}

EXPORT const matho_expression *
matho_next (const matho_expression *root)
{
	return root ? root->next : NULL;
}

EXPORT int
matho_conditional (const matho_expression *root)
{
	return root ? root->conditional : false;
}

EXPORT int
matho_inexact (const matho_expression *root)
{
	return root ? root->inexact : false;
}

/*
 * Make the left side of an equation space the difference of both sides.
 */
static void
make_residual (int en)
{
	int	i;

	for (i = 0; i < n_lhs[en]; i++)
		lhs[en][i].level++;
	put_operator(lhs[en], &n_lhs[en], MINUS, 1);
	put_expression(lhs[en], &n_lhs[en], rhs[en], n_rhs[en], 2);
}

static void
residual_task (void *argument)
{
	task_arguments	*a = (task_arguments *) argument;
	int		en;

	if (a->relation == NULL)
		fail(MATHO_BAD_ARGUMENT, "Relation missing.");
	en = load_relation(a->relation);
	make_residual(en);
	organize(lhs[en], &n_lhs[en]);
	a->result = new_expression(a->relation, lhs[en], n_lhs[en]);
}

EXPORT const matho_expression *
matho_residual (matho_relation *relation, matho_error *error)
{
	task_arguments	a;

	memset(&a, 0, sizeof(a));
	a.relation = relation;
	return run(residual_task, &a, error) ? a.result : NULL;
}

/*
 * Simplify the left side of an equation space, with the usual checks: by solving for a variable
 * that is put on the right side. The variables of the relation have to be loaded.
 *
 * Return it as an expression of the relation. "message" is the error if it is infinite.
 */
static matho_expression *
simplified (matho_relation *relation, int en, const char *message)
{
	root_type	roots[MAX_ROOTS];
	long		result = VAR_OFFSET + relation->n_names;

	var_names[relation->n_names] = copy_string("result", 6);
	n_rhs[en] = 0;
	put_variable(rhs[en], &n_rhs[en], result, 1);
	if (find_roots(en, result, roots) == 1)
		return new_expression(relation, rhs[roots[0].en], n_rhs[roots[0].en]);
	if (exp_contains_nan(lhs[en], n_lhs[en]) || exp_contains_infinity(lhs[en], n_lhs[en]))
		fail(MATHO_UNSOLVED, message);
	return new_expression(relation, lhs[en], n_lhs[en]);
}

/*
 * The same for a derivative, which has to be real.
 */
static matho_expression *
simplified_derivative (matho_relation *relation, int en)
{
	simp_trivial(lhs[en], &n_lhs[en]);
	if (found_var(lhs[en], n_lhs[en], IMAGINARY))
		fail(MATHO_UNSOLVED, "The derivative is not real.");
	return simplified(relation, en, "The derivative is infinite.");
}

static void
derivative_task (void *argument)
{
	task_arguments	*a = (task_arguments *) argument;
	int		en;

	if (a->expression == NULL)
		fail(MATHO_BAD_ARGUMENT, "Expression missing.");
	a->relation = a->expression->relation;
	if (a->variable < 0 || a->variable >= a->relation->n_names)
		fail(MATHO_BAD_ARGUMENT, "There is no such variable.");
	load_variables(a->relation);
	en = next_espace();
	load_side(lhs[en], &n_lhs[en], a->expression->tokens, a->expression->n_tokens);
	if (!differentiate(lhs[en], &n_lhs[en], VAR_OFFSET + a->variable))
		fail(MATHO_UNSOLVED, "Unable to differentiate this.");
	a->result = simplified_derivative(a->relation, en);
}

EXPORT const matho_expression *
matho_derivative (const matho_expression *expression, int variable, matho_error *error)
{
	task_arguments	a;

	memset(&a, 0, sizeof(a));
	a.expression = expression;
	a.variable = variable;
	return run(derivative_task, &a, error) ? a.result : NULL;
}

/*
 * The derivative of the variable by another one, from the relation as it is: with f for the difference of its sides,
 * this is -(df/dy)/(df/dx).
 */
static void
implicit_task (void *argument)
{
	task_arguments	*a = (task_arguments *) argument;
	int		i, en;

	if (a->relation == NULL)
		fail(MATHO_BAD_ARGUMENT, "Relation missing.");
	if (a->variable < 0 || a->variable >= a->relation->n_names || a->by < 0 || a->by >= a->relation->n_names)
		fail(MATHO_BAD_ARGUMENT, "There is no such variable.");
	if (a->by == a->variable)
		fail(MATHO_BAD_ARGUMENT, "This is the derivative of a variable with respect to itself.");
	if (!matho_variable_used(a->relation, a->variable))
		fail(MATHO_BAD_ARGUMENT, "The variable is not in the relation.");
	en = load_relation(a->relation);
	make_residual(en);
	blt(rhs[en], lhs[en], n_lhs[en] * sizeof(token_type));
	n_rhs[en] = n_lhs[en];
	if (!differentiate(lhs[en], &n_lhs[en], VAR_OFFSET + a->by) || !differentiate(rhs[en], &n_rhs[en], VAR_OFFSET + a->variable))
		fail(MATHO_UNSOLVED, "Unable to differentiate this.");
	for (i = 0; i < n_lhs[en]; i++)
		lhs[en][i].level += 2;
	put_operation(lhs[en], &n_lhs[en], TIMES, -1.0, 2);
	put_operator(lhs[en], &n_lhs[en], DIVIDE, 1);
	put_expression(lhs[en], &n_lhs[en], rhs[en], n_rhs[en], 2);
	a->result = simplified_derivative(a->relation, en);
}

EXPORT const matho_expression *
matho_implicit (matho_relation *relation, int variable, int by, matho_error *error)
{
	task_arguments	a;

	memset(&a, 0, sizeof(a));
	a.relation = relation;
	a.variable = variable;
	a.by = by;
	return run(implicit_task, &a, error) ? a.result : NULL;
}

/* ---------------- several relations ---------------- */

#define	MAX_SYSTEM	16	/* maximum number of relations that are solved together */

typedef struct {
	matho_relation		*relation;	/* what the new expression is made for */
	const matho_expression	*expression;
	int			n;
	int			variables[MAX_SYSTEM];
	const matho_expression	*replacements[MAX_SYSTEM];
	matho_expression	*result;
} replace_arguments;

static int
same_variables (const matho_relation *a, const matho_relation *b)
{
	int	i;

	if (a == NULL || b == NULL || a->n_names != b->n_names)
		return false;
	for (i = 0; i < a->n_names; i++) {
		if (strcmp(a->names[i], b->names[i]) != 0)
			return false;
	}
	return true;
}

/*
 * Replace a variable with an expression, which must be of a relation with the same variables as "relation".
 */
static void
replace_variable (const matho_relation *relation, token_type *side, int *np, int variable, const matho_expression *expression)
{
	if (expression == NULL || !same_variables(expression->relation, relation))
		fail(MATHO_BAD_ARGUMENT, "The expression is not of a relation with the same variables.");
	if (variable < 0 || variable >= relation->n_names)
		fail(MATHO_BAD_ARGUMENT, "There is no such variable.");
	subst_var_with_exp(side, np, expression->tokens, expression->n_tokens, VAR_OFFSET + variable);
	organize(side, np);
}

/*
 * Make a new relation of one, with a variable replaced.
 */
static void
substitute_task (void *argument)
{
	task_arguments	*a = (task_arguments *) argument;
	int		en;

	if (a->relation == NULL)
		fail(MATHO_BAD_ARGUMENT, "Relation missing.");
	en = load_relation(a->relation);
	replace_variable(a->relation, lhs[en], &n_lhs[en], a->variable, a->expression);
	replace_variable(a->relation, rhs[en], &n_rhs[en], a->variable, a->expression);
	store_relation(a->made, a->relation->names, a->relation->positive, a->relation->n_names, en);
}

EXPORT matho_relation *
matho_substitute (const matho_relation *relation, int variable, const matho_expression *expression, matho_error *error)
{
	task_arguments	a;

	memset(&a, 0, sizeof(a));
	a.relation = (matho_relation *) relation;	/* only read */
	a.variable = variable;
	a.expression = expression;
	a.made = (matho_relation *) calloc(1, sizeof(*a.made));
	if (a.made == NULL) {
		set_error(error, MATHO_NO_MEMORY, -1, "Out of memory.");
		return NULL;
	}
	if (!run(substitute_task, &a, error)) {
		matho_relation_free(a.made);
		return NULL;
	}
	return a.made;
}

/*
 * Make a simplified expression of one, with variables replaced.
 */
static void
replace_task (void *argument)
{
	replace_arguments	*a = (replace_arguments *) argument;
	int			i, en;

	if (a->expression == NULL || !same_variables(a->expression->relation, a->relation))
		fail(MATHO_BAD_ARGUMENT, "The expression is not of a relation with the same variables.");
	load_variables(a->relation);
	en = next_espace();
	load_side(lhs[en], &n_lhs[en], a->expression->tokens, a->expression->n_tokens);
	for (i = 0; i < a->n; i++)
		replace_variable(a->relation, lhs[en], &n_lhs[en], a->variables[i], a->replacements[i]);
	a->result = simplified(a->relation, en, "The result is infinite.");
}

typedef struct {			/* what solve_system() knows so far */
	matho_relation		*work[MAX_SYSTEM];	/* the relations, with the variables replaced that have a root */
	char			used[MAX_SYSTEM];	/* true for the relations that gave one */
	char			solved[MAX_SYSTEM];	/* true for the variables that have one */
	const matho_expression	*root[MAX_SYSTEM][MAX_SYSTEM];	/* of each relation for each variable, if tried */
	char			tried[MAX_SYSTEM][MAX_SYSTEM];
} system_type;

/*
 * Of all unused relations and unknown variables, find the pair with the best root: a single one before
 * one of several, an unconditional one before a conditional one, and then the shortest.
 *
 * Return the root, NULL if no relation can be solved for any of the variables.
 */
static const matho_expression *
best_root (system_type *s, const int *variables, int n, int *ip, int *jp, matho_error *error)
{
	const matho_expression	*root, *best = NULL;
	matho_error		e;
	size_t			size, best_size = 0;
	int			i, j;

	set_error(error, MATHO_UNSOLVED, -1, "Unable to solve the relations for the variables.");
	for (i = 0; i < n; i++) {
		for (j = 0; j < n && !s->used[i]; j++) {
			if (s->solved[j] || !matho_variable_used(s->work[i], variables[j]))
				continue;
			if (!s->tried[i][j]) {
				s->root[i][j] = matho_solve(s->work[i], variables[j], &e);
				s->tried[i][j] = true;
/* A relation that is too much to solve for a variable is like one without a root, another one may do. */
/* All else is something that trying on does not help: */
				if (s->root[i][j] == NULL && (e.status == MATHO_ABORTED || e.status == MATHO_NO_MEMORY
				    || e.status == MATHO_BAD_ARGUMENT || e.status == MATHO_INTERNAL)) {
					if (error)
						*error = e;
					return NULL;
				}
			}
			root = s->root[i][j];
			if (root == NULL)
				continue;
			size = strlen(root->text) + (root->next ? 100000 : 0) + (root->conditional ? 10000 : 0);
			if (best == NULL || size < best_size) {
				best = root;
				best_size = size;
				*ip = i;
				*jp = j;
			}
		}
	}
	return best;
}

/*
 * Solve the relations, of which s->work[] is a copy at first. There they are replaced with new ones,
 * as variables are replaced in them.
 *
 * Return false if that fails at some point.
 */
static int
solve_system (matho_relation *const *relations, system_type *s, const int *variables, int n,
    const matho_expression **roots, matho_error *error)
{
	matho_relation		*r;
	const matho_expression	*found[MAX_SYSTEM];	/* the root for each variable, with the ones solved later in it */
	replace_arguments	a;
	int			order[MAX_SYSTEM];
	int			i, j, k, step, conditional = false, inexact = false;

	for (step = 0; step < n; step++) {
		found[step] = best_root(s, variables, n, &i, &j, error);
		if (found[step] == NULL)
			return false;
		conditional |= (found[step]->next != NULL || found[step]->conditional);
		inexact |= found[step]->inexact;
		order[step] = j;
		s->used[i] = s->solved[j] = true;
		for (k = 0; k < n; k++) {
			if (s->used[k] || !matho_variable_used(s->work[k], variables[j]))
				continue;
			r = matho_substitute(s->work[k], variables[j], found[step], error);
			if (r == NULL)
				return false;
			if (s->work[k] != relations[k])
				matho_relation_free(s->work[k]);	/* made by a step before */
			s->work[k] = r;
			memset(s->tried[k], false, sizeof(s->tried[k]));
		}
	}
/* The root found last has none of the variables in it. Put it into the one before, and so on: */
	memset(&a, 0, sizeof(a));
	a.relation = relations[0];
	for (step = n - 1; step >= 0; step--) {
		a.expression = found[step];
		if (!run(replace_task, &a, error))
			return false;
		a.result->conditional = conditional;
		a.result->inexact = inexact;
		roots[order[step]] = a.result;
		a.variables[a.n] = variables[order[step]];
		a.replacements[a.n++] = a.result;
	}
	return true;
}

EXPORT int
matho_solve_system (matho_relation *const *relations, const int *variables, int n, const matho_expression **roots, matho_error *error)
{
	system_type	s;
	int		i, j, ok;

	if (relations == NULL || variables == NULL || roots == NULL || n < 1 || n > MAX_SYSTEM) {
		set_error(error, MATHO_BAD_ARGUMENT, -1, "From 1 to 16 relations and as many variables are needed.");
		return false;
	}
	memset(&s, 0, sizeof(s));
	for (i = 0; i < n; i++) {
		roots[i] = NULL;
		s.work[i] = relations[i];
		for (j = 0; j < i && variables[j] != variables[i]; j++)
			;
		if (!same_variables(relations[i], relations[0]) || j < i || variables[i] < 0 || variables[i] >= relations[0]->n_names) {
			set_error(error, MATHO_BAD_ARGUMENT, -1, "The relations need the same variables, and the variables to solve for must differ.");
			return false;
		}
	}
	ok = solve_system(relations, &s, variables, n, roots, error);
	for (i = 0; i < n; i++) {
		if (s.work[i] != relations[i])
			matho_relation_free(s.work[i]);
		if (!ok)
			roots[i] = NULL;
	}
	return ok;
}

/* ---------------- using expressions ---------------- */

EXPORT const char *
matho_text (const matho_expression *expression)
{
	return expression ? expression->text : NULL;
}

static void
code_task (void *argument)
{
	task_arguments		*a = (task_arguments *) argument;
	matho_expression	*e = (matho_expression *) a->expression;	/* only to store the result */
	enum language_list	language;
	int			i, en, len;

	if (e == NULL)
		fail(MATHO_BAD_ARGUMENT, "Expression missing.");
	switch (a->language) {
	case MATHO_C:
		language = C;
		break;
	case MATHO_JAVA:
		language = JAVA;
		break;
	case MATHO_PYTHON:
		language = PYTHON;
		break;
	default:
		fail(MATHO_BAD_ARGUMENT, "Unknown programming language.");
	}
	load_names(a->names ? a->names : (const char *const *) e->relation->names, e->relation->n_names);
	exact_names = (a->names != NULL);
	for (i = 1; language == JAVA && i < e->n_shown; i += 2) {
		if (e->shown[i].token.operatr == FACTORIAL)
			fail(MATHO_BAD_ARGUMENT, "Java has no function for factorials.");
		if (e->shown[i].token.operatr == NORMCDF || e->shown[i].token.operatr == NORMINV)
			fail(MATHO_BAD_ARGUMENT, "Java has no function for the normal distribution.");
	}
	for (i = 1; language != C && i < e->n_shown; i += 2) {
		if (e->shown[i].token.operatr == LAMBERTW || e->shown[i].token.operatr == LAMBERTWM1)
			fail(MATHO_BAD_ARGUMENT, "This language has no Lambert W function.");
		if (e->shown[i].token.operatr == DIGAMMA)
			fail(MATHO_BAD_ARGUMENT, "This language has no digamma function.");
	}
	en = next_espace();
	load_side(lhs[en], &n_lhs[en], e->shown, e->n_shown);
	free(e->code);
	e->code = NULL;
	len = list_code(lhs[en], &n_lhs[en], false, NULL, language, false);
	e->code = (char *) allocate(len + 1);
	list_code(lhs[en], &n_lhs[en], false, e->code, language, false);
}

EXPORT const char *
matho_code (const matho_expression *expression, matho_language language, const char *const *names, matho_error *error)
{
	task_arguments	a;

	memset(&a, 0, sizeof(a));
	a.expression = expression;
	a.language = language;
	a.names = names;
	return run(code_task, &a, error) ? expression->code : NULL;
}

EXPORT const char *
matho_function_code (const char *name)
{
	return name ? function_source(name) : NULL;
}

EXPORT const char *
matho_function_name (int index)
{
	return function_source_name(index);
}

/* How a power with a constant exponent is calculated, in the same way as the code from list_code() does it: */
enum {
	POWER_ANY,		/* pow() */
	POWER_SQUARE,
	POWER_CUBE,
	POWER_FOURTH,
	POWER_ROOT,		/* sqrt() */
	POWER_INTEGER,		/* 2.0000000000000004 is 2 */
	POWER_CUBE_ROOT,	/* cbrt(), then to the power of the numerator */
	POWER_ODD_ROOT		/* of a negative number, it is the negative root */
};

/*
 * Return which of these it is for an exponent, which is replaced with its numerator for POWER_INTEGER
 * and POWER_CUBE_ROOT: that is what power_of() needs for these.
 */
static int
power_kind (double *exponentp)
{
	double	exponent = *exponentp, numerator, denominator;

	if (exponent == 2.0)
		return POWER_SQUARE;
	if (exponent == 3.0)
		return POWER_CUBE;
	if (exponent == 4.0)
		return POWER_FOURTH;
	if (exponent == 0.5)
		return POWER_ROOT;
	if (fmod(exponent, 1.0) != 0.0 && f_to_fraction(exponent, &numerator, &denominator)) {
		if (denominator == 1.0 || (denominator == 3.0 && numerator > 0.0)) {
			*exponentp = numerator;
			return (denominator == 1.0) ? POWER_INTEGER : POWER_CUBE_ROOT;
		}
		if (fmod(denominator, 2.0) == 1.0 && fmod(numerator, 2.0) != 0.0)
			return POWER_ODD_ROOT;
	}
	return POWER_ANY;
}

static double
power_of (int kind, double base, double exponent)
{
	switch (kind) {
	case POWER_SQUARE:
		return base * base;
	case POWER_CUBE:
		return base * base * base;
	case POWER_FOURTH:
		return base * base * base * base;
	case POWER_ROOT:
		return sqrt(base);
	case POWER_INTEGER:
		return pow(base, exponent);
	case POWER_CUBE_ROOT:
		base = cbrt(base);
		return (exponent == 1.0) ? base : pow(base, exponent);
	case POWER_ODD_ROOT:
		if (base < 0.0)
			return -pow(-base, exponent);
		break;
	}
	return pow(base, exponent);
}

static int
constants_only (const token_type *p1, int n)
{
	int	i;

	for (i = 0; i < n; i += 2) {
		if (p1[i].kind != CONSTANT)
			return false;
	}
	return true;
}

/*
 * Calculate an expression. This doesn't change anything in the engine.
 */
static double
value_of (token_type *p1, int n, const double *values)
{
	int	i, start, op, level;
	double	d, d2;

	if (n == 1) {
		if (p1->kind == CONSTANT)
			return p1->token.constant;
		if (p1->kind != VARIABLE)
			return NAN;
		if (p1->token.variable >= VAR_OFFSET)
			return values[p1->token.variable - VAR_OFFSET];
		return var_is_const(p1->token.variable, &d) ? d : NAN;
	}
	level = min_level(p1, n);
	for (i = 1; i < n && p1[i].level > level; i += 2)
		;
	d = value_of(p1, i, values);
	while (i < n) {
		op = p1[i].token.operatr;
		start = i + 1;
		for (i += 2; i < n && p1[i].level > level; i += 2)
			;
		d2 = value_of(&p1[start], i - start, values);
		switch (op) {
		case PLUS:
			d += d2;
			break;
		case MINUS:
			d -= d2;
			break;
		case TIMES:
			d *= d2;
			break;
		case DIVIDE:
			d /= d2;
			break;
		case IDIVIDE:
			d = trunc(d / d2);
			break;
		case MODULUS:
			d = fmod(d, d2);
			if (d < 0.0)
				d += fabs(d2);
			break;
		case POWER:
			if (start == 2 && p1[0].kind == VARIABLE && p1[0].token.variable == V_E) {
				d = exp(d2);
				break;
			}
			if (constants_only(&p1[start], i - start)) {	/* odd roots are for constants only */
				op = power_kind(&d2);
				d = power_of(op, d, d2);
			} else {
				d = pow(d, d2);
			}
			break;
		case FACTORIAL:
			d = tgamma(d + 1.0);
			break;
		default:
			d = function_value(op, d);
			break;
		}
	}
	return d;
}

/*
 * The same is done several times faster by a list of steps, which an expression is compiled to when it is made.
 * A step changes the value at hand with an operand, or sets that value aside and takes a new one.
 */
enum {
	STEP_LOAD = 100,	/* set the value at hand aside, the operand is the new one */
	STEP_EXP,		/* e to the power of the value */
	STEP_POWER		/* to the power of the constant, POWER_ANY and so on is added to this */
};

enum {
	OPERAND_NONE,		/* a function of the value alone */
	OPERAND_ASIDE,		/* the value at hand is the operand, for the value set aside last */
	OPERAND_CONSTANT,
	OPERAND_VARIABLE
};

typedef struct step {
	short	op;		/* an operator, or one of the above */
	short	operand;
	int	variable;
	double	constant;
} step_type;

#define	MAX_ASIDE	40	/* maximum number of values set aside at a time */

/*
 * Return true if an expression has a variable of the relation, so that its value is not always the same.
 */
static int
has_variable (const token_type *p1, int n)
{
	int	i;

	for (i = 0; i < n; i += 2) {
		if (p1[i].kind == VARIABLE && p1[i].token.variable >= VAR_OFFSET)
			return true;
	}
	return false;
}

/*
 * Add a step. If its operand is the token "p1", "operand" is ignored.
 */
static step_type *
add_step (matho_expression *e, int op, int operand, token_type *p1)
{
	step_type	*step = &e->steps[e->n_steps++];

	step->op = op;
	step->operand = operand;
	if (p1 && p1->kind == VARIABLE && p1->token.variable >= VAR_OFFSET) {
		step->operand = OPERAND_VARIABLE;
		step->variable = p1->token.variable - VAR_OFFSET;
	} else if (p1) {
		step->operand = OPERAND_CONSTANT;
		step->constant = value_of(p1, 1, NULL);
	}
	return step;
}

/*
 * Add the steps that calculate an expression exactly as value_of() does.
 * They set one value aside, then the value at hand is that of the expression.
 * "aside" is the number of values set aside before.
 *
 * Return false if that gets too many.
 */
static int
compile (matho_expression *e, token_type *p1, int n, int aside)
{
	int		i, start, op, level;
	step_type	*step;

	if (aside >= MAX_ASIDE)
		return false;
	if (n == 1) {
		add_step(e, STEP_LOAD, OPERAND_CONSTANT, p1);
		return true;
	}
	if (!has_variable(p1, n)) {		/* something like (2*pi)^(1/2), calculated now */
		add_step(e, STEP_LOAD, OPERAND_CONSTANT, NULL)->constant = value_of(p1, n, NULL);
		return true;
	}
	level = min_level(p1, n);
	for (i = 1; i < n && p1[i].level > level; i += 2)
		;
	if (i == 1 && p1[1].token.operatr == POWER && p1[0].kind == VARIABLE && p1[0].token.variable == V_E) {
		for (i = 3; i < n && p1[i].level > level; i += 2)
			;
		if (!compile(e, &p1[2], i - 2, aside))
			return false;
		add_step(e, STEP_EXP, OPERAND_NONE, NULL);
	} else if (!compile(e, p1, i, aside)) {
		return false;
	}
	while (i < n) {
		op = p1[i].token.operatr;
		start = i + 1;
		for (i += 2; i < n && p1[i].level > level; i += 2)
			;
		if (op >= FACTORIAL) {
			add_step(e, op, OPERAND_NONE, NULL);
		} else if (op == POWER && constants_only(&p1[start], i - start)) {
			step = add_step(e, STEP_POWER, OPERAND_CONSTANT, NULL);
			step->constant = value_of(&p1[start], i - start, NULL);
			step->op += power_kind(&step->constant);
		} else if (i - start == 1) {
			add_step(e, op, OPERAND_CONSTANT, &p1[start]);
		} else if (!has_variable(&p1[start], i - start)) {
			add_step(e, op, OPERAND_CONSTANT, NULL)->constant = value_of(&p1[start], i - start, NULL);
		} else {
			if (!compile(e, &p1[start], i - start, aside + 1))
				return false;
			add_step(e, op, OPERAND_ASIDE, NULL);
		}
	}
	return true;
}

/*
 * Compile what the user gets of an expression. There are no more steps than tokens.
 */
static void
compile_expression (matho_expression *e)
{
	step_type	*steps;

	e->steps = (step_type *) allocate(e->n_shown * sizeof(step_type));
	if (!compile(e, e->shown, e->n_shown, 0))
		e->n_steps = 0;
	if (e->n_steps == 0) {
		free(e->steps);
		e->steps = NULL;
	} else if ((steps = (step_type *) realloc(e->steps, e->n_steps * sizeof(step_type))) != NULL) {
		e->steps = steps;
	}
}

static double
run_steps (const step_type *step, int n, const double *values)
{
	double	aside[MAX_ASIDE+1], d = 0.0, d2;
	int	n_aside = 0;

	for (; n > 0; n--, step++) {
		switch (step->operand) {
		case OPERAND_CONSTANT:
			d2 = step->constant;
			break;
		case OPERAND_VARIABLE:
			d2 = values[step->variable];
			break;
		case OPERAND_ASIDE:
			d2 = d;
			d = aside[--n_aside];
			break;
		default:
			d2 = 0.0;
			break;
		}
		switch (step->op) {
		case STEP_LOAD:
			aside[n_aside++] = d;
			d = d2;
			break;
		case PLUS:
			d += d2;
			break;
		case MINUS:
			d -= d2;
			break;
		case TIMES:
			d *= d2;
			break;
		case DIVIDE:
			d /= d2;
			break;
		case IDIVIDE:
			d = trunc(d / d2);
			break;
		case MODULUS:
			d = fmod(d, d2);
			if (d < 0.0)
				d += fabs(d2);
			break;
		case POWER:
			d = pow(d, d2);
			break;
		case STEP_EXP:
			d = exp(d);
			break;
		case FACTORIAL:
			d = tgamma(d + 1.0);
			break;
		case LOGARITHM:
			d = log(d);
			break;
		default:
			if (step->op >= STEP_POWER)
				d = power_of(step->op - STEP_POWER, d, d2);
			else
				d = function_value(step->op, d);
			break;
		}
	}
	return d;
}

EXPORT double
matho_value (const matho_expression *expression, const double *values)
{
	if (expression == NULL)
		return NAN;
	if (expression->n_steps)
		return run_steps(expression->steps, expression->n_steps, values);
	return value_of(expression->shown, expression->n_shown, values);
}

typedef struct {
	const matho_expression	*residual, *slope;
} root_arguments;

static double
residual_at (const double *values, void *argument)
{
	return matho_value(((root_arguments *) argument)->residual, values);
}

static double
slope_at (const double *values, void *argument)
{
	return matho_value(((root_arguments *) argument)->slope, values);
}

EXPORT double
matho_root (const matho_expression *residual, const matho_expression *slope, int variable, double *values)
{
	root_arguments	a;

	if (residual == NULL || slope == NULL || values == NULL || residual->relation != slope->relation
	    || variable < 0 || variable >= residual->relation->n_names)
		return NAN;
	a.residual = residual;
	a.slope = slope;
	return newton_root(residual_at, slope_at, &a, values, variable);
}

/* ---------------- the engine ---------------- */

EXPORT unsigned long
matho_limit (unsigned long limit)
{
	unsigned long	old = work_limit;

	work_limit = limit;
	return old;
}

EXPORT void
matho_abort (void)
{
	abort_requested = true;
	abort_flag = true;
}

EXPORT const char *
matho_version (void)
{
#ifdef	GIT_HASH
	return VERSION " " GIT_HASH;
#else
	return VERSION;
#endif
}

EXPORT void
matho_cleanup (void)
{
	if (engine_ready) {
		free_mem();
		engine_ready = false;
	}
}
