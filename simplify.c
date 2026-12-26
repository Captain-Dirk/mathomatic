/*
 * Mathomatic simplifying routines.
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
 * MAX_COMPARE_TERMS defines the maximum number of terms
 * on the same level of parentheses that can be compared.
 * Most of the stack usage is related this value.
 * Space for this many pointers is reserved on the stack
 * with each level of parentheses while comparing two expressions.
 */
#define	MAX_COMPARE_TERMS	(DEFAULT_N_TOKENS / 6)

static int org_recurse(token_type *equation, int *np, int loc, int level, int *elocp);
static int const_recurse(token_type *equation, int *np, int loc, int level, int iflag);
static int compare_recurse(token_type *p1, int n1, int l1, token_type *p2, int n2, int l2, int *diff_signp, int base);

/* Operands of the second expression in compare_recurse(), those of all recursion levels one after the other: */
static token_type	*compare_operands[MAX_COMPARE_TERMS];	/* operand pointer array */
static char		compare_used[MAX_COMPARE_TERMS];	/* operand used flag array */
static int order_recurse(token_type *equation, int *np, int loc, int level);

/*
 * Fix up levels of parentheses in an equation side.
 * Remove unnecessary parentheses and put similar operators on the same level.
 *
 * This is the inner-most loop in Mathomatic, make it fast.
 */
void
organize (
    token_type *equation,	/* equation side pointer */
    int *np			/* pointer to length of equation side */
)
{
#if	DEBUG
	if (equation == NULL || np == NULL) {
		error_bug("NULL pointer passed to organize().");
	}
#endif
	if (*np <= 0 || (*np & 1) == 0) {
		error_bug("Internal error: organize() called with bad expression size.");
	}
	if (*np > n_tokens) {
		error_bug("Internal error: expression array overflow detected in organize().");
	}
	org_recurse(equation, np, 0, 1, NULL);
}

static inline void
org_up_level (token_type *bp, token_type *ep, int level, int invert)
{
	if (invert) {
		for (; bp <= ep; bp++) {
			bp->level--;
			if (bp->level == level && bp->kind == OPERATOR) {
				switch (bp->token.operatr) {
				case PLUS:
					bp->token.operatr = MINUS;
					break;
				case MINUS:
					bp->token.operatr = PLUS;
					break;
				case TIMES:
					bp->token.operatr = DIVIDE;
					break;
				case DIVIDE:
					bp->token.operatr = TIMES;
					break;
				}
			}
		}
	} else {
		for (; bp <= ep; bp++) {
			bp->level--;
		}
	}
}

/*
 * Recurse through every sub-expression in "equation", starting at "loc",
 * moving up levels to "level" of parentheses.
 */
static int
org_recurse (
    token_type *equation,	/* equation side pointer */
    int *np,			/* pointer to length of equation side */
    int loc,
    int level,
    int *elocp
)
{
	token_type	*p1, *bp, *ep;
	int		op, sub_op;
	int		i;
	int		eloc;
	int		sub_eloc;
	int		min1;
	int		invert;

	bp = &equation[loc];
	ep = &equation[*np];
	min1 = bp->level;
	for (p1 = bp + 1; p1 < ep; p1 += 2) {
		if (p1->level < min1) {
			if (p1->level < level)
				break;
			min1 = p1->level;
		}
	}
	ep = p1;
	eloc = (ep - equation) - 1;
	if (elocp)
		*elocp = eloc;
	if (eloc == loc) {
		bp->level = max(level - 1, 1);
		return 0;
	}
	if (min1 > level) {
		for (p1 = bp; p1 < ep; p1++)
			p1->level -= min1 - level;
	}
	op = 0;
	for (p1 = bp + 1; p1 < ep; p1 += 2) {
		if (p1->level == level) {
			op = p1->token.operatr;
			break;
		}
	}
	for (i = loc; i <= eloc; i += 2) {
		if (equation[i].level > level) {
			sub_op = org_recurse(equation, np, i, level + 1, &sub_eloc);
			switch (sub_op) {
			case PLUS:
			case MINUS:
				if (op != PLUS && op != MINUS)
					break;
				invert = (i - 1 >= loc && equation[i-1].token.operatr == MINUS);
				org_up_level(&equation[i], &equation[sub_eloc], level, invert);
				break;
			case TIMES:
			case DIVIDE:
				if (op != TIMES && op != DIVIDE)
					break;
				invert = (i - 1 >= loc && equation[i-1].token.operatr == DIVIDE);
				org_up_level(&equation[i], &equation[sub_eloc], level, invert);
				break;
			}
			i = sub_eloc;
		}
	}
	return op;
}

/*
 * Return the value of a function, NaN if it is not real.
 */
double
function_value (int op, double d)
{
	switch (op) {
	case LOGARITHM:
		return log(d);
	case NORMCDF:
		return normal_below(d);
	case NORMINV:
		return normal_inverse(d);
	case ARCSINH:
		return asinh(d);
	case LAMBERTW:
		return lambert_w(d);
	case LAMBERTWM1:
		return lambert_w_lower(d);
	case DIGAMMA:
		return digamma_of(d);
	case SINE:
		return sin(d);
	case COSINE:
		return cos(d);
	case TANGENT:
		return tan(d);
	case ARCSINE:
		return asin(d);
	case ARCCOSINE:
		return acos(d);
	case ARCTANGENT:
		return atan(d);
	}
	return NAN;
}

/*
 * Return the inverse of a function operator.
 */
int
inverse_function (int op)
{
	switch (op) {
	case NORMCDF:
		return NORMINV;
	case NORMINV:
		return NORMCDF;
	case SINE:
		return ARCSINE;
	case COSINE:
		return ARCCOSINE;
	case TANGENT:
		return ARCTANGENT;
	case ARCSINE:
		return SINE;
	case ARCCOSINE:
		return COSINE;
	case ARCTANGENT:
		return TANGENT;
	}
	return 0;
}

/*
 * Replace the part of an expression from "start" to "end", which is in parentheses or a single operand,
 * with the "n" tokens in scratch[].
 */
void
replace_part (token_type *equation, int *np, int start, int end, int n)
{
	int	i, level;

	if (*np + n - (end - start) > n_tokens)
		error_huge();
	level = min_level(&equation[start], end - start) - min_level(scratch, n);
	if (end - start == 1)
		level++;	/* the level of a single operand is that of the operator next to it */
	blt(&equation[start+n], &equation[end], (*np - end) * sizeof(token_type));
	*np += n - (end - start);
	for (i = 0; i < n; i++) {
		equation[start+i] = scratch[i];
		equation[start+i].level += level;
	}
}

/*
 * Set the part of an expression from "start" to "end" to the constant "d".
 */
void
set_part (token_type *equation, int *np, int start, int end, double d)
{
	int	n = 0;

	put_constant(scratch, &n, d, 1);
	replace_part(equation, np, start, end, n);
}

/*
 * Return true if an expression is a number times pi, which is stored in "*dp".
 */
static int
multiple_of_pi (token_type *p, int n, double *dp)
{
	int	i, found = false, divide;
	double	d = 1.0;

	for (i = 0; i < n; i += 2) {
		divide = false;
		if (i > 0) {
			if (p[i-1].level != p[1].level || (p[i-1].token.operatr != TIMES && p[i-1].token.operatr != DIVIDE))
				return false;
			divide = (p[i-1].token.operatr == DIVIDE);
		}
		if (p[i].kind == CONSTANT) {
			d = divide ? d / p[i].token.constant : d * p[i].token.constant;
		} else {
			if (found || divide || p[i].token.variable != V_PI)
				return false;
			found = true;
		}
	}
	*dp = d;
	return found && isfinite(d);
}

/*
 * Put the exact value of a trigonometric function of "d" times pi in scratch[].
 *
 * Return the number of tokens, 0 if there is no simple value.
 */
static int
exact_value (int op, double d)
{
	int	n = 0;
	double	square;

	d = fmod(d, 2.0) * 12.0;
	if (fabs(d - my_round(d)) > 1.0e-10)
		return 0;
	d = function_value(op, my_round(d) * M_PI / 12.0);
	square = my_round(12.0 * d * d) / 12.0;		/* the square of all simple values is a multiple of 1/12 */
	if (fabs(d * d - square) > 1.0e-10 || square > 3.0)
		return 0;
	if (square == 0.0 || square == 0.25 || square == 1.0) {
		put_constant(scratch, &n, my_round(2.0 * d) / 2.0 + 0.0, 1);	/* not -0 */
		return n;
	}
/* 2^(1/2)/2, 3^(1/2)/2, 3^(1/2)/3, or 3^(1/2): */
	put_constant(scratch, &n, (square == 0.5) ? 2.0 : 3.0, 2);
	put_operation(scratch, &n, POWER, 0.5, 2);
	put_operation(scratch, &n, DIVIDE, copysign((square > 1.0) ? 1.0 : (square < 0.5) ? 3.0 : 2.0, d), 1);
	return n;
}

/*
 * Put the angle for which a trigonometric function has the value in the passed expression in scratch[].
 *
 * Return the number of tokens, 0 if it is not a simple multiple of pi.
 */
static int
exact_angle (int op, token_type *p, int len)
{
	static const double	angles[] = { 0.0, 2.0, 3.0, 4.0, 6.0 };		/* in units of pi/12 */
	double			d, d1, d2, numerator, denominator;
	int			i, n = 0;

	if (approximate_roots || var_count(p, len) || !get_constant(p, len, &d))
		return 0;
	for (i = 0;; i++) {
		if (i >= ARR_CNT(angles))
			return 0;
		d1 = angles[i] * M_PI / 12.0;
		d2 = (op == ARCTANGENT) ? tan(d1) : sin(d1);
		if (fabs(fabs(d) - d2) <= 4.0 * DBL_EPSILON * d2)
			break;
	}
	d1 = (d < 0.0) ? -angles[i] : angles[i];
	if (op == ARCCOSINE)
		d1 = 6.0 - d1;
	f_to_fraction(d1 / 12.0, &numerator, &denominator);
	put_variable(scratch, &n, V_PI, 1);
	put_operation(scratch, &n, TIMES, numerator, 1);
	put_operation(scratch, &n, DIVIDE, denominator, 1);
	return n;
}

/*
 * Put a function of an inverse function in scratch[], like (1-x^2)^(1/2) for cos(asin(x)).
 *
 * Return the number of tokens.
 */
static int
function_of_inverse (int op, int inverse, token_type *p, int len)
{
	int	n = 0;
	int	invert;		/* true for the reciprocal of the root */

	if (inverse_function(op) == inverse) {
		put_expression(scratch, &n, p, len, 1);
		return n;
	}
	invert = (inverse == ARCTANGENT || (op == TANGENT && inverse == ARCSINE));
/* sin(atan(x)), tan(asin(x)), and tan(acos(x)) also have a factor of x or 1/x: */
	if (op == TANGENT && inverse == ARCCOSINE) {
		put_constant(scratch, &n, 1.0, 1);
		put_operator(scratch, &n, DIVIDE, 1);
		put_expression(scratch, &n, p, len, 2);
	} else if (op == TANGENT || (op == SINE && inverse == ARCTANGENT)) {
		put_expression(scratch, &n, p, len, 2);
	} else {
		put_constant(scratch, &n, 1.0, 1);
	}
	put_operator(scratch, &n, invert ? DIVIDE : TIMES, 1);
	put_constant(scratch, &n, 1.0, 3);
	put_operator(scratch, &n, (inverse == ARCTANGENT) ? PLUS : MINUS, 3);
	put_expression(scratch, &n, p, len, 5);
	put_operation(scratch, &n, POWER, 2.0, 4);
	put_operation(scratch, &n, POWER, 0.5, 2);
	return n;
}

/*
 * Return true if an expression is a product with a negative number, or such a number.
 */
static int
is_negative (token_type *p, int n)
{
	part_type	parts[MAX_PARTS];
	int		i, negative = false;

	for (i = split_parts(p, 0, n, TIMES, DIVIDE, parts) - 1; i >= 0; i--) {
		if (parts[i].end == parts[i].start + 1 && p[parts[i].start].kind == CONSTANT && p[parts[i].start].token.constant < 0.0)
			negative = !negative;
	}
	return negative;
}

/*
 * Simplify a function of a sum that contains a multiple of pi/2, which is removed from the sum, like sin(x+pi) to -sin(x).
 * The function is from "start" to the operator at "loc".
 *
 * Return true if expression was modified.
 */
static int
shift_angle (token_type *equation, int *np, int start, int loc)
{
	part_type	terms[MAX_PARTS];
	int		i, n, n_terms, turns, op = equation[loc].token.operatr;
	double		d;

	n_terms = split_parts(equation, start, loc, PLUS, MINUS, terms);
	for (i = 0; n_terms > 1 && i < n_terms; i++) {
		n = terms[i].end - terms[i].start;
		if (!multiple_of_pi(&equation[terms[i].start], n, &d))
			continue;
		d = fmod(((terms[i].op == MINUS) ? -d : d) * 2.0, 4.0);
		if (fmod(d, 1.0) != 0.0)
			continue;
		turns = ((int) d + 4) % 4;		/* by pi/2 */
		set_part(equation, np, terms[i].start, terms[i].end, 0.0);
		loc -= n - 1;
		n = 0;
		if (op == TANGENT) {
			put_constant(scratch, &n, (turns & 1) ? -1.0 : 1.0, 1);
			put_operator(scratch, &n, (turns & 1) ? DIVIDE : TIMES, 1);
		} else {
			put_constant(scratch, &n, (((op == COSINE) ? turns + 1 : turns) & 2) ? -1.0 : 1.0, 1);
			put_operator(scratch, &n, TIMES, 1);
			if (turns & 1)
				op = (op == SINE) ? COSINE : SINE;
		}
		put_expression(scratch, &n, &equation[start], loc - start, 3);
		put_operation(scratch, &n, op, 1.0, 2);
		replace_part(equation, np, start, loc + 2, n);
		return true;
	}
	return false;
}

/*
 * If an expression is the sine, cosine, or tangent of something to the power of a number,
 * set "*locp" to the location of the function operator, and "*powerp" to the exponent.
 */
static int
function_power (token_type *equation, int start, int end, int *locp, double *powerp)
{
	int	loc;

	*powerp = 1.0;
	loc = outer_operator(equation, start, end);
	if (loc && loc == end - 2 && equation[loc].token.operatr == POWER && equation[loc+1].kind == CONSTANT) {
		*powerp = equation[loc+1].token.constant;
		end = loc;
		loc = outer_operator(equation, start, end);
	}
	*locp = loc;
	return loc && IS_ANGLE(equation[loc].token.operatr);
}

/*
 * Simplify sin(x)/cos(x) to tan(x), and the like, in the product from "start" to "end".
 * The first function is the one at "loc".
 *
 * Return true if expression was modified.
 */
