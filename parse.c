/*
 * Expression parsing routines for Mathomatic.
 *
 * Copyright (C) 1987-2012 George Gesslein II.

This library is free software; you can redistribute it and/or
modify it under the terms of the GNU Lesser General Public
License as published by the Free Software Foundation; either
version 2.1 of the License, or (at your option) any later version.

This library is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
Lesser General Public License for more details.

You should have received a copy of the GNU Lesser General Public
License along with this library; if not, write to the Free Software
Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA

The chief copyright holder can be contacted at gesslein@mathomatic.org, or
George Gesslein II, P.O. Box 224, Lansing, NY  14882-0224  USA.

 */

#include "includes.h"

/*
 * Convert all alphabetic characters in a string to lower case.
 */
void
str_tolower (char *cp)
{
	if (cp) {
		for (; *cp; cp++) {
			if (*cp >= 'A' && *cp <= 'Z')
				*cp = tolower(*cp);
		}
	}
}

/*
 * Display an up arrow pointing to the error, if appropriate.
 * The up arrow is positioned under the input string,
 * followed by the error message, which must be a constant string.
 */
void
put_up_arrow (
    int cnt,	/* position of error, relative to "input_column" */
    char *cp	/* error message (constant ASCII string) */
)
{
#if	!SILENT && !LIBRARY
	int	 i;

	cnt += input_column;
	if (!quiet_mode && point_flag && (screen_columns == 0 || cnt < screen_columns)) {
		for (i = 0; i < cnt; i++) {
			printf(" ");
		}
		printf("^ ");
	}
#endif
#if	LIBRARY
	error_position = input_column + cnt;
#endif
	error(cp);
}

#if	LIBRARY && !_WIN32
/*
 * Compare up to "n" characters of two strings, ignoring case.
 * Replaces the POSIX function strncasecmp(3), because the library needs only ISO C.
 */
int
strn_case_compare (const char *cp1, const char *cp2, size_t n)
{
	int	c1, c2;

	for (; n > 0; n--) {
		c1 = tolower((unsigned char) *cp1++);
		c2 = tolower((unsigned char) *cp2++);
		if (c1 != c2)
			return c1 - c2;
		if (c1 == '\0')
			break;
	}
	return 0;
}

int
str_case_compare (const char *cp1, const char *cp2)
{
	return strn_case_compare(cp1, cp2, strlen(cp1) + 1);
}
#endif

#if	LIBRARY
/*
 * Parse a variable name in the input of the library.
 *
 * Unlike parse_var(), any name in var_names[] is a normal variable, even "e", "sign" or "all".
 * Other names are an error if fixed_variables is set, otherwise they are added to var_names[].
 *
 * Return the new string position, or NULL if error.
 */
static char *
parse_name (long *vp, char *cp)
{
	char	*cp1;
	int	i, len;

	for (cp1 = cp; isvarchar((unsigned char) *cp1) || isdigit((unsigned char) *cp1); cp1++)
		;
	len = cp1 - cp;
	if (*cp1 == '(') {
		error((len == 3 && strncasecmp(cp, "log", 3) == 0) ? _("Use ln() for the natural logarithm.") : _("Unknown function."));
		return NULL;
	}
	for (i = 0; var_names[i]; i++) {
		if (strncmp(var_names[i], cp, len) == 0 && var_names[i][len] == '\0') {
			*vp = i + VAR_OFFSET;
			return cp1;
		}
	}
	if (len == 1 && *cp == 'e') {
		*vp = V_E;
		return cp1;
	}
	if (len == 2 && strncmp(cp, "pi", 2) == 0) {
		*vp = V_PI;
		return cp1;
	}
	if (fixed_variables) {
		error(_("Unknown variable."));
		return NULL;
	}
	if (len > MAX_VAR_LEN) {
		error(_("Variable name too long."));
		return NULL;
	}
	if (i >= (MAX_VAR_NAMES - 1)) {
		error(_("Maximum number of variable names reached."));
		return NULL;
	}
	var_names[i] = (char *) malloc(len + 1);
	if (var_names[i] == NULL) {
		error(_("Out of memory (can't malloc(3) variable name)."));
		return NULL;
	}
	blt(var_names[i], cp, len);
	var_names[i][len] = '\0';
	var_names[i+1] = NULL;
	*vp = i + VAR_OFFSET;
	return cp1;
}
#endif

/* Functions that can be used in input: */
enum function_list {
	SQRT_FUNCTION = 1,
	CBRT_FUNCTION,
	ABS_FUNCTION,
	EXP_FUNCTION,
	LN_FUNCTION,
	NORMCDF_FUNCTION,
	NORMINV_FUNCTION,
	SIN_FUNCTION,
	COS_FUNCTION,
	TAN_FUNCTION,
	ASIN_FUNCTION,
	ACOS_FUNCTION,
	ATAN_FUNCTION,
	SINH_FUNCTION,
	COSH_FUNCTION,
	TANH_FUNCTION,
	ASINH_FUNCTION,
	ACOSH_FUNCTION,
	ATANH_FUNCTION,
/* The argument of the following functions is DEEP_LEVELS deep: */
	NORMPDF_FUNCTION,
	ERF_FUNCTION,
	ERFC_FUNCTION
};

#define	DEEP_LEVELS	5	/* levels of parentheses around the argument, others have 3 */

