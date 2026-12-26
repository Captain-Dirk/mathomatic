/*
 * Mathomatic simplifying and general polynomial routines.
 * Includes polynomial and smart division, polynomial factoring, etc.
 * Globals tlhs[] and trhs[] are used and wiped out by most of these routines.
 *
 * The polynomial division and GCD routines here are not recursive,
 * due to the global static expression storage areas.
 * This limits the polynomial GCD routines to mostly univariate operation.
 * This also does not allow their use during solving.
 * So far, these limitations have been a good thing,
 * making Mathomatic faster and more stable and reliable.
 * Making polynomial GCD calculations partially recursive
 * with one level of recursion would enable multivariate operation for most cases, I think.
 *
 * Mathomatic has proved it is practical and efficient to do
 * generalized polynomial operations.  By generalized, I mean that
 * the coefficients of polynomials are not specially treated or stored in any way.
 * They are not separated out from the main variable of the polynomial.
 * Maximum simplification of all expressions is not possible unless everything is generalized.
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

#define	REMAINDER_IS_ZERO()	(n_trhs == 1 && trhs[0].kind == CONSTANT && trhs[0].token.constant == 0.0)

/*
 * The following static expression storage areas are of non-standard size
 * and must only be used for temporary storage.
 * Most Mathomatic expression manipulation and simplification routines should not be used
 * on non-standard or constant size expression storage areas.
 * Standard size expression storage areas that may be
 * manipulated or simplified are the equation spaces, tlhs[], trhs[], and tes[] only.
 */
token_type	divisor[DIVISOR_SIZE];		/* static expression storage areas for polynomial and smart division */
int		n_divisor;			/* length of expression in divisor[] */
token_type	quotient[DIVISOR_SIZE];
int		n_quotient;			/* length of expression in quotient[] */
token_type	gcd_divisor[DIVISOR_SIZE];	/* static expression storage area for polynomial GCD routine */
int		len_d;				/* length of expression in gcd_divisor[] */

static int pf_recurse(token_type *equation, int *np, int loc, int level, int do_repeat);
static int pf_sub(token_type *equation, int *np, int loc, int len, int level, int do_repeat);
static int save_factors(token_type *equation, int *np, int loc1, int len, int level);
static int do_gcd(long *vp);
static int mod_recurse(token_type *equation, int *np, int loc, int level);
static int polydiv_recurse(token_type *equation, int *np, int loc, int level);
static int pdiv_recurse(token_type *equation, int *np, int loc, int level, int code);
static int poly_div_sub(token_type *d1, int len1, token_type *d2, int len2, long *vp);
static int find_highest_count(token_type *p1, int n1, token_type *p2, int n2, long *vp1);

/*
 * Compare function for qsort(3).
 */
static int _cdecl
poly_vcmp (void const *v1, void const *v2)
{
	sort_type const *p1 = (sort_type const *)v1, *p2 = (sort_type const *)v2;
	if (p2->count == p1->count) {
		if (p1->v < p2->v)
			return -1;
		if (p1->v == p2->v)
			return 0;
		return 1;
	}
	return(p2->count - p1->count);
}

/*
 * Return true if passed expression is strictly a single polynomial term in variable v.
 * The general form of a polynomial term is c*(v^d)
 * The coefficient (c) and exponent (d) may be any expression,
 * as long as it doesn't contain the variable v.
 */
int
poly_in_v_sub (
    token_type *p1,	/* expression pointer */
    int n,		/* expression length */
    long v,		/* Mathomatic variable */
    int allow_divides	/* if true, allow division by variable */
)
{
	int	i, k;
	int	level, vlevel;
	int	count;

	level = min_level(p1, n);
	for (i = 0, count = 0; i < n; i += 2) {
		if (p1[i].kind == VARIABLE && p1[i].token.variable == v) {
			count++;
			if (count > 1)
				return false;
			vlevel = p1[i].level;
			if (vlevel == level || vlevel == (level + 1)) {
				for (k = 1; k < n; k += 2) {
					if (p1[k].level == level) {
						switch (p1[k].token.operatr) {
						case DIVIDE:
							if (!allow_divides && k == (i - 1))
								return false;
						case TIMES:
							continue;
						case POWER:
							if (k == (i + 1))
								continue;
						default:
							return false;
						}
					}
				}
				if (vlevel == (level + 1)) {
					if ((i + 1) < n && p1[i+1].level == vlevel
					    && p1[i+1].token.operatr == POWER) {
						continue;
					}
				} else {
					continue;
				}
			}
			return false;
		}
	}
	return true;
}

/*
 * Return true if passed expression is a polynomial in the given variable v.
 * The coefficients and exponents may be anything, as long as they don't contain the variable v.
 * The passed expression should be fully unfactored, for a proper determination.
 */
int
poly_in_v (
    token_type *p1,	/* expression pointer */
    int n,		/* expression length */
    long v,		/* Mathomatic variable */
    int allow_divides	/* allow variable to be right of a divide (negative exponents) as a polynomial term */
)
{
	int	i, j;

	for (i = 1, j = 0;; i += 2) {
		if (i >= n || (p1[i].level == 1
		    && (p1[i].token.operatr == PLUS || p1[i].token.operatr == MINUS))) {
			if (!poly_in_v_sub(&p1[j], i - j, v, allow_divides)) {
				return false;
			}
			j = i + 1;
		}
		if (i >= n)
			break;
	}
	return true;
}

/*
 * Factor polynomials by calling pf_sub() for every additive sub-expression.
 * Factors repeated factor polynomials (like (x+1)^5) if do_repeat is true.
 * And always factors multivariate polynomials with symbolic factors (like (x+a)*(x+b)).
 *
 * Does not factor polynomials with different numeric factors (like (x+1)*(x+2)).
 *
 * Because of accumulated floating point round-off error,
 * this routine does not succeed at factoring most large polynomials.
 *
 * Return true if equation side was modified (factored).
 */
int
poly_factor (
    token_type *equation,	/* pointer to the beginning of equation side */
    int *np,			/* pointer to length of equation side */
    int do_repeat		/* factor repeated factors flag */
)
{
	return pf_recurse(equation, np, 0, 1, do_repeat);
}

static int
pf_recurse (token_type *equation, int *np, int loc, int level, int do_repeat)
{
	int	modified = false;
	int	i;
	int	count = 0, level_count = 0;

	for (i = loc + 1; i < *np && equation[i].level >= level; i += 2) {
		switch (equation[i].token.operatr) {
		case PLUS:
		case MINUS:
			count++;
			if (equation[i].level == level) {
				level_count++;
			}
		}
	}
	if (level_count && count > 1) {	/* so we don't factor expressions with only one additive operator */
		/* try to factor the sub-expression */
		modified = pf_sub(equation, np, loc, i - loc, level, do_repeat);
	}
	for (i = loc; i < *np && equation[i].level >= level;) {
		if (equation[i].level > level) {
			modified |= pf_recurse(equation, np, i, level + 1, do_repeat);
			i++;
			for (; i < *np && equation[i].level > level; i += 2)
				;
			continue;
		}
		i++;
	}
	return modified;
}

/*
 * Polynomial factoring subroutine.
 * It can't factor everything, but it usually can factor polynomials
 * if it will make the expression size smaller.
 *
 * Return true if equation side was modified (factored).
 */
static int
pf_sub (
    token_type *equation,	/* equation side holding the possible polynomial to factor */
    int *np,			/* pointer to length of equation side */
    int loc,			/* index of start of polynomial in equation side */
    int len,			/* length of polynomial */
    int level,			/* level of additive operators in polynomial */
    int do_repeat		/* factor repeated factors flag */
)
{
	token_type	*p1;
	int		modified = false, symbolic_modified = false;
	int		i, j, k;
	long		v = 0, v1, last_v;
	int		len_first = 0;
	int		loc1, loc2, len2 = 0;
	int		loct, lent;
	int		count;
	jmp_buf		save_save;
	int		div_flag = 3;
	int		vc, cnt;
	sort_type	va[MAX_VARS];
	double		d;
	int		old_partial;

	debug_string(3, "Entering pf_sub().");
	old_partial = partial_flag;
	loc2 = loc1 = loc;
	find_greatest_power(&equation[loc1], len, &v, &d, &j, &k, &div_flag);
	if (v == 0)
		return false;
	blt(save_save, jmp_save, sizeof(jmp_save));
	if ((i = setjmp(jmp_save)) != 0) {	/* trap errors */
		partial_flag = old_partial;
		blt(jmp_save, save_save, sizeof(jmp_save));
		if (i == 13) {	/* critical error code */
			longjmp(jmp_save, i);
		}
		return(modified || symbolic_modified);
	}
/* First factor polynomials with repeated factors */
/* using poly_gcd(polynomial, v * differentiate(polynomial, v)) to discover the factors: */
	for (count = 1; do_repeat; count++) {
		blt(trhs, &equation[loc1], len * sizeof(token_type));
		n_trhs = len;
		partial_flag = false;
		uf_simp(trhs, &n_trhs);
		partial_flag = old_partial;
		if (level1_plus_count(trhs, n_trhs) < 2) {
/* must be at least 2 level 1 additive operators to be factorable */
			goto skip_factor;
		}
/* create a variable list with counts of the number of times each variable occurs: */
		last_v = 0;
		for (vc = 0; vc < ARR_CNT(va);) {
			cnt = 0;
			v1 = -1;
			for (i = 0; i < n_trhs; i += 2) {
				if (trhs[i].kind == VARIABLE && trhs[i].token.variable > last_v) {
					if (v1 == -1 || trhs[i].token.variable < v1) {
						v1 = trhs[i].token.variable;
						cnt = 1;
					} else if (trhs[i].token.variable == v1) {
						cnt++;
					}
				}
			}
			if (v1 == -1)
				break;
			last_v = v1;
			va[vc].v = v1;
			va[vc].count = cnt;
			vc++;
		}
		side_debug(3, &equation[loc1], len);
		side_debug(3, trhs, n_trhs);
/* Find a valid polynomial base variable "v": */
		cnt = -1;
		if (v) {
			if (vc > 1 && !poly_in_v(trhs, n_trhs, v, true)) {
				v = 0;
			}
		}
		for (i = 0; i < vc; i++) {
			if ((va[i].v & VAR_MASK) <= SIGN) {
				continue;
			}
			if (v == 0) {
				if (poly_in_v(trhs, n_trhs, va[i].v, true)) {
					v = va[i].v;
				}
			}
			if (cnt < 0 || va[i].count < cnt) {
				cnt = va[i].count;
			}
		}
		if (cnt <= 1)	/* A polynomial requires 2 or more instances of every normal variable to be factorable. */
			goto skip_factor;
		if (v == 0) {
#if	1
			goto skip_factor;
#else
/* no polynomial variables found, try differentiating with respect to each normal variable until one works */
			for (i = 0; i < vc; i++) {
				if ((va[i].v & VAR_MASK) <= SIGN) {
					continue;
				}
				v = va[i].v;
				blt(tlhs, trhs, n_trhs * sizeof(token_type));
				n_tlhs = n_trhs;
				if (differentiate(tlhs, &n_tlhs, v)) {
					break;
				}
				v = 0;
			}
			if (v == 0) {
				goto skip_factor;
			}
#endif
		} else {
			blt(tlhs, trhs, n_trhs * sizeof(token_type));
			n_tlhs = n_trhs;
			if (!differentiate(tlhs, &n_tlhs, v)) {
				break;
			}
		}
#if	!SILENT
		if (debug_level >= 3) {
			list_var(v, 0);
			fprintf(gfp, _("Differentiation successful using variable %s.\n"), var_str);
		}
#endif
		simp_loop(tlhs, &n_tlhs);
		if ((n_tlhs + 2) > min(DIVISOR_SIZE, n_tokens))
			break;
		for (i = 0; i < n_tlhs; i++)
			tlhs[i].level++;
		tlhs[n_tlhs].kind = OPERATOR;
		tlhs[n_tlhs].level = 1;
		tlhs[n_tlhs].token.operatr = TIMES;
		n_tlhs++;
		tlhs[n_tlhs].kind = VARIABLE;
		tlhs[n_tlhs].level = 1;
		tlhs[n_tlhs].token.variable = v;
		n_tlhs++;
		uf_simp(tlhs, &n_tlhs);
		if (poly_gcd(&equation[loc1], len, tlhs, n_tlhs, v) <= 0)
			break;
		if (level1_plus_count(tlhs, n_tlhs) == 0)
			break;
		if (!save_factors(equation, np, loc1, len, level))
			break;
		loc1 += n_tlhs + 1;
		len = n_trhs;
		switch (count) {
		case 1:
			debug_string(1, "Polynomial with repeated factor factored.");
			len_first = n_tlhs;
			loc2 = loc1;
			break;
		case 2:
			len2 = n_tlhs;
			break;
		}
		modified = true;
	}
/* Now factor polynomials with symbolic factors by grouping: */
	if (!modified) {
		last_v = 0;
next_v:
		p1 = &equation[loc1];
		blt(trhs, p1, len * sizeof(token_type));
		n_trhs = len;
		uf_simp_no_repeat(trhs, &n_trhs);
		if (level1_plus_count(trhs, n_trhs) < 2) {
/* must be at least 2 level 1 additive operators to be factorable */
			goto skip_factor;
		}
		for (;;) {
			v = -1;
			for (i = 0; i < len; i += 2) {
				if (p1[i].kind == VARIABLE && p1[i].token.variable > last_v) {
					if (v == -1 || p1[i].token.variable < v) {
						v = p1[i].token.variable;
					}
				}
			}
			if (v == -1) {
				break;
			}
			last_v = v;
			/* make sure there is more than one "v" raised to the highest power: */
			if (find_greatest_power(trhs, n_trhs, &v, &d, &j, &k, &div_flag) <= 1) {
				continue;
			}
			blt(tlhs, trhs, n_trhs * sizeof(token_type));
			n_tlhs = n_trhs;
			/* do the grouping: */
			while (factor_plus(tlhs, &n_tlhs, v, 0.0)) {
				simp_loop(tlhs, &n_tlhs);
			}
			/* extract the highest power group: */
			if (find_greatest_power(tlhs, n_tlhs, &v, &d, &j, &k, &div_flag) != 1) {
				continue;
			}
			if (j) {
				blt(tlhs, &tlhs[j], k * sizeof(token_type));
			}
			n_tlhs = k;
#if	!SILENT
			if (debug_level >= 3) {
				fprintf(gfp, _("Trying factor: "));
				list_proc(tlhs, n_tlhs, false);
				fprintf(gfp, "\n");
			}
#endif
			if (poly_gcd(&equation[loc1], len, tlhs, n_tlhs, 0L) <= 0)
				goto next_v;
			if (level1_plus_count(tlhs, n_tlhs) == 0)
				goto next_v;
			if (!symbolic_modified) {
				debug_string(1, "Symbolic polynomial factored.");
			} else {
				debug_string(1, "Found another symbolic factor.");
			}
			if (!save_factors(equation, np, loc1, len, level))
				break;
			len = n_tlhs;
			symbolic_modified = true;
			last_v = 0;
			goto next_v;
		}
	}
skip_factor:
	blt(jmp_save, save_save, sizeof(jmp_save));
	if (modified) {
/* Repeated factor was factored out. */
/* See if we can factor out more of the repeated factor. */
		if (len2) {
			loct = loc2;
			lent = len2;
		} else {
			loct = loc;
			lent = len_first;
		}
		if (poly_gcd(&equation[loc1], len, &equation[loct], lent, v) > 0) {
			if (save_factors(equation, np, loc1, len, level)) {
				loc1 += n_tlhs + 1;
				len = n_trhs;
			}
		}
		if (len2) {
			loc1 = loc2;
			len = len2;
		}
		if (poly_gcd(&equation[loc], len_first, &equation[loc1], len, 0L) > 0) {
			save_factors(equation, np, loc, len_first, level);
		}
	}
	if (modified || symbolic_modified) {
		for (i = loc; i < *np && equation[i].level >= level; i++)
			;
#if	DEBUG
		if ((i & 1) != 1) {
			error_bug("Error in result of pf_sub().");
		}
#endif
		debug_string(1, "Resulting factors of pf_sub():");
		side_debug(1, &equation[loc], i - loc);
	}
	return(modified || symbolic_modified);
}

static int
save_factors (token_type *equation, int *np, int loc1, int len, int level)
{
	int	i, j;

	i = n_tlhs + 1 + n_trhs;
	if (i > (len * 3))
		goto rejected;
	if ((*np + (i - len)) > n_tokens)
		goto rejected;
	blt(&equation[loc1+i], &equation[loc1+len], (*np - (loc1 + len)) * sizeof(token_type));
	*np += i - len;
	blt(&equation[loc1], tlhs, n_tlhs * sizeof(token_type));
	i = loc1 + n_tlhs;
	equation[i].level = 0;
	equation[i].kind = OPERATOR;
	equation[i].token.operatr = TIMES;
	i++;
	blt(&equation[i], trhs, n_trhs * sizeof(token_type));
	i += n_trhs;
	for (j = loc1; j < i; j++)
		equation[j].level += level;
	return true;
rejected:
	debug_string(1, "Polynomial factor rejected because too large.");
	return false;
}

/*
 * Remove level 1 trivial factors and divides from tlhs[].
 * Makes it a simpler factor that looks a lot nicer and is easier to work with.
 *
 * Return true if result is a level 1 additive expression.
 * If this returns false, nothing is removed.
 */
int
remove_factors(void)
{
	int	i, j, k;
	int	plus_flag = false, divide_flag = false;
	int	op;

	debug_string(3, "Entering remove_factors() with: ");
	side_debug(3, tlhs, n_tlhs);
	do {
		simp_ssub(tlhs, &n_tlhs, 0L, 1.0, false, true, 4);
	} while (uf_power(tlhs, &n_tlhs));
	for (i = 1, j = 0, k = 0;; i += 2) {
		if (i >= n_tlhs) {
			if (plus_flag && !divide_flag) {
				if (k > 0)
					j--;
				blt(&scratch[k], &tlhs[j], (i - j) * sizeof(token_type));
				k += i - j;
			}
			if (k <= 0) {
				debug_string(3, "Leaving remove_factors() with false return and no change.");
				return false;
			}
			blt(tlhs, scratch, k * sizeof(token_type));
			n_tlhs = k;
			debug_string(3, "Leaving remove_factors() with success and: ");
			side_debug(3, tlhs, n_tlhs);
			return true;
		}
		op = tlhs[i].token.operatr;
		switch (tlhs[i].level) {
		case 1:
			switch (op) {
			case PLUS:
			case MINUS:
				plus_flag = true;
				continue;
			case TIMES:
			case DIVIDE:
				break;
			default:
				debug_string(3, "Leaving remove_factors() with false return and no change.");
				return false;
			}
			if (plus_flag && !divide_flag) {
				if (k > 0)
					j--;
				blt(&scratch[k], &tlhs[j], (i - j) * sizeof(token_type));
				k += i - j;
			}
			plus_flag = false;
			divide_flag = (op == DIVIDE);
			j = i + 1;
			break;
		case 2:
			switch (op) {
			case PLUS:
			case MINUS:
				plus_flag = true;
			}
			break;
		}
	}
}