static int
simp_trig_product (token_type *equation, int *np, int start, int end, int loc)
{
	part_type	factors[MAX_PARTS];
	int		i, j, n, loc2, op1, op2, new_op, diff_sign;
	double		power1, power2;

	n = split_parts(equation, start, end, TIMES, DIVIDE, factors);
	for (i = 0; i < n && factors[i].end <= loc; i++)
		;
	if (i >= n || !function_power(equation, factors[i].start, factors[i].end, &loc2, &power1) || loc2 != loc)
		return false;
	op1 = equation[loc].token.operatr;
	for (j = 0; j < n; j++) {
		if (j == i || !function_power(equation, factors[j].start, factors[j].end, &loc2, &power2))
			continue;
		op2 = equation[loc2].token.operatr;
		if (factors[i].op != factors[j].op)
			power2 = -power2;
		if (op1 == SINE && op2 == COSINE && power1 == -power2 && (power1 > 0.0) == (factors[i].op != DIVIDE))
			new_op = TANGENT;	/* but cos(x)/sin(x) isn't 1/tan(x), it is zero for pi/2 */
		else if (op1 == TANGENT && op2 == COSINE && power1 == power2)
			new_op = SINE;
		else if (op1 == SINE && op2 == TANGENT && power1 == -power2)
			new_op = COSINE;
		else
			continue;
		if (!se_compare(&equation[factors[i].start], loc - factors[i].start,
		    &equation[factors[j].start], loc2 - factors[j].start, &diff_sign) || (diff_sign && op2 == TANGENT))
			continue;
		equation[loc].token.operatr = new_op;
		set_part(equation, np, factors[j].start, factors[j].end, 1.0);
		return true;
	}
	return false;
}

/*
 * Find sin(x)^2 or cos(x)^2 in a term of a sum, and append the term without it to scratch[].
 *
 * Return the location of the function operator, or 0 if there is none, then scratch[] has the whole term.
 */
static int
split_square (token_type *equation, part_type *term, int *startp, int *np)
{
	part_type	factors[MAX_PARTS];
	int		i, n, loc, found = 0;
	double		power;

	n = split_parts(equation, term->start, term->end, TIMES, DIVIDE, factors);
	if (n == 0) {
		put_expression(scratch, np, &equation[term->start], term->end - term->start, 1);
		return 0;
	}
	put_constant(scratch, np, 1.0, 1);
	for (i = 0; i < n; i++) {
		if (!found && factors[i].op == TIMES && function_power(equation, factors[i].start, factors[i].end, &loc, &power)
		    && power == 2.0 && equation[loc].token.operatr != TANGENT) {
			found = loc;
			*startp = factors[i].start;
			continue;
		}
		put_operator(scratch, np, factors[i].op, 1);
		put_expression(scratch, np, &equation[factors[i].start], factors[i].end - factors[i].start,
		    (factors[i].end - factors[i].start == 1) ? 1 : 2);
	}
	return found;
}

/*
 * Simplify a*sin(x)^2+a*cos(x)^2 to a, and a-a*sin(x)^2 to a*cos(x)^2, in the sum from "start" to "end".
 * The first square is that of the function at "loc".
 *
 * Return true if expression was modified.
 */
static int
simp_trig_sum (token_type *equation, int *np, int start, int end, int loc)
{
	part_type	terms[MAX_PARTS];
	int		i, j, n, n1 = 0, n2, loc2, start1, start2, diff_sign, shift;

	n = split_parts(equation, start, end, PLUS, MINUS, terms);
	for (i = 0; i < n && terms[i].end <= loc; i++)
		;
	if (i >= n || split_square(equation, &terms[i], &start1, &n1) != loc)
		return false;
	for (j = 0; j < n; j++) {
		if (j == i)
			continue;
		n2 = n1;
		loc2 = split_square(equation, &terms[j], &start2, &n2);
		if (loc2 && (equation[loc].token.operatr == equation[loc2].token.operatr
		    || !se_compare(&equation[start1], loc - start1, &equation[start2], loc2 - start2, &diff_sign)))
			continue;
		if (!se_compare(scratch, n1, &scratch[n1], n2 - n1, &diff_sign))
			continue;
		if (terms[i].op != terms[j].op)
			diff_sign = !diff_sign;
		if (diff_sign != (loc2 == 0))
			continue;
		if (loc2) {
			n2 = n1;		/* the term without the square */
		} else {			/* times the other square */
			blt(scratch, &scratch[n1], (n2 - n1) * sizeof(token_type));
			n2 -= n1;
			for (n1 = 0; n1 < n2; n1++)
				scratch[n1].level++;
			put_operator(scratch, &n2, TIMES, 1);
			put_expression(scratch, &n2, &equation[start1], loc - start1, 4);
			put_operation(scratch, &n2, (equation[loc].token.operatr == SINE) ? COSINE : SINE, 1.0, 3);
			put_operation(scratch, &n2, POWER, 2.0, 2);
			n1 = i;			/* it replaces the other term */
			i = j;
			j = n1;
		}
		shift = (j > i) ? n2 - (terms[i].end - terms[i].start) : 0;
		replace_part(equation, np, terms[i].start, terms[i].end, n2);
		set_part(equation, np, terms[j].start + shift, terms[j].end + shift, 0.0);
		return true;
	}
	return false;
}

/*
 * Extend the range from "*startp" to "*endp" to the expression in parentheses around it.
 *
 * Return an operator of that, 0 if there is nothing around it.
 */
static int
enclosing_operator (token_type *equation, int n, int *startp, int *endp)
{
	int	start = *startp, end = *endp, level = 0, op = 0;

	if (start > 0) {
		level = equation[start-1].level;
		op = equation[start-1].token.operatr;
	}
	if (end < n && equation[end].level > level) {
		level = equation[end].level;
		op = equation[end].token.operatr;
	}
	if (op == 0)
		return 0;
	for (; start > 0 && equation[start-1].level >= level; start--)
		;
	for (; end < n && equation[end].level >= level; end++)
		;
	*startp = start;
	*endp = end;
	return op;
}

/*
 * Return true if there is a sum anywhere in an expression.
 */
static int
has_sum (token_type *p, int n)
{
	int	i;

	for (i = 1; i < n; i += 2) {
		if (p[i].token.operatr == PLUS || p[i].token.operatr == MINUS)
			return true;
	}
	return false;
}

/*
 * If part of an expression is e^x or 1/e^x, return 1 or -1, and store where x starts, which goes to the end of the part.
 */
int
exponent_of_e (token_type *p, int start, int end, int *exponentp)
{
	int	loc, sign = 1;

	loc = outer_operator(p, start, end);
	if (loc == start + 1 && p[loc].token.operatr == DIVIDE && p[start].kind == CONSTANT && p[start].token.constant == 1.0) {
		sign = -1;
		start = loc + 1;
		loc = outer_operator(p, start, end);
	}
	if (loc != start + 1 || p[loc].token.operatr != POWER || p[start].kind != VARIABLE || p[start].token.variable != V_E)
		return 0;
	*exponentp = loc + 1;
	return sign;
}

/*
 * If the expression is the hyperbolic sine of something, like (e^x-1/e^x)/2, put what it is of into scratch[].
 *
 * Return its length, otherwise 0.
 */
static int
argument_of_sinh (token_type *p, int len)
{
	part_type	terms[MAX_PARTS];
	int		signs[2], exponents[2];
	int		i, n = 0, diff_sign;

	if (outer_operator(p, 0, len) != 1 || p[1].token.operatr != TIMES || p[0].kind != CONSTANT || p[0].token.constant != 0.5
	    || split_parts(p, 2, len, PLUS, MINUS, terms) != 2 || terms[1].op != MINUS)
		return 0;
	for (i = 0; i < 2; i++) {
		signs[i] = exponent_of_e(p, terms[i].start, terms[i].end, &exponents[i]);
		if (signs[i] == 0)
			return 0;
	}
	if (!se_compare(&p[exponents[0]], terms[0].end - exponents[0], &p[exponents[1]], terms[1].end - exponents[1], &diff_sign)
	    || (signs[0] == signs[1]) != (diff_sign != 0))
		return 0;
	put_expression(scratch, &n, &p[exponents[0]], terms[0].end - exponents[0], 2);
	put_operation(scratch, &n, TIMES, signs[0], 1);
	return n;
}

/*
 * Simplify asinh(), trigonometric functions, and those of the normal distribution.
 *
 * Return true if expression was modified.
 */
static int
simp_function (token_type *equation, int *np)
{
	int		i, j, k, n, op, start, start2, end, level, squared, diff_sign;
	double		d;
	part_type	factors[MAX_PARTS];

	for (i = 1; i < *np; i += 2) {
		op = equation[i].token.operatr;
		if (!IS_FUNCTION(op) || op == LOGARITHM)
			continue;
		if (!get_operands(equation, *np, i, &start, &end))
			continue;		/* something like x sin cos without parentheses */
		n = 0;
		if (op == ARCSINH) {
			n = argument_of_sinh(&equation[start], i - start);
		} else if (!IS_TRIG(op)) {	/* norminv(normcdf(x)) = normcdf(norminv(x)) = x */
			j = outer_operator(equation, start, i);
			if (j == i - 2 && equation[j].token.operatr == inverse_function(op))
				put_expression(scratch, &n, &equation[start], j - start, 1);
		} else if (!IS_ANGLE(op)) {
			n = exact_angle(op, &equation[start], i - start);
		} else if (multiple_of_pi(&equation[start], i - start, &d)) {
			n = exact_value(op, d);
		} else if ((j = outer_operator(equation, start, i)) == i - 2 && IS_TRIG(equation[j].token.operatr)
		    && !IS_ANGLE(equation[j].token.operatr)) {
			n = function_of_inverse(op, equation[j].token.operatr, &equation[start], j - start);
		}
		if (n) {
			replace_part(equation, np, start, end, n);
			return true;
		}
		if (IS_ANGLE(op) && shift_angle(equation, np, start, i))
			return true;
		if (op == COSINE) {		/* cos(sign*x) = cos(x) */
			for (j = split_parts(equation, start, i, TIMES, DIVIDE, factors) - 1; j >= 0; j--) {
				if (factors[j].end == factors[j].start + 1 && equation[factors[j].start].kind == VARIABLE
				    && (equation[factors[j].start].token.variable & VAR_MASK) == SIGN)
					break;
			}
			if (j >= 0) {
				set_part(equation, np, factors[j].start, factors[j].end, 1.0);
				return true;
			}
		}
/* f(-x) is f(x) for the cosine, 1-f(x) for normcdf, otherwise -f(x): */
		if (op == ARCCOSINE || op == NORMINV || op == LAMBERTW || op == LAMBERTWM1 || op == DIGAMMA)
			continue;
		if (op != NORMCDF && is_negative(&equation[start], i - start)) {
			put_constant(scratch, &n, (op == COSINE) ? 1.0 : -1.0, 1);
			put_operator(scratch, &n, TIMES, 1);
			put_constant(scratch, &n, -1.0, 3);
			put_operator(scratch, &n, TIMES, 3);
			put_expression(scratch, &n, &equation[start], i - start, 4);
			put_operation(scratch, &n, op, 1.0, 2);
			replace_part(equation, np, start, end, n);
			return true;
		}
/* Something like a-b and b-a, for a product with a negative number this has just been done: */
		for (j = (op == NORMCDF || has_sum(&equation[start], i - start)) ? i + 2 : *np; j < *np; j += 2) {
			if (equation[j].token.operatr != op || !get_operands(equation, *np, j, &start2, &k) || start2 <= i
			    || !se_compare(&equation[start], i - start, &equation[start2], j - start2, &diff_sign) || !diff_sign)
				continue;
			put_constant(scratch, &n, (op == COSINE || op == NORMCDF) ? 1.0 : -1.0, 1);
			put_operator(scratch, &n, (op == NORMCDF) ? MINUS : TIMES, 1);
			put_expression(scratch, &n, &equation[start], i - start, 3);
			put_operation(scratch, &n, op, 1.0, 2);
			replace_part(equation, np, start2, k, n);
			return true;
		}
		if (!IS_ANGLE(op))
			continue;
/* Look at the product and the sum it is in: */
		squared = false;
		level = (end < *np) ? equation[end].level : 0;
		if (level && equation[end].token.operatr == POWER && equation[end+1].level == level && equation[end+1].kind == CONSTANT
		    && (start == 0 || equation[start-1].level < level) && (end + 2 >= *np || equation[end+2].level < level)) {
			squared = (op != TANGENT && equation[end+1].token.constant == 2.0);
			end += 2;
		}
		k = enclosing_operator(equation, *np, &start, &end);
		if (k == TIMES || k == DIVIDE) {
			if (op != COSINE && simp_trig_product(equation, np, start, end, i))
				return true;
			if (squared)
				k = enclosing_operator(equation, *np, &start, &end);
		}
		if (squared && (k == PLUS || k == MINUS) && simp_trig_sum(equation, np, start, end, i))
			return true;
	}
	return false;
}

/*
 * If the operator at "i" is the one of e^x, find a function in x that can be simplified together with it:
 * a logarithm that is not part of anything but a product, or an asinh() only times a constant.
 *
 * Return the location of the function and where its operand starts, and where x ends, otherwise 0.
 */
static int
function_in_exponent (token_type *equation, int n, int i, int *startp, int *endp)
{
	part_type	factors[MAX_PARTS];
	int		j, k, constants, end, level = equation[i].level;

	if (equation[i].token.operatr != POWER || equation[i-1].kind != VARIABLE || equation[i-1].token.variable != V_E
	    || (i > 1 && equation[i-2].level >= level))
		return 0;
	for (end = i + 1; end < n && equation[end].level > level; end++)
		;
	if (end < n && equation[end].level == level)
		return 0;	/* something like e^x^y */
	*endp = end;
	n = split_parts(equation, i + 1, end, TIMES, DIVIDE, factors);
	for (constants = k = 0; k < n; k++) {
		constants += (factors[k].end == factors[k].start + 1 && equation[factors[k].start].kind == CONSTANT);
	}
	for (k = 0; k < n; k++) {
		j = outer_operator(equation, factors[k].start, factors[k].end);
		if (j && factors[k].op == TIMES && (equation[j].token.operatr == LOGARITHM
		    || (equation[j].token.operatr == ARCSINH && constants == n - 1))) {
			*startp = factors[k].start;
			return j;
		}
	}
	return 0;
}

/*
 * Replace the e of e^x at "i" with what the function in x at "loc" is the logarithm of, and that function with 1.
 */
static void
replace_e (token_type *equation, int *np, int i, int start, int loc)
{
	int	n = 0;

	if (equation[loc].token.operatr == ARCSINH)
		put_with_root(scratch, &n, &equation[start], loc - start, PLUS, 1);
	else
		put_expression(scratch, &n, &equation[start], loc - start, 1);
	replace_part(equation, np, i - 1, i, n);
	set_part(equation, np, start + n - 1, loc + 1 + n, 1.0);
}