static const struct {
	const char		*name;		/* in lower case, upper case works too */
	enum function_list	function;
} functions[] = {
	{ "sqrt", SQRT_FUNCTION },
	{ "cbrt", CBRT_FUNCTION },
	{ "abs", ABS_FUNCTION },
	{ "exp", EXP_FUNCTION },
	{ "ln", LN_FUNCTION },
	{ "normcdf", NORMCDF_FUNCTION },	/* of the normal distribution: the probability of a value below x, */
	{ "norminv", NORMINV_FUNCTION },	/* the inverse of that, */
	{ "normpdf", NORMPDF_FUNCTION },	/* and the density */
	{ "erf", ERF_FUNCTION },
	{ "erfc", ERFC_FUNCTION },
	{ "sin", SIN_FUNCTION },		/* angles are in radians */
	{ "cos", COS_FUNCTION },
	{ "tan", TAN_FUNCTION },
	{ "asin", ASIN_FUNCTION },
	{ "acos", ACOS_FUNCTION },
	{ "atan", ATAN_FUNCTION },
	{ "sinh", SINH_FUNCTION },
	{ "cosh", COSH_FUNCTION },
	{ "tanh", TANH_FUNCTION },
	{ "asinh", ASINH_FUNCTION },
	{ "acosh", ACOSH_FUNCTION },
	{ "atanh", ATANH_FUNCTION }
};

/*
 * Return the function if the string starts with a function name directly followed by "(", otherwise 0.
 * The library allows spaces before the "(", unless there is a variable with this name.
 */
static int
parse_function (const char *cp, int *lenp)
{
	int	i, len;
#if	LIBRARY
	int	j;
#endif

	for (i = 0; i < ARR_CNT(functions); i++) {
		len = strlen(functions[i].name);
		if (strncasecmp(cp, functions[i].name, len) != 0)
			continue;
#if	LIBRARY
		if (cp[len] == ' ' || cp[len] == '\t') {
			for (j = 0; var_names[j]; j++) {
				if (strncmp(var_names[j], cp, len) == 0 && var_names[j][len] == '\0')
					return 0;
			}
			while (cp[len] == ' ' || cp[len] == '\t')
				len++;
		}
#endif
		if (cp[len] == '(') {
			*lenp = len;
			return functions[i].function;
		}
	}
	return 0;
}

/*
 * Append an operator and a constant operand to an expression while parsing.
 */
static void
append_operation (token_type *equation, int *np, int level, int op, double d)
{
	equation[*np].level = level;
	equation[*np].kind = OPERATOR;
	equation[*np].token.operatr = op;
	(*np)++;
	equation[*np].level = level;
	equation[*np].kind = CONSTANT;
	equation[*np].token.constant = d;
	(*np)++;
}

/*
 * Replace the argument of a hyperbolic function, which starts at "start", with the function made of e^x or ln(x).
 * "level" is that of the function in the expression.
 */
static void
make_hyperbolic (token_type *equation, int *np, int level, int function, int start)
{
	int	n = *np - start;

	blt(scratch, &equation[start], n * sizeof(token_type));
	*np = start;
	switch (function) {
	case SINH_FUNCTION:		/* (e^x-e^(x*-1))/2 */
	case COSH_FUNCTION:
		put_variable(equation, np, V_E, level + 3);
		put_operator(equation, np, POWER, level + 3);
		put_expression(equation, np, scratch, n, level + 5);
		put_operator(equation, np, (function == SINH_FUNCTION) ? MINUS : PLUS, level + 2);
		put_variable(equation, np, V_E, level + 3);
		put_operator(equation, np, POWER, level + 3);
		put_expression(equation, np, scratch, n, level + 5);
		append_operation(equation, np, level + 4, TIMES, -1.0);
		append_operation(equation, np, level + 1, DIVIDE, 2.0);
		break;
	case TANH_FUNCTION:		/* 1-2/(e^(x*2)+1), this has x only once */
		put_constant(equation, np, 1.0, level + 1);
		put_operator(equation, np, MINUS, level + 1);
		put_constant(equation, np, 2.0, level + 2);
		put_operator(equation, np, DIVIDE, level + 2);
		put_variable(equation, np, V_E, level + 4);
		put_operator(equation, np, POWER, level + 4);
		put_expression(equation, np, scratch, n, level + 6);
		append_operation(equation, np, level + 5, TIMES, 2.0);
		append_operation(equation, np, level + 3, PLUS, 1.0);
		break;
	case ASINH_FUNCTION:		/* ln(x+(x^2+1)^.5) */
	case ACOSH_FUNCTION:
		put_expression(equation, np, scratch, n, level + 3);
		put_operator(equation, np, PLUS, level + 2);
		put_expression(equation, np, scratch, n, level + 6);
		append_operation(equation, np, level + 5, POWER, 2.0);
		append_operation(equation, np, level + 4, (function == ASINH_FUNCTION) ? PLUS : MINUS, 1.0);
		append_operation(equation, np, level + 3, POWER, 0.5);
		append_operation(equation, np, level + 1, LOGARITHM, 1.0);
		break;
	case ATANH_FUNCTION:		/* ln((1+x)/(1-x))/2 */
		put_constant(equation, np, 1.0, level + 4);
		put_operator(equation, np, PLUS, level + 4);
		put_expression(equation, np, scratch, n, level + 5);
		put_operator(equation, np, DIVIDE, level + 3);
		put_constant(equation, np, 1.0, level + 4);
		put_operator(equation, np, MINUS, level + 4);
		put_expression(equation, np, scratch, n, level + 5);
		append_operation(equation, np, level + 2, LOGARITHM, 1.0);
		append_operation(equation, np, level + 1, DIVIDE, 2.0);
		break;
	}
}