/*
 * This is the Euclidean GCD algorithm applied to polynomials.
 * It needs to be made multivariate by making it recursive.
 *
 * Return the number of iterations (divisions), if successful,
 * with the polynomial GCD result in gcd_divisor[] and len_d.
 * Else return 0 or negative on failure.  If 0, might work if operands switched,
 * If a negative number, switching operands won't work either.
 */
static int
do_gcd (
    long *vp	/* polynomial base variable pointer */
)
{
	int	i;
	int	count;

	for (count = 1; count < 50; count++) {
		switch (poly_div(trhs, n_trhs, gcd_divisor, len_d, vp)) {
		case 0:
			/* divide failed */
			return(1 - count);
		case 2:
			/* Total success!  Remainder is zero. */
			debug_string(2, "Found raw polynomial GCD:");
			side_debug(2, gcd_divisor, len_d);
			return count;
		}
		/* Do the Euclidean shuffle: swap trhs[] (remainder) and gcd_divisor[] */
		if (len_d > n_tokens || n_trhs > DIVISOR_SIZE)
			return 0;
		blt(scratch, trhs, n_trhs * sizeof(token_type));
		blt(trhs, gcd_divisor, len_d * sizeof(token_type));
		blt(gcd_divisor, scratch, n_trhs * sizeof(token_type));
		i = n_trhs;
		n_trhs = len_d;
		len_d = i;
	}
	return 0;
}

/*
 * Compute the simplified and normalized polynomial Greatest Common Divisor
 * of the expressions in "larger" and "smaller".
 * This polynomial GCD routine is used for polynomial factoring, etc.
 *
 * Return a positive integer if successful.
 * Return the GCD in trhs[].
 * Return larger/GCD in tlhs[].
 * The results are unfactored and simplified.
 */
int
poly_gcd (
    token_type *larger,		/* larger polynomial */
    int llen,			/* larger polynomial length */
    token_type *smaller,	/* smaller polynomial */
    int slen,			/* smaller polynomial length */
    long v			/* polynomial base variable */
)
{
	int		count;

	debug_string(3, "Entering poly_gcd():");
	side_debug(3, larger, llen);
	side_debug(3, smaller, slen);
	if (llen > n_tokens || slen > min(ARR_CNT(gcd_divisor), n_tokens))
		return 0;
	if (trhs != larger) {
		blt(trhs, larger, llen * sizeof(token_type));
	}
	n_trhs = llen;
	if (tlhs != smaller) {
		blt(tlhs, smaller, slen * sizeof(token_type));
	}
	n_tlhs = slen;
	if (!remove_factors())
		return 0;
	if (n_tlhs > ARR_CNT(gcd_divisor))
		return 0;
	blt(gcd_divisor, tlhs, n_tlhs * sizeof(token_type));
	len_d = n_tlhs;
	count = do_gcd(&v);
	if (count <= 0)
		return 0;
	if (count > 1) {
		if (len_d > n_tokens)
			return 0;
		blt(tlhs, gcd_divisor, len_d * sizeof(token_type));
		n_tlhs = len_d;
		if (!remove_factors())
			return 0;
		if (n_tlhs > ARR_CNT(gcd_divisor))
			return 0;
		blt(gcd_divisor, tlhs, n_tlhs * sizeof(token_type));
		len_d = n_tlhs;
		if (poly_div(larger, llen, gcd_divisor, len_d, &v) != 2) {
			debug_string(1, "Polynomial GCD found, but larger divide failed in poly_gcd().");
			return 0;
		}
	}
	if (len_d > n_tokens)
		return 0;
	blt(trhs, gcd_divisor, len_d * sizeof(token_type));
	n_trhs = len_d;
	uf_simp(tlhs, &n_tlhs);
	uf_simp(trhs, &n_trhs);
	debug_string(3, "poly_gcd() successful.");
	return(count);
}

/*
 * Compute the polynomial Greatest Common Divisor of the expressions in "larger" and "smaller".
 * This polynomial GCD routine is used by the division simplifiers.
 *
 * Return a positive integer if successful.
 * Return larger/GCD in tlhs[].
 * Return smaller/GCD in trhs[].
 */
int
poly2_gcd (
    token_type *larger,		/* larger polynomial */
    int llen,			/* larger polynomial length */
    token_type *smaller,	/* smaller polynomial */
    int slen,			/* smaller polynomial length */
    long v,			/* polynomial base variable */
    int require_additive	/* require the GCD to contain addition or subtraction */
)
{
	int		i;
	int		count;
#if	0
	jmp_buf		save_save;
#endif

	if (require_additive) {
/* Require an additive operator in both polynomials to continue. */
		count = 0;
		for (i = 1; i < llen; i += 2) {
			if (larger[i].token.operatr == PLUS || larger[i].token.operatr == MINUS) {
				count++;
				break;
			}
		}
		if (count == 0)
			return 0;
		count = 0;
		for (i = 1; i < slen; i += 2) {
			if (smaller[i].token.operatr == PLUS || smaller[i].token.operatr == MINUS) {
				count++;
			}
		}
		if (count == 0 /* || count > 200 */)
			return 0;
	}
	debug_string(3, "Entering poly2_gcd():");
	side_debug(3, larger, llen);
	side_debug(3, smaller, slen);
	if (llen > n_tokens || slen > min(ARR_CNT(gcd_divisor), n_tokens))
		return 0;
	blt(trhs, larger, llen * sizeof(token_type));
	n_trhs = llen;
	blt(tlhs, smaller, slen * sizeof(token_type));
	n_tlhs = slen;
#if	0
	if (require_additive) {
/* Require a level 1 additive operator in the divisor. */
		blt(save_save, jmp_save, sizeof(jmp_save));
		if ((i = setjmp(jmp_save)) != 0) {	/* trap errors */
			blt(jmp_save, save_save, sizeof(jmp_save));
			if (i == 13) {	/* critical error code */
				longjmp(jmp_save, i);
			}
			return 0;
		}
		uf_simp(tlhs, &n_tlhs);
		blt(jmp_save, save_save, sizeof(jmp_save));
		if (level1_plus_count(tlhs, n_tlhs) == 0)
			return 0;
	}
#endif
	if (n_tlhs > ARR_CNT(gcd_divisor))
		return 0;
	blt(gcd_divisor, tlhs, n_tlhs * sizeof(token_type));
	len_d = n_tlhs;
	count = do_gcd(&v);
	if (count <= 0)
		return count;
	if (count > 1) {
		if (require_additive && level1_plus_count(gcd_divisor, len_d) == 0)
			return 0;
		if (poly_div(smaller, slen, gcd_divisor, len_d, &v) != 2) {
			debug_string(1, "Polynomial GCD found, but smaller divide failed in poly2_gcd().");
			return 0;
		}
		blt(trhs, gcd_divisor, len_d * sizeof(token_type));
		n_trhs = len_d;
		if (n_tlhs > ARR_CNT(gcd_divisor))
			return 0;
		blt(gcd_divisor, tlhs, n_tlhs * sizeof(token_type));
		len_d = n_tlhs;
		blt(tlhs, trhs, n_trhs * sizeof(token_type));
		n_tlhs = n_trhs;
		if (poly_div(larger, llen, tlhs, n_tlhs, &v) != 2) {
			debug_string(1, "Polynomial GCD found, but larger divide failed in poly2_gcd().");
			return 0;
		}
		blt(trhs, gcd_divisor, len_d * sizeof(token_type));
		n_trhs = len_d;
	} else {
		n_trhs = 1;
		trhs[0] = one_token;
	}
	debug_string(3, "poly2_gcd() successful.");
	return count;
}

/*
 * This function returns true if the passed Mathomatic variable
 * is of type integer.
 *
 * Integer variable names start with "integer".
 */
int
is_integer_var (long v)
{
#if	LIBRARY			/* the names have no meaning, and users don't know this one */
	return false;
#else
	char	*cp;
	int	(_cdecl *strncmpfunc) (char const *, char const *, size_t);

	if (case_sensitive_flag) {
		strncmpfunc = strncmp;
	} else {
		strncmpfunc = strncasecmp;
	}

	cp = var_name(v);
	if (cp && strncmpfunc(cp, V_INTEGER_PREFIX, strlen(V_INTEGER_PREFIX)) == 0)
		return true;
	else
		return false;
#endif
}

/*
 * This function is a strict test that
 * returns true if passed expression is entirely integer and all variables
 * are either "integer" or "sign".
 *
 * The result of evaluating the expression must be integer if this returns true.
 * Should first be unfactored with uf_pplus() for a proper determination.
 */
int
is_integer_expr (
    token_type *p1,	/* expression pointer */
    int n		/* length of expression */
)
{
	int	i;
	long	v;

#if	DEBUG
	if (p1 == NULL || n < 1) {
		error_bug("(p1 == NULL || n < 1) in is_integer_expr().");
	}
#endif
	for (i = 0; i < n; i++) {
		switch (p1[i].kind) {
		case OPERATOR:
			if (p1[i].token.operatr == DIVIDE || IS_FUNCTION(p1[i].token.operatr))
				return false;
			break;
		case CONSTANT:
			if (fmod(p1[i].token.constant, 1.0) != 0.0)
				return false;
			break;
		case VARIABLE:
			v = labs(p1[i].token.variable);
			if (!is_integer_var(v) && (v & VAR_MASK) != SIGN)
				return false;
			break;
		}
	}
	return true;
}

/*
 * This routine is the modulus operator (%) simplifier for equation sides.
 * Using "integer" variables will allow more simplification here.
 * Globals tlhs[] and trhs[] are wiped out by the polynomial division.
 *
 * Return true if equation side was modified.
 */
int
mod_simp (
    token_type *equation,	/* pointer to the beginning of equation side to simplify */
    int *np			/* pointer to length of the equation side */
)
{
	return mod_recurse(equation, np, 0, 1);
}

static int
mod_recurse (token_type *equation, int *np, int loc, int level)
{
	int	modified = false;
	int	i, j, k;
	int	i1, i2, i3, i4, i5;
	int	op, last_op2;
	int	len1, len2, len3;
	int	diff_sign;

	for (i = loc; i < *np && equation[i].level >= level;) {
		if (equation[i].level > level) {
			modified |= mod_recurse(equation, np, i, level + 1);
			i++;
			for (; i < *np && equation[i].level > level; i += 2)
				;
			continue;
		}
		i++;
	}
	if (modified)	/* make sure the deepest levels are completed, first */
		return true;
	for (i = loc + 1; i < *np && equation[i].level >= level; i += 2) {
		if (!(equation[i].level == level && equation[i].token.operatr == MODULUS))
			continue;
		for (k = i + 2;; k += 2) {
			if (k >= *np || equation[k].level <= level)
				break;
		}
		len1 = k - (i + 1);
		last_op2 = 0;
		for (j = loc; j < *np && equation[j].level >= level; j++) {
			if (equation[j].level == level && equation[j].kind == OPERATOR) {
				last_op2 = equation[j].token.operatr;
				continue;
			}
			if (last_op2 == MODULUS) {
				continue;
			}
			last_op2 = MODULUS;
			op = 0;
			for (i1 = k = j + 1; k < *np && equation[k].level > level; k += 2) {
				if (equation[k].level == (level + 1)) {
					op = equation[k].token.operatr;
					i1 = k;
				}
			}
			len2 = k - j;
			switch (op) {
			case MODULUS:
				/* simplify (x%n)%n to x%n */
				len3 = k - (i1 + 1);
				if (se_compare(&equation[i+1], len1, &equation[i1+1], len3, &diff_sign)) {
					blt(&equation[i1], &equation[k], (*np - k) * sizeof(token_type));
					*np -= len3 + 1;
					return true;
				}
				break;
			case TIMES:
				if (!is_integer_expr(&equation[j], len2))
					break;
				/* simplify (i%n*j)%n to (i*j)%n if j is integer */
				for (i2 = i1 = j + 1;; i1 += 2) {
					if (i1 >= k || equation[i1].level == (level + 1)) {
						for (; i2 < i1; i2 += 2) {
							if (equation[i2].level == (level + 2)
							    && equation[i2].token.operatr == MODULUS) {
								len3 = i1 - (i2 + 1);
								if (se_compare(&equation[i+1], len1, &equation[i2+1], len3, &diff_sign)) {
									blt(&equation[i2], &equation[i1], (*np - i1) * sizeof(token_type));
									*np -= len3 + 1;
									return true;
								}
							}
						}
					}
					if (i1 >= k)
						break;
				}
				break;
			case PLUS:
			case MINUS:
				/* simplify (i%n+j)%n to (i+j)%n */
				/* and ((i%n)*j+k)%n to (i*j+k)%n, when j is integer */
				for (i2 = i1 = j + 1, i3 = j - 1;; i1 += 2) {
					if (i1 >= k || equation[i1].level == (level + 1)) {
						for (; i2 < i1; i2 += 2) {
							if (equation[i2].level == (level + 2)) {
								switch (equation[i2].token.operatr) {
								case MODULUS:
									len3 = i1 - (i2 + 1);
									if (se_compare(&equation[i+1], len1, &equation[i2+1], len3, &diff_sign)) {
										blt(&equation[i2], &equation[i1], (*np - i1) * sizeof(token_type));
										*np -= len3 + 1;
										return true;
									}
									break;
								case TIMES:
									i2 = i1 - 2;
									if (!is_integer_expr(&equation[i3+1], i1 - (i3 + 1))) {
										break;
									}
									for (i4 = i3 + 2; i4 < i1; i4 += 2) {
										if (equation[i4].level == (level + 3)
										    && equation[i4].token.operatr == MODULUS) {
											for (i5 = i4 + 2; i5 < i1 && equation[i5].level > (level + 3); i5 += 2)
												;
											len3 = i5 - (i4 + 1);
											if (se_compare(&equation[i+1], len1, &equation[i4+1], len3, &diff_sign)) {
												blt(&equation[i4], &equation[i5], (*np - i5) * sizeof(token_type));
												*np -= len3 + 1;
												return true;
											}
										}
									}
									break;
								}
							}
						}
						i3 = i1;
					}
					if (i1 >= k)
						break;
				}
				break;
			}
#if	1
			/* Remove integer*n multiples in x for x%n by doing */
			/* polynomial division x/n and replacing with remainder%n. */
			/* Globals tlhs[] and trhs[] are wiped out by the polynomial division here. */
			if (poly_div(&equation[j], len2, &equation[i+1], len1, NULL)) {
				uf_pplus(tlhs, &n_tlhs);	/* so integer%(integer^integer) isn't simplified to 0 */
				if (is_integer_expr(tlhs, n_tlhs)) {
					if (n_trhs < len2 || REMAINDER_IS_ZERO()) {	/* if it will make it smaller */
						if ((*np + (n_trhs - len2)) > n_tokens)
							error_huge();
						for (k = 0; k < n_trhs; k++)
							trhs[k].level += level;
						blt(&equation[j+n_trhs], &equation[j+len2], (*np - (j + len2)) * sizeof(token_type));
						*np += n_trhs - len2;
						blt(&equation[j], trhs, n_trhs * sizeof(token_type));
						debug_string(2, "Polynomial division successful in modulus simplification.  The result is:");
						side_debug(2, equation, *np);
						return true;
					}
				}
			}
#endif
		}
	}
	return modified;
}

/*
 * This routine is a division simplifier for equation sides.
 * It reduces algebraic fractions.
 *
 * Return true if any polynomial Greatest Common Divisor (GCD)
 * between a numerator and denominator was found and
 * the expression was simplified by dividing the numerator
 * and denominator by the GCD.
 */
int
poly_gcd_simp (token_type *equation, int *np)
{
	return polydiv_recurse(equation, np, 0, 1);
}

static int
polydiv_recurse (token_type *equation, int *np, int loc, int level)
{
	int	modified = false;
	int	i, j, k;
	int	last_op2;
	int	len1, len2;
	int	rv;

	for (i = loc; i < *np && equation[i].level >= level;) {
		if (equation[i].level > level) {
			modified |= polydiv_recurse(equation, np, i, level + 1);
			i++;
			for (; i < *np && equation[i].level > level; i += 2)
				;
			continue;
		}
		i++;
	}
start:
	for (i = loc + 1; i < *np && equation[i].level >= level; i += 2) {
#if	DEBUG
		if (equation[i].kind != OPERATOR)
			error_bug("Bug in poly_gcd_simp().");
#endif
		if (equation[i].level == level && equation[i].token.operatr == DIVIDE) {
			for (k = i + 2;; k += 2) {
				if (k >= *np || equation[k].level <= level)
					break;
			}
			len1 = k - (i + 1);
			last_op2 = 0;
			for (j = loc; j < *np && equation[j].level >= level; j++) {
				if (equation[j].level == level && equation[j].kind == OPERATOR) {
					last_op2 = equation[j].token.operatr;
					continue;
				}
				switch (last_op2) {
				case DIVIDE:
					continue;
				case 0:
				case TIMES:
					break;
				default:
					error_bug("Expression is corrupt in poly_gcd_simp().");
				}
				last_op2 = DIVIDE;
				for (k = j + 1;; k += 2) {
					if (k >= *np || equation[k].level <= level)
						break;
				}
				len2 = k - j;
				if ((rv = poly2_gcd(&equation[i+1], len1, &equation[j], len2, 0L, true)) > 0) {
store_code:
					for (k = 0; k < n_tlhs; k++)
						tlhs[k].level += level;
					for (k = 0; k < n_trhs; k++)
						trhs[k].level += level;
					if (((*np + (n_trhs - len2)) > n_tokens)
					    || ((*np + (n_trhs - len2) + (n_tlhs - len1)) > n_tokens))
						error_huge();
					blt(&equation[j+n_trhs], &equation[j+len2], (*np - (j + len2)) * sizeof(token_type));
					*np += n_trhs - len2;
					if (i > j)
						i += n_trhs - len2;
					blt(&equation[j], trhs, n_trhs * sizeof(token_type));
					blt(&equation[i+n_tlhs+1], &equation[i+1+len1], (*np - (i + 1 + len1)) * sizeof(token_type));
					*np += n_tlhs - len1;
					blt(&equation[i+1], tlhs, n_tlhs * sizeof(token_type));
					debug_string(1, _("Division simplified with polynomial GCD."));
					modified = true;
					goto start;
				}
				if (rv == 0 && poly2_gcd(&equation[j], len2, &equation[i+1], len1, 0L, true) > 0) {
					k = j - 1;
					j = i + 1;
					i = k;
					k = len1;
					len1 = len2;
					len2 = k;
					goto store_code;
				}
			}
		}
	}
	return modified;
}

/*
 * This routine is a division simplifier for equation sides.
 * Check for divides and do polynomial and smart division.
 * For example: (c - b + a)/(b - a) will be converted to (c/(b - a)) - 1.
 * Will only make expressions with algebraic fractions smaller,
 * otherwise it would go into an infinite loop.
 * An expression with less operators is judged to be smaller.
 * Complex fractions (fractions within fractions) are sometimes
 * created by this, especially if quick_flag is false.
 *
 * Return true if expression was simplified.
 */
int
div_remainder (
    token_type *equation,
    int *np,
    int poly_flag,	/* if true, try polynomial division first, then smart division */
    int quick_flag	/* if true, keep algebraic fractions simpler */
)
{
	int	rv = false;

	debug_string(3, "Entering div_remainder().");
	if (quick_flag)
		group_proc(equation, np);
	rv = pdiv_recurse(equation, np, 0, 1, poly_flag);
	if (quick_flag)
		organize(equation, np);
	debug_string(3, "Leaving div_remainder().");
	return rv;
}