/*
 * Return true if something is divided by the operand of a power, which is at "i".
 */
static int
is_divisor (token_type *equation, int i)
{
	return (i > 1 && equation[i-1].token.operatr == DIVIDE && equation[i-1].level == equation[i+1].level - 1);
}

/*
 * Return true if there are both e^x and 1/e^x with an asinh() in x, like in sinh(asinh(y)).
 */
static int
has_asinh_pair (token_type *equation, int n)
{
	int	i, j, k, start, end, end2, diff_sign;

	for (i = 3; i < n; i += 2) {
		k = function_in_exponent(equation, n, i, &start, &end);
		if (k == 0 || equation[k].token.operatr != ARCSINH)
			continue;
		for (j = 1; j < i; j += 2) {
			k = function_in_exponent(equation, n, j, &start, &end2);
			if (k && se_compare(&equation[i+1], end - (i + 1), &equation[j+1], end2 - (j + 1), &diff_sign)
			    && (diff_sign != 0) == (is_divisor(equation, i - 1) == is_divisor(equation, j - 1)))
				return true;
		}
	}
	return false;
}

/*
 * Convert all e^(k*asinh(x)) with a constant k to (x+(x^2+1)^.5)^k. This is inaccurate for large negative x.
 *
 * Return true if equation side was modified.
 */
int
expand_asinh (token_type *equation, int *np)
{
	int	i, j, start, end, modified = false;

	for (i = *np - 2; i > 0; i -= 2) {
		j = function_in_exponent(equation, *np, i, &start, &end);
		if (j && equation[j].token.operatr == ARCSINH) {
			replace_e(equation, np, i, start, j);
			modified = true;
		}
	}
	return modified;
}

/*
 * Simplify ln(e) to 1, ln(e^x) and e^ln(x) to x, and e^(k*ln(x)) to x^k.
 * If there are both e^asinh(x) and 1/e^asinh(x), convert them, because the roots are likely to cancel.
 *
 * Return true if equation side was modified.
 */
static int
simp_log (token_type *equation, int *np)
{
	int	i, j, start, end, level, found = false;

	for (i = 1; i < *np; i += 2) {
		level = equation[i].level;
		switch (equation[i].token.operatr) {
		case LOGARITHM:
/* The operand is e^x if it starts with e, followed by a power operator on the same, lowest level. */
			for (start = i - 1; start > 0 && equation[start-1].level > level; start--)
				;
			if (equation[start].kind != VARIABLE || equation[start].token.variable != V_E)
				continue;
			if (i - start == 1) {		/* ln(e) = 1 */
				set_part(equation, np, start, i + 2, 1.0);
				return true;
			}
			if (equation[start+1].token.operatr != POWER || equation[start+1].level != level + 1)
				continue;
			for (j = start + 3; j < i && equation[j].level > level + 1; j += 2)
				;
			if (j < i)
				continue;	/* something like e^x^y */
			blt(&equation[i], &equation[i+2], (*np - (i + 2)) * sizeof(token_type));
			*np -= 2;
			blt(&equation[start], &equation[start+2], (*np - (start + 2)) * sizeof(token_type));
			*np -= 2;
			return true;
		case ARCSINH:
			found = true;
			break;
		case POWER:
			j = function_in_exponent(equation, *np, i, &start, &end);
			if (j && equation[j].token.operatr == LOGARITHM) {
				replace_e(equation, np, i, start, j);
				return true;
			}
			break;
		}
	}
	return (found && has_asinh_pair(equation, *np) && expand_asinh(equation, np));
}

/*
 * Count the effort, and leave the current operation if there was too much of it, or if it shall be aborted.
 * To be called wherever much time is spent, "n" is about the number of tokens processed.
 */
void
count_work (int n)
{
	if (abort_flag) {
		/* Control-C pressed, gracefully return to main prompt and leave unsimplified */
		abort_flag = false;
#if	DEBUG && !SILENT
		char	*cp, buf[100];

		my_strlcpy(prompt_str, _("Enter debug level, or an empty line to abort the current operation: "), sizeof(prompt_str));
		if ((cp = get_string(buf, sizeof(buf))) == NULL || *cp == '\0') {
			longjmp(jmp_save, 13);
		} else {
			debug_level = decstrtol(cp, NULL);
			printf(_("Debug level set to %d.\n"), debug_level);
		}
#else
		longjmp(jmp_save, 13);
#endif
	}
	work_done += n;
	if (work_limit && work_done > work_limit) {
		error(_("Effort limit exceeded."));
		longjmp(jmp_save, 13);
	}
}

/*
 * The quickest, most basic simplification loop.
 * Just does constant simplification.
 */
void
elim_loop (
    token_type *equation,	/* pointer to the beginning of equation side to simplify */
    int *np			/* pointer to length of equation side */
)
{
	count_work(*np);
	side_debug(6, equation, *np);
	do {
		do {
			do {
				organize(equation, np);
			} while (combine_constants(equation, np, true));
		} while (elim_k(equation, np));
	} while (simp_pp(equation, np) || simp_log(equation, np) || simp_function(equation, np));
	if (reorder(equation, np)) {
		do {
			organize(equation, np);
		} while (elim_k(equation, np));
	}
	side_debug(5, equation, *np);
}

/*
 * Configurable high level simplify routine.
 */
void
simp_ssub (
    token_type *equation,	/* pointer to the beginning of equation side to simplify */
    int *np,			/* pointer to length of equation side */
    long v,			/* variable to factor, 0L or MATCH_ANY to factor all variables */
    double d,			/* factor expressions raised to the power of this if v */
    int power_flag,		/* factor_power() flag */
    int times_flag,		/* factor_times() flag */
    int fc_level		/* factor constants code, passed to factor_constants() */
)
{
	do {
		do {
			do {
				do {
					do {
						do {
							do {
								do {
									elim_loop(equation, np);
								} while (simp2_power(equation, np));
							} while (times_flag && factor_times(equation, np));
						} while (elim_sign(equation, np));
					} while (subtract_itself(equation, np));
				} while (factor_constants(equation, np, fc_level));
			} while (factor_divide(equation, np, v, d));
		} while (factor_plus(equation, np, v, d));
	} while (power_flag && factor_power(equation, np));
}

#if	!LIBRARY
/*
 * Quickly and very basically simplify an equation space.
 * No factoring is done.
 */
void
simp_equation (
    int n	/* equation space number to simplify */
)
{
	if (empty_equation_space(n))
		return;
	simp_loop(lhs[n], &n_lhs[n]);
	if (n_rhs[n] > 0) {
		simp_loop(rhs[n], &n_rhs[n]);
	}
}
#endif

/*
 * For quick, mid-range simplification of an equation side.
 * Trivial factoring is done.
 */
void
mid_simp_side (
    token_type *equation,	/* pointer to the beginning of equation side to simplify */
    int *np			/* pointer to length of equation side */
)
{
	simp_ssub(equation, np, 0L, 1.0, true, true, 6);
}

#if	!LIBRARY
/*
 * For quick, mid-range simplification of an equation space.
 * Trivial factoring is done.
 */
void
mid_simp_equation (
    int n	/* equation space number to simplify */
)
{
	if (empty_equation_space(n))
		return;
	mid_simp_side(lhs[n], &n_lhs[n]);
	if (n_rhs[n] > 0) {
		mid_simp_side(rhs[n], &n_rhs[n]);
	}
}
#endif

/*
 * This function is the mid-range simplifier used by the solver.
 */
void
simps_side (
    token_type *equation,	/* pointer to the beginning of equation side to simplify */
    int *np,			/* pointer to length of equation side */
    int zsolve			/* true for solving for zero */
)
{
	elim_loop(equation, np);
	simp_constant_power(equation, np);
	do {
		simp_ssub(equation, np, 0L, 0.0, !zsolve, true, 6);
	} while (super_factor(equation, np, 0));
}

#if	!LIBRARY
/*
 * This function is used by the factor command.
 */
void
simpv_side (
    token_type *equation,	/* pointer to the beginning of equation side to factor */
    int *np,			/* pointer to length of equation side */
    long v			/* variable to factor, 0 for all variables */
)
{
	simp_ssub(equation, np, v, 0.0, v == 0, true, 6);
}

/*
 * For factoring an equation space like the factor command.
 * Trivial factoring is done.
 */
void
simpv_equation (
    int n,	/* equation space number to simplify */
    long v	/* Mathomatic variable to factor or 0 */
)
{
	if (empty_equation_space(n))
		return;
	simpv_side(lhs[n], &n_lhs[n], v);
	if (n_rhs[n] > 0) {
		simpv_side(rhs[n], &n_rhs[n], v);
	}
}
#endif

/*
 * Factor out and simplify imaginary constants in an equation side.
 * Do complex number root approximation and other complex number simplification.
 *
 * Return true if anything was approximated.
 */
int
factor_imaginary (
    token_type *equation,	/* pointer to the beginning of equation side */
    int *np			/* pointer to equation side length */
)
{
	int	rv;

	rv = approximate_complex_roots(equation, np);
	factorv(equation, np, IMAGINARY);
	return rv;
}

/*
 * Factor out only the specified variable "v" and simplify a little.
 * Does not do any approximation.
 *
 * If v is IMAGINARY, simplify imaginary number division, so that the imaginary unit is
 * not in the divisor.
 */
void
factorv (
    token_type *equation,	/* pointer to the beginning of equation side to factor */
    int *np,			/* pointer to equation side length */
    long v			/* Mathomatic variable to factor */
)
{
	do {
		do {
			simp_loop(equation, np);
		} while (factor_plus(equation, np, v, 0.0));
	} while (v == IMAGINARY && div_imaginary(equation, np));
}

/*
 * Simplify and approximate for the calculate command and for more successful comparisons.
 * Includes complex number simplification.
 */
void
calc_simp (token_type *equation, int *np)
{
	approximate_roots = true;
	subst_constants(equation, np);
	mid_simp_side(equation, np);
	factor_imaginary(equation, np);
	ufactor(equation, np);
	factor_imaginary(equation, np);
	uf_simp(equation, np);
	factor_imaginary(equation, np);
	mid_simp_side(equation, np);
	make_simple_fractions(equation, np);
	uf_tsimp(equation, np);
	approximate_roots = false;
}

#if	!LIBRARY
/*
 * Approximate an equation side for the approximate command.
 */
void
approximate (token_type *equation, int *np)
{
	if (repeat_flag) {
		/* do more */
		calc_simp(equation, np);
	} else {
		subst_constants(equation, np);
		approximate_roots = true;
		simp_loop(equation, np);
		factor_imaginary(equation, np);
		approximate_roots = false;
	}
}
#endif

#if	LIBRARY
/*
 * Only remove unneeded parentheses and operations with constants like 0 + x and 1*x,
 * and convert x^-y to 1/(x^y).
 * Unlike all other simplifying functions, this never splits or combines roots.
 */
void
simp_trivial (token_type *equation, int *np)
{
	do {
		do {
			do {
				organize(equation, np);
			} while (combine_constants(equation, np, false));
		} while (elim_k(equation, np));
	} while (simp2_power(equation, np));
}
#endif

/*
 * Try to eliminate imaginary units (i#) from an equation side by converting
 * expressions like (i#*(b^.5)) to ((-1*b)^.5).
 *
 * Return true if any imaginary units where substituted.
 */
int
simp_i (token_type *equation, int *np)
{
	int	i;
	int	level;
	int	rv = false;

	simp_loop(equation, np);
	for (i = 0; i < *np; i++) {
		switch (equation[i].kind) {
		case VARIABLE:
			if (equation[i].token.variable == IMAGINARY) {
				if (*np + 2 > n_tokens) {
					error_huge();
				}
				level = equation[i].level + 1;
				blt(&equation[i+2], &equation[i], (*np - i) * sizeof(token_type));
				*np += 2;
				equation[i].level = level;
				equation[i].kind = CONSTANT;
				equation[i].token.constant = -1.0;
				i++;
				equation[i].level = level;
				equation[i].kind = OPERATOR;
				equation[i].token.operatr = POWER;
				i++;
				equation[i].level = level;
				equation[i].kind = CONSTANT;
				equation[i].token.constant = 0.5;
				rv = true;
			}
			break;
		case OPERATOR:
#if	0
			if (equation[i].token.operatr != POWER)
				continue;
			level = equation[i].level;
/* Skip imaginary units on the right side of any power operator. */
			for (; i < *np && equation[i].level >= level; i += 2)
				;
			i--;
#endif
			break;
		case CONSTANT:
			break;
		}
	}
	do {
		do {
			do {
				do {
					do {
						organize(equation, np);
					} while (combine_constants(equation, np, false));
				} while (elim_k(equation, np));
			} while (simp_pp(equation, np));
/* The following factor_power() messes up absolute values and complex numbers sometimes: */
		} while (factor_power(equation, np));
	} while (factor_times(equation, np));
	simp_loop(equation, np);
	return rv;
}

#if	!LIBRARY
/*
 * Combine all like denominators.
 */
void
simp_divide (token_type *equation, int *np)
{
	do {
		do {
			simp_loop(equation, np);
		} while (factor_constants(equation, np, 1));
	} while (factor_divide(equation, np, 0L, 0.0));
}
#endif

/*
 * Combine all like denominators containing variable "v".
 * Don't call factor_times().
 *
 * For beauty simplifier simpb_side() below.
 */
void
simp2_divide (token_type *equation, int *np, long v, int fc_level)
{
	do {
		do {
			do {
				do {
					do {
						elim_loop(equation, np);
					} while (simp2_power(equation, np));
				} while (elim_sign(equation, np));
			} while (subtract_itself(equation, np));
		} while (factor_constants(equation, np, fc_level));
	} while (factor_divide(equation, np, v, 0.0));
}

/*
 * Compare function for qsort(3) within simpb_side() below.
 */
static int _cdecl
simpb_vcmp (void const *v1, void const *v2)
{
	sort_type const *p1 = (sort_type const *)v1, *p2 = (sort_type const *)v2;
	if (((p1->v & VAR_MASK) == SIGN) == ((p2->v & VAR_MASK) == SIGN)) {
		if (p2->count == p1->count) {
			if (p1->v < p2->v)
				return -1;
			if (p1->v == p2->v)
				return 0;
			return 1;
		}
		return(p2->count - p1->count);
	} else {
		if ((p1->v & VAR_MASK) == SIGN) {
			return -1;
		} else {
			return 1;
		}
	}
}

/*
 * Beauty simplifier for equation sides.
 * This is the neat simplify and variable factor routine, to make a pleasing display.
 * Factors variables in order: "sign" variables first, then by frequency.
 */