/*
 * Append the operations of a function to its argument while parsing, which starts at "start".
 * "level" is that of the function in the expression, at most 10 tokens are appended.
 */
static void
append_function (token_type *equation, int *np, int level, int function, int start)
{
	switch (function) {
	case SIN_FUNCTION:
		append_operation(equation, np, level + 1, SINE, 1.0);
		break;
	case COS_FUNCTION:
		append_operation(equation, np, level + 1, COSINE, 1.0);
		break;
	case TAN_FUNCTION:
		append_operation(equation, np, level + 1, TANGENT, 1.0);
		break;
	case ASIN_FUNCTION:
		append_operation(equation, np, level + 1, ARCSINE, 1.0);
		break;
	case ACOS_FUNCTION:
		append_operation(equation, np, level + 1, ARCCOSINE, 1.0);
		break;
	case ATAN_FUNCTION:
		append_operation(equation, np, level + 1, ARCTANGENT, 1.0);
		break;
	case SINH_FUNCTION:
	case COSH_FUNCTION:
	case TANH_FUNCTION:
	case ASINH_FUNCTION:
	case ACOSH_FUNCTION:
	case ATANH_FUNCTION:
		make_hyperbolic(equation, np, level, function, start);
		break;
	case SQRT_FUNCTION:
		append_operation(equation, np, level + 1, POWER, 0.5);
		break;
	case CBRT_FUNCTION:
		append_operation(equation, np, level + 1, POWER, 1.0);
		equation[*np-1].level++;
		append_operation(equation, np, level + 2, DIVIDE, 3.0);
		break;
	case ABS_FUNCTION:
		append_operation(equation, np, level + 2, POWER, 2.0);
		append_operation(equation, np, level + 1, POWER, 0.5);
		break;
	case LN_FUNCTION:
		append_operation(equation, np, level + 1, LOGARITHM, 1.0);
		break;
	case NORMCDF_FUNCTION:
		append_operation(equation, np, level + 1, NORMCDF, 1.0);
		break;
	case NORMINV_FUNCTION:
		append_operation(equation, np, level + 1, NORMINV, 1.0);
		break;
	case NORMPDF_FUNCTION:		/* e^(x^2*-1/2)*(2*pi)^(-1/2), e^ is there already */
		append_operation(equation, np, level + 4, POWER, 2.0);
		append_operation(equation, np, level + 3, TIMES, -0.5);
		append_operation(equation, np, level + 1, TIMES, 2.0);
		equation[*np-1].level = level + 3;
		append_operation(equation, np, level + 3, TIMES, 0.0);
		equation[*np-1].kind = VARIABLE;
		equation[*np-1].token.variable = V_PI;
		append_operation(equation, np, level + 2, POWER, -0.5);
		break;
	case ERF_FUNCTION:		/* normcdf(x*2^(1/2))*2-1 */
		append_operation(equation, np, level + 4, TIMES, 2.0);
		equation[*np-1].level++;
		append_operation(equation, np, level + 5, POWER, 0.5);
		append_operation(equation, np, level + 3, NORMCDF, 1.0);
		append_operation(equation, np, level + 2, TIMES, 2.0);
		append_operation(equation, np, level + 1, MINUS, 1.0);
		break;
	case ERFC_FUNCTION:		/* normcdf(x*-1*2^(1/2))*2, this is exact for large x */
		append_operation(equation, np, level + 4, TIMES, -1.0);
		append_operation(equation, np, level + 4, TIMES, 2.0);
		equation[*np-1].level++;
		append_operation(equation, np, level + 5, POWER, 0.5);
		append_operation(equation, np, level + 3, NORMCDF, 1.0);
		append_operation(equation, np, level + 1, TIMES, 2.0);
		break;
	}
}

/*
 * Return true if character is a valid starting variable character.
 */
int
isvarchar (int ch)
{
	if (isdigit(ch)) {	/* variable names can never start with a digit */
		return false;
	}
	return(ch == '_' || (ch && strchr(special_variable_characters, ch)) || isalpha(ch));
}

/*
 * Return +1 for an opening parenthesis, -1 for a closing parenthesis.
 * Otherwise, return 0.
 */
int
paren_increment (int ch)
{
	switch (ch) {
	case '(':
		return 1;
	case ')':
		return -1;
	}
	return 0;
}

#if	!LIBRARY
/*
 * Return true if character (ch) is the beginning of a Mathomatic operator.
 */
int
is_mathomatic_operator (int ch)
{
	switch (ch) {
	case '!':
	case '*':
	case '^':
	case '/':
	case '%':
	case '+':
	case '-':
	case '=':
	case '|':
		return true;
	}
	return false;
}
#endif

/*
 * Parenthesize an operator.
 */
void
binary_parenthesize (
    token_type *p1,	/* pointer to expression */
    int n,		/* length of expression */
    int i		/* location of operator to parenthesize in expression */
)
{
	int	j;
	int	level;
	int	skip_negate;

#if	DEBUG
	if (i >= (n - 1) || (n & 1) != 1 || (i & 1) != 1 || p1[i].kind != OPERATOR) {
		error_bug("Internal error in arguments to binary_parenthesize().");
	}
#endif
	skip_negate = (p1[i].token.operatr != NEGATE);
	level = p1[i].level++;
	if (p1[i-1].level++ > level) {
		for (j = i - 2; j >= 0; j--) {
			if (p1[j].level <= level)
				break;
			p1[j].level++;
		}
	}
finish:
	if (p1[i+1].level++ > level) {
		for (j = i + 2; j < n; j++) {
			if (p1[j].level <= level)
				break;
			p1[j].level++;
		}
	} else if (skip_negate && p1[i+1].level > level && i + 3 < n && p1[i+2].level == level
	    && p1[i+2].token.operatr == NEGATE) {
		p1[i+2].level++;
		i += 2;
		goto finish;
	}
}