static int
pdiv_recurse (token_type *equation, int *np, int loc, int level, int code)
{
	int	modified = false;
	int	i, j, k;
	int	op, op2, last_op2;
	int	len1, len2, real_len1;
	int	rv = 0;
	int	flag, power_flag, zero_remainder;

	for (i = loc + 1; i < *np && equation[i].level >= level; i += 2) {
		if (!(equation[i].level == level && equation[i].token.operatr == DIVIDE))
			continue;
		for (k = i + 2;; k += 2) {
			if (k >= *np || equation[k].level <= level)
				break;
		}
		len1 = real_len1 = k - (i + 1);
		last_op2 = 0;
		for (j = loc; j < *np && equation[j].level >= level; j++) {
			if (equation[j].level == level && equation[j].kind == OPERATOR) {
				last_op2 = equation[j].token.operatr;
				continue;
			}
			if (last_op2 == DIVIDE) {
				continue;
			}
			last_op2 = DIVIDE;
			op = 0;
			for (k = j + 1; k < *np && equation[k].level > level; k += 2) {
				if (equation[k].level == (level + 1)) {
					op = equation[k].token.operatr;
				}
			}
			if (op != PLUS && op != MINUS) {
				continue;
			}
			len2 = k - j;
			flag = code;
			power_flag = false;
			op = 0;
			op2 = 0;
			for (k = i + 2; k < *np && equation[k].level > level; k += 2) {
				if (equation[k].level == level + 3) {
					switch (equation[k].token.operatr) {
					case PLUS:
					case MINUS:
						op2 = PLUS;
					}
				} else if (equation[k].level == level + 2) {
					op = equation[k].token.operatr;
				} else if (equation[k].level == level + 1) {
					if (equation[k].token.operatr == POWER
					    && (op == PLUS || op == MINUS || (op == TIMES && op2 == PLUS))) {
						power_flag = true;
						len1 = k - (i + 1);
					}
					break;
				}
			}
next_thingy:
			if (!power_flag) {
				len1 = real_len1;
			}
			if (flag || power_flag) {
				rv = poly_div(&equation[j], len2, &equation[i+1], len1, NULL);
			} else {
				rv = smart_div(&equation[j], len2, &equation[i+1], len1);
			}
			zero_remainder = (rv > 0 && REMAINDER_IS_ZERO());
			if (power_flag && !zero_remainder) {
				rv = 0;
			}
			if (rv > 0) { /* if successful and the result is smaller than the original: */
				if ((n_tlhs + 2 + n_trhs + len1) > n_tokens)
					error_huge();
				for (k = 0; k < n_tlhs; k++)
					tlhs[k].level++;
				tlhs[n_tlhs].level = 1;
				tlhs[n_tlhs].kind = OPERATOR;
				tlhs[n_tlhs].token.operatr = PLUS;
				n_tlhs++;
				for (k = 0; k < n_trhs; k++)
					trhs[k].level += 2;
				blt(&tlhs[n_tlhs], trhs, n_trhs * sizeof(token_type));
				n_tlhs += n_trhs;
				tlhs[n_tlhs].level = 2;
				tlhs[n_tlhs].kind = OPERATOR;
				tlhs[n_tlhs].token.operatr = DIVIDE;
				n_tlhs++;
				k = n_tlhs;
				blt(&tlhs[n_tlhs], &equation[i+1], len1 * sizeof(token_type));
				n_tlhs += len1;
				for (; k < n_tlhs; k++)
					tlhs[k].level += 2;
				side_debug(3, &equation[j], len2);
				side_debug(3, &equation[i+1], len1);
				simpb_side(tlhs, &n_tlhs, false, true, 3);	/* parameters should match what's used in simpa_side() */
				side_debug(3, tlhs, n_tlhs);
				if (power_flag) {
					k = (var_count(tlhs, n_tlhs) <= var_count(&equation[j], len2));
				} else {
					k = ((var_count(tlhs, n_tlhs) + (n_tlhs >= len1 + 1 + len2)) <= (var_count(&equation[j], len2) + var_count(&equation[i+1], len1)));
				}
				if (k) {
					for (k = 0; k < n_tlhs; k++)
						tlhs[k].level += level;
					if (power_flag) {
						if ((*np - len2 + n_tlhs + 2) > n_tokens)
							error_huge();
						for (k = i + 2 + len1; k <= i + real_len1; k++) {
							equation[k].level++;
						}
						blt(&equation[i+real_len1+3], &equation[k], (*np - k) * sizeof(token_type));
						*np += 2;
						equation[k].level = level + 2;
						equation[k].kind = OPERATOR;
						equation[k].token.operatr = MINUS;
						k++;
						equation[k].level = level + 2;
						equation[k].kind = CONSTANT;
						equation[k].token.constant = 1.0;
						if (i < j) {
							j += 2;
						}
					} else {
						if ((*np - (len1 + 1 + len2) + n_tlhs) > n_tokens)
							error_huge();
						blt(&equation[i], &equation[i+1+len1], (*np - (i + 1 + len1)) * sizeof(token_type));
						*np -= len1 + 1;
						if (i < j) {
							j -= len1 + 1;
						}
					}
					blt(&equation[j+n_tlhs], &equation[j+len2], (*np - (j + len2)) * sizeof(token_type));
					*np -= len2 - n_tlhs;
					blt(&equation[j], tlhs, n_tlhs * sizeof(token_type));
					if (flag || power_flag) {
						debug_string(1, _("Polynomial division successful."));
					} else {
						debug_string(1, _("Smart division successful."));
					}
					side_debug(3, equation, *np);
					return true;
				}
			}
			if (power_flag) {
				power_flag = false;
				goto next_thingy;
			}
			if (flag == code) {
				flag = !flag;
				goto next_thingy;
			}
		}
	}
	for (i = loc; i < *np && equation[i].level >= level;) {
		if (equation[i].level > level) {
			modified |= pdiv_recurse(equation, np, i, level + 1, code);
			i++;
			for (; i < *np && equation[i].level > level; i += 2)
				;
			continue;
		}
		i++;
	}
	return modified;
}

/*
 * Do generalized and accurate polynomial division.
 * This is the main polynomial division function for Mathomatic.
 * Works with any number of variables and any pair of expressions.
 *
 * Returns non-zero if successful: 2 if remainder is 0,
 * 1 if result is smaller than the original two expressions,
 * negative if result is larger.
 * Quotient is returned in tlhs[] and remainder in trhs[].
 *
 * If *vp is 0, automatically select the best polynomial base variable and return it in *vp.
 */
int
poly_div (
    token_type *d1,	/* pointer to dividend */
    int len1,		/* length of dividend */
    token_type *d2,	/* pointer to divisor */
    int len2,		/* length of divisor */
    long *vp		/* pointer to polynomial base variable */
)
{
	int		i;
	int		rv;
	int		old_partial;
	jmp_buf		save_save;

	old_partial = partial_flag;
	partial_flag = false;	/* We want full unfactoring during polynomial division. */
	blt(save_save, jmp_save, sizeof(jmp_save));
	if ((i = setjmp(jmp_save)) != 0) {	/* Trap errors so we almost always return normally. */
		blt(jmp_save, save_save, sizeof(jmp_save));
		partial_flag = old_partial;
		if (i == 13) {	/* critical error code */
			longjmp(jmp_save, i);
		}
		return false;
	}
	rv = poly_div_sub(d1, len1, d2, len2, vp);
	blt(jmp_save, save_save, sizeof(jmp_save));
	partial_flag = old_partial;
	return rv;
}

#define	MAX_GREATEST_POWER_TERMS	50	/* a limit to keep polynomial division from taking too long */

/*
 * Do the actual polynomial division using a simple,
 * generalized, polynomial long division algorithm.
 */
static int
poly_div_sub (token_type *d1, int len1, token_type *d2, int len2, long *vp)
{
	int		i;
	int		t1, len_t1;
	int		t2, len_t2;
	int		sign;
	int		divide_flag;
	double		last_power, divisor_power, d;
	int		sum_size;
	int		last_count, count;	/* dividend number of terms raised to the highest power */
	int		divisor_count;		/* divisor number of terms raised to the highest power */
	long		tmp_v = 0;

	if (vp == NULL)
		vp = &tmp_v;
	if (len1 > n_tokens || len2 > n_tokens)
		return false;
	/* Copy the source polynomials to where we want them (tlhs and trhs). */
	if (trhs != d1) {
		blt(trhs, d1, len1 * sizeof(token_type));
	}
	n_trhs = len1;
	if (tlhs != d2) {
		blt(tlhs, d2, len2 * sizeof(token_type));
	}
	n_tlhs = len2;
	/* Do the basic unfactoring and simplification of the dividend and divisor. */
	uf_simp(trhs, &n_trhs);
	uf_simp(tlhs, &n_tlhs);
	if (*vp == 0) {
		/* Select the best polynomial base variable. */
		if (!find_highest_count(trhs, n_trhs, tlhs, n_tlhs, vp))
			return false;
	}
#if	!SILENT
	/* Display debugging info. */
	if (debug_level >= 3) {
		list_var(*vp, 0);
		fprintf(gfp, _("poly_div() starts using base variable %s:\n"), var_str);
		side_debug(3, trhs, n_trhs);
		side_debug(3, tlhs, n_tlhs);
	}
#endif
	/* Determine divide_flag and if the polynomials can be divided. */
	divide_flag = 2;
	last_count = find_greatest_power(trhs, n_trhs, vp, &last_power, &t1, &len_t1, &divide_flag);
	divisor_count = find_greatest_power(tlhs, n_tlhs, vp, &divisor_power, &t2, &len_t2, &divide_flag);
	if (divisor_power <= 0 || last_power < divisor_power) {
		divide_flag = !divide_flag;
		last_count = find_greatest_power(trhs, n_trhs, vp, &last_power, &t1, &len_t1, &divide_flag);
		divisor_count = find_greatest_power(tlhs, n_tlhs, vp, &divisor_power, &t2, &len_t2, &divide_flag);
		if (divisor_power <= 0 || last_power < divisor_power) {
			return false;
		}
	}
	if (divisor_count > 1 || last_count > MAX_GREATEST_POWER_TERMS)	/* Need recursion and factoring to do more than this. */
		return false;

	/* Initialize the quotient. */
	n_quotient = 1;
	quotient[0] = zero_token;
	/* Store the divisor. */
	if (n_tlhs > ARR_CNT(divisor))
		return false;
	blt(divisor, tlhs, n_tlhs * sizeof(token_type));
	n_divisor = n_tlhs;
	sum_size = n_trhs + n_quotient;
	/* Loop until polynomial division is finished. */
	for (;;) {
		if (t1 > 0 && trhs[t1-1].token.operatr == MINUS)
			sign = MINUS;
		else
			sign = PLUS;
		if (t2 > 0 && divisor[t2-1].token.operatr == MINUS) {
			if (sign == MINUS)
				sign = PLUS;
			else
				sign = MINUS;
		}
		if ((len_t1 + len_t2 + 1) > n_tokens)
			return false;
		blt(tlhs, &trhs[t1], len_t1 * sizeof(token_type));
		n_tlhs = len_t1;
		for (i = 0; i < n_tlhs; i++)
			tlhs[i].level++;
		tlhs[n_tlhs].level = 1;
		tlhs[n_tlhs].kind = OPERATOR;
		tlhs[n_tlhs].token.operatr = DIVIDE;
		n_tlhs++;
		blt(&tlhs[n_tlhs], &divisor[t2], len_t2 * sizeof(token_type));
		i = n_tlhs;
		n_tlhs += len_t2;
		for (; i < n_tlhs; i++)
			tlhs[i].level++;
		if (!simp_loop(tlhs, &n_tlhs))
			return false;
		if ((n_quotient + 1 + n_tlhs) > min(ARR_CNT(quotient), n_tokens))
			return false;
		for (i = 0; i < n_tlhs; i++)
			tlhs[i].level++;
		quotient[n_quotient].level = 1;
		quotient[n_quotient].kind = OPERATOR;
		quotient[n_quotient].token.operatr = sign;
		n_quotient++;
		blt(&quotient[n_quotient], tlhs, n_tlhs * sizeof(token_type));
		n_quotient += n_tlhs;
		if ((n_trhs + n_tlhs + n_divisor + 2) > n_tokens)
			return false;
		blt(&trhs[t1+1], &trhs[t1+len_t1], (n_trhs - (t1 + len_t1)) * sizeof(token_type));
		n_trhs -= len_t1 - 1;
		trhs[t1] = zero_token;
		for (i = 0; i < n_trhs; i++)
			trhs[i].level++;
		trhs[n_trhs].level = 1;
		trhs[n_trhs].kind = OPERATOR;
		if (sign == PLUS)
			trhs[n_trhs].token.operatr = MINUS;
		else
			trhs[n_trhs].token.operatr = PLUS;
		n_trhs++;
		blt(&trhs[n_trhs], tlhs, n_tlhs * sizeof(token_type));
		i = n_trhs;
		n_trhs += n_tlhs;
		for (; i < n_trhs; i++)
			trhs[i].level++;
		trhs[n_trhs].level = 2;
		trhs[n_trhs].kind = OPERATOR;
		trhs[n_trhs].token.operatr = TIMES;
		n_trhs++;
		i = n_trhs;
		blt(&trhs[n_trhs], divisor, t2 * sizeof(token_type));
		n_trhs += t2;
		trhs[n_trhs] = zero_token;
		n_trhs++;
		blt(&trhs[n_trhs], &divisor[t2+len_t2], (n_divisor - (t2 + len_t2)) * sizeof(token_type));
		n_trhs += (n_divisor - (t2 + len_t2));
		for (; i < n_trhs; i++)
			trhs[i].level += 2;
		side_debug(3, trhs, n_trhs);
		uf_repeat(trhs, &n_trhs);
		uf_tsimp(trhs, &n_trhs);
		side_debug(4, trhs, n_trhs);
		count = find_greatest_power(trhs, n_trhs, vp, &d, &t1, &len_t1, &divide_flag);
		if (d < divisor_power) {
			/* Success!  Polynomial division ends here. */
			debug_string(3, "Successful polynomial division!");
			blt(tlhs, quotient, n_quotient * sizeof(token_type));
			n_tlhs = n_quotient;
			debug_string(3, "Quotient:");
			side_debug(3, tlhs, n_tlhs);
			debug_string(3, "Remainder:");
			side_debug(3, trhs, n_trhs);
			if (REMAINDER_IS_ZERO())
				return 2;
			if ((n_trhs + n_quotient) >= (sum_size /* - (sum_size / 10) */)) {
				if ((n_trhs + 1) > sum_size && n_trhs > n_divisor)
					return -2;
				else
					return -1;
			}
			return 1;
		} else if (d < last_power) {
			last_power = d;
			last_count = count;
			if (last_count > MAX_GREATEST_POWER_TERMS)	/* Need factoring to do more than this. */
				return false;
		} else if (d > last_power) {
			return false;
		} else {
			if (count >= last_count) {
				return false;
			}
			last_count = count;
		}
	}
}

/*
 * Do smart division.
 *
 * Smart division is heuristic division much like polynomial division,
 * however instead of basing the division on the highest powers of a base variable,
 * every term in the dividend is tried, and if a trial makes the
 * expression smaller, we go with that.
 *
 * Only one term in the divisor is tried, to save time.
 * Currently, the divisor term used is the one with the least number
 * of variables, not including any terms with no variables.
 *
 * Returns true if successful.
 * Quotient is returned in tlhs[] and remainder in trhs[].
 */