void
simpb_side (
    token_type *equation,	/* pointer to the beginning of equation side */
    int *np,			/* pointer to length of equation side */
    int uf_power_flag,		/* uf_allpower() flag */
    int power_flag,		/* factor_power() flag */
    int fc_level		/* factor constants code, passed to factor_constants() */
)
{
	int		i;
	int		vc, cnt;	/* counts */
	long		v1, last_v;	/* Mathomatic variables */
	sort_type	va[MAX_VARS];	/* array of all real variables found in equation side */

	elim_loop(equation, np);
	if (uf_power_flag) {
		uf_allpower(equation, np);
	}
	last_v = 0;
	for (vc = 0; vc < ARR_CNT(va);) {
		cnt = 0;
		v1 = -1;
		for (i = 0; i < *np; i += 2) {
			if (equation[i].kind == VARIABLE && equation[i].token.variable > last_v) {
				if (v1 == -1 || equation[i].token.variable < v1) {
					v1 = equation[i].token.variable;
					cnt = 1;
				} else if (equation[i].token.variable == v1) {
					cnt++;
				}
			}
		}
		if (v1 == -1)
			break;
		last_v = v1;
		if (v1 > IMAGINARY) {	/* ignore constant variables */
			va[vc].v = v1;
			va[vc].count = cnt;
			vc++;
		}
	}
	if (vc) {
		/* sort variable array va[] */
		qsort((char *) va, vc, sizeof(*va), simpb_vcmp);
		/* factor division by most frequently occurring variables first */
		simp2_divide(equation, np, va[0].v, fc_level);
		for (i = 1; i < vc; i++) {
			if (factor_divide(equation, np, va[i].v, 0.0))
				simp2_divide(equation, np, va[i].v, fc_level);
		}
		simp2_divide(equation, np, 0L, fc_level);
		/* factor all sub-expressions in order of most frequently occurring variables */
		for (i = 0; i < vc; i++) {
			while (factor_plus(equation, np, va[i].v, 0.0)) {
				simp2_divide(equation, np, 0L, fc_level);
			}
		}
	}
#if	0	/* Messes up support/gcd.in and tests/quartic.in */
	make_simple_fractions(equation, np);
#endif
	/* make sure equation side is completely factored */
	while (factor_divide(equation, np, MATCH_ANY, 0.0)) {
		simp2_divide(equation, np, MATCH_ANY, fc_level);
	}
	while (factor_plus(equation, np, MATCH_ANY, 0.0)) {
		simp2_divide(equation, np, 0L, fc_level);
	}
	simp_ssub(equation, np, MATCH_ANY, 0.0, power_flag, true, fc_level);
#if	0	/* Seems to complicate and change constants slightly when enabled. */
	if (power_flag) {
		make_simple_fractions(equation, np);
		factor_power(equation, np);
		simp_ssub(equation, np, MATCH_ANY, 0.0, power_flag, true, fc_level);
	}
#endif
}

/*
 * Convert expressions with any algebraic fractions into a single simple fraction.
 * Used by the fraction command.
 *
 * Globals tlhs[] and trhs[] are wiped out.
 */
void
simple_frac_side (
    token_type *equation,	/* pointer to the beginning of equation side */
    int *np			/* pointer to length of equation side */
)
{
	if (*np == 1) {
		make_simple_fractions(equation, np);
		fractions_and_group(equation, np);
		return;
	}
	simp_loop(equation, np);
	poly_factor(equation, np, true);
	do {
		do {
			do {
				simp_ssub(equation, np, 0L, 0.0, false, true, 5);
			} while (poly_gcd_simp(equation, np));
		} while (uf_power(equation, np));
	} while (super_factor(equation, np, 3));
	side_debug(2, equation, *np);

	make_simple_fractions(equation, np);
	uf_tsimp(equation, np);
#if	0	/* Not really needed, but makes it end up the same as the simplify command. */
	make_simple_fractions(equation, np);
	uf_power(equation, np);
	integer_root_simp(equation, np);
	simpb_side(equation, np, true, true, 3);
#endif
	poly_factor(equation, np, true);
	simpb_side(equation, np, true, false, 2);
	simpb_side(equation, np, true, false, 2);	/* Added for thoroughness, making sure everything is uf_power()ed. */
	fractions_and_group(equation, np);
}

/*
 * This is the slow and thorough simplify of the simplify command.
 * Applies many equivalent algebraic transformations and their inverses (like unfactor and factor),
 * then does generalized polynomial simplifications.
 *
 * Globals tlhs[] and trhs[] are wiped out.
 */
void
simpa_side (
    token_type *equation,	/* pointer to the beginning of equation side to simplify */
    int *np,			/* pointer to length of the equation side */
    int quick_flag,		/* "simplify quick" option, simpler with no (x+1)^2 expansion */
    int frac_flag		/* "simplify fraction" option, simplify to the ratio of two polynomials */
)
{
	int		i;
	int		flag, poly_flag = true;
	jmp_buf		save_save;

	if (*np == 1) {	/* no need to full simplify a single constant or variable */
		make_simple_fractions(equation, np);
		simpb_side(equation, np, true, !frac_flag, 2);
		return;
	}
	debug_string(2, "Simplify input:");
	side_debug(2, equation, *np);
	simp_loop(equation, np);
#if	1
	do {
		simp_ssub(equation, np, 0L, 1.0, false, true, 5);
	} while (uf_power(equation, np));
	while (factor_power(equation, np)) {
		simp_loop(equation, np);
	}
#else
	simpb_side(equation, np, false, true, 5);
#endif
	if (rationalize_denominators) {
		rationalize(equation, np);
	}
	unsimp_power(equation, np);
	uf_tsimp(equation, np);

/* Here is the only place in Mathomatic that we do complete modulus (%) simplification: */
	uf_pplus(equation, np);
	uf_repeat(equation, np);
	do {
		elim_loop(equation, np);
	} while (mod_simp(equation, np));

/* Here we try to simplify out unnecessary negative constants and imaginary numbers: */
	simp_i(equation, np);
	unsimp_power(equation, np);
	uf_times(equation, np);
	simp_ssub(equation, np, 0L, 1.0, true, true, 5);
	unsimp_power(equation, np);
	uf_neg_help(equation, np);
	uf_tsimp(equation, np);
	do {
		do {
			simp_ssub(equation, np, 0L, 1.0, false, true, 6);
		} while (uf_power(equation, np));
	} while (!quick_flag && super_factor(equation, np, 2));
	if (poly_gcd_simp(equation, np)) {
		simp_ssub(equation, np, 0L, 1.0, false, true, 6);
	}
	side_debug(2, equation, *np);
	unsimp_power(equation, np);
	uf_times(equation, np);
	factorv(equation, np, IMAGINARY);
	uf_pplus(equation, np);
	simp_ssub(equation, np, 0L, 1.0, true, false, 5);
	if (poly_gcd_simp(equation, np)) {
		factorv(equation, np, IMAGINARY);
		uf_pplus(equation, np);
		simp_ssub(equation, np, 0L, 1.0, true, false, 5);
	}
	uf_times(equation, np);
	uf_pplus(equation, np);
	factor_imaginary(equation, np);
	uf_power(equation, np);
	do {
		do {
			simp_ssub(equation, np, 0L, 1.0, false, true, 6);
		} while (uf_power(equation, np));
	} while (!quick_flag && super_factor(equation, np, 2));

/* Here we do the greatest expansion; if it fails, do less expansion. */
	partial_flag = frac_flag;
	n_tlhs = *np;
	blt(tlhs, equation, n_tlhs * sizeof(token_type));
	blt(save_save, jmp_save, sizeof(jmp_save));
	if ((i = setjmp(jmp_save)) != 0) {	/* trap errors */
		blt(jmp_save, save_save, sizeof(jmp_save));
		if (i == 13) {	/* critical error code */
			longjmp(jmp_save, i);
		}
		/* an error occurred, restore the original expression */
		*np = n_tlhs;
		blt(equation, tlhs, n_tlhs * sizeof(token_type));
		if (i == 14) {
			debug_string(1, "Simplify not expanding fully, due to oversized expression.");
		} else {
			debug_string(0, "Simplify not expanding fully, due to some error.");
		}
		partial_flag = true;	/* expand less */
		uf_tsimp(equation, np);
	} else {
		if (quick_flag) {
			uf_tsimp(equation, np);
		} else {
			/* expand powers of 2 and higher, might result in error_huge() trap */
			do {
				uf_power(equation, np);
				uf_repeat(equation, np);
			} while (uf_tsimp(equation, np));
		}
		blt(jmp_save, save_save, sizeof(jmp_save));
	}
	partial_flag = true;

	simpb_side(equation, np, true, true, 2);
	debug_string(1, "Simplify result before applying polynomial operations:");
	side_debug(1, equation, *np);
	for (flag = false;;) {
		/* divide top and bottom of fractions by any polynomial GCD found */
		if (poly_gcd_simp(equation, np)) {
			flag = false;
			simpb_side(equation, np, false, true, 3);
		}
		/* factor polynomials */
		if (!flag && poly_factor(equation, np, true)) {
			flag = true;
			simpb_side(equation, np, false, true, 3);
			continue;
		}
		/* simplify algebraic fractions with polynomial and smart division */
		if (!frac_flag && div_remainder(equation, np, poly_flag, quick_flag)) {
			flag = false;
			simpb_side(equation, np, false, true, 3);
			continue;
		}
		break;
	}
	debug_string(2, "Raw simplify result after applying polynomial operations:");
	side_debug(2, equation, *np);
	simp_constant_power(equation, np);
	simp_ssub(equation, np, 0L, 1.0, true, true, 5);
	unsimp_power(equation, np);
	make_simple_fractions(equation, np);
	factor_power(equation, np);
	uf_tsimp(equation, np);
	make_simple_fractions(equation, np);
	uf_power(equation, np);
	integer_root_simp(equation, np);
	simpb_side(equation, np, true, true, 3);
	poly_factor(equation, np, true);
	simpb_side(equation, np, true, !frac_flag, 2);
}

/*
 * Split the logarithm of a number into those of its prime factors: ln(12) into 2*ln(2)+ln(3), and ln(1/9) into -2*ln(3).
 *
 * Return true if there was one that is no prime.
 */
static int
split_number_logarithms (token_type *equation, int *np)
{
	double	parts[2];	/* the numerator and the denominator */
	int	i, j, k, n, primes, modified = false;

	for (i = 1; i < *np; i += 2) {
		if (equation[i].token.operatr != LOGARITHM || equation[i-1].kind != CONSTANT
		    || (i > 1 && equation[i-2].level >= equation[i].level)
		    || !f_to_fraction(equation[i-1].token.constant, &parts[0], &parts[1])
		    || parts[0] <= 0.0 || parts[0] > 1.0e9 || parts[1] > 1.0e9)
			continue;
		n = primes = 0;
		put_constant(scratch, &n, 0.0, 1);
		for (k = 0; k < 2; k++) {
			if (parts[k] == 1.0 || !factor_one(parts[k]))
				continue;
			for (j = 0; j < uno; j++) {
				if (ucnt[j] <= 0)
					continue;
				primes += ucnt[j];
				put_operator(scratch, &n, k ? MINUS : PLUS, 1);
				put_constant(scratch, &n, (double) ucnt[j], 2);
				put_operator(scratch, &n, TIMES, 2);
				put_constant(scratch, &n, unique[j], 4);
				put_operation(scratch, &n, LOGARITHM, 1.0, 3);
			}
		}
		if (primes < 2 && parts[1] == 1.0)
			continue;		/* a prime, or 1 */
		replace_part(equation, np, i - 1, i + 2, n);
		modified = true;
	}
	return modified;
}

/*
 * Split the logarithms of products, quotients and powers in an expression, if it gets shorter by that,
 * like ln(2*x)-ln(2), ln(x^3)-3*ln(x) and ln(8)/ln(2). What is in a logarithm is positive, see infer_positive().
 *
 * Global tes[] is wiped out.
 */
static void
shorter_logarithms (token_type *equation, int *np, int quick_flag, int frac_flag)
{
	int	i, mark, modified;

	for (i = 1; i < *np && equation[i].token.operatr != LOGARITHM; i += 2)
		;
	if (i >= *np)
		return;
#if	!LIBRARY
	forget_inferred(0);	/* nothing else marks variables in the program, and an error may have left some */
#endif
	mark = inferred_mark();
	n_tes = *np;
	blt(tes, equation, n_tes * sizeof(token_type));
	infer_positive(equation, *np);
	modified = split_logarithms(0L, equation, np);
	modified |= split_number_logarithms(equation, np);
	if (modified)
		simpa_side(equation, np, quick_flag, frac_flag);
	if (*np >= n_tes) {
		blt(equation, tes, n_tes * sizeof(token_type));
		*np = n_tes;
	}
	forget_inferred(mark);		/* this is only known about the expression as it was */
}

/*
 * This routine is used by the simplify command,
 * and is the slowest and most thorough simplify of all.
 * It repeats the simplification until the smallest expression is achieved,
 * if repeat_flag is true.
 *
 * Globals tes[], tlhs[], and trhs[] are wiped out.
 */
void
simpa_repeat_side (
    token_type *equation,	/* pointer to the beginning of equation side to simplify */
    int *np,			/* pointer to length of the equation side */
    int quick_flag,		/* "simplify quick" option, simpler fractions with no (x+1)^2 expansion */
    int frac_flag		/* "simplify fraction" option, simplify to the ratio of two polynomials */
)
{
	if (*np <= 0)
		return;
	if (is_rational_zero(equation, *np)) {		/* exactly, which the transformations below don't always find */
		*np = 0;
		put_constant(equation, np, 0.0, 1);
		return;
	}
	simpa_side(equation, np, quick_flag, frac_flag);
	if (repeat_flag && *np > 1) {
		do {
			n_tes = *np;
			blt(tes, equation, n_tes * sizeof(token_type));
			simpa_side(equation, np, quick_flag, frac_flag);
		} while (*np < n_tes);
		if (*np != n_tes) {
			*np = n_tes;
			blt(equation, tes, n_tes * sizeof(token_type));
		}
	}
	if (!frac_flag)
		shorter_normal_form(equation, np);
	shorter_logarithms(equation, np, quick_flag, frac_flag);
}

/*
 * Completely and repeatedly (if repeat_flag) simplify an equation space to the smallest possible size.
 *
 * Globals tes[], tlhs[], and trhs[] are clobbered.
 */
void
simpa_repeat (
    int n,		/* equation space number to simplify */
    int quick_flag,	/* "simplify quick" option, simpler fractions with no (x+1)^2 expansion */
    int frac_flag	/* "simplify fraction" option, simplify to the ratio of two polynomials */
)
{
	if (empty_equation_space(n))
		return;
	simpa_repeat_side(lhs[n], &n_lhs[n], quick_flag, frac_flag);
	if (n_rhs[n] > 0) {
		simpa_repeat_side(rhs[n], &n_rhs[n], quick_flag, frac_flag);
	}
}