/*
 * Handle and remove the special NEGATE operator.
 */
void
handle_negate (token_type *equation, int *np)
{
	int	i;

	for (i = 1; i < *np; i += 2) {
		if (equation[i].token.operatr == NEGATE) {
			/* parenthesize it first: */
			binary_parenthesize(equation, *np, i);
			/* finish changing negate operator to -1.0 times the operand: */
			equation[i].token.operatr = TIMES;
		}
	}
}

/*
 * Parenthesize most operators so that expression evaluation is in the correct order.
 * Gives different operators on the same level in an expression the correct priority.
 * Similar operators on the same level are always evaluated or grouped left to right,
 * except for the power operator.
 *
 * organize() should be called after this to remove unneeded parentheses.
 */
void
give_priority (
    token_type *equation,	/* pointer to expression */
    int *np			/* pointer to expression length */
)
{
	int	i;

/* Higher priority (precedence) operators need to be parenthesized first: */
	for (i = 1; i < *np; i += 2) {
		if (equation[i].token.operatr >= FACTORIAL) {
			binary_parenthesize(equation, *np, i);
		}
	}

	if (right_associative_power) {
		for (i = *np - 2; i >= 1; i -= 2) {	/* count down (for right to left evaluation) */
			if (equation[i].token.operatr == POWER) {
				binary_parenthesize(equation, *np, i);
			}
		}
	} else {
		for (i = 1; i < *np; i += 2) {		/* count up (for left to right evaluation) */
			if (equation[i].token.operatr == POWER) {
				binary_parenthesize(equation, *np, i);
			}
		}
	}

	for (i = 1; i < *np; i += 2) {
		switch (equation[i].token.operatr) {
		case TIMES:
		case DIVIDE:
		case MODULUS:
		case IDIVIDE:
			binary_parenthesize(equation, *np, i);
			break;
		}
	}
	handle_negate(equation, np);	/* Make this the first called function here to make negate highest priority. */
}

/*
 * This is a simple, non-recursive mathematical expression parser.
 * To parse, the character string is sequentially read and stored
 * in the internal storage format.
 * The maximum length that can be parsed is the size of an equation side (n_tokens).
 * Any syntax and other errors are carefully reported and give a NULL return.
 *
 * Returns the new string position, or NULL if error.
 */