int
smart_div (
    token_type *d1,	/* pointer to dividend */
    int len1,		/* length of dividend */
    token_type *d2,	/* pointer to divisor */
    int len2		/* length of divisor */
)
{
	int		i, j, k;
	int		t1, len_t1;
	int		t2 = 0, len_t2 = 0;
	int		sign;
	int		old_n_quotient;
	int		trhs_size;
	int		term_size = 0, term_count;
	int		term_pos = 0, skip_terms[100];
	int		skip_count;
	token_type	*qp;
	int		q_size;
	int		sum_size;
	int		count;
	int		dcount = 0;		/* divisor term count */
	int		flag;

	blt(trhs, d1, len1 * sizeof(token_type));
	n_trhs = len1;
	blt(tlhs, d2, len2 * sizeof(token_type));
	n_tlhs = len2;
	/* Do the basic unfactoring and simplification of the dividend and divisor. */
	uf_simp_no_repeat(trhs, &n_trhs);
	uf_simp_no_repeat(tlhs, &n_tlhs);
	/* Display debugging info. */
	debug_string(3, "smart_div() starts:");
	side_debug(3, trhs, n_trhs);
	side_debug(3, tlhs, n_tlhs);
	/* Find which divisor term to use. */
	for (i = 0, j = 0, k = 0, flag = false;; i++) {
		if (i >= n_tlhs || (tlhs[i].kind == OPERATOR && tlhs[i].level == 1
		    && (tlhs[i].token.operatr == PLUS || tlhs[i].token.operatr == MINUS))) {
			dcount++;
			if (flag) {
				if (len_t2 == 0 || var_count(&tlhs[j], i - j) < k) {
					len_t2 = i - j;
					t2 = j;
					k = var_count(&tlhs[t2], len_t2);
				}
			}
			flag = false;
			j = i + 1;
		} else if (tlhs[i].kind == VARIABLE && tlhs[i].token.variable != IMAGINARY) {
			flag = true;
		}
		if (i >= n_tlhs)
			break;
	}
	if (len_t2 <= 0)
		return false;
	/* Initialize the quotient. */
	n_quotient = 1;
	quotient[0] = zero_token;
	if (n_tlhs > ARR_CNT(divisor))
		return false;
	blt(divisor, tlhs, n_tlhs * sizeof(token_type));
	n_divisor = n_tlhs;
try_one:
	trhs_size = n_trhs;
	for (skip_count = 0, count = 0;;) {
		sum_size = n_trhs + n_quotient;
		for (term_count = 1, q_size = 0;; term_count++) {
			if (!get_term(trhs, n_trhs, term_count, &t1, &len_t1))
				break;
			flag = false;
			for (i = 0; i < skip_count; i++) {
				if (skip_terms[i] == t1) {
					flag = true;
					break;
				}
			}
			if (flag)
				continue;
			if ((len_t1 + len_t2 + 1) > n_tokens)
				return false;
			blt(tlhs, &trhs[t1], len_t1 * sizeof(token_type));
			n_tlhs = len_t1;
			for (i = 0; i < n_tlhs; i++)
				tlhs[i].level++;
			tlhs[n_tlhs].level = 1;
			tlhs[n_tlhs].kind = OPERATOR;
			tlhs[n_tlhs].token.operatr = DIVIDE;
			n_tlhs++;
			blt(&tlhs[n_tlhs], &divisor[t2], len_t2 * sizeof(token_type));
			i = n_tlhs;
			n_tlhs += len_t2;
			for (; i < n_tlhs; i++)
				tlhs[i].level++;
			if (!simp_loop(tlhs, &n_tlhs))
				continue;
			if (basic_size(tlhs, n_tlhs) <= basic_size(&trhs[t1], len_t1)) {
				q_size = n_tlhs;
				term_pos = t1;
				term_size = len_t1;
				break;
			}
		}
		if (q_size <= 0) {
			if (count <= 0) {
				if (dcount > 1) {
					dcount = 1;
					t2 = 0;
					len_t2 = n_divisor;
					goto try_one;	/* Try using the whole divisor as the divisor term. */
				}
				return false;
			}
end_div:
			if (dcount > 1) {
				if (n_quotient + n_trhs >= trhs_size + 1) {
					return false;
				}
			}
end_div2:
			blt(tlhs, quotient, n_quotient * sizeof(token_type));
			n_tlhs = n_quotient;
			side_debug(3, tlhs, n_tlhs);
			side_debug(3, trhs, n_trhs);
			return true;	/* Success! */
		}
		t1 = term_pos;
		len_t1 = term_size;
		if (t1 > 0 && trhs[t1-1].token.operatr == MINUS)
			sign = MINUS;
		else
			sign = PLUS;
		if (t2 > 0 && divisor[t2-1].token.operatr == MINUS) {
			if (sign == MINUS)
				sign = PLUS;
			else
				sign = MINUS;
		}
		if ((len_t1 + len_t2 + 1) > n_tokens)
			return false;
		blt(tlhs, &trhs[t1], len_t1 * sizeof(token_type));
		n_tlhs = len_t1;
		for (i = 0; i < n_tlhs; i++)
			tlhs[i].level++;
		tlhs[n_tlhs].level = 1;
		tlhs[n_tlhs].kind = OPERATOR;
		tlhs[n_tlhs].token.operatr = DIVIDE;
		n_tlhs++;
		blt(&tlhs[n_tlhs], &divisor[t2], len_t2 * sizeof(token_type));
		i = n_tlhs;
		n_tlhs += len_t2;
		for (; i < n_tlhs; i++)
			tlhs[i].level++;
		simp_loop(tlhs, &n_tlhs);
		if ((n_quotient + 1 + n_tlhs) > min(ARR_CNT(quotient), n_tokens))
			return false;
		for (i = 0; i < n_tlhs; i++)
			tlhs[i].level++;
		old_n_quotient = n_quotient;
		quotient[n_quotient].level = 1;
		quotient[n_quotient].kind = OPERATOR;
		quotient[n_quotient].token.operatr = sign;
		n_quotient++;
		qp = &quotient[n_quotient];
		q_size = n_tlhs;
		blt(&quotient[n_quotient], tlhs, n_tlhs * sizeof(token_type));
		n_quotient += n_tlhs;
		if ((n_trhs + q_size + n_divisor + 2) > n_tokens)
			return false;
		blt(tlhs, trhs, n_trhs * sizeof(token_type));
		n_tlhs = n_trhs;
		blt(&trhs[t1+1], &trhs[t1+len_t1], (n_trhs - (t1 + len_t1)) * sizeof(token_type));
		n_trhs -= len_t1 - 1;
		trhs[t1] = zero_token;
		for (i = 0; i < n_trhs; i++)
			trhs[i].level++;
		trhs[n_trhs].level = 1;
		trhs[n_trhs].kind = OPERATOR;
		if (sign == PLUS)
			trhs[n_trhs].token.operatr = MINUS;
		else
			trhs[n_trhs].token.operatr = PLUS;
		n_trhs++;
		blt(&trhs[n_trhs], qp, q_size * sizeof(token_type));
		i = n_trhs;
		n_trhs += q_size;
		for (; i < n_trhs; i++)
			trhs[i].level++;
		trhs[n_trhs].level = 2;
		trhs[n_trhs].kind = OPERATOR;
		trhs[n_trhs].token.operatr = TIMES;
		n_trhs++;
		i = n_trhs;
		blt(&trhs[n_trhs], divisor, t2 * sizeof(token_type));
		n_trhs += t2;
		trhs[n_trhs] = zero_token;
		n_trhs++;
		blt(&trhs[n_trhs], &divisor[t2+len_t2], (n_divisor - (t2 + len_t2)) * sizeof(token_type));
		n_trhs += (n_divisor - (t2 + len_t2));
		for (; i < n_trhs; i++)
			trhs[i].level += 2;
		side_debug(3, trhs, n_trhs);
		uf_tsimp(trhs, &n_trhs);
		side_debug(4, trhs, n_trhs);
		if (REMAINDER_IS_ZERO())
			goto end_div2;
		if (dcount > 1) {
			if ((n_trhs + n_quotient) >= sum_size) {
				if (skip_count >= ARR_CNT(skip_terms)) {
					if (count == 0) {
						return false;
					} else {
						n_quotient = old_n_quotient;
						blt(trhs, tlhs, n_tlhs * sizeof(token_type));
						n_trhs = n_tlhs;
						goto end_div;
					}
				}
				skip_terms[skip_count] = term_pos;
				skip_count++;
				n_quotient = old_n_quotient;
				blt(trhs, tlhs, n_tlhs * sizeof(token_type));
				n_trhs = n_tlhs;
				debug_string(3, "Skipping last operation.");
				continue;
			}
		}
		if (n_trhs == 1 && trhs[0].kind == CONSTANT)
			goto end_div;
		skip_count = 0;
		count++;
	}
}

/*
 * Return the size of a sub-expression,
 * minus any constant multiplier.
 */
int
basic_size (token_type *p1, int len)
{
	int	i, j;
	int	level;
	int	rv;
	int	constant_flag = true;

	rv = len;
	level = min_level(p1, len);
	for (i = 0, j = -1; i < len; i++) {
		if (p1[i].kind == OPERATOR) {
			if (p1[i].level == level
			    && (p1[i].token.operatr == TIMES || p1[i].token.operatr == DIVIDE)) {
				if (constant_flag) {
					rv -= i - j;
				}
				j = i;
				constant_flag = true;
			}
		} else if (p1[i].kind != CONSTANT)
			constant_flag = false;
	}
	if (constant_flag) {
		rv -= i - j;
	}
	return rv;
}

int
get_term (token_type *p1, int n1, int count, int *tp1, int *lentp1)
{
	int	i, j;
	int	no;

	for (no = 0, i = 1, j = 0;; i += 2) {
		if (i >= n1 || (p1[i].level == 1
		    && (p1[i].token.operatr == PLUS
		    || p1[i].token.operatr == MINUS))) {
			no++;
			if (no >= count) {
				*tp1 = j;
				*lentp1 = i - j;
				return true;
			}
			j = i + 1;
		}
		if (i >= n1)
			return false;
	}
}

/*
 * This routine automatically finds the best variable to do polynomial division with.
 *
 * Returns 0 if nothing was found,
 * otherwise the selected polynomial base variable is returned in *vp1,
 * and the number of times it occurs in the dividend is returned.
 */
static int
find_highest_count (
    token_type *p1,	/* pointer to dividend expression */
    int n1,		/* length of dividend */
    token_type *p2,	/* pointer to divisor expression */
    int n2,		/* length of divisor */
    long *vp1		/* variable pointer to return base variable with */
)
{
	int		i;
	int		vc, cnt;
	long		v1, last_v, cv;		/* Mathomatic variables */
	sort_type	va[MAX_VARS];
	int		divide_flag;
	int		t1, len_t1;
	int		t2, len_t2;
	double		d1, d2;
	int		count1, count2;

	last_v = 0;
	for (vc = 0; vc < ARR_CNT(va);) {
		cnt = 0;
		v1 = -1;
		for (i = 0; i < n1; i += 2) {
			if (p1[i].kind == VARIABLE && p1[i].token.variable > last_v) {
				if (v1 == -1 || p1[i].token.variable < v1) {
					v1 = p1[i].token.variable;
					cnt = 1;
				} else if (p1[i].token.variable == v1) {
					cnt++;
				}
			}
		}
		if (v1 == -1)
			break;
		last_v = v1;
		va[vc].v = v1;
		va[vc].count = cnt;
		vc++;
	}
	if (vc <= 0)
		return 0;
	qsort((char *) va, vc, sizeof(*va), poly_vcmp);
	for (cv = IMAGINARY + 1; cv > 0; cv--) {
		for (i = 0; i < vc; i++) {
			if ((cv > IMAGINARY) ? ((va[i].v & VAR_MASK) <= SIGN) : (va[i].v != cv)) {
				continue;
			}
			*vp1 = va[i].v;
			divide_flag = 2;
			count1 = find_greatest_power(p1, n1, vp1, &d1, &t1, &len_t1, &divide_flag);
			count2 = find_greatest_power(p2, n2, vp1, &d2, &t2, &len_t2, &divide_flag);
			if (d2 <= 0 || d1 < d2 || count2 > count1) {
				divide_flag = !divide_flag;
				count1 = find_greatest_power(p1, n1, vp1, &d1, &t1, &len_t1, &divide_flag);
				count2 = find_greatest_power(p2, n2, vp1, &d2, &t2, &len_t2, &divide_flag);
				if (d2 <= 0 || d1 < d2 || count2 > count1) {
					continue;
				}
			}
			return va[i].count;
		}
#if	1
		break;
#endif
	}
	return 0;
}

#define	VALUE_CNT	3

void
term_value (double *dp, token_type *p1, int n1, int loc)
{
	int	i, j, k;
	int	divide_flag = false;
	int	level, div_level = 0;
	double	d, sub_count, sub_sum;

	for (i = 0; i < VALUE_CNT; i++)
		dp[i] = 0.0;
	for (i = loc; i < n1; i++) {
		level = p1[i].level;
		if (p1[i].kind == VARIABLE) {
			if (divide_flag) {
				dp[0] -= 1.0;
				dp[1] -= p1[i].token.variable;
				dp[2] -= p1[i].token.variable;
			} else {
				dp[0] += 1.0;
				dp[1] += p1[i].token.variable;
				dp[2] += p1[i].token.variable;
			}
		} else if (p1[i].kind == OPERATOR) {
			if (level == 1 && (p1[i].token.operatr == PLUS || p1[i].token.operatr == MINUS))
				break;
			if (p1[i].token.operatr == DIVIDE) {
				if (divide_flag && level >= div_level)
					continue;
				div_level = level;
				divide_flag = true;
			} else if (divide_flag && level <= div_level) {
				divide_flag = false;
			}
		}
	}
	divide_flag = false;
	for (j = loc + 1; j < i; j += 2) {
		level = p1[j].level;
		if (p1[j].token.operatr == DIVIDE) {
			if (divide_flag && level >= div_level)
				continue;
			div_level = level;
			divide_flag = true;
		} else if (divide_flag && level <= div_level) {
			divide_flag = false;
		}
		if (p1[j].token.operatr == POWER && level == p1[j+1].level && p1[j+1].kind == CONSTANT) {
			d = p1[j+1].token.constant - 1.0;
			sub_count = 0.0;
			sub_sum = 0.0;
			for (k = j - 1; k >= loc && p1[k].level >= level; k--) {
				if (p1[k].kind == VARIABLE) {
					sub_count += 1;
					sub_sum += p1[k].token.variable;
				}
			}
			if (divide_flag) {
				dp[0] -= d * sub_count;
				dp[2] -= d * sub_sum;
			} else {
				dp[0] += d * sub_count;
				dp[2] += d * sub_sum;
			}
		}
	}
}

/*
 * This routine finds the additive term raised the highest power,
 * with ordering and much flexibility.
 *
 * The number of terms raised to the highest power is returned, unless *vp1 == 0,
 * then 0 is returned and *vp1 is set to a valid polynomial base variable, if any.
 */
int
find_greatest_power (
    token_type *p1,	/* pointer to expression */
    int n1,		/* length of expression */
    long *vp1,		/* polynomial base variable */
    double *pp1,	/* returned power of the returned term, which will be the highest power */
    int *tp1,
    int *lentp1,	/* the returned term index and length */
    int *dcodep		/* divide flag pointer indicates if term is a denominator; */
)
			/* for example: for x^5 it is false, for 1/x^5 it is true. */
			/* If equal to 2, set it; if equal to 3, ignore it. */
{
	int		i, j, k, ii;
	double		d;
	int		flag, divide_flag = false;
	int		level, div_level = 0;
	long		v = 0;
	int		was_power = false;
	double		last_va[VALUE_CNT];
	double		va[VALUE_CNT];
	int		rv;
	int		count = 0;

	CLEAR_ARRAY(last_va);
	*pp1 = 0.0;
	*tp1 = -1;
	*lentp1 = 0;
	rv = *dcodep;
	for (j = 0, i = 1;; i += 2) {
		if (i >= n1 || ((p1[i].token.operatr == PLUS || p1[i].token.operatr == MINUS) && p1[i].level == 1)) {
			divide_flag = false;
			if (!was_power && *pp1 <= 1.0) {
				for (k = j; k < i; k++) {
					if (p1[k].kind == VARIABLE) {
						if (*dcodep <= 1 && *dcodep != divide_flag)
							continue;
						if (*vp1) {
							if (p1[k].token.variable == *vp1) {
								term_value(va, p1, n1, j);
								flag = (*pp1 == 1.0 && (rv > divide_flag));
								if (*pp1 == 1.0 && rv == divide_flag) {
									if (*tp1 != j)
										count++;
									for (ii = 0; ii < ARR_CNT(va); ii++) {
										if (va[ii] == last_va[ii])
											continue;
										if (va[ii] < last_va[ii])
											flag = true;
										break;
									}
								} else if (*pp1 < 1.0 || flag) {
									count = 1;
								}
								if (*pp1 < 1.0 || flag) {
									blt(last_va, va, sizeof(last_va));
									*pp1 = 1.0;
									*tp1 = j;
									rv = divide_flag;
								}
								break;
							}
						} else if ((p1[k].token.variable & VAR_MASK) > SIGN) {
							v = p1[k].token.variable;
							*pp1 = 1.0;
							*tp1 = j;
							rv = divide_flag;
							break;
						}
					} else if (p1[k].kind == OPERATOR) {
						if (p1[k].token.operatr == DIVIDE) {
							if (divide_flag && p1[k].level >= div_level)
								continue;
							div_level = p1[k].level;
							divide_flag = true;
						} else if (divide_flag && p1[k].level <= div_level) {
							divide_flag = false;
						}
						if (p1[k].token.operatr == POWER) {
							level = p1[k].level;
							do {
								k += 2;
							} while (k < i && p1[k].level > level);
							k--;
						}
					}
				}
			}
			if (i >= n1)
				break;
			j = i + 1;
			was_power = false;
			divide_flag = false;
			continue;
		}
		level = p1[i].level;
		if (p1[i].token.operatr == DIVIDE) {
			if (divide_flag && level >= div_level)
				continue;
			div_level = level;
			divide_flag = true;
		} else if (divide_flag && level <= div_level) {
			divide_flag = false;
		}
		if (p1[i].token.operatr == POWER && p1[i+1].kind == CONSTANT
		    && (*vp1 || level == p1[i+1].level)) {
			if (*dcodep <= 1 && *dcodep != divide_flag)
				continue;
			d = p1[i+1].token.constant;
			for (k = i;;) {
				if (p1[k-1].kind == VARIABLE) {
					if (*vp1) {
						if (p1[k-1].token.variable == *vp1) {
							was_power = true;
							term_value(va, p1, n1, j);
							flag = (d == *pp1 && (rv > divide_flag));
							if (d == *pp1 && rv == divide_flag) {
								if (*tp1 != j)
									count++;
								for (ii = 0; ii < ARR_CNT(va); ii++) {
									if (va[ii] == last_va[ii])
										continue;
									if (va[ii] < last_va[ii])
										flag = true;
									break;
								}
							} else if (d > *pp1 || flag) {
								count = 1;
							}
							if (d > *pp1 || flag) {
								blt(last_va, va, sizeof(last_va));
								*pp1 = d;
								*tp1 = j;
								rv = divide_flag;
							}
							break;
						}
					} else if ((p1[k-1].token.variable & VAR_MASK) > SIGN) {
						was_power = true;
						if (d > *pp1) {
							v = p1[k-1].token.variable;
							*pp1 = d;
							*tp1 = j;
							rv = divide_flag;
						}
						break;
					}
				}
				k -= 2;
				if (k <= j)
					break;
				if (p1[k].level <= level)
					break;
			}
		}
	}
	if (*vp1 == 0) {
		*vp1 = v;
	}
	if (*tp1 >= 0) {
		for (i = *tp1 + 1; i < n1; i += 2) {
			if ((p1[i].token.operatr == PLUS || p1[i].token.operatr == MINUS)
			    && p1[i].level == 1) {
				break;
			}
		}
		*lentp1 = i - *tp1;
	}
	if (*dcodep == 2)
		*dcodep = rv;
	return count;
}

/*
 * Exact rational functions, for splitting polynomial equations into factors.
 *
 * An expression is converted to num/den, two polynomials with integer coefficients in its "atoms":
 * the variables, and each part that is no polynomial, like sin(x), e^x or a root, counts as one atom.
 * num and den have no common factor and the leading coefficient of den is positive.
 * Coefficients are 64-bit integers, anything larger makes the conversion fail.
 * All memory is taken from an arena that is reset by each call, so that leaving by longjmp() loses nothing.
 */

#define	RF_ATOMS	24		/* maximum number of atoms */
#define	RF_ARENA	(4L << 20)	/* bytes of memory for one call */
#define	RF_MAX		((rf_int) 1 << 62)	/* limit of the coefficients */
#define	RF_EXACT	((rf_int) 1 << 53)	/* limit of those in a result, which are doubles */
#define	RF_MAX_POWER	64		/* largest integer power that is calculated */
#define	RF_MAX_DEGREE	255

typedef long long	rf_int;

typedef struct {
	rf_int		c;
	unsigned char	e[RF_ATOMS];	/* the power of each atom */
} rf_term;

typedef struct {
	int		n;		/* number of terms, 0 for the polynomial 0 */
	rf_term		*t;		/* the highest first, in lexicographic order of the powers */
} rf_poly;

typedef struct {
	rf_poly		num, den;
} rf_frac;

static struct {
	token_type	*p;		/* the expression, in the arena */
	int		n;
	long		v;		/* the variable, if it is one */
	int		root;		/* q if it is a root u^(1/q), otherwise 0 */
	int		reducible;	/* true if u is a polynomial, so that atom^q is replaced with it */
	rf_poly		radicand;	/* u */
} rf_atoms[RF_ATOMS];

static char	*rf_arena;
static size_t	rf_used;
static jmp_buf	rf_jmp;			/* where to go if a conversion is not possible */
static int	rf_nv;			/* number of atoms */
static int	rf_roots;		/* number of them that are reducible roots */
static int	rf_no_gcd;		/* true to leave common factors in fractions, which is enough to see if one is 0 */
static long	rf_max_terms;		/* a product with more terms than this is not calculated */

static void
rf_fail (void)
{
	longjmp(rf_jmp, 1);
}

static void *
rf_alloc (size_t size)
{
	void	*p;

	size = (size + 15) & ~(size_t) 15;
	if (rf_used + size > (size_t) RF_ARENA)
		rf_fail();
	p = rf_arena + rf_used;
	rf_used += size;
	return p;
}

/*
 * Free the memory of the functions below.
 */
void
free_rational (void)
{
	free(rf_arena);
	rf_arena = NULL;
}