#if	!LIBRARY
/*
 * This routine is used by the fraction command.
 * It repeats the simplification until the smallest expression is achieved,
 * if repeat_flag is true.
 *
 * Globals tes[], tlhs[], and trhs[] are wiped out.
 */
void
simple_frac_repeat_side (
    token_type *equation,	/* pointer to the beginning of equation side to simplify */
    int *np			/* pointer to length of the equation side */
)
{
	if (*np <= 0)
		return;
	simple_frac_side(equation, np);
	if (repeat_flag) {
		do {
			n_tes = *np;
			blt(tes, equation, n_tes * sizeof(token_type));
			simple_frac_side(equation, np);
		} while (*np < n_tes);
		if (*np != n_tes) {
			*np = n_tes;
			blt(equation, tes, n_tes * sizeof(token_type));
		}
	}
}
#endif

/*
 * Commonly used quick simplify routine that doesn't factor.
 *
 * Return true if factor_times() did something.
 */
int
simp_loop (
    token_type *equation,	/* pointer to the beginning of equation side to simplify */
    int *np			/* pointer to length of equation side */
)
{
	int	i;
	int	rv = false;

	do {
		do {
			do {
				do {
					elim_loop(equation, np);
				} while (simp2_power(equation, np));
				i = factor_times(equation, np);
				if (i)
					rv = true;
			} while (i);
		} while (elim_sign(equation, np));
	} while (subtract_itself(equation, np));
	return rv;
}

/*
 * Convert (x^n)^m to x^(n*m) when appropriate.
 * Fixed to work the same as Maxima when symb_flag is false,
 * otherwise always converts (x^n)^m to x^(n*m), which sometimes simplifies more.
 *
 * Earlier versions of Mathomatic always converted (x^n)^m to x^(n*m),
 * which is the wrong thing to do, because they are not always equivalent.
 * That is now the job of the "simplify symbolic" command, which sets symb_flag to true.
 *
 * Return true if equation side was modified.
 */
int
simp_pp (token_type *equation, int *np)
{
	int		i, j, k;
	int		ilevel, jlevel;
	int		modified = false;
	double		numerator, denominator;

	for (i = 1; i < *np; i += 2) {
#if	DEBUG
		if (equation[i].kind != OPERATOR) {
			error_bug("Bug found in simp_pp(), operators are misplaced.");
		}
#endif
		if (equation[i].token.operatr != POWER)
			continue;
		ilevel = equation[i].level;
		for (j = i + 2; j < *np; j += 2) {
			jlevel = equation[j].level;
			if (jlevel == ilevel - 1 && equation[j].token.operatr == POWER) {
				for (k = i - 1; k > 0 && equation[k-1].level >= ilevel; k--)
					;
				if (!symb_flag && !(equation[i-1].level == ilevel
				    && ((equation[i-1].kind == CONSTANT && equation[i-1].token.constant >= 0)
				    || (equation[i-1].kind == VARIABLE && equation[i-1].token.variable == V_E)))
				    && !is_positive(&equation[k], i - k)) {
					if (jlevel == equation[j+1].level && equation[j+1].kind == CONSTANT) {
						f_to_fraction(equation[j+1].token.constant, &numerator, &denominator);
						if (fmod(denominator, 2.0) == 0.0) {
							if ((i + 2) == j && equation[i+1].kind == CONSTANT) {
								f_to_fraction(equation[i+1].token.constant, &numerator, &denominator);
								if (fmod(numerator, 2.0) == 0.0) {
/* (x^4)^(1/4) is not x, but it is (x^2)^(1/2): */
									if (denominator == 1.0 && numerator >= 4.0) {
										equation[j+1].token.constant *= numerator / 2.0;
										equation[i+1].token.constant = 2.0;
										modified = true;
									}
									break;
								}
							} else
								break;
						}
					} else {
						if ((i + 2) == j && equation[i+1].kind == CONSTANT) {
							f_to_fraction(equation[i+1].token.constant, &numerator, &denominator);
							if (fmod(numerator, 2.0) == 0.0) {
								break;
							}
						} else
							break;
					}
				}
				equation[j].token.operatr = TIMES;
				for (k = j; k < *np && equation[k].level >= jlevel; k++) {
					equation[k].level += 2;
				}
				for (k = i + 1; k < j; k++)
					equation[k].level++;
				i -= 2;
				modified = true;
				break;
			}
			if (jlevel <= ilevel)
				break;
		}
	}
	return modified;
}

/*
 * Simplify surds like 12^(1/2) to 2*3^(1/2).
 *
 * Return true if equation side was modified.
 */
int
integer_root_simp (token_type *equation, int *np)
{
	int	modified = false;
	int	i, j;
	int	level;
	double	d1, d2, numerator, denominator;

	for (i = 1; (i + 3) < *np; i += 2) {
#if	DEBUG
		if (equation[i].kind != OPERATOR) {
			error_bug("Bug found in integer_root_simp(), operators are misplaced.");
		}
#endif
		if (equation[i].token.operatr == POWER) {
			level = equation[i].level;
			if (equation[i-1].level == level
			    && equation[i+1].level == level + 1
			    && equation[i+2].level == level + 1
			    && equation[i+3].level == level + 1
			    && equation[i+2].token.operatr == DIVIDE
			    && equation[i-1].kind == CONSTANT
			    && equation[i+1].kind == CONSTANT
			    && equation[i+3].kind == CONSTANT) {
				if ((i + 4) < *np && equation[i+4].level >= level)
					continue;
				numerator = equation[i+1].token.constant;
				if (numerator > 50.0 || numerator < 1.0 || fmod(numerator, 1.0) != 0.0)
					continue;
				denominator = equation[i+3].token.constant;
				if (denominator > 50.0 || denominator < 2.0 || fmod(denominator, 1.0) != 0.0)
					continue;
				errno = 0;
				d2 = pow(equation[i-1].token.constant, numerator);
				if (errno) {
					continue;
				}
				if (!factor_one(d2))
					continue;
				d1 = 1.0;
				for (j = 0; j < uno; j++) {
					if (unique[j] > 0.0) {
						while (ucnt[j] >= denominator) {
							d1 *= unique[j];
							ucnt[j] -= denominator;
						}
					}
				}
				if (d1 == 1.0) {
/* 9^(1/4) is 3^(1/2): divide the exponents of the prime factors and the denominator by what they have in common. */
/* Not for a negative number, of which an even root would become an odd one. */
					if (d2 < 0.0)
						continue;
					d1 = denominator;
					for (j = 0; j < uno; j++) {
						if (unique[j] > 0.0)
							d1 = gcd(d1, (double) ucnt[j]);
					}
					if (d1 > 1.0 && fmod(d1, 1.0) == 0.0) {
						for (j = 0; j < uno; j++) {
							if (unique[j] > 0.0)
								ucnt[j] /= (int) d1;
						}
						equation[i-1].token.constant = multiply_out_unique();
						equation[i+1].token.constant = 1.0;
						equation[i+3].token.constant = denominator / d1;
						modified = true;
					}
					continue;
				}
				if (*np + 2 > n_tokens) {
					error_huge();
				}
				equation[i+1].token.constant = 1.0;
				equation[i-1].token.constant = multiply_out_unique();
				for (j = i - 1; j < (i + 4); j++) {
					equation[j].level++;
				}
				blt(&equation[i+1], &equation[i-1], (*np - (i - 1)) * sizeof(token_type));
				*np += 2;
				equation[i-1].level = level;
				equation[i-1].kind = CONSTANT;
				equation[i-1].token.constant = d1;
				equation[i].level = level;
				equation[i].kind = OPERATOR;
				equation[i].token.operatr = TIMES;
				modified = true;
				i += 4;
			}
		}
	}
	return modified;
}

/*
 * Simplify constant^(constant*x) to (constant^constant)^x.
 * I am not sure if this is a good thing, because it changes the base of the exponent.
 * The tests don't require this routine.
 *
 * Return true if equation side was modified.
 */
int
simp_constant_power (token_type *equation, int *np)
{
	int	i, j;
	int	level;
	int	modified = false;

	for (i = 1; i < *np; i += 2) {
		if (equation[i].token.operatr != POWER) {
			continue;
		}
		level = equation[i].level;
		if (equation[i-1].level != level || equation[i-1].kind != CONSTANT)
			continue;
		if (equation[i-1].token.constant < 0 && !symb_flag)
			continue;
		if (equation[i+1].level != level + 1 || equation[i+1].kind != CONSTANT
		    || equation[i+1].token.constant == 1.0)
			continue;
		j = i + 2;
		if (j >= *np || equation[j].level != level + 1)
			continue;
		switch (equation[j].token.operatr) {
		case TIMES:
			break;
		case DIVIDE:
			if (*np + 2 > n_tokens) {
				error_huge();
			}
			blt(&equation[j+2], &equation[j], (*np - j) * sizeof(token_type));
			*np += 2;
			equation[j+1].level = level + 1;
			equation[j+1].kind = CONSTANT;
			equation[j+1].token.constant = 1.0;
			break;
		default:
			continue;
		}
		equation[j].level = level;
		equation[j].token.operatr = POWER;
		equation[i-1].level++;
		equation[i].level++;
		modified = true;
	}
	return modified;
}

/*
 * Convert x^-y to 1/(x^y).
 *
 * Return true if equation side was modified.
 */
int
simp2_power (token_type *equation, int *np)
{
	int	i, i1, j, k;
	int	level;
	int	op;
	int	modified = false;

	for (i = 1; i < *np; i += 2) {
		if (equation[i].token.operatr == POWER) {
			level = equation[i].level;
			op = 0;
			k = -1;
			for (j = i + 1; j < *np && equation[j].level >= level; j++) {
				if (equation[j].level == level + 1) {
					if (equation[j].kind == OPERATOR) {
						op = equation[j].token.operatr;
					} else if (equation[j].kind == CONSTANT && equation[j].token.constant < 0.0) {
						k = j;
					}
				}
			}
			if (j - i <= 2 && equation[i+1].kind == CONSTANT && equation[i+1].token.constant < 0.0) {
				k = i + 1;
			} else if (k < 0)
				continue;
			switch (op) {
			case 0:
			case TIMES:
			case DIVIDE:
				if (*np + 2 > n_tokens) {
					error_huge();
				}
				equation[k].token.constant = -equation[k].token.constant;
				for (k = i - 2;; k--) {
					if (k < 0 || equation[k].level < level)
						break;
				}
				k++;
				for (i1 = k; i1 < j; i1++)
					equation[i1].level++;
				blt(&equation[k+2], &equation[k], (*np - k) * sizeof(token_type));
				*np += 2;
				equation[k].level = level;
				equation[k].kind = CONSTANT;
				equation[k].token.constant = 1.0;
				k++;
				equation[k].level = level;
				equation[k].kind = OPERATOR;
				equation[k].token.operatr = DIVIDE;
				modified = true;
			}
		}
	}
	return modified;
}

/*
 * fmod(3) in the standard C math library has some problems.
 * Hopefully this fixes them.
 */
double
fixed_fmod (double k1, double k2)
{
	double	d;

	if (k2 == 0 || !isfinite(k1) || !isfinite(k2) || (fmod(k1, 1.0) == 0 && fmod(k2, 1.0) == 0)) {
		k1 = fmod(k1, k2);
	} else {
		/* fmod() doesn't work well with fractional amounts. */
		/* Another way to get the remainder of division: */
		k1 = modf(k1 / k2, &d) * k2;
	}
	return k1;
}

/*
 * Combine two or more constants on the same level of parentheses.
 * If "iflag" is false, don't produce imaginary numbers.
 *
 * Return true if equation side was modified.
 */
int
combine_constants (
    token_type *equation,	/* pointer to the beginning of equation side */
    int *np,			/* pointer to length of equation side */
    int iflag			/* produce imaginary numbers flag */
)
{
	return const_recurse(equation, np, 0, 1, iflag);
}

/*
 * Do the floating point arithmetic for Mathomatic.
 *
 * Return true if successful.
 * domain_check must be set to false after this.
 */