char *
parse_section (
    token_type *equation,	/* where the parsed expression is stored (equation side) */
    int *np,			/* pointer to the returned parsed expression length */
    char *cp,			/* string to parse */
    int allow_space		/* if false, any space characters terminate parsing */
)
{
	int		i, len;
	int		n = 0;			/* position in equation[] */
#if	!LIBRARY
	int		old_n;
#endif
	int		cur_level = 1;		/* current level of parentheses */
	int		operand = false;	/* flip-flop between operand and operator */
	char		*cp_start, *cp1;
	double		d;
	int		abs_count = 0;
	int		abs_array[10];
	char		*number_end = NULL;	/* end of the last number parsed */
	int		func_count = 0;		/* number of functions that are open, */
	int		func_level[50];		/* the level of their arguments, */
	int		func_array[50];		/* what they are, */
	int		func_start[50];		/* and where their arguments start */

	if (cp == NULL)
		return(NULL);
	cp_start = cp;
	for (;; cp++) {
		if (n > (n_tokens - 10)) {
			error_huge();
		}
		switch (*cp) {
		case '(':
		case '{':
			if (operand) {
#if	1
/* Allow things like (x)(y) and x{y} by defaulting to the times operator.  The result is x*y. */
				operand = false;
				equation[n].level = cur_level;
				equation[n].kind = OPERATOR;
				equation[n].token.operatr = TIMES;
				n++;
#else
				goto syntax_error;
#endif
			}
			cur_level++;
			continue;
		case ')':
		case '}':
			if (func_count > 0 && cur_level == func_level[func_count-1] && *cp == ')') {
				if (!operand) {
					goto syntax_error;
				}
				func_count--;
				cur_level -= (func_array[func_count] >= NORMPDF_FUNCTION) ? DEEP_LEVELS : 3;
				append_function(equation, &n, cur_level, func_array[func_count], func_start[func_count]);
				continue;
			}
			cur_level--;
			if (cur_level <= 0 || (abs_count > 0 && cur_level < abs_array[abs_count-1])
			    || (func_count > 0 && cur_level < func_level[func_count-1])) {
				put_up_arrow(cp - cp_start, _("Unmatched parenthesis: too many )"));
				return(NULL);
			}
			if (!operand) {
				goto syntax_error;
			}
			continue;
		case ' ':
		case '\t':
		case '\f':
			if (allow_space)
				continue;
		case ',':
		case '=':
		case ';':
		case '\0':
		case '\n':
			goto p_out;	/* terminator encountered */
		case '\r':
			continue;
		case '\033':
			if (cp[1] == '[' || cp[1] == 'O') {
				error(_("Cursor or function key string encountered, unable to interpret."));
				return(NULL);
			}
			continue;
		}
		operand = !operand;
		switch (*cp) {
		case '|':
			if (operand) {
				if (abs_count >= ARR_CNT(abs_array)) {
					error(_("Too many nested absolute values."));
					return(NULL);
				}
				cur_level += 3;
				abs_array[abs_count++] = cur_level;
			} else {
				if (abs_count <= 0 || cur_level != abs_array[--abs_count]) {
					goto syntax_error;
				}
				cur_level--;
				equation[n].level = cur_level;
				equation[n].kind = OPERATOR;
				equation[n].token.operatr = POWER;
				n++;
				equation[n].level = cur_level;
				equation[n].kind = CONSTANT;
				equation[n].token.constant = 2.0;
				n++;
				cur_level--;
				equation[n].level = cur_level;
				equation[n].kind = OPERATOR;
				equation[n].token.operatr = POWER;
				n++;
				equation[n].level = cur_level;
				equation[n].kind = CONSTANT;
				equation[n].token.constant = 0.5;
				n++;
				cur_level--;
			}
			operand = !operand;
			break;
		case '!':
			if (operand) {
				goto syntax_error;
			}
			if (cp[1] == '!' && cp[2] != '!') {
				warning(_("Multifactorial not implemented, using x!! = (x!)!"));
			}
			equation[n].level = cur_level;
			equation[n].kind = OPERATOR;
			equation[n].token.operatr = FACTORIAL;
			n++;
			equation[n].level = cur_level;
			equation[n].kind = CONSTANT;
			equation[n].token.constant = 1.0;
			n++;
			operand = true;
			break;
		case '^':
parse_power:
			if (operand) {
				goto syntax_error;
			}
			equation[n].level = cur_level;
			equation[n].kind = OPERATOR;
			equation[n].token.operatr = POWER;
			n++;
			break;
		case '*':
			if (cp[1] == '*') {	/* for "**" */
				cp++;
				goto parse_power;
			}
			if (operand) {
				goto syntax_error;
			}
			equation[n].level = cur_level;
			equation[n].kind = OPERATOR;
			equation[n].token.operatr = TIMES;
			n++;
			break;
		case '/':
			if (operand) {
				goto syntax_error;
			}
			if (cp[1] == '/') {
				cp++;
				equation[n].level = cur_level;
				equation[n].kind = OPERATOR;
				equation[n].token.operatr = IDIVIDE;
			} else {
				equation[n].level = cur_level;
				equation[n].kind = OPERATOR;
				equation[n].token.operatr = DIVIDE;
			}
			n++;
			break;
		case '%':
			if (operand) {
#if	!LIBRARY
/* Allow Maxima's %e, %i, and %pi by ignoring % in the wrong place. */
				if (isalpha(cp[1])) {
					operand = false;
					break;
				}
#endif
				goto syntax_error;
			}
			equation[n].level = cur_level;
			equation[n].kind = OPERATOR;
			equation[n].token.operatr = MODULUS;
			n++;
			break;
		case '+':
		case '-':
			if (!operand) {
				equation[n].level = cur_level;
				equation[n].kind = OPERATOR;
				equation[n].token.operatr = ((*cp == '+') ? PLUS : MINUS);
				n++;
			}
#if	!LIBRARY
			if (strncmp(cp, "+/-", 3) == 0) {
				equation[n].level = cur_level;
				equation[n].kind = VARIABLE;
				next_sign(&equation[n].token.variable);
				n++;
				equation[n].level = cur_level;
				equation[n].kind = OPERATOR;
				equation[n].token.operatr = TIMES;
				n++;
				cp += 2;
				operand = false;
				break;
			}
#endif
			if (!operand) {
				break;
			}
		case '0':
		case '1':
		case '2':
		case '3':
		case '4':
		case '5':
		case '6':
		case '7':
		case '8':
		case '9':
		case '.':
			if (!operand) {
/* Two numbers in a row, like "1 234.5" or "1.2.3", are a typing error, not a product. */
				if (number_end && number_end + strspn(number_end, " \t\f\r") == cp) {
					put_up_arrow(cp - cp_start, _("Operator missing between two numbers."));
					return(NULL);
				}
				operand = true;
				equation[n].level = cur_level;
				equation[n].kind = OPERATOR;
				equation[n].token.operatr = TIMES;
				n++;
			}
			if (*cp == '-') {
				equation[n].kind = CONSTANT;
				equation[n].token.constant = -1.0;
				equation[n].level = cur_level;
				n++;
				equation[n].kind = OPERATOR;
				equation[n].token.operatr = NEGATE;
				equation[n].level = cur_level;
				n++;
				operand = false;
				continue;
			}
			if (*cp == '+' && !isdigit((unsigned char) cp[1]) && cp[1] != '.') {
				goto syntax_error;	/* strtod(3) would accept "+inf" and "+nan" */
			}
			cp1 = cp;
			errno = 0;
			d = str_to_double(cp1, &cp);
			if (cp == cp1) {
				goto syntax_error;
			}
			number_end = cp;
			if (errno) {
				put_up_arrow(cp1 - cp_start, _("Constant out of range."));
				return(NULL);
			}
			equation[n].kind = CONSTANT;
			equation[n].token.constant = d;
			equation[n].level = cur_level;
			n++;
			cp--;
			break;
#if	!LIBRARY
		case '#':
			if (!operand) {
				goto syntax_error;
			}
			cp++;
			cp1 = NULL;
			switch (*cp) {
			case '+':
			case '-':
				i = strtol(cp, &cp1, 10);
				i = cur_equation + i;
				break;
			default:
				i = strtol(cp, &cp1, 10) - 1;
				break;
			}
			if (cp1 == NULL || cp == cp1) {
				put_up_arrow(cp - cp_start, _("Error parsing equation space number after #."));
				return NULL;
			}
			if (empty_equation_space(i)) {
				put_up_arrow(cp - cp_start, _("No expression available in # specified equation space."));
				return NULL;
			}
			cp = cp1 - 1;
			old_n = n;
			if (n_rhs[i]) {
				n += n_rhs[i];
				if (n > n_tokens) {
					error_huge();
				}
				blt(&equation[old_n], rhs[i], n_rhs[i] * sizeof(token_type));
			} else {
				n += n_lhs[i];
				if (n > n_tokens) {
					error_huge();
				}
				blt(&equation[old_n], lhs[i], n_lhs[i] * sizeof(token_type));
			}
			for (; old_n < n; old_n++) {
				equation[old_n].level += cur_level;
			}
			break;
#endif
		default:
			if (!isvarchar(*cp)) {
				put_up_arrow(cp - cp_start, _("Unrecognized character."));
				return(NULL);
			}
			if (!operand) {
				operand = true;
				equation[n].level = cur_level;
				equation[n].kind = OPERATOR;
				equation[n].token.operatr = TIMES;
				n++;
			}
			i = parse_function(cp, &len);
			if (i) {
				if (func_count >= ARR_CNT(func_array)) {
					error(_("Too many nested functions."));
					return(NULL);
				}
				if (i == EXP_FUNCTION || i == NORMPDF_FUNCTION) {	/* e^(x) */
					equation[n].level = cur_level + ((i == EXP_FUNCTION) ? 1 : 2);
					equation[n].kind = VARIABLE;
					equation[n].token.variable = V_E;
					n++;
					equation[n].level = equation[n-1].level;
					equation[n].kind = OPERATOR;
					equation[n].token.operatr = POWER;
					n++;
				}
				cur_level += (i >= NORMPDF_FUNCTION) ? DEEP_LEVELS : 3;
				func_level[func_count] = cur_level;
				func_start[func_count] = n;
				func_array[func_count++] = i;
				cp += len;		/* skip the name and the parenthesis */
				operand = false;	/* the argument is next */
				break;
			}
			cp1 = cp;
#if	LIBRARY
			equation[n].kind = VARIABLE;
			cp = parse_name(&equation[n].token.variable, cp);
			if (cp == NULL) {
				put_up_arrow(cp1 - cp_start, (char *) error_str);
				return(NULL);
			}
#else
			if (strncasecmp(cp, "inf", strlen("inf")) == 0
			    && !isvarchar(cp[strlen("inf")])) {
				equation[n].kind = CONSTANT;
				equation[n].token.constant = INFINITY;	/* the infinity constant */
				cp += strlen("inf");
			} else if (strncasecmp(cp, INFINITY_NAME, strlen(INFINITY_NAME)) == 0
			    && !isvarchar(cp[strlen(INFINITY_NAME)])) {
				equation[n].kind = CONSTANT;
				equation[n].token.constant = INFINITY;	/* the infinity constant */
				cp += strlen(INFINITY_NAME);
			} else {
				equation[n].kind = VARIABLE;
				cp = parse_var(&equation[n].token.variable, cp);
				if (cp == NULL) {
					return(NULL);
				}
			}
#endif
			if (*cp == '(') {
/* Other named functions are not implemented, except when using m4. */
#if	LIBRARY
				put_up_arrow(cp1 - cp_start, _("Unknown function."));
#else
				put_up_arrow(cp1 - cp_start, _("Unknown function; try using rmath, which allows more functions."));
#endif
				return(NULL);
			}
			cp--;
			equation[n].level = cur_level;
			n++;
			break;
		}
	}
p_out:
	if (abs_count != 0 || (n && !operand)) {
		goto syntax_error;
	}
	if (cur_level != 1) {
		put_up_arrow(cp - cp_start, _("Unmatched parenthesis: missing )"));
		return(NULL);
	}
	while (*cp == '=')
		cp++;
	*np = n;
	if (n) {
		give_priority(equation, np);
		organize(equation, np);
	}
	input_column += (cp - cp_start);
	return cp;

syntax_error:
	put_up_arrow(cp - cp_start, _("Syntax error."));
	return(NULL);
}