static int
rf_start (void)
{
	if (rf_arena == NULL && (rf_arena = (char *) malloc(RF_ARENA)) == NULL)
		return false;
	rf_used = 0;
	rf_nv = rf_roots = 0;
	rf_no_gcd = false;
	rf_max_terms = 1000000L;
	return true;
}

static rf_int
rf_iadd (rf_int a, rf_int b)
{
	rf_int	r = a + b;	/* both are less than 2^62 */

	if (r >= RF_MAX || r <= -RF_MAX)
		rf_fail();
	return r;
}

static rf_int
rf_imul (rf_int a, rf_int b)
{
	rf_int	aa = (a < 0) ? -a : a, bb = (b < 0) ? -b : b;

	if (aa != 0 && bb >= RF_MAX / aa)
		rf_fail();
	return a * b;
}

static rf_int
rf_igcd (rf_int a, rf_int b)
{
	rf_int	t;

	if (a < 0)
		a = -a;
	if (b < 0)
		b = -b;
	while (b) {
		t = a % b;
		a = b;
		b = t;
	}
	return a;
}

/*
 * Compare the powers of two terms, in lexicographic order.
 */
static int
rf_cmp (const unsigned char *a, const unsigned char *b)
{
	int	k;

	for (k = 0; k < rf_nv; k++) {
		if (a[k] != b[k])
			return (a[k] > b[k]) ? 1 : -1;
	}
	return 0;
}

static int _cdecl
rf_term_cmp (const void *a, const void *b)
{
	return rf_cmp(((const rf_term *) b)->e, ((const rf_term *) a)->e);
}

static rf_poly
rf_new (int n)
{
	rf_poly	a;

	a.n = 0;
	a.t = (rf_term *) rf_alloc((size_t) max(n, 1) * sizeof(rf_term));
	return a;
}

/*
 * Release the memory allocated since "mark", which is a former value of rf_used, except that of one or two polynomials,
 * which are moved down. They have to be in the order they were allocated; bp may be NULL.
 */
static void
rf_keep (size_t mark, rf_poly *ap, rf_poly *bp)
{
	rf_poly	*pp;
	size_t	size;

	for (pp = ap; pp; pp = (pp == ap) ? bp : NULL) {
		if ((char *) pp->t < rf_arena + mark)
			continue;		/* older than the mark */
		size = ((size_t) max(pp->n, 1) * sizeof(rf_term) + 15) & ~(size_t) 15;
		memmove(rf_arena + mark, pp->t, (size_t) pp->n * sizeof(rf_term));
		pp->t = (rf_term *) (rf_arena + mark);
		mark += size;
	}
	rf_used = mark;
}

static rf_poly
rf_constant (rf_int c)
{
	rf_poly	a = rf_new(1);

	memset(&a.t[0], 0, sizeof(rf_term));
	a.t[0].c = c;
	a.n = (c != 0);
	return a;
}

static rf_poly
rf_atom (int k)
{
	rf_poly	a = rf_constant(1);

	a.t[0].e[k] = 1;
	return a;
}

static int
rf_is_constant (rf_poly a)
{
	int	k;

	if (a.n > 1)
		return false;
	for (k = 0; a.n && k < rf_nv; k++) {
		if (a.t[0].e[k])
			return false;
	}
	return true;
}

static int
rf_is_one (rf_poly a)
{
	return rf_is_constant(a) && a.n == 1 && a.t[0].c == 1;
}

static int
rf_equal (rf_poly a, rf_poly b)
{
	int	i;

	if (a.n != b.n)
		return false;
	for (i = 0; i < a.n; i++) {
		if (a.t[i].c != b.t[i].c || rf_cmp(a.t[i].e, b.t[i].e) != 0)
			return false;
	}
	return true;
}

/*
 * Return a + sign * b.
 */
static rf_poly
rf_add (rf_poly a, rf_poly b, rf_int sign)
{
	rf_poly	r = rf_new(a.n + b.n);
	rf_int	c;
	int	i = 0, j = 0, k;

	count_work(a.n + b.n);
	while (i < a.n || j < b.n) {
		k = (i >= a.n) ? -1 : ((j >= b.n) ? 1 : rf_cmp(a.t[i].e, b.t[j].e));
		if (k > 0) {
			r.t[r.n++] = a.t[i++];
		} else if (k < 0) {
			r.t[r.n] = b.t[j++];
			r.t[r.n].c = rf_imul(r.t[r.n].c, sign);
			r.n++;
		} else {
			c = rf_iadd(a.t[i].c, rf_imul(b.t[j].c, sign));
			if (c != 0) {
				r.t[r.n] = a.t[i];
				r.t[r.n++].c = c;
			}
			i++;
			j++;
		}
	}
	return r;
}

static rf_poly
rf_scale (rf_poly a, rf_int c)
{
	rf_poly	r = rf_new(a.n);

	if (c == 0)
		return r;
	for (r.n = 0; r.n < a.n; r.n++) {
		r.t[r.n] = a.t[r.n];
		r.t[r.n].c = rf_imul(a.t[r.n].c, c);
	}
	return r;
}

/*
 * Sort the terms and add those with the same powers.
 */
static rf_poly
rf_normalize (rf_poly r)
{
	int	i, n = 0;

	qsort(r.t, r.n, sizeof(rf_term), rf_term_cmp);
	for (i = 0; i < r.n; i++) {
		if (n > 0 && rf_cmp(r.t[n-1].e, r.t[i].e) == 0)
			r.t[n-1].c = rf_iadd(r.t[n-1].c, r.t[i].c);
		else
			r.t[n++] = r.t[i];
	}
	r.n = n;
	for (i = n = 0; i < r.n; i++) {
		if (r.t[i].c != 0)
			r.t[n++] = r.t[i];
	}
	r.n = n;
	return r;
}

static rf_poly
rf_mul (rf_poly a, rf_poly b)
{
	rf_poly	r;
	rf_term	*t;
	int	i, j, k, m;

	if (a.n == 0 || b.n == 0)
		return rf_constant(0);
	if ((long) a.n * b.n > rf_max_terms)
		rf_fail();
	count_work(a.n * b.n);
	r = rf_new(a.n * b.n);
	for (i = 0; i < a.n; i++) {
		for (j = 0; j < b.n; j++) {
			t = &r.t[r.n++];
			*t = a.t[i];
			t->c = rf_imul(a.t[i].c, b.t[j].c);
			for (k = 0; k < rf_nv; k++) {
				m = a.t[i].e[k] + b.t[j].e[k];
				if (m > RF_MAX_DEGREE)
					rf_fail();
				t->e[k] = (unsigned char) m;
			}
		}
	}
	return rf_normalize(r);
}

static rf_poly
rf_power (rf_poly a, int k)
{
	rf_poly	r = rf_constant(1);

	for (; k > 0; k >>= 1) {
		if (k & 1)
			r = rf_mul(r, a);
		if (k > 1)
			a = rf_mul(a, a);
	}
	return r;
}

/*
 * Return the highest power of atom "v" in "a", -1 for 0.
 */
static int
rf_degree (rf_poly a, int v)
{
	int	i, d = -1;

	for (i = 0; i < a.n; i++) {
		if (a.t[i].e[v] > d)
			d = a.t[i].e[v];
	}
	return d;
}

/*
 * Return the coefficient of v^k.
 */
static rf_poly
rf_coefficient (rf_poly a, int v, int k)
{
	rf_poly	r = rf_new(a.n);
	int	i;

	for (i = 0; i < a.n; i++) {
		if (a.t[i].e[v] == k) {
			r.t[r.n] = a.t[i];
			r.t[r.n++].e[v] = 0;
		}
	}
	return r;
}

/*
 * Return a times v^k, k may be negative if a has v^-k.
 */
static rf_poly
rf_shift (rf_poly a, int v, int k)
{
	rf_poly	r = rf_new(a.n);
	int	m;

	for (r.n = 0; r.n < a.n; r.n++) {
		r.t[r.n] = a.t[r.n];
		m = a.t[r.n].e[v] + k;
		if (m < 0 || m > RF_MAX_DEGREE)
			rf_fail();
		r.t[r.n].e[v] = (unsigned char) m;
	}
	return r;
}

static rf_poly
rf_derivative (rf_poly a, int v)
{
	rf_poly	r = rf_new(a.n);
	int	i;

	for (i = 0; i < a.n; i++) {
		if (a.t[i].e[v] == 0)
			continue;
		r.t[r.n] = a.t[i];
		r.t[r.n].c = rf_imul(a.t[i].c, a.t[i].e[v]);
		r.t[r.n++].e[v]--;
	}
	return r;
}

/*
 * Return true with the quotient in *qp, if "a" is a multiple of "b".
 */
static int
rf_divide (rf_poly a, rf_poly b, rf_poly *qp)
{
	rf_poly	q = rf_constant(0), t = rf_constant(1);
	size_t	mark;
	int	k, m;

	if (b.n == 0)
		rf_fail();
	while (a.n > 0) {
		mark = rf_used;
		for (k = 0; k < rf_nv; k++) {
			m = a.t[0].e[k] - b.t[0].e[k];
			if (m < 0)
				return false;
			t.t[0].e[k] = (unsigned char) m;
		}
		if (a.t[0].c % b.t[0].c != 0)
			return false;
		t.t[0].c = a.t[0].c / b.t[0].c;
		q = rf_add(q, t, 1);
		a = rf_add(a, rf_mul(t, b), -1);
		rf_keep(mark, &q, &a);
	}
	*qp = q;
	return true;
}

static rf_poly
rf_exact (rf_poly a, rf_poly b)
{
	rf_poly	q;

	if (!rf_divide(a, b, &q))
		rf_fail();	/* a bug, but no reason to stop */
	return q;
}

/*
 * Return the first atom that is in "a" or "b", -1 if both are constants.
 */
static int
rf_main_atom (rf_poly a, rf_poly b)
{
	int	i, k;

	for (k = 0; k < rf_nv; k++) {
		for (i = 0; i < a.n; i++) {
			if (a.t[i].e[k])
				return k;
		}
		for (i = 0; i < b.n; i++) {
			if (b.t[i].e[k])
				return k;
		}
	}
	return -1;
}

static rf_poly
rf_positive (rf_poly a)
{
	return (a.n && a.t[0].c < 0) ? rf_scale(a, -1) : a;
}

/*
 * The pseudo-remainder of a divided by b, as polynomials in v: a times a power of the leading coefficient of b,
 * minus a multiple of b, of a lower degree than b.
 */
static rf_poly
rf_prem (rf_poly a, rf_poly b, int v)
{
	int	db = rf_degree(b, v), da;
	rf_poly	lb = rf_coefficient(b, v, db);
	size_t	mark;

	while ((da = rf_degree(a, v)) >= db) {
		mark = rf_used;
		a = rf_add(rf_mul(lb, a), rf_shift(rf_mul(rf_coefficient(a, v, da), b), v, da - db), -1);
		rf_keep(mark, &a, NULL);
	}
	return a;
}

/*
 * Complete factoring of a polynomial in one variable with integer coefficients and without repeated factors.
 * It is factored modulo a prime that is larger than twice any coefficient that a factor can have,
 * by the algorithm of Cantor and Zassenhaus. Then the products of these factors are searched for
 * that divide the polynomial over the integers. The prime is below 2^31, so that products fit into 64 bits;
 * polynomials with coefficients too large for that are not factored.
 */

#define	RF_FACTOR_DEGREE	24	/* highest degree of a polynomial that is factored */
#define	RF_MODULAR_FACTORS	14	/* most factors modulo the prime, as their combinations are tried */

typedef struct {
	int	n;				/* degree, -1 for the polynomial 0 */
	rf_int	c[2*RF_FACTOR_DEGREE+2];	/* coefficients of x^0, x^1, ... */
} rf_dense;

static rf_int	rf_p;				/* the prime of the pm_ functions */

static rf_int
pm_inverse (rf_int a)
{
	rf_int	t = 0, new_t = 1, r = rf_p, new_r = a, q, tmp;

	while (new_r) {
		q = r / new_r;
		tmp = t - q * new_t;
		t = new_t;
		new_t = tmp;
		tmp = r - q * new_r;
		r = new_r;
		new_r = tmp;
	}
	return (t < 0) ? t + rf_p : t;
}

static void
pm_trim (rf_dense *a)
{
	while (a->n >= 0 && a->c[a->n] == 0)
		a->n--;
}

static void
pm_monic (rf_dense *a)
{
	rf_int	inverse;
	int	i;

	if (a->n < 0 || a->c[a->n] == 1)
		return;
	inverse = pm_inverse(a->c[a->n]);
	for (i = 0; i <= a->n; i++)
		a->c[i] = a->c[i] * inverse % rf_p;
}

/*
 * Divide a by f, which is monic: the remainder is left in a, the quotient stored in q, if that is not NULL.
 */
static void
pm_divide (rf_dense *a, const rf_dense *f, rf_dense *q)
{
	rf_int	c;
	int	i, j;

	count_work(1 + a->n / 4);
	if (q)
		q->n = (a->n < f->n) ? -1 : a->n - f->n;
	for (i = a->n; i >= f->n; i--) {
		c = a->c[i];
		if (q)
			q->c[i-f->n] = c;
		if (c == 0)
			continue;
		for (j = 0; j <= f->n; j++)
			a->c[i-f->n+j] = (a->c[i-f->n+j] + (rf_p - c) * f->c[j]) % rf_p;
	}
	a->n = min(a->n, f->n - 1);
	pm_trim(a);
}

/*
 * r = a * b, modulo f if that is not NULL. r may be a or b.
 */
static void
pm_multiply (rf_dense *r, const rf_dense *a, const rf_dense *b, const rf_dense *f)
{
	rf_dense	t;
	int		i, j;

	t.n = (a->n < 0 || b->n < 0) ? -1 : a->n + b->n;
	for (i = 0; i <= t.n; i++)
		t.c[i] = 0;
	for (i = 0; i <= a->n; i++) {
		if (a->c[i] == 0)
			continue;
		for (j = 0; j <= b->n; j++)
			t.c[i+j] = (t.c[i+j] + a->c[i] * b->c[j]) % rf_p;
	}
	if (f)
		pm_divide(&t, f, NULL);
	*r = t;
}

/*
 * r = a^e modulo f. r may be a.
 */
static void
pm_power (rf_dense *r, const rf_dense *a, rf_int e, const rf_dense *f)
{
	rf_dense	base = *a, result;

	result.n = 0;
	result.c[0] = 1;
	for (; e > 0; e >>= 1) {
		if (e & 1)
			pm_multiply(&result, &result, &base, f);
		if (e > 1)
			pm_multiply(&base, &base, &base, f);
	}
	*r = result;
}

/*
 * g = the monic greatest common divisor of a and b.
 */
static void
pm_gcd (rf_dense *g, const rf_dense *a, const rf_dense *b)
{
	rf_dense	x = *a, y = *b, t;

	while (y.n >= 0) {
		pm_monic(&y);
		t = x;
		pm_divide(&t, &y, NULL);
		x = y;
		y = t;
	}
	pm_monic(&x);
	*g = x;
}

/*
 * a = a - c, for a constant c from 0 to p-1 times x^k, k is 0 or 1.
 */
static void
pm_subtract (rf_dense *a, rf_int c, int k)
{
	while (a->n < k)
		a->c[++a->n] = 0;
	a->c[k] = (a->c[k] + rf_p - c) % rf_p;
	pm_trim(a);
}

/*
 * Split f, a monic product of different irreducible polynomials of degree d, into these, and append them to out[].
 *
 * Return the new number of polynomials in out[], -1 if that failed.
 */
static int
pm_equal_degree (const rf_dense *f, int d, rf_dense *out, int n_out, int max_out, unsigned long long *seedp)
{
	rf_dense	a, s, product, g, q;
	int		i, tries;

	if (f->n == d) {
		if (n_out >= max_out)
			return -1;
		out[n_out++] = *f;
		return n_out;
	}
	for (tries = 0; tries < 100; tries++) {
		a.n = f->n - 1;			/* a random polynomial, always the same sequence */
		for (i = 0; i <= a.n; i++) {
			*seedp = *seedp * 6364136223846793005ULL + 1442695040888963407ULL;
			a.c[i] = (rf_int) ((*seedp >> 33) % (unsigned long long) rf_p);
		}
		pm_trim(&a);
		if (a.n < 1)
			continue;
/* a^((p^d-1)/2) is 1 modulo about half of the factors: (p^d-1)/2 = (1+p+...+p^(d-1))*(p-1)/2 */
		s = product = a;
		for (i = 1; i < d; i++) {
			pm_power(&s, &s, rf_p, f);
			pm_multiply(&product, &product, &s, f);
		}
		pm_power(&g, &product, (rf_p - 1) / 2, f);
		pm_subtract(&g, 1, 0);
		pm_gcd(&g, &g, f);
		if (g.n <= 0 || g.n >= f->n)
			continue;
		a = *f;
		pm_divide(&a, &g, &q);
		n_out = pm_equal_degree(&g, d, out, n_out, max_out, seedp);
		if (n_out < 0)
			return -1;
		return pm_equal_degree(&q, d, out, n_out, max_out, seedp);
	}
	return -1;
}

/*
 * Factor f, which is monic and has no repeated factors, modulo the prime.
 *
 * Return the number of factors stored in out[], -1 if that failed.
 */
static int
pm_factor (const rf_dense *f0, rf_dense *out, int max_out)
{
	rf_dense		f = *f0, h, g, t;
	unsigned long long	seed = 1;
	int			d, n_out = 0;

	h.n = 1;			/* x^(p^d) - x is the product of all irreducible polynomials with a degree that divides d */
	h.c[0] = 0;
	h.c[1] = 1;
	for (d = 1; 2 * d <= f.n; d++) {
		pm_power(&h, &h, rf_p, &f);
		t = h;
		pm_subtract(&t, 1, 1);
		pm_gcd(&g, &t, &f);
		if (g.n > 0) {
			n_out = pm_equal_degree(&g, d, out, n_out, max_out, &seed);
			if (n_out < 0)
				return -1;
			t = f;
			pm_divide(&t, &g, &f);
			pm_divide(&h, &f, NULL);
		}
	}
	if (f.n > 0) {
		if (n_out >= max_out)
			return -1;
		out[n_out++] = f;
	}
	return n_out;
}

/*
 * If g[0..ng] divides f[0..nf] over the integers, return true with the quotient in q[]. q may be f.
 */
static int
rf_divide_dense (const rf_int *f, int nf, const rf_int *g, int ng, rf_int *q)
{
	rf_int	r[RF_FACTOR_DEGREE+1], c, t;
	int	i, j;

	for (i = 0; i <= nf; i++)
		r[i] = f[i];
	for (i = nf; i >= ng; i--) {
		if (r[i] % g[ng])
			return false;
		c = r[i] / g[ng];
		for (j = 0; c && j <= ng; j++) {
			t = (g[j] < 0) ? -g[j] : g[j];
			if (t && ((c < 0) ? -c : c) >= RF_MAX / t)
				return false;
			t = r[i-ng+j] - c * g[j];
			if (t >= RF_MAX || t <= -RF_MAX)
				return false;
			r[i-ng+j] = t;
		}
		r[i] = c;		/* the quotient is collected above the remainder */
	}
	for (i = 0; i < ng; i++) {
		if (r[i])
			return false;
	}
	for (i = 0; i <= nf - ng; i++)
		q[i] = r[i+ng];
	return true;
}