int
calc (
    int *op1p,		/* Pointer to operator 1, which comes immediately before operand 1 if this operator exists. */
    double *k1p,	/* Pointer to operand 1 and where to store the result of the calculation. */
    int op2,		/* Operator 2; always exists and comes immediately before operand 2, and usually after operand 1. */
    double k2		/* Operand 2; ignored for unary operators. */
)
{
	int	op1;
	double	d, d1, d2;

	domain_check = false;
	errno = 0;
	if (op1p) {
		op1 = *op1p;
	} else {
		op1 = 0;
	}
	switch (op2) {
	case PLUS:
	case MINUS:
		if (op1 == MINUS)
			d = -(*k1p);
		else
			d = *k1p;
		d1 = fabs(d) * epsilon;
		if (op2 == PLUS) {
			d += k2;
		} else {
			d -= k2;
		}
/* Ignore accumulated round-off, but the difference of two integers is exact. */
		if (fabs(d) < d1 && !(fabs(*k1p) <= MAX_K_INTEGER && fabs(k2) <= MAX_K_INTEGER
		    && fmod(*k1p, 1.0) == 0.0 && fmod(k2, 1.0) == 0.0))
			d = 0.0;
		if (op1 == 0) {
			*k1p = d;
		} else {
			if (d >= 0.0) {
				*op1p = PLUS;
				*k1p = d;
			} else {
				*op1p = MINUS;
				*k1p = -d;
			}
		}
		break;
	case TIMES:
	case DIVIDE:
		if (op1 == 0)
			op1 = TIMES;
		if (op1 == op2) {
			*k1p *= k2;
		} else {
			if (op1 == DIVIDE) {
				check_divide_by_zero(*k1p);
				*k1p = k2 / *k1p;
				*op1p = TIMES;
			} else if (op2 == DIVIDE) {
				check_divide_by_zero(k2);
				*k1p = *k1p / k2;
			}
		}
		break;
	case IDIVIDE:
		check_divide_by_zero(k2);
		modf(*k1p / k2, k1p);
		break;
	case MODULUS:
		if (k2 == 0) {
			warning(_("Modulo 0 encountered."));
		}
		*k1p = fixed_fmod(*k1p, k2);
		if (modulus_mode && *k1p < 0.0) {
			*k1p += fabs(k2);	/* make positive */
		}
		if (modulus_mode == 1 && k2 < 0.0 && *k1p > 0.0) {
			*k1p += k2;		/* make negative */
		}
		/* modulus_mode == 0 result same sign as dividend,
		   modulus_mode == 1 result same sign as divisor,
		   modulus_mode == 2 result is always positive or zero */
		break;
	case POWER:
		if (*k1p < 0.0 && fmod(k2, 1.0) != 0.0) {
			/* it's probably imaginary; pow() will give a domain error, so skip these calculations */
			break;
		}
		domain_check = true;
		if (*k1p == 0.0 && k2 == 0.0) {
			warning(_("0^0 encountered, might be considered indeterminate."));
			d = 1.0;	/* 0^0 = 1 */
		} else if (*k1p == 0 && k2 < 0.0) {
			warning(_("Divide by zero (0 raised to negative power)."));
			d = INFINITY;
		} else {
			d = pow(*k1p, k2);
			if (preserve_surds && !approximate_roots) {
				if (isfinite(k2) && fmod(k2, 1.0) != 0.0 && f_to_fraction(*k1p, &d1, &d2)) {
					if (!f_to_fraction(d, &d1, &d2)) {
						domain_check = false;
						return false;
					}
				}
			}
		}
#if	1
		if (errno == ERANGE) {	/* preserve overflowed powers rather than aborting with an error message */
			domain_check = false;
			return false;
		}
#endif
		check_err();
		if (domain_check)
			*k1p = d;
		break;
	case FACTORIAL:
#if	NOGAMMA
#warning "Using integer factorial only."
		/* calculate integer factorial if gamma() functions don't exist */
		if (*k1p > 170.0 || *k1p < 0.0 || fmod(*k1p, 1.0) != 0.0) {
			return false;
		}
		d = 1.0;
		for (d1 = 2.0; d1 <= *k1p; d1 += 1.0) {
			d *= d1;
		}
#else
#if	_XOPEN_SOURCE >= 600 || _ISOC99_SOURCE || __USE_ISOC99 || MINGW || __APPLE__ || USE_TGAMMA
		/* Use true gamma for factorial if available, it is the nicest gamma() function. */
		/* Problem is I don't know how to properly tell if it is available. */
		d = tgamma(*k1p + 1.0);
		if (errno) {	/* don't evaluate if overflow */
			return false;
		}
#else
#if	!_REENTRANT
#warning "Using lgamma(3); Not a problem, but tgamma(3) is more direct, if available."
		d = exp(lgamma(*k1p + 1.0)) * signgam;
#else	/* use re-entrant version: */
#warning "Using lgamma_r(3); Not a problem, but tgamma(3) is more direct, if available."
		{
			int	sign = 1;

			d = exp(lgamma_r(*k1p + 1.0, &sign));
			d *= sign;
		}
#endif
/* Just compile with -DUSE_TGAMMA, if tgamma(3) is available and not being used. */
		if (errno) {	/* don't evaluate if overflow */
			return false;
		}
#endif
#endif
		*k1p = d;
		break;
	case LOGARITHM:
/* Keep things like ln(2) as they are, like roots, because they can't be represented exactly. */
		if (!(*k1p > 0.0) || (*k1p != 1.0 && !approximate_roots))
			return false;
		*k1p = log(*k1p);
		break;
	case NORMINV:
		if (!(*k1p > 0.0 && *k1p < 1.0) || (*k1p != 0.5 && !approximate_roots))
			return false;
		*k1p = normal_inverse(*k1p);
		break;
	case LAMBERTWM1:
	case DIGAMMA:
		if (!approximate_roots)
			return false;
/* fall through, there is no argument for which these are exact */
	case NORMCDF:
	case ARCSINH:
	case LAMBERTW:
	case SINE:
	case COSINE:
	case TANGENT:
	case ARCSINE:
	case ARCCOSINE:
	case ARCTANGENT:
		if (*k1p != ((op2 == ARCCOSINE) ? 1.0 : 0.0) && !approximate_roots)
			return false;
		d = function_value(op2, *k1p);
		if (!isfinite(d))
			return false;
/* pi is not exact as a number, but don't make something else zero for that: */
		if (IS_ANGLE(op2) && fabs(d) < min(fabs(*k1p), 10000.0) * small_epsilon)
			d = 0.0;
		*k1p = d;
		break;
	default:
		return false;
	}
	return true;
}

static int
const_recurse (token_type *equation, int *np, int loc, int level, int iflag)
{
	int		loc1, old_loc;
	int		const_count = 0;
	int		op;
	int		modified = false;
	double		d1, d2, d3, numerator, denominator;
	complexs	cv, p;

	loc1 = old_loc = loc;
	for (;; loc++) {
beginning:
		if (loc >= *np || equation[loc].level < level) {
			if (loc - old_loc == 1)	/* decrement the level of parentheses if only one constant left */
				equation[old_loc].level = max(level - 1, 1);
			return modified;
		}
		if (equation[loc].level > level) {
			modified |= const_recurse(equation, np, loc, level + 1, iflag);
			for (; loc < *np && equation[loc].level > level; loc++)
				;
			goto beginning;
		}
		if (equation[loc].kind == CONSTANT) {
			if (const_count == 0) {
				loc1 = loc;
				const_count++;
				continue;
			}
			op = equation[loc-1].token.operatr;
			d1 = equation[loc1].token.constant;
			d2 = equation[loc].token.constant;
			if (calc((loc1 <= old_loc) ? NULL : &equation[loc1-1].token.operatr, &d1, op, d2)) {
				if (op == POWER && !domain_check) {
					if (!f_to_fraction(d2, &numerator, &denominator)) {	/* if irrational power */
						if (!iflag || (preserve_surds && !approximate_roots))
							return modified;
						cv.re = d1;
						cv.im = 0.0;
						p.re = d2;
						p.im = 0.0;
						cv = complex_pow(cv, p);
						if (*np + 2 > n_tokens) {
							error_huge();
						}
						blt(&equation[loc1+2], &equation[loc1], (*np - loc1) * sizeof(token_type));
						*np += 2;
						equation[loc1].level = level;
						equation[loc1].kind = CONSTANT;
						equation[loc1].token.constant = cv.re;
						loc1++;
						equation[loc1].level = level;
						equation[loc1].kind = OPERATOR;
						equation[loc1].token.operatr = PLUS;
						level++;
						equation[loc].level = level;
						equation[loc].kind = VARIABLE;
						equation[loc].token.variable = IMAGINARY;
						loc++;
						equation[loc].level = level;
						equation[loc].kind = OPERATOR;
						equation[loc].token.operatr = TIMES;
						loc++;
						equation[loc].level = level;
						equation[loc].kind = CONSTANT;
						equation[loc].token.constant = cv.im;
						return true;
					}
					errno = 0;
					d3 = pow(-d1, d2);
					check_err();
					if (!always_positive(denominator)) {
						if (*np + 2 > n_tokens) {
							error_huge();
						}
						blt(&equation[loc1+2], &equation[loc1], (*np - loc1) * sizeof(token_type));
						*np += 2;
						equation[loc1].level = level + 1;
						equation[loc1].kind = CONSTANT;
						equation[loc1].token.constant = -d1;
						loc1++;
						equation[loc1].level = level + 1;
						equation[loc1].kind = OPERATOR;
						equation[loc1].token.operatr = POWER;
						equation[loc].level = level + 1;
						equation[loc].kind = CONSTANT;
						equation[loc].token.constant = d2;
						loc++;
						equation[loc].level = level;
						equation[loc].kind = OPERATOR;
						equation[loc].token.operatr = TIMES;
						loc++;
						equation[loc].level = level;
						equation[loc].kind = CONSTANT;
						if (always_positive(numerator)) {
							equation[loc].token.constant = 1.0;
						} else {
							equation[loc].token.constant = -1.0;
						}
						return true;
					}
					if (!iflag)
						return modified;
					if (*np + 2 > n_tokens) {
						error_huge();
					}
					blt(&equation[loc1+2], &equation[loc1], (*np - loc1) * sizeof(token_type));
					*np += 2;
					if (d2 == 0.5) {
						equation[loc1].level = level + 1;
						equation[loc1].kind = CONSTANT;
						equation[loc1].token.constant = -d1;
						loc1++;
						equation[loc1].level = level + 1;
						equation[loc1].kind = OPERATOR;
						equation[loc1].token.operatr = POWER;
						equation[loc].level = level + 1;
						equation[loc].kind = CONSTANT;
						equation[loc].token.constant = d2;
						loc++;
						equation[loc].level = level;
						equation[loc].kind = OPERATOR;
						equation[loc].token.operatr = TIMES;
						loc++;
						equation[loc].level = level;
						equation[loc].kind = VARIABLE;
						equation[loc].token.variable = IMAGINARY;
					} else {
						equation[loc1].level = level;
						equation[loc1].kind = CONSTANT;
						equation[loc1].token.constant = d3;
						loc1++;
						equation[loc1].level = level;
						equation[loc1].kind = OPERATOR;
						equation[loc1].token.operatr = TIMES;
						level++;
						equation[loc].level = level;
						equation[loc].kind = VARIABLE;
						equation[loc].token.variable = IMAGINARY;
						loc++;
						equation[loc].level = level;
						equation[loc].kind = OPERATOR;
						equation[loc].token.operatr = POWER;
						loc++;
						equation[loc].level = level;
						equation[loc].kind = CONSTANT;
						equation[loc].token.constant = d2 * 2.0;
					}
					return true;
				} else {
					equation[loc1].token.constant = d1;
					modified = true;
					domain_check = false;
					blt(&equation[loc-1], &equation[loc+1], (*np - (loc + 1)) * sizeof(token_type));
					*np -= 2;
					loc -= 2;
				}
			} else {
				domain_check = false;
			}
		}
	}
}

/*
 * Eliminate or fix operations involving constants that can be simplified or normalized.
 *
 * Return true if equation side was significantly modified.
 */
int
elim_k (
    token_type *equation,	/* equation side pointer */
    int *np			/* pointer to length of equation side */
)
{
	token_type	*p1, *p2, *p3, *p4;
	token_type	*ep;			/* end pointer */
	int		modified = false;
	int		level;
	double		d, numerator, denominator;
	int		flag;

	for (p1 = equation + 1;;) {
		ep = &equation[*np];
		if (p1 >= ep)
			break;
		if (p1->kind != OPERATOR) {
			p1++;
			continue;
		}
		level = p1->level;
		switch (p1->token.operatr) {
		case PLUS:
		case MINUS:
/* Fix addition/subtraction of negative, zero, or infinity constants. */
			p2 = p1 + 1;
			if (p1 + 2 < ep && (p1 + 2)->level == level + 1
			    && ((p1 + 2)->token.operatr == TIMES || (p1 + 2)->token.operatr == DIVIDE)
			    && p2->kind == CONSTANT && p2->token.constant < 0.0) {
				if (p1->token.operatr == PLUS)
					p1->token.operatr = MINUS;
				else
					p1->token.operatr = PLUS;
				p2->token.constant = -(p2->token.constant);
			}
			if (p2->level == level && p2->kind == CONSTANT) {
				if (p2->token.constant < 0.0) {
					if (p1->token.operatr == PLUS)
						p1->token.operatr = MINUS;
					else
						p1->token.operatr = PLUS;
					p2->token.constant = -p2->token.constant;
				}
				if (p2->token.constant == 0.0) {
					blt(p1, p1 + 2, (char *) ep - (char *) (p1 + 2));
					*np -= 2;
					modified = true;
					continue;
				}
			}
			if ((p1 - 1)->level == level && (p1 - 1)->kind == CONSTANT && isinf((p1 - 1)->token.constant)) {
				p2 = p1 - 1;
			}
			if (p2->level == level && p2->kind == CONSTANT && isinf(p2->token.constant)) {
				flag = false;
				for (p3 = p1;; p3--) {
					if (p3->level < level) {
						p3++;
						break;
					}
					if (p3->kind == CONSTANT && p3 != p2 && !isfinite(p3->token.constant)) {
						flag = true;
					}
					if (p3 == equation)
						break;
				}
				for (p4 = p1; p4 < ep && p4->level >= level; p4++) {
					if (p4->kind == CONSTANT && p4 != p2 && !isfinite(p4->token.constant)) {
						flag = true;
					}
				}
				if (!flag) { /* no other infinities on level */
					if (p2 > p3 && (p2 - 1)->token.operatr == MINUS) {
						p2->token.constant = -(p2->token.constant);
					}
					blt(p2 + 1, p4, (char *) ep - (char *) p4);
					*np -= p4 - (p2 + 1);
					ep = &equation[*np];
					blt(p3, p2, (char *) ep - (char *) p2);
					*np -= p2 - p3;
					return true;
				}
			}
			break;
		}
		p2 = p1 - 1;
		switch (p1->token.operatr) {
		case PLUS:
/* remove 0+ */
			if (p2->level == level && p2->kind == CONSTANT && p2->token.constant == 0.0) {
				blt(p2, p1 + 1, (char *) ep - (char *) (p1 + 1));
				*np -= 2;
				modified = true;
				continue;
			}
			break;
		case MINUS:
/* 0-x to (-1*x) */
			if (p2->level == level && p2->kind == CONSTANT && p2->token.constant == 0.0) {
				if (p2 == equation || (p2 - 1)->level < level) {
					p2->token.constant = -1.0;
					p1->token.operatr = TIMES;
					binary_parenthesize(equation, *np, p1 - equation);
					modified = true;
					continue;
				}
			}
			break;
		case TIMES:
			if (p2->level == level && p2->kind == CONSTANT) {
				if (p2->token.constant == 0.0) {
/* Replace 0*x with 0. */
					for (p2 = p1 + 2; p2 < ep; p2 += 2) {
						if (p2->level < level)
							break;
					}
					blt(p1, p2, (char *) ep - (char *) p2);
					*np -= p2 - p1;
					modified = true;
					continue;
				}
				if (fabs(p2->token.constant - 1.0) <= epsilon) {
/* Replace 1*x with x. */
					blt(p2, p1 + 1, (char *) ep - (char *) (p1 + 1));
					*np -= 2;
					modified = true;
					continue;
				}
			}
			if ((p1 + 1)->level == level && (p1 + 1)->kind == CONSTANT) {
/* Move any constant to the beginning of a multiplicative sub-expression. */
				d = (p1 + 1)->token.constant;
				for (p2 = p1 - 1; p2 > equation; p2--) {
					if ((p2 - 1)->level < level)
						break;
				}
				if (p2->level == level && p2->kind == CONSTANT) {
					/* already a constant at the beginning, so don't move anything */
					break;
				}
				blt(p2 + 2, p2, (char *) p1 - (char *) p2);
				p2->level = level;
				p2->kind = CONSTANT;
				p2->token.constant = d;
				(p2 + 1)->level = level;
				(p2 + 1)->kind = OPERATOR;
				(p2 + 1)->token.operatr = TIMES;
				if (p2 > equation) {
					p1 = p2 - 1;
				} else {
					p1 = equation + 1;
				}
				continue;
			}
			break;
		case DIVIDE:
			if (p2->level == level && p2->kind == CONSTANT && p2->token.constant == 0.0) {
/* Replace 0/x with 0. */
				for (p2 = p1 + 2; p2 < ep; p2 += 2) {
					if (p2->level < level)
						break;
				}
				blt(p1, p2, (char *) ep - (char *) p2);
				*np -= p2 - p1;
				modified = true;
				continue;
			}
			p2 = p1 + 1;
			if (p2->level == level && p2->kind == CONSTANT) {
/* Replace division by a constant with times its reciprocal. */
				f_to_fraction(p2->token.constant, &numerator, &denominator);
				check_divide_by_zero(numerator);
				p2->token.constant = denominator / numerator;
				p1->token.operatr = TIMES;
				continue;
			}
			if (p2->level == level && p2->kind == VARIABLE && (p2->token.variable & VAR_MASK) == SIGN) {
/* Replace division by a sign variable with times the sign variable. */
				p1->token.operatr = TIMES;
				continue;
			}
			break;
		case MODULUS:
		case IDIVIDE:
			if (p2->level == level && p2->kind == CONSTANT && p2->token.constant == 0.0) {
/* Replace 0%x with 0. */
				for (p2 = p1 + 2; p2 < ep; p2 += 2) {
					if (p2->level < level)
						break;
				}
				blt(p1, p2, (char *) ep - (char *) p2);
				*np -= p2 - p1;
				modified = true;
				continue;
			}
			if (p1->token.operatr == MODULUS) {
				if ((p1 + 1)->level == level && (p1 + 1)->kind == CONSTANT) {
					d = fabs((p1 + 1)->token.constant);
					if (d > epsilon && fmod(1.0 / d, 1.0) == 0.0) {
						for (p2 = p1 - 1; p2 > equation; p2--) {
							if ((p2 - 1)->level < level)
								break;
						}
						if (is_integer_expr(p2, p1 - p2)) {
							blt(p2, p1 + 1, (char *) ep - (char *) (p1 + 1));
							*np -= (p1 + 1) - p2;
							p2->token.constant = 0.0;
							if (p2 > equation) {
								p1 = p2 - 1;
							} else {
								p1 = equation + 1;
							}
							modified = true;
							continue;
						}
					}
				}
			}
			break;
		case POWER:
			if (p2->level == level && p2->kind == CONSTANT) {
				if (p2->token.constant == 1.0) {
/* Replace 1^x with 1. */
					for (p2 = p1 + 2; p2 < ep; p2 += 2) {
						if (p2->level <= level)
							break;
					}
					blt(p1, p2, (char *) ep - (char *) p2);
					*np -= p2 - p1;
					modified = true;
					continue;
				}
			}
			p2 = p1 + 1;
			if (p2->level == level && p2->kind == CONSTANT) {
				if (p2->token.constant == 0.0) {
/* Replace x^0 with 1. */
					for (p2 = p1 - 1; p2 > equation; p2--) {
						if ((p2 - 1)->level <= level)
							break;
					}
					blt(p2, p1 + 1, (char *) ep - (char *) (p1 + 1));
					*np -= (p1 + 1) - p2;
					p2->token.constant = 1.0;
					p1 = p2 + 1;
					modified = true;
					continue;
				}
				if (fabs(p2->token.constant - 1.0) <= epsilon) {
/* Replace x^1 with x. */
					blt(p1, p1 + 2, (char *) ep - (char *) (p1 + 2));
					*np -= 2;
					modified = true;
					continue;
				}
			}
			break;
		}
		p1 += 2;
	}
	return modified;
}