#if	!LIBRARY
/*
 * Parse an equation string into equation space "n".
 * The result will not necessarily be an equation,
 * because this can parse any expression or equation.
 *
 * Returns the new string position, or NULL if error.
 * Currently, there can be no more to parse in the string when this returns.
 */
char *
parse_equation (
    int n,	/* equation space number */
    char *cp	/* pointer to the beginning of the equation character string */
)
{
	if ((cp = parse_expr(lhs[n], &n_lhs[n], cp, true)) != NULL) {
		if ((cp = parse_expr(rhs[n], &n_rhs[n], cp, true)) != NULL) {
			if (!extra_characters(cp))
				return cp;
		}
	}
	n_lhs[n] = 0;
	n_rhs[n] = 0;
	return NULL;
}
#endif

/*
 * Parse an expression (not an equation) string, with equation space pull
 * if the string contains "#" followed by an equation number.
 *
 * Returns the new string position, or NULL if error.
 */
char *
parse_expr (
    token_type *equation,	/* where the parsed expression is stored (equation side) */
    int *np,			/* pointer to the returned parsed expression length */
    char *cp,			/* string to parse */
    int allow_space		/* if true, allow and ignore space characters; if false, space means terminate parsing */
)
{
	if (cp == NULL)
		return NULL;
	if (!case_sensitive_flag) {
		str_tolower(cp);
	}
	cp = parse_section(equation, np, cp, allow_space);
	return cp;
}