/*
 * Compare two factors, so that their order doesn't depend on how they were found:
 * by degree, linear ones by their root, others by their coefficients.
 */
static int
rf_compare_dense (const rf_dense *a, const rf_dense *b)
{
	double	d;
	int	i;

	if (a->n != b->n)
		return a->n - b->n;
	if (a->n == 1) {
		d = (double) b->c[0] * (double) a->c[1] - (double) a->c[0] * (double) b->c[1];
		return (d > 0.0) - (d < 0.0);
	}
	for (i = a->n; i >= 0; i--) {
		if (a->c[i] != b->c[i])
			return (a->c[i] > b->c[i]) ? 1 : -1;
	}
	return 0;
}

/*
 * Factor the polynomial with the coefficients a[0..n] completely. It has no repeated factors, and a[0] is not 0.
 *
 * Return the number of irreducible factors stored in out[], with integer coefficients and a positive highest one,
 * 1 if it is irreducible, or 0 if that is not known, because the coefficients or the number of combinations are too large.
 */
static int
rf_factor_dense (const rf_int *a, int n, rf_dense *out, int max_out)
{
	static const rf_int	primes[] = { 2147483647LL, 2147483629LL, 2147483587LL, 2147483579LL, 2147483563LL, 2147483549LL };
	rf_dense	*factors, *best, f, d, g;
	rf_int		fz[RF_FACTOR_DEGREE+1], gz[RF_FACTOR_DEGREE+1], c, content, best_p = 0;
	double		norm = 0.0, binomial = 1.0;
	int		active[RF_FACTOR_DEGREE], idx[RF_FACTOR_DEGREE];
	int		i, j, k, s, m = 0, nf = n, ds, tried = 0, n_out = 0, found;

	if (n < 2 || n > RF_FACTOR_DEGREE || a[0] == 0 || a[n] == 0)
		return 0;
/* The coefficients of a factor g of degree k are at most binomial(k, k/2) times the norm of f (Mignotte), */
/* and a[n]/lc(g)*g is what is reconstructed, of a degree up to n/2: */
	for (i = 0; i <= n; i++)
		norm += (double) a[i] * (double) a[i];
	for (i = 1; i <= n / 4; i++)
		binomial *= (double) (n / 2 - i + 1) / i;
	if (!(2.0 * fabs((double) a[n]) * ceil(binomial) * sqrt(norm) + 2.0 < (double) primes[ARR_CNT(primes)-1]))
		return 0;
	factors = (rf_dense *) rf_alloc(2 * RF_FACTOR_DEGREE * sizeof(rf_dense));
	best = &factors[RF_FACTOR_DEGREE];
	for (i = 0; i < ARR_CNT(primes) && tried < 3 && m != 1; i++) {	/* use the prime with the fewest factors */
		rf_p = primes[i];
		f.n = n;
		d.n = n - 1;
		for (j = 0; j <= n; j++) {
			f.c[j] = (a[j] % rf_p + rf_p) % rf_p;
			if (j)
				d.c[j-1] = f.c[j] * j % rf_p;
		}
		pm_monic(&f);
		pm_trim(&d);
		pm_gcd(&g, &f, &d);
		if (g.n != 0)
			continue;		/* it has repeated factors modulo this prime */
		k = pm_factor(&f, factors, RF_FACTOR_DEGREE);
		if (k < 1)
			continue;
		tried++;
		if (m == 0 || k < m) {
			m = k;
			best_p = rf_p;
			blt(best, factors, k * sizeof(rf_dense));
		}
	}
	if (m == 0 || m > RF_MODULAR_FACTORS)
		return 0;
	rf_p = best_p;
	for (i = 0; i <= n; i++)
		fz[i] = a[i];
	for (i = 0; i < m; i++)
		active[i] = i;
/* Try the products of s of the m factors, the smaller ones first, so that what divides is irreducible: */
	for (s = 1; s < m; s += !found) {
		found = false;
		for (i = 0; i < s; i++)
			idx[i] = i;
		for (;;) {
			count_work(1);
			for (i = ds = 0; i < s; i++)
				ds += best[active[idx[i]]].n;
			if (2 * ds <= nf) {
				c = (fz[nf] % rf_p + rf_p) % rf_p;	/* first only the constant, it has to divide that of lc*f */
				for (i = 0; i < s; i++)
					c = c * best[active[idx[i]]].c[0] % rf_p;
				if (c > rf_p / 2)
					c -= rf_p;
				if (c != 0 && (fz[nf] * fz[0]) % c == 0) {
					g.n = 0;
					g.c[0] = (fz[nf] % rf_p + rf_p) % rf_p;
					for (i = 0; i < s; i++)
						pm_multiply(&g, &g, &best[active[idx[i]]], NULL);
					for (i = 0, content = 0; i <= ds; i++) {
						gz[i] = (g.c[i] > rf_p / 2) ? g.c[i] - rf_p : g.c[i];
						content = rf_igcd(content, gz[i]);
					}
					if (gz[ds] < 0)
						content = -content;
					for (i = 0; i <= ds; i++)
						gz[i] /= content;
					if (rf_divide_dense(fz, nf, gz, ds, fz)) {
						if (n_out + 1 >= max_out)
							return 0;
						g.n = ds;
						for (i = 0; i <= ds; i++)
							g.c[i] = gz[i];
						for (i = n_out++; i > 0 && rf_compare_dense(&g, &out[i-1]) < 0; i--)
							out[i] = out[i-1];
						out[i] = g;
						nf -= ds;
						for (i = j = k = 0; i < m; i++) {	/* remove the factors used */
							if (k < s && idx[k] == i)
								k++;
							else
								active[j++] = active[i];
						}
						m = j;
						found = true;
						break;
					}
				}
			}
			for (i = s - 1; i >= 0 && idx[i] == m - s + i; i--)
				;
			if (i < 0)
				break;
			idx[i]++;
			for (j = i + 1; j < s; j++)
				idx[j] = idx[j-1] + 1;
		}
	}
	g.n = nf;				/* what is left is irreducible */
	for (i = 0; i <= nf; i++)
		g.c[i] = (fz[nf] < 0) ? -fz[i] : fz[i];
	for (i = n_out++; i > 0 && rf_compare_dense(&g, &out[i-1]) < 0; i--)
		out[i] = out[i-1];
	out[i] = g;
	return n_out;
}

/*
 * Return the polynomial in atom "v" with the coefficients c[0..n] times "scale".
 */
static rf_poly
rf_from_dense (const rf_int *c, int n, int v, rf_int scale)
{
	rf_poly	r = rf_new(n + 1);
	int	i;

	for (i = n; i >= 0; i--) {		/* the highest power first */
		if (c[i] == 0)
			continue;
		memset(&r.t[r.n], 0, sizeof(rf_term));
		r.t[r.n].c = rf_imul(c[i], scale);
		r.t[r.n++].e[v] = (unsigned char) i;
	}
	return r;
}

/*
 * Store the coefficients of a polynomial in atom "v" alone in c[], divided by their greatest common divisor *contentp.
 *
 * Return its degree, -1 if it has other atoms or its degree is not from 1 to RF_FACTOR_DEGREE.
 */
static int
rf_to_dense (rf_poly f, int v, rf_int *c, rf_int *contentp)
{
	int	i, k, n = rf_degree(f, v);

	if (n < 1 || n > RF_FACTOR_DEGREE)
		return -1;
	for (i = 0; i <= n; i++)
		c[i] = 0;
	*contentp = 0;
	for (i = 0; i < f.n; i++) {
		for (k = 0; k < rf_nv; k++) {
			if (k != v && f.t[i].e[k])
				return -1;
		}
		c[f.t[i].e[v]] = f.t[i].c;
		*contentp = rf_igcd(*contentp, f.t[i].c);
	}
	for (i = 0; i <= n; i++)
		c[i] /= *contentp;
	return n;
}

/*
 * The greatest common divisor of two polynomials in atom "v" alone, calculated modulo a prime, and verified
 * by dividing both by it. This avoids the huge numbers that Euclid's algorithm has in between.
 *
 * Return true with the result, false if it can't be done this way.
 */
static int
rf_gcd_modular (rf_poly a, rf_poly b, int v, rf_poly *gp)
{
	static const rf_int	primes[] = { 2147483647LL, 2147483629LL, 2147483587LL };
	rf_dense	x, y, g;
	rf_int		az[RF_FACTOR_DEGREE+1], bz[RF_FACTOR_DEGREE+1], gz[RF_FACTOR_DEGREE+1], qz[RF_FACTOR_DEGREE+1];
	rf_int		ca, cb, lc, content;
	int		i, k, na, nb;

	na = rf_to_dense(a, v, az, &ca);
	nb = rf_to_dense(b, v, bz, &cb);
	if (na < 0 || nb < 0)
		return false;
	lc = rf_igcd(az[na], bz[nb]);
	for (k = 0; k < ARR_CNT(primes); k++) {
		rf_p = primes[k];
		if (az[na] % rf_p == 0 || bz[nb] % rf_p == 0)
			continue;
		x.n = na;
		for (i = 0; i <= na; i++)
			x.c[i] = (az[i] % rf_p + rf_p) % rf_p;
		y.n = nb;
		for (i = 0; i <= nb; i++)
			y.c[i] = (bz[i] % rf_p + rf_p) % rf_p;
		pm_trim(&x);
		pm_trim(&y);
		pm_gcd(&g, &x, &y);
		if (g.n == 0) {			/* the degree is never lower than that of the true one */
			*gp = rf_constant(rf_igcd(ca, cb));
			return true;
		}
		for (i = 0, content = 0; i <= g.n; i++) {
			gz[i] = g.c[i] * (lc % rf_p) % rf_p;
			if (gz[i] > rf_p / 2)
				gz[i] -= rf_p;
			content = rf_igcd(content, gz[i]);
		}
		if (gz[g.n] < 0)
			content = -content;
		for (i = 0; i <= g.n; i++)
			gz[i] /= content;
		if (rf_divide_dense(az, na, gz, g.n, qz) && rf_divide_dense(bz, nb, gz, g.n, qz)) {
			*gp = rf_from_dense(gz, g.n, v, rf_igcd(ca, cb));
			return true;
		}
	}
	return false;
}

/*
 * Factor a polynomial in atom "v" alone completely, which has no repeated factors and is not a multiple of v.
 *
 * Return the number of factors stored in out[], 1 if it is irreducible, or 0 if that is not known.
 */
static int
rf_factor_univariate (rf_poly f, int v, rf_poly *out, int max_out)
{
	rf_dense	*factors;
	rf_int		a[RF_FACTOR_DEGREE+1], content;
	int		i, k, n;

	n = rf_to_dense(f, v, a, &content);
	if (n < 2)
		return 0;
	factors = (rf_dense *) rf_alloc(RF_FACTOR_DEGREE * sizeof(rf_dense));
	k = rf_factor_dense(a, n, factors, min(max_out, RF_FACTOR_DEGREE));
	for (i = 0; i < k; i++)
		out[i] = rf_from_dense(factors[i].c, factors[i].n, v, 1);
	return k;
}

static rf_poly rf_gcd(rf_poly a, rf_poly b);

/*
 * Return the greatest common divisor of the coefficients of the powers of v.
 */
static rf_poly
rf_content (rf_poly a, int v)
{
	rf_poly	g = rf_constant(0);
	int	k;

	for (k = rf_degree(a, v); k >= 0 && !rf_is_one(g); k--) {
		g = rf_gcd(g, rf_coefficient(a, v, k));
	}
	return g;
}

/*
 * The greatest common divisor, with a positive leading coefficient. Euclid's algorithm with primitive parts,
 * applied recursively: as polynomials in the first atom with coefficients in the others.
 */
static rf_poly
rf_gcd (rf_poly a, rf_poly b)
{
	rf_poly	ca, cb, c, r, t;
	size_t	mark;
	int	v;

	if (a.n == 0)
		return rf_positive(b);
	if (b.n == 0)
		return rf_positive(a);
	v = rf_main_atom(a, b);
	if (v < 0)
		return rf_constant(rf_igcd(a.t[0].c, b.t[0].c));
	if (rf_degree(a, v) == 0)
		return rf_gcd(a, rf_content(b, v));
	if (rf_degree(b, v) == 0)
		return rf_gcd(rf_content(a, v), b);
	if (rf_gcd_modular(a, b, v, &t))
		return t;
	ca = rf_content(a, v);
	cb = rf_content(b, v);
	c = rf_gcd(ca, cb);
	a = rf_exact(a, ca);
	b = rf_exact(b, cb);
	if (rf_degree(a, v) < rf_degree(b, v)) {
		t = a;
		a = b;
		b = t;
	}
	for (;;) {
		mark = rf_used;
		r = rf_prem(a, b, v);
		if (r.n == 0)
			break;
		if (rf_degree(r, v) == 0)
			return c;
		a = b;
		b = rf_exact(r, rf_content(r, v));
		rf_keep(mark, &b, NULL);
	}
	return rf_positive(rf_mul(c, b));
}

/*
 * Return the greatest common divisor of all coefficients.
 */
static rf_int
rf_int_content (rf_poly a)
{
	rf_int	g = 0;
	int	i;

	for (i = 0; i < a.n && g != 1; i++)
		g = rf_igcd(g, a.t[i].c);
	return g;
}

/*
 * Replace the powers of roots: with r = u^(1/q), r^q is u. That is so wherever r is real.
 */
static rf_poly
rf_reduce_roots (rf_poly a)
{
	rf_poly	low, high;
	int	i, k, q, again;

	if (rf_roots == 0)
		return a;
	do {
		again = false;
		for (k = 0; k < rf_nv; k++) {
			q = rf_atoms[k].root;
			if (q == 0 || !rf_atoms[k].reducible || rf_degree(a, k) < q)
				continue;
			low = rf_new(a.n);
			high = rf_new(a.n);
			for (i = 0; i < a.n; i++) {
				if (a.t[i].e[k] >= q) {
					high.t[high.n] = a.t[i];
					high.t[high.n++].e[k] -= q;
				} else {
					low.t[low.n++] = a.t[i];
				}
			}
			a = rf_add(low, rf_mul(high, rf_atoms[k].radicand), 1);
			again = true;
		}
	} while (again);
	return a;
}

/*
 * Cancel the common factors of num and den, and make the leading coefficient of den positive.
 */
static rf_frac
rf_reduce (rf_poly num, rf_poly den)
{
	rf_frac	f;
	rf_poly	g;
	rf_int	k;

	num = rf_reduce_roots(num);
	den = rf_reduce_roots(den);
	if (den.n == 0)
		rf_fail();		/* division by zero */
	if (num.n == 0) {
		f.num = num;
		f.den = rf_constant(1);
		return f;
	}
	if (rf_is_constant(den)) {
		k = rf_igcd(rf_int_content(num), den.t[0].c);
		g = rf_constant((den.t[0].c < 0) ? -k : k);
	} else if (rf_no_gcd) {
		if (rf_equal(num, den)) {
			f.num = f.den = rf_constant(1);
			return f;
		}
		k = rf_igcd(rf_int_content(num), rf_int_content(den));
		g = rf_constant((den.t[0].c < 0) ? -k : k);
	} else {
		g = rf_gcd(num, den);
		if (den.t[0].c < 0)
			g = rf_scale(g, -1);
	}
	f.num = rf_exact(num, g);
	f.den = rf_exact(den, g);
	return f;
}

static rf_frac
rf_frac_add (rf_frac a, rf_frac b, rf_int sign)
{
	if (rf_is_one(a.den) && rf_is_one(b.den)) {
		a.num = rf_add(a.num, b.num, sign);
		return a;
	}
	if (rf_equal(a.den, b.den))
		return rf_reduce(rf_add(a.num, b.num, sign), a.den);
	return rf_reduce(rf_add(rf_mul(a.num, b.den), rf_mul(b.num, a.den), sign), rf_mul(a.den, b.den));
}

static rf_frac
rf_frac_mul (rf_frac a, rf_frac b)
{
	if (rf_is_one(a.den) && rf_is_one(b.den)) {
		a.num = rf_reduce_roots(rf_mul(a.num, b.num));
		return a;
	}
	return rf_reduce(rf_mul(a.num, b.num), rf_mul(a.den, b.den));
}

static rf_frac
rf_frac_divide (rf_frac a, rf_frac b)
{
	return rf_reduce(rf_mul(a.num, b.den), rf_mul(a.den, b.num));
}

static rf_frac
rf_frac_power (rf_frac a, int k)
{
	rf_poly	t;

	if (k < 0) {
		if (a.num.n == 0)
			rf_fail();
		t = a.num;
		a.num = a.den;
		a.den = t;
		k = -k;
		if (a.den.t[0].c < 0) {
			a.num = rf_scale(a.num, -1);
			a.den = rf_scale(a.den, -1);
		}
	}
	a.num = rf_power(a.num, k);
	a.den = rf_power(a.den, k);
	return rf_roots ? rf_reduce(a.num, a.den) : a;
}

static rf_frac
rf_from_poly (rf_poly a)
{
	rf_frac	f;

	f.num = a;
	f.den = rf_constant(1);
	return f;
}

static rf_frac
rf_from_constant (double d)
{
	double	num = d, den = 1.0;

	if (!isfinite(d) || (d != floor(d) && !f_to_fraction(d, &num, &den)) || fabs(num) >= MAX_K_INTEGER || den >= MAX_K_INTEGER)
		rf_fail();
	return rf_reduce(rf_constant((rf_int) num), rf_constant((rf_int) den));
}

/*
 * An expression that is no polynomial, or a variable.
 */
static rf_frac
rf_from_atom (token_type *p, int n)
{
	int	k, diff_sign;

	for (k = 0; k < rf_nv; k++) {
		if (se_compare(rf_atoms[k].p, rf_atoms[k].n, p, n, &diff_sign))
			return rf_from_poly(rf_scale(rf_atom(k), diff_sign ? -1 : 1));
	}
	if (rf_nv >= RF_ATOMS)
		rf_fail();
	rf_atoms[k].p = (token_type *) rf_alloc(n * sizeof(token_type));
	blt(rf_atoms[k].p, p, n * sizeof(token_type));
	rf_atoms[k].n = n;
	rf_atoms[k].v = (n == 1) ? p[0].token.variable : 0;
	rf_atoms[k].root = 0;
	rf_nv++;
	return rf_from_poly(rf_atom(k));
}

static rf_frac rf_from_tokens(token_type *p, int n);

/*
 * u^(num/den): the root u^(1/den) is an atom, of which this is a power. u is p[0..loc], followed by the power operator.
 */
static rf_frac
rf_from_root (token_type *p, int loc, int num, int den)
{
	token_type	*copy;
	rf_frac		base;
	int		k, diff_sign, n = loc + 2;

	copy = (token_type *) rf_alloc(n * sizeof(token_type));
	blt(copy, p, n * sizeof(token_type));
	copy[n-1].kind = CONSTANT;
	copy[n-1].level = copy[loc].level;
	copy[n-1].token.constant = 1.0 / den;
	for (k = 0; k < rf_nv; k++) {
		if (rf_atoms[k].root == den && se_compare(rf_atoms[k].p, rf_atoms[k].n, copy, n, &diff_sign) && !diff_sign)
			break;
	}
	if (k >= rf_nv) {
		base = rf_from_tokens(p, loc);		/* this might add atoms */
		if (rf_nv >= RF_ATOMS)
			rf_fail();
		k = rf_nv++;
		rf_atoms[k].p = copy;
		rf_atoms[k].n = n;
		rf_atoms[k].v = 0;
		rf_atoms[k].root = den;
		rf_atoms[k].reducible = rf_is_one(base.den);
		rf_atoms[k].radicand = base.num;
		rf_roots += rf_atoms[k].reducible;
	}
	return rf_frac_power(rf_from_poly(rf_atom(k)), num);
}