/*
 * Compare two sub-expressions for equality.
 * This is quick and low level and does not simplify or modify the expressions.
 *
 * If equal, return true with *diff_signp = 0.
 * if p1 * -1 == p2, return true with *diff_signp = 1.
 * Otherwise return false.
 */
int
se_compare (
    token_type *p1,		/* first sub-expression pointer */
    int n1,			/* first sub-expression length */
    token_type *p2,		/* second sub-expression pointer */
    int n2,			/* second sub-expression length */
    int *diff_signp		/* different sign flag pointer */
)
{
	int	l1, l2;
	int	rv;
#if	DEBUG
	int	rv_should_be_false = false;

	if (n1 < 1 || n2 < 1 || (n1 & 1) != 1 || (n2 & 1) != 1 || diff_signp == NULL || p1 == NULL || p2 == NULL) {
		error_bug("Programming error in call to se_compare().");
	}
#endif
	if (((n1 > n2) ? ((n1 + 1) / (n2 + 1)) : ((n2 + 1) / (n1 + 1))) > 3) {
		/* expressions are grossly different in size, no need to compare, they are different */
#if	DEBUG
		rv_should_be_false = true;
#else
		*diff_signp = false;
		return false;
#endif
	}
	/* Find the proper ground levels of parentheses for the two sub-expressions: */
	l1 = min_level(p1, n1);
	l2 = min_level(p2, n2);
	rv = compare_recurse(p1, n1, l1, p2, n2, l2, diff_signp, 0);
#if	DEBUG
	if (rv && rv_should_be_false) {
		error_bug("Expression compare optimization failed in se_compare().");
	}
#endif
	return rv;
}

/*
 * Recursively compare each parenthesized sub-expression.
 * This is the most used function in Mathomatic.
 * Optimizing or streamlining this would greatly speed things up.
 */
static int
compare_recurse (
    token_type *p1, int n1, int l1,
    token_type *p2, int n2, int l2,
    int *diff_signp,
    int base		/* number of entries used in compare_operands[] */
)
{
#define	compare_epsilon	epsilon

	token_type	*pv1, *ep1, *ep2;
	int		i, j;
	int		len;
	int		first;
	int		oc2;				/* operand count 2 */
	token_type	**opa2 = &compare_operands[base];	/* operand pointer array 2 */
	char		*used = &compare_used[base];	/* operand used flag array 2 */
	int		last_op1, op1 = 0, op2 = 0;
	int		diff_op = false;
	double		d1, c1, c2;

	*diff_signp = false;
	if (n1 == 1 && n2 == 1) {
		if (p1->kind != p2->kind) {
			return false;
		}
		switch (p1->kind) {
		case VARIABLE:
			if (sign_cmp_flag && (p1->token.variable & VAR_MASK) == SIGN) {
				return((p2->token.variable & VAR_MASK) == SIGN);
			} else {
				return(p1->token.variable == p2->token.variable);
			}
			break;
		case CONSTANT:
			c1 = p1->token.constant;
			c2 = p2->token.constant;
			if (c1 == c2) {
				return true;
			} else if (c1 == -c2) {
				*diff_signp = true;
				return true;
			}
			d1 = fabs(c1) * compare_epsilon;
			if (fabs(c1 - c2) < d1) {
				return true;
			}
			if (fabs(c1 + c2) < d1) {
				*diff_signp = true;
				return true;
			}
			break;
		case OPERATOR:
			error_bug("Programming error in call to compare_recurse().");
			break;
		}
		return false;
	}
#if	DEBUG
	if (n1 < 1 || n2 < 1 || (n1 & 1) != 1 || (n2 & 1) != 1) {
		error_bug("Programming error in call to compare_recurse().");
	}
#endif
	ep1 = &p1[n1];
	ep2 = &p2[n2];
	for (pv1 = p1 + 1; pv1 < ep1; pv1 += 2) {
		if (pv1->level == l1) {
			op1 = pv1->token.operatr;
			break;
		}
	}
	for (pv1 = p2 + 1; pv1 < ep2; pv1 += 2) {
		if (pv1->level == l2) {
			op2 = pv1->token.operatr;
			break;
		}
	}
	if (op2 == 0) {
		if (op1 != TIMES && op1 != DIVIDE)
			return false;
		goto no_op2;
	}
	switch (op1) {
	case PLUS:
	case MINUS:
		if (op2 != PLUS && op2 != MINUS)
			diff_op = true;
		break;
	case 0:
		if (op2 != TIMES && op2 != DIVIDE)
			return false;
		break;
	case TIMES:
	case DIVIDE:
		if (op2 != TIMES && op2 != DIVIDE)
			diff_op = true;
		break;
	default:
		if (op2 != op1)
			diff_op = true;
		break;
	}
	if (diff_op) {
		if (p1->kind == CONSTANT && p1->level == l1 && op1 == TIMES) {
			if (fabs(fabs(p1->token.constant) - 1.0) <= compare_epsilon) {
				if (!compare_recurse(p1 + 2, n1 - 2, min_level(p1 + 2, n1 - 2), p2, n2, l2, diff_signp, base)) {
					return false;
				}
				if (p1->token.constant < 0.0) {
					*diff_signp ^= true;
				}
				return true;
			}
		}
		if (p2->kind == CONSTANT && p2->level == l2 && op2 == TIMES) {
			if (fabs(fabs(p2->token.constant) - 1.0) <= compare_epsilon) {
				if (!compare_recurse(p1, n1, l1, p2 + 2, n2 - 2, min_level(p2 + 2, n2 - 2), diff_signp, base)) {
					return false;
				}
				if (p2->token.constant < 0.0) {
					*diff_signp ^= true;
				}
				return true;
			}
		}
		return false;
	}
no_op2:
	if (base + 1 >= ARR_CNT(compare_operands)) {
		debug_string(1, "Expression too big to compare, because MAX_COMPARE_TERMS exceeded.");
		return false;
	}
	opa2[0] = p2;
	used[0] = false;
	oc2 = 1;
	for (pv1 = p2 + 1; pv1 < ep2; pv1 += 2) {
		if (pv1->level == l2) {
			opa2[oc2] = pv1 + 1;
			used[oc2] = false;
			if (base + ++oc2 >= ARR_CNT(compare_operands)) {
				debug_string(1, "Expression too big to compare, because MAX_COMPARE_TERMS exceeded.");
				return false;
			}
		}
	}
	opa2[oc2] = pv1 + 1;
	last_op1 = 0;
	first = true;
	for (pv1 = p1;;) {
		for (len = 1; &pv1[len] < ep1; len += 2)
			if (pv1[len].level <= l1)
				break;
		for (i = 0;; i++) {
			if (i >= oc2) {
				if ((op1 == TIMES || op1 == DIVIDE) && pv1->level == l1 && pv1->kind == CONSTANT) {
					if (fabs(fabs(pv1->token.constant) - 1.0) <= compare_epsilon) {
						if (pv1->token.constant < 0.0) {
							*diff_signp ^= true;
						}
						break;
					}
				}
				return false;
			}
			if (used[i]) {
				continue;
			}
			switch (op1) {
			case PLUS:
			case MINUS:
				break;
			case 0:
			case TIMES:
			case DIVIDE:
				if ((last_op1 == DIVIDE) != ((i != 0)
				    && ((opa2[i] - 1)->token.operatr == DIVIDE)))
					continue;
				break;
			default:
				if ((last_op1 == 0) != (i == 0))
					return false;
				break;
			}
			if (compare_recurse(pv1, len, (pv1->level <= l1) ? l1 : (l1 + 1),
			    opa2[i], (opa2[i+1] - opa2[i]) - 1, (opa2[i]->level <= l2) ? l2 : (l2 + 1), &j, base + oc2 + 1)) {
				switch (op1) {
				case 0:
				case TIMES:
				case DIVIDE:
					*diff_signp ^= j;
					break;
				case PLUS:
				case MINUS:
					if (last_op1 == MINUS)
						j = !j;
					if (i != 0 && (opa2[i] - 1)->token.operatr == MINUS)
						j = !j;
					if (!first) {
						if (*diff_signp != j)
							continue;
					} else {
						*diff_signp = j;
						first = false;
					}
					break;
/*				case POWER:
Someday fix so that (x-y)^6 compares identical to (y-x)^6.
Also (x-y)^5 should compare identical with different sign to (y-x)^5.
*/
				default:
					if (j)
						continue;
					break;
				}
				used[i] = true;
				break;
			}
		}
		pv1 += len;
		if (pv1 >= ep1)
			break;
		last_op1 = pv1->token.operatr;
		pv1++;
	}
	for (i = 0; i < oc2; i++) {
		if (!used[i]) {
			if ((op2 == TIMES || op2 == DIVIDE) && opa2[i]->level == l2 && opa2[i]->kind == CONSTANT) {
				if (fabs(fabs(opa2[i]->token.constant) - 1.0) <= compare_epsilon) {
					if (opa2[i]->token.constant < 0.0) {
						*diff_signp ^= true;
					}
					continue;
				}
			}
			return false;
		}
	}
	return true;
}

/*
 * Take out meaningless "sign" variables and negative constants.
 * Simplify imaginary numbers raised to the power of some constants.
 *
 * Return true if equation side was modified.
 */
int
elim_sign (token_type *equation, int *np)
{
	int		i, j, k;
	int		level;
	int		modified = false;
	int		op;
	double		d;
	double		numerator, denominator;

	for (i = 1; i < *np; i += 2) {
#if	DEBUG
		if (equation[i].kind != OPERATOR) {
			error_bug("Error in elim_sign().");
		}
#endif
		level = equation[i].level;
		if (equation[i+1].kind == CONSTANT
		    && equation[i].token.operatr == POWER
		    && ((equation[i+1].level == level)
		    || (equation[i+1].level == level + 1))) {
			if (equation[i+1].level == level + 1) {
				if (i + 3 >= *np || equation[i+2].token.operatr != TIMES)
					continue;
				for (k = i + 2; k < *np && equation[k].level >= (level + 1); k += 2)
					;
				if (k <= i + 2)
					continue;
				if (!is_integer_expr(&equation[i+3], k - (i + 3)))
					continue;
			}
			f_to_fraction(equation[i+1].token.constant, &numerator, &denominator);
			if (always_positive(numerator)) {
				if (equation[i-1].level == level
				    && equation[i-1].kind == VARIABLE
				    && equation[i-1].token.variable == IMAGINARY) {
					equation[i-1].kind = CONSTANT;
					equation[i-1].token.constant = -1.0;
					equation[i+1].token.constant /= 2.0;
					modified = true;
					continue;
				}
				op = 0;
				for (j = i - 1; (j >= 0) && equation[j].level >= level; j--) {
					if (equation[j].level <= level + 1) {
						if (equation[j].kind == OPERATOR) {
							op = equation[j].token.operatr;
							break;
						}
					}
				}
				switch (op) {
				case 0:
				case TIMES:
				case DIVIDE:
					for (j = i - 1; (j >= 0) && equation[j].level >= level; j--) {
						if (equation[j].level <= level + 1) {
							if (equation[j].kind == VARIABLE
							    && (equation[j].token.variable & VAR_MASK) == SIGN) {
								equation[j].kind = CONSTANT;
								equation[j].token.constant = 1.0;
								modified = true;
							} else if (equation[j].kind == CONSTANT
#if	LIBRARY						/* matho_value() and the code are NaN for the wrong sign in (-1*x)^(2/5) */
							    && denominator <= 3.0
#endif
							    && equation[j].token.constant < 0.0) {
								equation[j].token.constant = -equation[j].token.constant;
								modified = true;
							}
						}
					}
				}
			} else {
				if (equation[i-1].level == level && equation[i-1].kind == VARIABLE) {
					if (equation[i-1].token.variable == IMAGINARY && equation[i+1].level == level) {
						d = fmod(equation[i+1].token.constant, 4.0);
						if (d == 1.0) {
							equation[i].token.operatr = TIMES;
							equation[i+1].token.constant = 1.0;
							modified = true;
						} else if (d == 3.0) {
							equation[i].token.operatr = TIMES;
							equation[i+1].token.constant = -1.0;
							modified = true;
						}
					} else if ((equation[i-1].token.variable & VAR_MASK) == SIGN) {
						if (fmod(denominator, 2.0) == 1.0) {
							/* odd root, make root (denominator) 1 */
							numerator = fmod(numerator, 2.0);
							/* all sign^2 now translate to 1 */
							if (numerator != equation[i+1].token.constant) {
								equation[i+1].token.constant = numerator;
								modified = true;
							}
						}
					}
				}
			}
		}
	}
	return modified;
}