/*
 * Parse variable name string pointed to by "cp".
 * The variable name is converted to Mathomatic format and stored in "*vp".
 *
 * If the variable is not special and never existed before, it is created.
 *
 * Return new string position if successful.
 * Display error message and return NULL on failure.
 */
char *
parse_var (long *vp, char *cp)
{
	int	i, j;
	long	vtmp;
	char	buf[MAX_VAR_LEN+1];
	char	*cp1;
	int	len;
	int	level;		/* parentheses level */
	int	(_cdecl *strcmpfunc) (char const *, char const *);

	if (case_sensitive_flag) {
		strcmpfunc = strcmp;
	} else {
		strcmpfunc = strcasecmp;
	}
	if (!isvarchar(*cp) || paren_increment(*cp) < 0) {
		error(_("Invalid variable."));
		return(NULL);	/* variable name must start with a valid variable character */
	}
	for (level = 0, cp1 = cp, i = 0; *cp1;) {
		if (level <= 0 && !isvarchar(*cp1)) {
			break;
		}
		j = paren_increment(*cp1);
		level += j;
		if (level < 0)
			break;
		if (i >= MAX_VAR_LEN) {
			error(_("Variable name too long."));
			return(NULL);
		}
		buf[i++] = *cp1++;
		if (j == -1 && level <= 0)
			break;
	}
	buf[i] = '\0';
	if (level > 0) {
		error(_("Unmatched parenthesis: missing )"));
		return(NULL);
	}

	if (strcasecmp(buf, NAN_NAME) == 0) {
		warning(_("Attempt to enter NaN (Not a Number); Converted to variable."));
	}
	if (strcasecmp(buf, "inf") == 0 || strcasecmp(buf, INFINITY_NAME) == 0) {
		error(_("Infinity cannot be used as a variable."));
		return(NULL);
	} else if ((*strcmpfunc)(buf, "sign") == 0) {
		vtmp = SIGN;
	} else {
		if (strncasecmp(cp, "i#", 2) == 0) {
			*vp = IMAGINARY;
			return(cp + 2);
		}
		if (strncasecmp(cp, "e#", 2) == 0) {
			*vp = V_E;
			return(cp + 2);
		}
		if (strncasecmp(cp, "pi#", 3) == 0) {
			*vp = V_PI;
			return(cp + 3);
		}
		for (level = 0, cp1 = cp, i = 0; *cp1;) {
			if (level <= 0 && !isvarchar(*cp1) && !isdigit(*cp1)) {
				break;
			}
			j = paren_increment(*cp1);
			level += j;
			if (level < 0)
				break;
			if (i >= MAX_VAR_LEN) {
				error(_("Variable name too long."));
				return(NULL);
			}
			buf[i++] = *cp1++;
			if (j == -1 && level <= 0)
				break;
		}
		if (i <= 0) {
			error(_("Empty variable name parsed!"));
			return(NULL);
		}
		buf[i] = '\0';
		if (level > 0) {
			error(_("Unmatched parenthesis: missing )"));
			return(NULL);
		}
		if ((*strcmpfunc)(buf, "i") == 0) {
			*vp = IMAGINARY;
			return(cp1);
		}
		if ((*strcmpfunc)(buf, "e") == 0) {
			*vp = V_E;
			return(cp1);
		}
		if ((*strcmpfunc)(buf, "pi") == 0) {
			*vp = V_PI;
			return(cp1);
		}
		if (is_all(buf)) {
			error(_("\"all\" is a reserved word and may not be used as a variable name."));
			return(NULL);
		}
		vtmp = 0;
		for (i = 0; var_names[i]; i++) {
			if ((*strcmpfunc)(buf, var_names[i]) == 0) {
				vtmp = i + VAR_OFFSET;
				break;
			}
		}
		if (vtmp == 0) {
			if (i >= (MAX_VAR_NAMES - 1)) {
				error(_("Maximum number of variable names reached."));
#if	!SILENT
				printf(_("Please restart or use \"clear all\".\n"));
#endif
				return(NULL);
			}
			len = strlen(buf) + 1;
			var_names[i] = (char *) malloc(len);
			if (var_names[i] == NULL) {
				error(_("Out of memory (can't malloc(3) variable name)."));
				return(NULL);
			}
			blt(var_names[i], buf, len);
			vtmp = i + VAR_OFFSET;
			var_names[i+1] = NULL;
		}
		*vp = vtmp;
		return cp1;
	}
/* for "sign" variables: */
	if (isdigit(*cp1)) {
		j = strtol(cp1, &cp1, 10);
		if (j < 0 || j > MAX_SUBSCRIPT) {
			error(_("Maximum subscript exceeded in special variable name."));
			return(NULL);
		}
		if (vtmp == SIGN) {
			sign_array[j+1] = true;
		}
		vtmp += ((long) (j + 1)) << VAR_SHIFT;
	} else if (vtmp == SIGN) {
		sign_array[0] = true;
	}
	*vp = vtmp;
	return cp1;
}

#if	!LIBRARY
/*
 * Remove trailing spaces from a string.
 */