static rf_frac
rf_from_tokens (token_type *p, int n)
{
	rf_frac	f, g;
	int	i, k, start, level, op = 0, kind = 0;
	double	d, numerator, denominator;

	count_work(n);
	if (n == 1) {
		if (p[0].kind == CONSTANT)
			return rf_from_constant(p[0].token.constant);
		if (p[0].token.variable == IMAGINARY)
			rf_fail();
		return rf_from_atom(p, n);
	}
	level = min_level(p, n);
	for (i = 1; i < n; i += 2) {
		if (p[i].level != level)
			continue;
		k = p[i].token.operatr;
		k = (k == PLUS || k == MINUS) ? 1 : ((k == TIMES || k == DIVIDE) ? 2 : 3);
		if (kind && kind != k)
			rf_fail();	/* operators of a different precedence at the same level */
		kind = k;
	}
	if (kind == 1 || kind == 2) {
		f = rf_from_poly(rf_constant(0));
		for (i = 1, start = 0;; i += 2) {
			if (i < n && p[i].level != level)
				continue;
			g = rf_from_tokens(&p[start], i - start);
			if (start == 0)
				f = g;
			else if (op == PLUS || op == MINUS)
				f = rf_frac_add(f, g, (op == PLUS) ? 1 : -1);
			else if (op == TIMES)
				f = rf_frac_mul(f, g);
			else
				f = rf_frac_divide(f, g);
			if (i >= n)
				return f;
			op = p[i].token.operatr;
			start = i + 1;
		}
	}
	i = outer_operator(p, 0, n);
	if (i && p[i].token.operatr == POWER && ((i == n - 2 && p[n-1].kind == CONSTANT)	/* a number, or one divided by another */
	    || (i == n - 4 && p[n-3].kind == CONSTANT && p[n-2].token.operatr == DIVIDE && p[n-1].kind == CONSTANT))) {
		d = (i == n - 2) ? p[n-1].token.constant : p[n-3].token.constant / p[n-1].token.constant;
		if (d == floor(d) && fabs(d) <= RF_MAX_POWER)
			return rf_frac_power(rf_from_tokens(p, i), (int) d);
		if (f_to_fraction(d, &numerator, &denominator) && denominator >= 2.0 && denominator <= 12.0 && fabs(numerator) <= RF_MAX_POWER)
			return rf_from_root(p, i, (int) numerator, (int) denominator);
	}
	return rf_from_atom(p, n);
}

/*
 * Return the number of tokens that rf_put_poly() makes of a polynomial.
 */
static int
rf_size (rf_poly a)
{
	int	i, k, n = 1;

	for (i = 0; i < a.n; i++) {
		n += 2;
		for (k = 0; k < rf_nv; k++) {
			if (a.t[i].e[k])
				n += 1 + rf_atoms[k].n + ((a.t[i].e[k] > 1) ? 2 : 0);
		}
	}
	return n;
}

/*
 * Fail if a coefficient is too large for a double to have it exactly.
 */
static void
rf_check_exact (rf_poly a)
{
	int	i;

	for (i = 0; i < a.n; i++) {
		if (a.t[i].c >= RF_EXACT || a.t[i].c <= -RF_EXACT)
			rf_fail();
	}
}

/*
 * Append a polynomial as an expression.
 */
static void
rf_put_poly (token_type *equation, int *np, rf_poly a, int level)
{
	rf_int	c;
	int	i, k;

	rf_check_exact(a);
	if (a.n == 0)
		put_constant(equation, np, 0.0, level);
	for (i = 0; i < a.n; i++) {
		c = a.t[i].c;
		if (i > 0) {
			put_operator(equation, np, (c < 0) ? MINUS : PLUS, level);
			c = (c < 0) ? -c : c;
		}
		put_constant(equation, np, (double) c, level + 1);
		for (k = 0; k < rf_nv; k++) {
			if (a.t[i].e[k] == 0)
				continue;
			put_operator(equation, np, TIMES, level + 1);
			put_expression(equation, np, rf_atoms[k].p, rf_atoms[k].n, level + 3);
			if (a.t[i].e[k] > 1)
				put_operation(equation, np, POWER, (double) a.t[i].e[k], level + 2);
		}
	}
}

/*
 * Split a polynomial in atom "v" alone into linear factors q*v-p, one for each rational root p/q, and the rest.
 *
 * Return the number of factors, 0 if there are none.
 */
static int
rf_rational_roots (rf_poly f, int v, rf_poly *out, int max_out)
{
	rf_int	a[RF_MAX_DEGREE+1], b[RF_MAX_DEGREE+1], ps[200], qs[200], p, q, r;
	int	i, j, k, s, d = rf_degree(f, v), n_ps, n_qs, n = 0, tries = 0;

	for (i = 0; i <= d; i++)
		a[i] = 0;
	for (i = 0; i < f.n; i++)
		a[f.t[i].e[v]] = f.t[i].c;
	for (k = 0; k < 2; k++) {	/* the divisors of the constant and the highest coefficient */
		r = (k == 0) ? a[0] : a[d];
		r = (r < 0) ? -r : r;
		if (r == 0 || r > 1000000000000LL)
			return 0;
		for (i = 0, p = 1; p * p <= r; p++) {
			if (r % p)
				continue;
			if (i + 2 > ARR_CNT(ps))
				return 0;
			(k ? qs : ps)[i++] = p;
			if (p * p != r)
				(k ? qs : ps)[i++] = r / p;
		}
		if (k)
			n_qs = i;
		else
			n_ps = i;
	}
	for (i = 0; i < n_ps && d > 1; i++) {
		for (j = 0; j < n_qs && d > 1; j++) {
			if (rf_igcd(ps[i], qs[j]) != 1)
				continue;
			for (s = -1; s <= 1 && d > 1; s += 2) {
				p = s * ps[i];
				q = qs[j];
				if (++tries > 20000)
					goto done;
/* divide by q*v-p: b[d-1] = a[d]/q, b[k-1] = (a[k]+p*b[k])/q, and -p*b[0] has to be a[0] */
				if (a[d] % q)
					continue;
				b[d-1] = a[d] / q;
				for (k = d - 1; k >= 1; k--) {
					r = rf_iadd(a[k], rf_imul(p, b[k]));
					if (r % q)
						break;
					b[k-1] = r / q;
				}
				if (k >= 1 || rf_imul(-p, b[0]) != a[0])
					continue;
				if (n + 2 > max_out)
					goto done;
				out[n] = rf_add(rf_scale(rf_atom(v), q), rf_constant(p), -1);
				n++;
				d--;
				for (k = 0; k <= d; k++)
					a[k] = b[k];
			}
		}
	}
done:
	if (n == 0)
		return 0;
	out[n] = rf_constant(0);
	for (k = 0; k <= d; k++) {
		if (a[k])
			out[n] = rf_add(out[n], rf_scale(rf_shift(rf_constant(1), v, k), a[k]), 1);
	}
	return n + 1;
}

/*
 * Split a polynomial that is primitive in v into factors without repeated ones, by Yun's algorithm.
 */
static int
rf_square_free (rf_poly f, int v, rf_poly *out, int max_out)
{
	rf_poly	g, c, d, a;
	int	n = 0, i;

	g = rf_gcd(f, rf_derivative(f, v));
	if (rf_degree(g, v) <= 0) {
		out[0] = f;
		return 1;
	}
	c = rf_exact(f, g);
	d = rf_add(rf_exact(rf_derivative(f, v), g), rf_derivative(c, v), -1);
	for (i = 0; rf_degree(c, v) > 0; i++) {
		if (i > RF_MAX_DEGREE)
			rf_fail();
		a = rf_gcd(c, d);
		c = rf_exact(c, a);
		d = rf_add(rf_exact(d, a), rf_derivative(c, v), -1);
		if (rf_degree(a, v) > 0) {
			if (n >= max_out)
				rf_fail();
			out[n++] = a;
		}
	}
	return n;
}

typedef struct {		/* a cubic in v, as t^3+p*t+q with v = t-shift */
	rf_frac	p, q, shift;
	int	kinds;		/* 1 for Cardano's formula, 2 for the three roots with cosines, 3 for both, 4 for a cube root */
	int	numbers;	/* true if p and q are numbers */
} rf_cubic;

typedef struct {		/* a quartic in v, as t^4+p*t^2+q*t+r with v = t-shift */
	rf_frac		p, q, r, shift;
	rf_cubic	m;	/* the cubic m^3+p*m^2+(p^2/4-r)*m-q^2/8 that makes a square of it, its largest root is positive */
	int		k;	/* which root that is, see below; not used if q is 0 */
} rf_quartic;

typedef struct {		/* a factor to solve, or a root of a cubic or quartic */
	rf_poly		f;
	rf_cubic	*cubic;
	int		quartic;	/* true if it is a root of the quartic f, which has numbers as coefficients */
	int		k;	/* which root of a cubic: -1 Cardano's, 0 to 2 those with cosines, 3 the cube root, */
				/* and of a quartic: 0 to 3 */
	int		has_number;	/* true if the coefficients are numbers and the root is real: then it is "number", */
	double		number;		/* for the case that its formula has numbers that are too large */
} rf_item;

static rf_frac
rf_frac_constant (rf_int num, rf_int den)
{
	return rf_reduce(rf_constant(num), rf_constant(den));
}

static rf_frac
rf_frac_scale (rf_frac a, rf_int num, rf_int den)
{
	return rf_frac_mul(a, rf_frac_constant(num, den));
}

static int
rf_frac_value (rf_frac f, double *dp)
{
	if (!rf_is_constant(f.num) || !rf_is_constant(f.den))
		return false;
	*dp = (f.num.n ? (double) f.num.t[0].c : 0.0) / (double) f.den.t[0].c;
	return true;
}

/*
 * The coefficient of v^k of a polynomial, divided by "lead", which is that of the highest power.
 */
static rf_frac
rf_monic (rf_poly f, int v, int k, rf_frac lead)
{
	return rf_frac_divide(rf_from_poly(rf_coefficient(f, v, k)), lead);
}

/*
 * Return the sign of a polynomial if it is known, which is so if all that is in it is known to be positive,
 * see is_positive(), and all coefficients have the same sign: 1 or -1, and 0 for the polynomial 0. Otherwise 2.
 */
static int
rf_sign (rf_poly a)
{
	int	i, k;

	if (a.n == 0)
		return 0;
	for (i = 0; i < a.n; i++) {
		if ((a.t[i].c < 0) != (a.t[0].c < 0))
			return 2;
		for (k = 0; k < rf_nv; k++) {
			if (a.t[i].e[k] && !is_positive(rf_atoms[k].p, rf_atoms[k].n))
				return 2;
		}
	}
	return (a.t[0].c < 0) ? -1 : 1;
}

static int
rf_frac_sign (rf_frac f)
{
	int	num = rf_sign(f.num), den = rf_sign(f.den);

	return (num == 2 || den == 2) ? 2 : num * den;
}

/*
 * q^2/4+p^3/27 of a cubic, the sign of which tells how many real roots it has.
 */
static rf_frac
rf_discriminant (rf_cubic *cp)
{
	return rf_frac_add(rf_frac_scale(rf_frac_power(cp->q, 2), 1, 4), rf_frac_scale(rf_frac_power(cp->p, 3), 1, 27), 1);
}

/*
 * Return the sign of that if it is known, see rf_sign(), otherwise 2. The common factors of this fraction
 * do not matter. Finding them fails with several variables, and so can this, which only means that it is not known.
 */
static int
rf_discriminant_sign (rf_cubic *cp)
{
	jmp_buf		save_jmp;
	volatile int	sign = 2;
	int		no_gcd = rf_no_gcd;

	blt(save_jmp, rf_jmp, sizeof(rf_jmp));
	rf_no_gcd = true;
	if (setjmp(rf_jmp) == 0)
		sign = rf_frac_sign(rf_discriminant(cp));
	rf_no_gcd = no_gcd;
	blt(rf_jmp, save_jmp, sizeof(rf_jmp));
	return sign;
}

/*
 * The depressed form of a cubic, and which formula gives its real roots.
 * The sign of q^2/4+p^3/27 decides: one real root if it is positive, which it always is if p is, three if it is negative.
 * If that depends on other variables, it is both: the roots of the formula that doesn't apply are not real,
 * and the caller finds out which are at the points where it checks the roots. If the other formula never applies there,
 * its roots are missing.
 */
static void
rf_depress (rf_frac b, rf_frac c, rf_frac d, rf_cubic *cp)	/* t^3 + b*t^2 + c*t + d */
{
	double	p, q;
	int	sign;

	cp->shift = rf_frac_scale(b, 1, 3);
	cp->p = rf_frac_add(c, rf_frac_scale(rf_frac_mul(b, b), 1, 3), -1);
	cp->q = rf_frac_add(rf_frac_add(rf_frac_scale(rf_frac_power(b, 3), 2, 27), rf_frac_scale(rf_frac_mul(b, c), 1, 3), -1), d, 1);
	cp->numbers = (rf_frac_value(cp->p, &p) && rf_frac_value(cp->q, &q));
	sign = rf_frac_sign(cp->p);
	if (sign == 0) {
		cp->kinds = 4;
	} else if (sign == 1) {
		cp->kinds = 1;
	} else if (cp->numbers) {
		cp->kinds = (q * q / 4.0 + p * p * p / 27.0 > 0.0) ? 1 : 2;
	} else {
		sign = rf_discriminant_sign(cp);
		cp->kinds = (sign == 2) ? 3 : (sign == 1) ? 1 : 2;
	}
}

static void
rf_put_frac (token_type *equation, int *np, rf_frac f, int level)
{
	if (rf_is_one(f.den)) {
		rf_put_poly(equation, np, f.num, level);
		return;
	}
	rf_put_poly(equation, np, f.num, level + 1);
	put_operator(equation, np, DIVIDE, level);
	rf_put_poly(equation, np, f.den, level + 1);
}

/*
 * Append root k of a cubic at "level":
 * Cardano's (-q/2+(q^2/4+p^3/27)^(1/2))^(1/3) + (-q/2-(q^2/4+p^3/27)^(1/2))^(1/3) - shift,
 * 2*(-p/3)^(1/2)*cos(acos(3*q/(2*p)*(-3/p)^(1/2))/3 - 2*pi*k/3) - shift, or (-q)^(1/3) - shift.
 */
static void
rf_put_cubic_root (token_type *equation, int *np, rf_cubic *cp, int k, int level)
{
	rf_frac	s, r;
	int	i;

	if (k < 0) {
		s = rf_frac_scale(cp->q, -1, 2);
		if (cp->numbers)
			r = rf_discriminant(cp);
		for (i = 0; i < 2; i++) {
			if (i)
				put_operator(equation, np, PLUS, level);
			rf_put_frac(equation, np, s, level + 3);
			put_operator(equation, np, i ? MINUS : PLUS, level + 2);
			if (cp->numbers) {
				rf_put_frac(equation, np, r, level + 4);
			} else {		/* as it is, the sum of these fractions can be too much to calculate */
				rf_put_frac(equation, np, cp->q, level + 7);
				put_operation(equation, np, POWER, 2.0, level + 6);
				put_operation(equation, np, DIVIDE, 4.0, level + 5);
				put_operator(equation, np, PLUS, level + 4);
				rf_put_frac(equation, np, cp->p, level + 7);
				put_operation(equation, np, POWER, 3.0, level + 6);
				put_operation(equation, np, DIVIDE, 27.0, level + 5);
			}
			put_operation(equation, np, POWER, 0.5, level + 3);
			put_operator(equation, np, POWER, level + 1);
			put_constant(equation, np, 1.0, level + 2);
			put_operation(equation, np, DIVIDE, 3.0, level + 2);
		}
	} else if (k < 3) {
		put_constant(equation, np, 2.0, level + 1);
		put_operator(equation, np, TIMES, level + 1);
		rf_put_frac(equation, np, rf_frac_scale(cp->p, -1, 3), level + 3);
		put_operation(equation, np, POWER, 0.5, level + 2);
		put_operator(equation, np, TIMES, level + 1);
		if (!cp->numbers) {
/* If p is not a number, simplifying takes the sign out of a (-p)^(1/2) that something is divided by, and nothing */
/* is real then. So this is -3*3^(1/2)/2*q/(p^2)^(3/4), which is the same for a negative p. For a positive one, */
/* where these are no roots, the root in front is not real. */
			put_constant(equation, np, -1.5, level + 6);
			put_operator(equation, np, TIMES, level + 6);
			put_constant(equation, np, 3.0, level + 7);
			put_operation(equation, np, POWER, 0.5, level + 7);
			put_operator(equation, np, TIMES, level + 6);
			rf_put_frac(equation, np, cp->q, level + 7);
			put_operator(equation, np, DIVIDE, level + 6);
			rf_put_frac(equation, np, rf_frac_mul(cp->p, cp->p), level + 8);
			put_operation(equation, np, POWER, 0.75, level + 7);
		} else {
			rf_put_frac(equation, np, rf_frac_divide(rf_frac_scale(cp->q, 3, 2), cp->p), level + 7);
			put_operator(equation, np, TIMES, level + 6);
			rf_put_frac(equation, np, rf_frac_divide(rf_frac_constant(-3, 1), cp->p), level + 8);
			put_operation(equation, np, POWER, 0.5, level + 7);
		}
		put_operation(equation, np, ARCCOSINE, 1.0, level + 5);
		put_operation(equation, np, DIVIDE, 3.0, level + 4);
		if (k > 0) {
			put_operator(equation, np, MINUS, level + 3);
			put_constant(equation, np, 2.0 * k / 3.0, level + 4);
			put_operator(equation, np, TIMES, level + 4);
			put_variable(equation, np, V_PI, level + 4);
		}
		put_operation(equation, np, COSINE, 1.0, level + 2);
	} else {
		rf_put_frac(equation, np, rf_frac_scale(cp->q, -1, 1), level + 2);
		put_operator(equation, np, POWER, level + 1);
		put_constant(equation, np, 1.0, level + 2);
		put_operation(equation, np, DIVIDE, 3.0, level + 2);
	}
	put_operator(equation, np, MINUS, level);
	rf_put_frac(equation, np, cp->shift, level + 1);
}

/*
 * The depressed form of the quartic f in v, and the root m of its cubic. With that, the quartic is
 * (t^2 + p/2 + m)^2 = (t*(2*m)^(1/2) - q/(2*(2*m)^(1/2)))^2, the formula of Ferrari.
 * This fails if the numbers get too large for it.
 */