/*
 * Do complex number division and move the imaginary number from the denominator to the numerator.
 * This is done by multiplying the numerator and denominator by
 * the conjugate of the complex number in the denominator.
 * This often complicates expressions, so use with care.
 *
 * Includes simple division (1/i# -> -1*i#) conversions now.
 *
 * Return true if equation side was modified.
 */
int
div_imaginary (token_type *equation, int *np)
{
	int		i, j, k;
	int		n;
	int		level;
	int		ilevel;
	int		op;
	int		iloc, biloc, eiloc;
	int		eloc;
	int		modified = false;

	for (i = 1; i < *np; i += 2) {
#if	DEBUG
		if (equation[i].kind != OPERATOR) {
			error_bug("Error in div_imaginary().");
		}
#endif
		if (equation[i].token.operatr == DIVIDE) {
			level = equation[i].level;
#if	1	/* This necessary code makes complex number calculations give different (maybe wrong) results. */
		/* It converts x/i to x*-1*i.  Might be better to do this only when symb_flag is true. */
			if (equation[i+1].level == level
			    && equation[i+1].kind == VARIABLE
			    && equation[i+1].token.variable == IMAGINARY) {
				if (*np + 2 > n_tokens) {
					error_huge();
				}
				blt(&equation[i+2], &equation[i], (*np - i) * sizeof(token_type));
				*np += 2;
				equation[i].level = level;
				equation[i].kind = OPERATOR;
				equation[i].token.operatr = TIMES;
				i++;
				equation[i].level = level;
				equation[i].kind = CONSTANT;
				equation[i].token.constant = -1.0;
				i++;
				equation[i].level = level;
				equation[i].kind = OPERATOR;
				equation[i].token.operatr = TIMES;
				modified = true;
				continue;
			}
#endif
			op = 0;
			iloc = biloc = eiloc = -1;
			k = i;
			for (j = i + 1; j < *np && equation[j].level > level; j++) {
				if (equation[j].kind == OPERATOR && equation[j].level == level + 1) {
					op = equation[j].token.operatr;
					k = j;
					if (iloc >= 0 && eiloc < 0) {
						eiloc = j;
					}
				} else if (equation[j].kind == VARIABLE && equation[j].token.variable == IMAGINARY) {
					if (iloc >= 0) {
						op = 0;
						break;
					}
					iloc = j;
					biloc = k + 1;
				}
			}
			eloc = j;
			if (iloc >= 0 && eiloc < 0) {
				eiloc = j;
			}
			if (iloc < 0 || (op != PLUS && op != MINUS))
				continue;
			ilevel = equation[iloc].level;
			if (ilevel != level + 1) {
				if (ilevel != level + 2) {
					continue;
				}
				if (iloc > biloc && equation[iloc-1].token.operatr != TIMES)
					continue;
				if (iloc + 1 < eiloc) {
					switch (equation[iloc+1].token.operatr) {
					case TIMES:
					case DIVIDE:
						break;
					default:
						continue;
					}
				}
			}
			if ((eloc - (i + 1)) + 5 + (eiloc - biloc) + *np + 2 > n_tokens)
				error_huge();
			n = eloc - (i + 1);
			blt(scratch, &equation[i+1], n * sizeof(token_type));
			scratch[iloc-(i+1)].kind = CONSTANT;
			scratch[iloc-(i+1)].token.constant = 0.0;
			for (j = 0; j < n; j++)
				scratch[j].level += 2;
			scratch[n].level = level + 2;
			scratch[n].kind = OPERATOR;
			scratch[n].token.operatr = POWER;
			n++;
			scratch[n].level = level + 2;
			scratch[n].kind = CONSTANT;
			scratch[n].token.constant = 2.0;
			n++;
			scratch[n].level = level + 1;
			scratch[n].kind = OPERATOR;
			scratch[n].token.operatr = PLUS;
			n++;
			blt(&scratch[n], &equation[biloc], (eiloc - biloc) * sizeof(token_type));
			j = n;
			n += (eiloc - biloc);
			for (k = j; k < n; k++)
				scratch[k].level += 2;
			scratch[n].level = level + 2;
			scratch[n].kind = OPERATOR;
			scratch[n].token.operatr = POWER;
			n++;
			scratch[n].level = level + 2;
			scratch[n].kind = CONSTANT;
			scratch[n].token.constant = 2.0;
			n++;
			scratch[j+(iloc-biloc)].kind = CONSTANT;
			scratch[j+(iloc-biloc)].token.constant = 1.0;
			blt(&equation[iloc+2], &equation[iloc], (*np - iloc) * sizeof(token_type));
			*np += 2;
			ilevel++;
			equation[iloc].level = ilevel;
			equation[iloc].kind = CONSTANT;
			equation[iloc].token.constant = -1.0;
			iloc++;
			equation[iloc].level = ilevel;
			equation[iloc].kind = OPERATOR;
			equation[iloc].token.operatr = TIMES;
			iloc++;
			equation[iloc].level = ilevel;
			blt(&equation[i+1+n], &equation[i], (*np - i) * sizeof(token_type));
			*np += n + 1;
			blt(&equation[i+1], scratch, n * sizeof(token_type));
			i += n + 1;
			equation[i].token.operatr = TIMES;
			modified = true;
		}
	}
	return modified;
}

/*
 * Convert 1/m*(-1*b+y) to (y-b)/m in equation side.
 *
 * Returns true if equation side was modified.
 * "elim_k()" should be called after this if it returns true.
 *
 * This routine also checks the validity of the equation side.
 */
int
reorder (token_type *equation, int *np)
{
	return(order_recurse(equation, np, 0, 1));
}

static void
swap (token_type *equation, int *np, int level, int i1, int i2)
{
	int	e1, e2;
	int	n1, n2;

	for (e1 = i1 + 1;; e1 += 2) {
		if (e1 >= *np || equation[e1].level <= level)
			break;
	}
	for (e2 = i2 + 1;; e2 += 2) {
		if (e2 >= *np || equation[e2].level <= level)
			break;
	}
	n1 = e1 - i1;
	n2 = e2 - i2;
	blt(scratch, &equation[i1], (e2 - i1) * sizeof(token_type));
	if ((i1 + n2) != e1) {
		blt(&equation[i1+n2], &equation[e1], (i2 - e1) * sizeof(token_type));
	}
	blt(&equation[i1], &scratch[i2-i1], n2 * sizeof(token_type));
	blt(&equation[e2-n1], scratch, n1 * sizeof(token_type));
}

/*
 * Recursively check and possibly reorder a "level" sub-expression
 * which starts at "loc" in an equation side.
 */
static int
order_recurse (token_type *equation, int *np, int loc, int level)
{
	int	i, j, k, n;
	int	op = 0;
	int	modified = false;

/* check passed sub-expression for validity: */
	if ((loc & 1) != 0) {
		goto corrupt;
	}
	for (i = loc; i < *np;) {
		if (equation[i].level < level) {
			if (equation[i].kind != OPERATOR || equation[i].level < 1) {
				goto corrupt;
			}
			break;
		}
		if (equation[i].level > level) {
			modified |= order_recurse(equation, np, i, level + 1);
			i++;
			for (; i < *np && equation[i].level > level; i++)
				;
			continue;
		} else {
			if (equation[i].kind == OPERATOR) {
				if ((i & 1) == 0 || equation[i].token.operatr == 0) {
					goto corrupt;
				}
				if (op) {
					switch (equation[i].token.operatr) {
					case PLUS:
					case MINUS:
						if (op == PLUS || op == MINUS)
							break;
						goto corrupt;
					case TIMES:
					case DIVIDE:
						if (op == TIMES || op == DIVIDE)
							break;
					default:
						goto corrupt;
					}
				} else {
					op = equation[i].token.operatr;
				}
			} else {
				if ((i & 1) != 0)
					goto corrupt;
			}
		}
		i++;
	}
	if ((i & 1) == 0) {	/* "i" should be at the end of the current sub-expression */
		goto corrupt;
	}
/* reorder sub-expression if needed: */
	switch (op) {
	case PLUS:
	case MINUS:
		if (equation[loc].kind == CONSTANT && equation[loc].token.constant < 0.0) {
			if (equation[loc].level == level || (equation[loc+1].level == level + 1
			    && (equation[loc+1].token.operatr == TIMES || equation[loc+1].token.operatr == DIVIDE))) {
				for (j = loc + 1; j < i; j += 2) {
					if (equation[j].level == level && equation[j].token.operatr == PLUS) {
						swap(equation, np, level, loc, j + 1);
						modified = true;
						break;
					}
				}
			}
		}
		break;
	case TIMES:
	case DIVIDE:
		for (j = loc + 1;; j += 2) {
			if (j >= i)
				return modified;
			if (equation[j].level == level && equation[j].token.operatr == DIVIDE)
				break;
		}
		for (k = j + 2; k < i;) {
			if (equation[k].level == level && equation[k].token.operatr == TIMES) {
				for (n = k + 2; n < i && equation[n].level > level; n += 2)
					;
				n -= k;
				blt(scratch, &equation[k], n * sizeof(token_type));
				blt(&equation[j+n], &equation[j], (k - j) * sizeof(token_type));
				blt(&equation[j], scratch, n * sizeof(token_type));
				j += n;
				k += n;
				modified = true;
				continue;
			}
			k += 2;
		}
		break;
	}
	return modified;
corrupt:
	error_bug("Internal representation of expression is corrupt!");
	return modified;	/* not reached */
}

/*
 * Try to rationalize the denominator of algebraic fractions.
 * Only works with a square root in the denominator
 * and sometimes helps with simplification.
 *
 * Returns true if something was done.
 * Unfactoring needs to be done immediately, if this returns true.
 */
int
rationalize (token_type *equation, int *np)
{
	int	i, j, k;
	int	i1, k1;
	int	div_level;
	int	end_loc, neg_one_loc = -1;
	int	flag;
	int	modified = false;
	int	count;

	for (i = 1;; i += 2) {
be_thorough:
		if (i >= *np)
			break;
#if	DEBUG
		if (equation[i].kind != OPERATOR) {
			error_bug("Bug in rationalize().");
		}
#endif
		if (equation[i].token.operatr == DIVIDE) {
			div_level = equation[i].level;
			count = 0;
			j = -1;
			for (end_loc = i + 2; end_loc < *np && equation[end_loc].level > div_level; end_loc += 2) {
				if (equation[end_loc].level == (div_level + 1)) {
					count++;
					if (j < 0) {
						j = end_loc;
					}
				}
			}
			if (j < 0)
				continue;
			switch (equation[j].token.operatr) {
			case PLUS:
			case MINUS:
				break;
			default:
				continue;
			}
			i1 = i;
do_again:
			flag = false;
			for (k = j - 2; k > i1; k -= 2) {
				if (equation[k].level == (div_level + 2)) {
					switch (equation[k].token.operatr) {
					case TIMES:
					case DIVIDE:
						flag = 1;
						break;
					case POWER:
						flag = 2;
						break;
					}
					break;
				}
			}
			if (flag) {
				for (k = j - 2; k > i1; k -= 2) {
					if ((equation[k].level == (div_level + 2)
					    || (equation[k].level == (div_level + 3) && flag == 1))
					    && equation[k].token.operatr == POWER
					    && equation[k].level == equation[k+1].level
					    && equation[k+1].kind == CONSTANT
					    && fmod(equation[k+1].token.constant, 1.0) == 0.5) {
						for (k1 = i + 2; k1 < end_loc; k1 += 2) {
							if (equation[k1].token.operatr == POWER
							    && equation[k1].level == equation[k1+1].level
							    && equation[k1+1].kind == CONSTANT
							    && fmod(equation[k1+1].token.constant, 1.0) == 0.5) {
								/* make sure we will actually be eliminating ^.5 from the denominator: */
								if (k != k1 && !(equation[k1].level == (div_level + 2) && count == 1)) {
									i += 2;
									goto be_thorough;
								}
								/* avoid rationalizing absolute values: */
								if (equation[k1-1].level == (equation[k1].level + 1)
								    && equation[k1-2].level == equation[k1-1].level
								    && equation[k1-1].kind == CONSTANT
								    && equation[k1-2].token.operatr == POWER) {
									i += 2;
									goto be_thorough;
								}
							}
						}
						neg_one_loc = i1 + 1;
						k = i1 - i;
						blt(scratch, &equation[i+1], k * sizeof(token_type));
						scratch[k].level = div_level + 2;
						scratch[k].kind = CONSTANT;
						scratch[k].token.constant = -1.0;
						k++;
						scratch[k].level = div_level + 2;
						scratch[k].kind = OPERATOR;
						scratch[k].token.operatr = TIMES;
						k++;
						blt(&scratch[k], &equation[neg_one_loc], (end_loc - neg_one_loc) * sizeof(token_type));
						for (k1 = 0; k1 < (j - neg_one_loc); k1++, k++)
							scratch[k].level++;
						k = end_loc - (i + 1) + 2;
						if (*np + 2 * (k + 1) > n_tokens) {
							error_huge();
						}
						blt(&equation[end_loc+(2*(k+1))], &equation[end_loc], (*np - end_loc) * sizeof(token_type));
						*np += 2 * (k + 1);
						k1 = end_loc;
						equation[k1].level = div_level;
						equation[k1].kind = OPERATOR;
						equation[k1].token.operatr = TIMES;
						k1++;
						blt(&equation[k1], scratch, k * sizeof(token_type));
						k1 += k;
						equation[k1].level = div_level;
						equation[k1].kind = OPERATOR;
						equation[k1].token.operatr = DIVIDE;
						k1++;
						blt(&equation[k1], scratch, k * sizeof(token_type));
						k1 += k;
						debug_string(1, "Square roots in denominator rationalized:");
						side_debug(1, &equation[i+1], k1 - (i + 1));
						i = k1;
						modified = true;
						goto be_thorough;
					}
				}
			}
			if (j >= end_loc)
				continue;
			i1 = j;
			for (j += 2; j < end_loc; j += 2) {
				if (equation[j].level == (div_level + 1)) {
					break;
				}
			}
			goto do_again;
		}
	}
	return modified;
}