void
remove_trailing_spaces (char *cp)
{
	int	i;

	i = strlen(cp) - 1;
	while (i >= 0 && isspace(cp[i])) {
		cp[i] = '\0';
		i--;
	}
}

/*
 * This should be called for all line input.
 * Set point_flag to true if pointing to the input error will work for the passed string.
 * Truncate string to the actual content.
 *
 * Return true if anything but white space was cut off.
 */
int
set_error_level (
    char *cp	/* input string */
)
{
	char	*cp1;
	int	len;
	int	cut = false;

	point_flag = true;
/* handle comments, line breaks, and the DOS EOF character (control-Z) by truncating the string where found */
	cp1 = cp;
	while ((cp1 = strpbrk(cp1, ";\n\r\032"))) {
		if (cp1 > cp && *(cp1 - 1) == '\\') {
			if (*cp1 == ';') {
/* skip backslash escaped semicolon */
				point_flag = false;
				len = strlen(cp1);
				blt(cp1 - 1, cp1, len + 1);
				continue;
			}
		}
		break;
	}
	if (cp1) {
		cut = (cp1[strspn(cp1, "; \t\f\n\r\032")] != '\0');
		*cp1 = '\0';
	}
	remove_trailing_spaces(cp);
/* set point_flag to false if non-printable characters encountered */
	for (cp1 = cp; *cp1; cp1++) {
		if (!isprint((unsigned char) *cp1)) {
			point_flag = false;
		}
	}
	return cut;
}
#endif

/*
 * Same as strtod(3), but the decimal point is always '.',
 * whatever locale the program using this code has set.
 */
double
str_to_double (
    const char *cp,	/* string to convert */
    char **endp		/* returned position after the number, or NULL */
)
{
	const char	*point = localeconv()->decimal_point;
	const char	*start, *p, *dot = NULL;
	char		*buf, *end;
	size_t		len, point_len;
	double		d;

	if (strcmp(point, ".") == 0)
		return strtod(cp, endp);
/* Find the extent of the number, then convert a copy that has the decimal point of the locale. */
	for (start = cp; isspace((unsigned char) *start); start++)
		;
	p = start;
	if (*p == '+' || *p == '-')
		p++;
	if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')
	    && (isxdigit((unsigned char) p[2]) || (p[2] == '.' && isxdigit((unsigned char) p[3])))) {
		for (p += 2; isxdigit((unsigned char) *p) || (*p == '.' && dot == NULL); p++) {
			if (*p == '.')
				dot = p;
		}
		if ((*p == 'p' || *p == 'P')
		    && isdigit((unsigned char) p[(p[1] == '+' || p[1] == '-') ? 2 : 1])) {
			for (p += 2; isdigit((unsigned char) *p); p++)
				;
		}
	} else if (isdigit((unsigned char) *p) || (*p == '.' && isdigit((unsigned char) p[1]))) {
		for (; isdigit((unsigned char) *p) || (*p == '.' && dot == NULL); p++) {
			if (*p == '.')
				dot = p;
		}
		if ((*p == 'e' || *p == 'E')
		    && isdigit((unsigned char) p[(p[1] == '+' || p[1] == '-') ? 2 : 1])) {
			for (p += 2; isdigit((unsigned char) *p); p++)
				;
		}
	}
	if (dot == NULL && *p != point[0])
		return strtod(cp, endp);	/* the locale makes no difference */
	len = p - start;
	point_len = strlen(point);
	buf = (char *) malloc(len + point_len + 1);
	if (buf == NULL) {
		error(_("Out of memory (can't malloc(3))."));
		longjmp(jmp_save, 2);
	}
	if (dot) {
		memcpy(buf, start, dot - start);
		memcpy(&buf[dot - start], point, point_len);
		memcpy(&buf[dot - start + point_len], dot + 1, p - (dot + 1));
		len += point_len - 1;
	} else {
		memcpy(buf, start, len);
	}
	buf[len] = '\0';
	d = strtod(buf, &end);
	if (endp)
		*endp = (char *) (end == buf ? cp : p);
	free(buf);
	return d;
}

/*
 * Return true if passed variable "v" is a constant.
 * Return value of constant in "*dp".
 */
int
var_is_const (long v, double *dp)
{
	if (v == V_E) {
		if (dp)
			*dp = M_E;
		return true;
	}
	if (v == V_PI) {
		if (dp)
			*dp = M_PI;
		return true;
	}
	return false;
}

/*
 * Substitute E and PI variables with their respective constants.
 *
 * Return true if anything was substituted (therefore approximated).
 */
int
subst_constants (token_type *equation, int *np)
{
	int	i;
	int	modified = false;
	double	d;

	for (i = 0; i < *np; i += 2) {
		if (equation[i].kind == VARIABLE) {
			if (var_is_const(equation[i].token.variable, &d)) {
				equation[i].kind = CONSTANT;
				equation[i].token.constant = d;
				modified = true;
			}
		}
	}
	return modified;
}

#ifndef	my_strlcpy
/*
 * A very efficient strlcpy(), which isn't available in some distributions, hence this code.
 *
 * Copy up to (n - 1) characters from string in src
 * to dest and null-terminate the result.
 *
 * Return length of src.
 */
int
my_strlcpy (char *dest, const char *src, int n)
{
	int	len, len_src;

	len_src = strlen(src);
	if (n > 0) {
		len = min(n - 1, len_src);
		memmove(dest, src, len);
		dest[len] = '\0';
	}
	return len_src;
}
#endif