static void
rf_depress_quartic (rf_poly f, int v, rf_quartic *qp)
{
	rf_frac	a = rf_from_poly(rf_coefficient(f, v, 4)), b, c, d, e, b2;

	b = rf_monic(f, v, 3, a);
	c = rf_monic(f, v, 2, a);
	d = rf_monic(f, v, 1, a);
	e = rf_monic(f, v, 0, a);
	b2 = rf_frac_mul(b, b);
	qp->shift = rf_frac_scale(b, 1, 4);
	qp->p = rf_frac_add(c, rf_frac_scale(b2, 3, 8), -1);
	qp->q = rf_frac_add(rf_frac_add(rf_frac_scale(rf_frac_mul(b2, b), 1, 8), rf_frac_scale(rf_frac_mul(b, c), 1, 2), -1), d, 1);
	qp->r = rf_frac_add(rf_frac_add(rf_frac_add(rf_frac_scale(rf_frac_mul(b2, b2), -3, 256), rf_frac_scale(rf_frac_mul(b2, c), 1, 16), 1),
	    rf_frac_scale(rf_frac_mul(b, d), 1, 4), -1), e, 1);
	if (qp->q.num.n == 0)
		return;			/* a quadratic in t^2, which needs no m */
	rf_depress(qp->p, rf_frac_add(rf_frac_scale(rf_frac_mul(qp->p, qp->p), 1, 4), qp->r, -1),
	    rf_frac_scale(rf_frac_mul(qp->q, qp->q), -1, 8), &qp->m);
	qp->k = (qp->m.kinds & 1) ? -1 : (qp->m.kinds & 2) ? 0 : 3;
}

/*
 * The real roots of a quartic with the numbers c[0] to c[4] as coefficients, by the same formula with numbers.
 * Root k is the one of rf_put_quartic_root().
 *
 * Return which of the four are real, as a bit for each. -1 if that is not known, as two roots are too close to each other.
 */
static int
rf_quartic_numbers (const double *c, double *roots)
{
	double	b = c[3] / c[4], c2 = c[2] / c[4], d = c[1] / c[4], e = c[0] / c[4];
	double	p, q, r, m, mc, md, mp, mq, t, size;
	int	k, real = 0;

	for (k = 0; k < 4; k++)
		roots[k] = 0.0;
	p = c2 - 3.0 * b * b / 8.0;
	q = b * b * b / 8.0 - b * c2 / 2.0 + d;
	r = -3.0 * b * b * b * b / 256.0 + b * b * c2 / 16.0 - b * d / 4.0 + e;
	if (fabs(q) <= 1e-12 * (fabs(b * b * b) + fabs(b * c2) + fabs(d))) {	/* a quadratic in t^2 */
		t = p * p - 4.0 * r;
		size = p * p + 4.0 * fabs(r);
		if (fabs(t) < 1e-9 * size)
			return -1;
		for (k = 0; k < 4; k++) {
			m = (k & 2) ? -p - sqrt(fabs(t)) : -p + sqrt(fabs(t));
			if (fabs(m) < 1e-9 * (fabs(p) + sqrt(fabs(t))))
				return -1;
			if (t > 0.0 && m > 0.0) {
				real |= 1 << k;
				roots[k] = ((k & 1) ? -1.0 : 1.0) * sqrt(m / 2.0) - b / 4.0;
			}
		}
		return real;
	}
	mc = p * p / 4.0 - r;			/* the cubic m^3 + p*m^2 + mc*m + md */
	md = -q * q / 8.0;
	mp = mc - p * p / 3.0;
	mq = 2.0 * p * p * p / 27.0 - p * mc / 3.0 + md;
	t = mq * mq / 4.0 + mp * mp * mp / 27.0;
	if (mp == 0.0)
		m = cbrt(-mq);
	else if (t > 0.0)
		m = cbrt(-mq / 2.0 + sqrt(t)) + cbrt(-mq / 2.0 - sqrt(t));
	else
		m = 2.0 * sqrt(-mp / 3.0) * cos(acos(3.0 * mq / (2.0 * mp) * sqrt(-3.0 / mp)) / 3.0);
	m -= p / 3.0;
	if (!(m > 0.0))
		return -1;
	for (k = 0; k < 4; k++) {
		t = (k & 1) ? 2.0 * q / sqrt(2.0 * m) : -2.0 * q / sqrt(2.0 * m);
		size = 2.0 * fabs(p) + 2.0 * m + fabs(t);
		t += -2.0 * p - 2.0 * m;
		if (fabs(t) < 1e-9 * size)
			return -1;
		if (t > 0.0) {
			real |= 1 << k;
			roots[k] = (((k & 1) ? -1.0 : 1.0) * sqrt(2.0 * m) + ((k & 2) ? -1.0 : 1.0) * sqrt(t)) / 2.0 - b / 4.0;
		}
	}
	return real;
}

/*
 * Append (2*m)^(1/2) at "level".
 */
static void
rf_put_quartic_m (token_type *equation, int *np, rf_quartic *qp, int level)
{
	put_constant(equation, np, 2.0, level + 1);
	put_operator(equation, np, TIMES, level + 1);
	rf_put_cubic_root(equation, np, &qp->m, qp->k, level + 2);
	put_operation(equation, np, POWER, 0.5, level);
}

/*
 * Append root k of a quartic at "level": with s for 1 or -1 it is
 * (s*(2*m)^(1/2) +/- (-2*p - 2*m - s*2*q/(2*m)^(1/2))^(1/2))/2 - shift.
 * If q is 0, it is s*((-p +/- (p^2 - 4*r)^(1/2))/2)^(1/2) - shift.
 */
static void
rf_put_quartic_root (token_type *equation, int *np, rf_quartic *qp, int k, int level)
{
	if (qp->q.num.n == 0) {
		put_constant(equation, np, (k & 1) ? -1.0 : 1.0, level + 1);
		put_operator(equation, np, TIMES, level + 1);
		put_constant(equation, np, -1.0, level + 6);
		put_operator(equation, np, TIMES, level + 6);
		rf_put_frac(equation, np, qp->p, level + 7);
		put_operator(equation, np, (k & 2) ? MINUS : PLUS, level + 5);
		rf_put_frac(equation, np, rf_frac_add(rf_frac_mul(qp->p, qp->p), rf_frac_scale(qp->r, 4, 1), -1), level + 7);
		put_operation(equation, np, POWER, 0.5, level + 6);
		put_operation(equation, np, DIVIDE, 2.0, level + 4);
		put_operation(equation, np, POWER, 0.5, level + 2);
		put_operator(equation, np, MINUS, level);
		rf_put_frac(equation, np, qp->shift, level + 1);
		return;
	}
	put_constant(equation, np, (k & 1) ? -1.0 : 1.0, level + 3);
	put_operator(equation, np, TIMES, level + 3);
	rf_put_quartic_m(equation, np, qp, level + 4);
	put_operator(equation, np, (k & 2) ? MINUS : PLUS, level + 2);
	put_constant(equation, np, -2.0, level + 5);
	put_operator(equation, np, TIMES, level + 5);
	rf_put_frac(equation, np, qp->p, level + 6);
	put_operator(equation, np, MINUS, level + 4);
	put_constant(equation, np, 2.0, level + 5);
	put_operator(equation, np, TIMES, level + 5);
	rf_put_cubic_root(equation, np, &qp->m, qp->k, level + 6);
	put_operator(equation, np, (k & 1) ? PLUS : MINUS, level + 4);
	put_constant(equation, np, 2.0, level + 5);
	put_operator(equation, np, TIMES, level + 5);
	rf_put_frac(equation, np, qp->q, level + 6);
	put_operator(equation, np, DIVIDE, level + 5);
	rf_put_quartic_m(equation, np, qp, level + 6);
	put_operation(equation, np, POWER, 0.5, level + 3);
	put_operation(equation, np, DIVIDE, 2.0, level + 1);
	put_operator(equation, np, MINUS, level);
	rf_put_frac(equation, np, qp->shift, level + 1);
}

/*
 * Root k of a cubic with numbers as coefficients, as a number, by the formulas of rf_put_cubic_root().
 */
static double
rf_cubic_number (rf_cubic *cp, int k)
{
	double	p, q, shift, t;

	if (!rf_frac_value(cp->p, &p) || !rf_frac_value(cp->q, &q) || !rf_frac_value(cp->shift, &shift))
		return 0.0;
	if (k < 0) {
		t = sqrt(q * q / 4.0 + p * p * p / 27.0);
		return cbrt(-q / 2.0 + t) + cbrt(-q / 2.0 - t) - shift;
	}
	if (k == 3)
		return cbrt(-q) - shift;
	t = 3.0 * q / (2.0 * p) * sqrt(-3.0 / p);
	t = (t > 1.0) ? 1.0 : (t < -1.0) ? -1.0 : t;
	return 2.0 * sqrt(-p / 3.0) * cos(acos(t) / 3.0 - 2.0 * acos(-1.0) * k / 3.0) - shift;
}

/*
 * Append the root of a cubic or quartic in v that an item is, at "level": as its formula, and if the numbers
 * get too large for that, as a number. A quartic without a real root gets a root of -1 then.
 * This fails if there is neither.
 */
static void
rf_put_root (token_type *equation, int *np, rf_item *ip, int v, int level)
{
	jmp_buf		save_jmp;
	rf_quartic	q;
	volatile int	ok = false;
	const int	n = *np;

	blt(save_jmp, rf_jmp, sizeof(rf_jmp));
	if (setjmp(rf_jmp) == 0) {
		if (ip->cubic) {
			rf_put_cubic_root(equation, np, ip->cubic, ip->k, level);
		} else {
			rf_depress_quartic(ip->f, v, &q);
			rf_put_quartic_root(equation, np, &q, ip->k, level);
		}
		ok = true;
	}
	blt(rf_jmp, save_jmp, sizeof(rf_jmp));
	if (ok)
		return;
	*np = n;
	if (ip->has_number) {
		put_constant(equation, np, ip->number, level - 1);
	} else if (ip->quartic) {
		put_constant(equation, np, -1.0, level);
		put_operation(equation, np, POWER, 0.5, level);
	} else {
		rf_fail();
	}
}

/*
 * Get the coefficients of a polynomial in v of a degree up to 4. Return false if they are not all numbers.
 */
static int
rf_numbers (rf_poly f, int v, double *c)
{
	int	k;

	for (k = rf_degree(f, v); k >= 0; k--) {
		if (!rf_frac_value(rf_from_poly(rf_coefficient(f, v, k)), &c[k]))
			return false;
	}
	return true;
}

/*
 * A root of a cubic or quartic with numbers as coefficients may come out of its formula as a number,
 * a few rounding errors away from the root. Improve it with Newton's method, so that it passes as a root.
 */
static void
rf_polish (rf_poly f, int v, double *xp)
{
	double	c[5], x = *xp, y, slope;
	int	i, k, d = rf_degree(f, v);

	if (!rf_numbers(f, v, c))
		return;
	for (i = 0; i < 3; i++) {
		for (k = d, y = slope = 0.0; k >= 0; k--) {
			slope = slope * x + y;
			y = y * x + c[k];
		}
		if (y == 0.0 || !isfinite(y / slope) || fabs(y / slope) > 1e-6 * fabs(x))
			break;
		x -= y / slope;
	}
	*xp = x;
}

static void
rf_add_item (rf_item *items, int *np, int max, const rf_item *item)
{
	if (*np >= max)
		rf_fail();
	items[(*np)++] = *item;
}

/*
 * Split the numerator of the expression in p[] into factors with variable "v", if it is a rational function of v:
 * v itself, if it is a root, and the factors without repeated ones. Of these, a polynomial with numbers as coefficients
 * is factored completely, or if they are too large for that, has a linear factor for each rational root split off.
 * Instead of a cubic or quartic factor, its roots are used, as v-root.
 * Each is stored in an equation space of its own, with 0 on the right side.
 * inexact[] is set to true for those that are roots of a cubic with other variables in its coefficients:
 * these lose digits where a root is close to another one, or much smaller than the coefficients.
 *
 * Return the number of factors, 0 if this is not possible or doesn't make the polynomial smaller.
 */
int
polynomial_factors (token_type *p, int n, long v, int *ens, char *inexact, int max_factors)
{
	rf_poly	f, sqf[RF_ATOMS], *out;
	rf_frac	r;
	rf_item	*items, item;
	rf_frac	lead;
	double	c[5], numbers[4];
	int	i, j, k, kv, d, degree, real, n_sqf, n_out = 0, n_items = 0, en;

	if (!rf_start() || setjmp(rf_jmp) != 0)
		return 0;
	r = rf_from_tokens(p, n);
	for (kv = 0; kv < rf_nv && rf_atoms[kv].v != v; kv++)
		;
	if (kv >= rf_nv)
		return 0;
	for (k = 0; k < rf_nv; k++) {
		if (k != kv && found_var(rf_atoms[k].p, rf_atoms[k].n, v))
			return 0;	/* v is in a function or root */
	}
	f = r.num;
	if ((d = rf_degree(f, kv)) < 1)
		return 0;
	out = (rf_poly *) rf_alloc(max_factors * sizeof(rf_poly));
	for (i = 0, k = d; i < f.n; i++)
		k = min(k, f.t[i].e[kv]);
	if (k > 0) {			/* v = 0 */
		out[n_out++] = rf_atom(kv);
		f = rf_shift(f, kv, -k);
	}
	f = rf_exact(f, rf_content(f, kv));
	if (rf_degree(f, kv) > 0) {
		n_sqf = rf_square_free(f, kv, sqf, ARR_CNT(sqf));
		for (i = 0; i < n_sqf; i++) {
			for (k = 0; k < rf_nv && (k == kv || rf_degree(sqf[i], k) <= 0); k++)
				;
			if (k >= rf_nv && n_out < max_factors) {	/* numbers only */
				j = rf_factor_univariate(sqf[i], kv, &out[n_out], max_factors - n_out);
				if (j == 0)
					j = rf_rational_roots(sqf[i], kv, &out[n_out], max_factors - n_out);
				if (j > 1) {
					n_out += j;
					continue;
				}
			}
			if (n_out >= max_factors)
				return 0;
			out[n_out++] = sqf[i];
		}
	}
	if (n_out == 0)
		return 0;
	items = (rf_item *) rf_alloc(max_factors * sizeof(rf_item));
	for (i = 0; i < n_out; i++) {
		memset(&item, 0, sizeof(item));
		item.f = out[i];
		degree = rf_degree(out[i], kv);
		if (degree == 4 && rf_numbers(out[i], kv, c)) {
			real = rf_quartic_numbers(c, numbers);
			item.quartic = true;
			for (item.k = 0; real >= 0 && item.k < 4; item.k++) {
				item.has_number = (real >> item.k) & 1;
				item.number = numbers[item.k];
				if (item.has_number || real == 0)	/* if none is real, all four: the caller sees that */
					rf_add_item(items, &n_items, max_factors, &item);
			}
			if (real >= 0)
				continue;
			item.quartic = item.has_number = false;
		}
		if (degree != 3) {
			if (n_out == 1 && degree == d)
				return 0;	/* no smaller polynomial */
			rf_add_item(items, &n_items, max_factors, &item);
			continue;
		}
		lead = rf_from_poly(rf_coefficient(out[i], kv, 3));
		item.cubic = (rf_cubic *) rf_alloc(sizeof(rf_cubic));
		rf_depress(rf_monic(out[i], kv, 2, lead), rf_monic(out[i], kv, 1, lead), rf_monic(out[i], kv, 0, lead), item.cubic);
		for (item.k = -1; item.k <= 3; item.k++) {
			if ((item.k < 0 && !(item.cubic->kinds & 1)) || (item.k >= 0 && item.k < 3 && !(item.cubic->kinds & 2))
			    || (item.k == 3 && item.cubic->kinds != 4))
				continue;
			item.has_number = item.cubic->numbers;
			item.number = rf_cubic_number(item.cubic, item.k);
			rf_add_item(items, &n_items, max_factors, &item);
		}
	}
	for (i = 0; i < n_items; i++) {
		ens[i] = en = next_espace();
		n_lhs[en] = n_rhs[en] = 0;
		if (items[i].cubic || items[i].quartic) {
			put_variable(lhs[en], &n_lhs[en], v, 1);
			put_operator(lhs[en], &n_lhs[en], MINUS, 1);
			rf_put_root(lhs[en], &n_lhs[en], &items[i], kv, 2);
		} else {
			rf_put_poly(lhs[en], &n_lhs[en], items[i].f, 1);
		}
		elim_loop(lhs[en], &n_lhs[en]);
		inexact[i] = (items[i].cubic && !items[i].cubic->numbers);
		if ((items[i].cubic || items[i].quartic) && n_lhs[en] == 3 && lhs[en][2].kind == CONSTANT) {
			if (lhs[en][1].token.operatr == PLUS) {		/* make it v minus the root */
				lhs[en][2].token.constant = -lhs[en][2].token.constant;
				lhs[en][1].token.operatr = MINUS;
			}
			rf_polish(items[i].f, kv, &lhs[en][2].token.constant);
		}
		put_constant(rhs[en], &n_rhs[en], 0.0, 1);
	}
	return n_items;
}

/*
 * Return true if an expression is 0 for all values where it is real: as a rational function of its variables,
 * functions and roots, with the powers of roots reduced, its numerator is 0.
 */
int
is_rational_zero (token_type *p, int n)
{
	volatile int	gcd;
	int		i, level;

	if (n < 3)
		return false;
	level = min_level(p, n);
	for (i = 1; i < n && p[i].level != level; i += 2)
		;
	if (i >= n || (p[i].token.operatr != PLUS && p[i].token.operatr != MINUS))
		return false;		/* only a sum can be recognized this way */
	for (gcd = 0; gcd < 2; gcd++) {	/* first without, common divisors with several variables can have huge numbers in between */
		if (!rf_start())
			return false;
		rf_no_gcd = !gcd;
		rf_max_terms = 4000L + 40L * n;
		if (setjmp(rf_jmp) == 0)
			return rf_from_tokens(p, n).num.n == 0;
	}
	return false;
}

/*
 * Replace an expression with its normal form as a rational function, if that is shorter:
 * the numerator divided by the denominator, both multiplied out, without common factors, and with the powers of roots reduced.
 *
 * Return true if the expression was replaced.
 */
int
shorter_normal_form (token_type *equation, int *np)
{
	token_type	*save;
	rf_frac		r;
	int		n = 0, old_n = *np;

	if (old_n < 7 || !rf_start() || setjmp(rf_jmp) != 0)
		return false;
	rf_max_terms = 4L * old_n;	/* much longer in between means not shorter in the end */
	r = rf_from_tokens(equation, old_n);
	if (rf_size(r.num) + (rf_is_one(r.den) ? 0 : rf_size(r.den)) > old_n + 16)
		return false;
	rf_check_exact(r.num);		/* before the expression is overwritten */
	rf_check_exact(r.den);
	save = (token_type *) rf_alloc(old_n * sizeof(token_type));
	blt(save, equation, old_n * sizeof(token_type));
	if (rf_is_one(r.den)) {
		rf_put_poly(equation, &n, r.num, 1);
	} else {
		rf_put_poly(equation, &n, r.num, 2);
		put_operator(equation, &n, DIVIDE, 1);
		rf_put_poly(equation, &n, r.den, 2);
	}
	elim_loop(equation, &n);
	if (n >= old_n) {
		blt(equation, save, old_n * sizeof(token_type));
		return false;
	}
	*np = n;
	return true;
}
