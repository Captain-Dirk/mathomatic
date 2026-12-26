/*
 * Mathomatic symbolic solve routines.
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

#define	MAX_RAISE_POWER	20	/* Maximum number of times to increase power in solve function. */

#define	MAX_BRANCH_SIGNS	4	/* Maximum number of sign variables handled in remove_false_roots(). */
#define	MAX_BRANCH_VARS		MAX_VARS	/* Maximum number of variables handled in remove_false_roots(). */
#define	MAX_BRANCH_CONSTANTS	8	/* Maximum number of constants near which solutions are tried. */
#define	BRANCH_SAMPLES		4000	/* Maximum number of points at which each solution is tried. */
#define	BRANCH_FAILURES		100	/* Number of points at which a solution has to fail to be removed. */
#define	BRANCH_WORK		3000000	/* Maximum number of tokens to evaluate in remove_false_roots(). */

typedef struct {		/* a floating point number and a bound for its rounding error */
	double	value;
	double	error;
} approx_type;

typedef struct {		/* a variable and its numerical value */
	long		v;
	approx_type	d;
} var_value_type;

typedef struct {		/* source of reproducible random points at which solutions are tried */
	var_value_type	values[MAX_BRANCH_VARS+1];	/* the solve variable comes first, then the sign variables of the solution */
	int		n_values;
	char		exponent[MAX_BRANCH_VARS+1];	/* true if the variable is part of an exponent */
	int		n_fixed;	/* number of solve and sign variables */
	int		given;		/* index in values[] of the variable the equation is solved for, or 0 */
	token_type	*given_p;	/* the expression that variable is equal to */
	int		given_n;
	double		constants[MAX_BRANCH_CONSTANTS];	/* sizes of constants of the equation */
	int		n_constants;
	double		wanted;		/* the value of the solve variable, if this point was calculated from it, or NaN */
	int		positive;	/* true if all random values are positive */
	int		count;		/* number of points used so far */
	unsigned long	seed;
	double		work;		/* number of tokens evaluated so far */
} sampler_type;

/* return values of test_root(): */
enum {
	ROOT_FAILS = -1,	/* certainly not a solution */
	ROOT_UNKNOWN = 0,	/* can't be decided because of rounding errors */
	ROOT_HOLDS = 1,		/* solves the equation accurately */
	ROOT_LIKELY = 2,	/* solves the equation as far as can be told */
	ROOT_NOT_REAL = 3	/* the equation has no real value there */
};

static int is_zero(token_type *p, int n);
static int solve_recurse(token_type *wantp, int wantn, token_type *leftp, int *leftnp, token_type *rightp, int *rightnp);
static int increase(double d, long v);
static void solve_divisor(long v, int en);
static int poly_solve(long v);
static int g_of_f(int op, token_type *operandp, token_type *side1p, int *side1np, token_type *side2p, int *side2np);
static int flip(token_type *side1p, int *side1np, token_type *side2p, int *side2np);
static int solve_by_method(int method, long v, token_type *leftp, int *leftnp, token_type *rightp, int *rightnp);
static void free_solutions(int n);
static int start_samples(sampler_type *s, int en, int n_fixed);
static int next_sample(sampler_type *s);
static int test_root(int en, approx_type root, var_value_type *values, int n_values);

#define	SOLVE_METHODS	10	/* number of ways to solve an equation if the normal one fails */
#define	MAX_FACTORS	16	/* maximum number of factors of a polynomial */
#define	METHOD_WORK	2000000	/* effort limit of each in the library, those that work rarely need a tenth of that */

#define	ONLY_ZERO	3	/* return value of solve_recurse(), if 0 is the only possible solution, but not checked yet */

static int	repeat_count;
static int	prev_n1, prev_n2;
static long	solve_variable;		/* what solve_recurse() solves for, 0 if that is no variable */
static int	lost_factor;		/* true if increase() removed a factor with the solve variable from a product that is 0 */
static int	divisors[16];		/* equation spaces with the factors with the solve variable that increase() divided by, */
static int	n_divisors;		/* so that the roots where they are 0 can be tried */

static int	last_int_var = 0;

static int	other_solutions[16];	/* equation spaces with solutions found by solve_sub() besides its result */
static int	n_other_solutions;
static char	other_strict[16];	/* true for those that have to hold wherever they are real, see solve_divisor() */
static char	other_inexact[16];	/* true for those that lose digits for some values, see polynomial_factors() */
static int	solved_inexact;		/* the same for the result of solve_sub() */

#if	!LIBRARY
/*
 * Solve using equation spaces.	 Almost always displays a message.
 *
 * Return true if successful.  If successful, you should display the solve result.
 * You are allowed to simplify the result before display however,
 * preferably with "simplify quick".  Just plain "simplify" expands too much sometimes.
 */
int
solve_espace (
    int want,	/* equation number containing what to solve for */
    int have	/* equation number to solve */
)
{
	int	i;
	jmp_buf	save_save;
	int	rv = 0;		/* solve_sub() return value */

	if (want == have || !equation_space_is_equation(have)) {
#if	!HELP
		error(_("Solving requires an equation."));
#else
		error(_("Please enter an equation to solve, or a command like \"help\"."));
#endif
		printf(_("Solve failed for equation space #%d.\n"), have + 1);
		return false;
	}
	blt(save_save, jmp_save, sizeof(jmp_save));
	if ((i = setjmp(jmp_save)) != 0) {	/* trap errors */
		clean_up();
		if (i == 14) {
			error(_("Expression too large."));
		}
		rv = 0;
	} else {
		if (n_lhs[want]) {
			if (n_rhs[want]) {
				/* Something in the LHS and RHS of equation number "want". */
				error(_("Can only solve for a single variable or for 0, possibly raised to a power."));
				rv = 0;
			} else {
				/* Normal solve: */
				rv = solve_sub(lhs[want], n_lhs[want], lhs[have], &n_lhs[have], rhs[have], &n_rhs[have]);
			}
		} else {
			/* Solve variable was preceded by an equals sign, solve using reversed equation sides: */
			rv = solve_sub(rhs[want], n_rhs[want], rhs[have], &n_rhs[have], lhs[have], &n_lhs[have]);
		}
	}
	blt(jmp_save, save_save, sizeof(jmp_save));
	if (rv <= 0) {
		printf(_("Solve failed for equation space #%d.\n"), have + 1);
	} else {
		debug_string(0, _("Solve successful:"));
	}
	return(rv > 0);
}
#endif

/*
 * Main Mathomatic symbolic solve routine.
 *
 * This works by moving everything containing the variable to solve for
 * to the LHS (via transposition), then moving everything not containing the variable to the
 * RHS.	 Many tricks are used, and this routine works very well.
 *
 * Globals tlhs[] and trhs[] are used to hold the actual equation while manipulating.
 *
 * Returns a positive integer if successful, with the result placed in the passed LHS and RHS.
 * Returns 1 for normal success.
 * Returns 2 if successful and a solution was zero and removed.
 * Returns 0 on failure.  Might succeed at a numeric solve.
 * Returns -1 if solving for a variable and the equation is an identity.
 * Returns -2 if unsolvable in all realms.
 *
 * Unless successful, the passed equation is left unchanged,
 * so it can be solved for another variable.
 */
int
solve_sub (
    token_type *wantp,	/* expression to solve for */
    int wantn,		/* length of expression to solve for */
    token_type *leftp,	/* LHS of equation */
    int *leftnp,	/* pointer to length of LHS */
    token_type *rightp,	/* RHS of equation */
    int *rightnp	/* pointer to length of RHS */
)
{
	return solve_ways(wantp, wantn, leftp, leftnp, rightp, rightnp, SOLVE_METHODS);
}

/*
 * Return false if 0 for variable "v" certainly isn't a solution of the equation in p[], the left and then the right side.
 *
 * Global tlhs[] is wiped out.
 */
static int
zero_solves (token_type *p, int n_left, int n_right, long v)
{
	n_tlhs = 0;
	put_expression(tlhs, &n_tlhs, p, n_left, 2);
	put_operator(tlhs, &n_tlhs, MINUS, 1);
	put_expression(tlhs, &n_tlhs, &p[n_left], n_right, 2);
	subst_var_with_exp(tlhs, &n_tlhs, &zero_token, 1, v);
	approximate_roots = true;		/* the caller restores it */
	simp_loop(tlhs, &n_tlhs);
	return (n_tlhs > 1 || tlhs[0].kind != CONSTANT || fabs(tlhs[0].token.constant) <= epsilon);
}

/*
 * The same with a limited number of extra ways to solve, see solve_by_method().
 */
int
solve_ways (token_type *wantp, int wantn, token_type *leftp, int *leftnp, token_type *rightp, int *rightnp, int n_methods)
{
	const int	n_left = max(*leftnp, 0), n_right = max(*rightnp, 0), n_other = n_other_solutions;
	const int	old_symb = symb_flag, old_approximate = approximate_roots;
	const unsigned long	limit = work_limit;
	token_type	*saved;		/* copy of the equation */
	jmp_buf		save_save;
	volatile int	method;		/* 0 is the normal way, for the others see solve_by_method() */
	const int	old_divisors = n_divisors;
	const int	mark = inferred_mark();
	int		divided[ARR_CNT(divisors)];
	int		i, j, n;
	int		rv = 0;

	saved = (token_type *) malloc((n_left + n_right + 1) * sizeof(token_type));
	if (saved == NULL) {
		error(_("Out of memory (can't malloc(3))."));
		return false;
	}
	blt(saved, leftp, n_left * sizeof(token_type));
	blt(&saved[n_left], rightp, n_right * sizeof(token_type));
	blt(save_save, jmp_save, sizeof(jmp_save));
	for (method = 0; method <= n_methods; method++) {
#if	LIBRARY
		if (method && (limit == 0 || work_done + METHOD_WORK < limit))
			work_limit = work_done + METHOD_WORK;
#endif
		if ((i = setjmp(jmp_save)) == 0) {
			if (method)
				rv = solve_by_method(method, wantp->token.variable, leftp, leftnp, rightp, rightnp);
			else
				rv = solve_recurse(wantp, wantn, leftp, leftnp, rightp, rightnp);
			if (rv == ONLY_ZERO) {
				rv = true;
				if (!zero_solves(saved, n_left, n_right, wantp->token.variable)) {
					error(_("There are no possible values for the solve variable."));
					rv = -2;
				}
			}
		} else {
			forget_inferred(mark);	/* what an expression told is not known beyond it */
			if (method && (i != 13 || (work_limit != limit && work_done > work_limit)))
				rv = i = 0;	/* it was only a try */
		}
		work_limit = limit;
		partial_flag = true;		/* these might have been changed temporarily */
		symb_flag = old_symb;
		approximate_roots = old_approximate;
		if (i != 0 || rv <= 0) {
			blt(leftp, saved, n_left * sizeof(token_type));
			*leftnp = n_left;
			blt(rightp, &saved[n_left], n_right * sizeof(token_type));
			*rightnp = n_right;
			free_solutions(n_other);
		}
		if (i != 0 || rv != 0 || wantn != 1 || wantp->kind != VARIABLE)
			break;
	}
	blt(jmp_save, save_save, sizeof(jmp_save));
	free(saved);
	n = n_divisors - old_divisors;		/* those of the normal way, if it worked */
	blt(divided, &divisors[old_divisors], n * sizeof(divided[0]));
	n_divisors = old_divisors;
	for (j = 0; j < n; j++) {
		if (i == 0 && rv > 0 && method == 0)
			solve_divisor(wantp->token.variable, divided[j]);
		n_lhs[divided[j]] = n_rhs[divided[j]] = 0;
	}
	if (i != 0) {
		longjmp(jmp_save, i);
	}
	return rv;
}

/*
 * The solve routine proper, see solve_sub() above.
 * Might destroy the passed equation when not successful.
 */
static int
solve_recurse (
    token_type *wantp,	/* expression to solve for */
    int wantn,		/* length of expression to solve for */
    token_type *leftp,	/* LHS of equation */
    int *leftnp,	/* pointer to length of LHS */
    token_type *rightp,	/* RHS of equation */
    int *rightnp	/* pointer to length of RHS */
)
{
	int		i, j;
	int		found, found_count;
	int		worked;
	int		diff_sign;
	int		op, op_kind;
	token_type	*p1, *b1, *ep;
	long		v = 0;			/* variable to solve for */
	int		need_flip;
	int		uf_flag = false;	/* unfactor flag */
	int		qtries = 0;
	int		zflag;			/* true if RHS is currently zero */
	int		zsolve;			/* true if we are solving for zero */
	int		inc_count = 0;
	int		zero_solved = false;
	int		removed = false;	/* true if the solution 0 was removed */
	double		numerator, denominator;
	int		success = 1;

	repeat_count = 0;
	prev_n1 = 0;
	prev_n2 = 0;
	solve_variable = (wantn == 1 && wantp->kind == VARIABLE) ? wantp->token.variable : 0;
	if (solve_variable)
		lost_factor = false;
	if (*leftnp <= 0 || *rightnp <= 0) {
#if	!HELP
		error(_("Solving requires an equation."));
#else
		error(_("Please enter an equation to solve, or a command like \"help\"."));
#endif
		return false;
	}
	if (wantn != 1) {
		if (wantn == 3 && wantp[1].token.operatr == POWER
		    && wantp[2].kind == CONSTANT && wantp[2].token.constant > 0.0 && wantp[2].token.constant != 1.0) {
/*
 * Solving for 0^2 will isolate the square root and then square both sides of an equation;
 * and solving for variable^2 will isolate the square root of that variable
 * and then square both sides of the equation.	Works for any power and variable.
 */
			if (wantp[0].kind == VARIABLE) {
				v = wantp[0].token.variable;
			}
			if (solve_recurse(&zero_token, 1, rightp, rightnp, leftp, leftnp) <= 0)
				return false;
			n_tlhs = *leftnp;
			blt(tlhs, leftp, n_tlhs * sizeof(*leftp));
			n_trhs = *rightnp;
			blt(trhs, rightp, n_trhs * sizeof(*rightp));
			uf_simp(tlhs, &n_tlhs);
			if (increase(1 / wantp[2].token.constant, v) != true) {
				error(_("Unable to isolate root."));
				return false;
			}
			list_tdebug(2);
			mid_simp_side(tlhs, &n_tlhs);
			simp_loop(trhs, &n_trhs);
			uf_simp(trhs, &n_trhs);
			list_tdebug(1);

			blt(leftp, tlhs, n_tlhs * sizeof(*leftp));
			*leftnp = n_tlhs;
			blt(rightp, trhs, n_trhs * sizeof(*rightp));
			*rightnp = n_trhs;
			return true;
		}
		error(_("Can only solve for a single variable or for 0, possibly raised to a power."));
		return false;
	}
	/* copy the equation to temporary storage where it will be manipulated */
	n_tlhs = *leftnp;
	blt(tlhs, leftp, n_tlhs * sizeof(*leftp));
	n_trhs = *rightnp;
	blt(trhs, rightp, n_trhs * sizeof(*rightp));

	if (wantp->kind == VARIABLE) {
		v = wantp->token.variable;
		if (!found_var(trhs, n_trhs, v) && !found_var(tlhs, n_tlhs, v)) {
			/* variable v is 0 or not found */
			error(_("Solve variable not found."));
			return false;
		}
		zsolve = false;
	} else {
		v = 0;
		if (wantp->kind != CONSTANT || wantp->token.constant != 0.0) {
			error(_("Can only solve for a single variable or for 0, possibly raised to a power."));
			return false;
		}
		debug_string(1, _("Solving for zero..."));
		zsolve = true;
	}
	uf_power(tlhs, &n_tlhs);
	uf_power(trhs, &n_trhs);
simp_again:
	/* Make sure equation is a bit simplified. */
	list_tdebug(2);
	simps_side(tlhs, &n_tlhs, zsolve);
	if (uf_flag) {
		simp_loop(trhs, &n_trhs);
		uf_simp(trhs, &n_trhs);
		factorv(trhs, &n_trhs, v);
	} else {
		simps_side(trhs, &n_trhs, zsolve);
	}
	list_tdebug(1);
no_simp:
	/* First selectively move sub-expressions from the RHS to the LHS. */
	op = 0;
	ep = &trhs[n_trhs];
	if (zsolve) {
		for (b1 = p1 = trhs; p1 < ep; p1++) {
			if (p1->level == 1 && p1->kind == OPERATOR) {
				op = p1->token.operatr;
				b1 = p1 + 1;
				if (op == DIVIDE) {
					if (!g_of_f(op, b1, trhs, &n_trhs, tlhs, &n_tlhs))
						return false;
					goto simp_again;
				}
			}
		}
	} else {
		for (b1 = p1 = trhs; p1 < ep; p1++) {
			if (p1->kind == VARIABLE && v == p1->token.variable) {
				if (op == 0) {
					for (p1++;; p1++) {
						if (p1 >= ep) {
							op = PLUS;
							break;
						}
						if (p1->level == 1 && p1->kind == OPERATOR) {
							switch (p1->token.operatr) {
							case TIMES:
							case DIVIDE:
								op = TIMES;
								break;
							case PLUS:
							case MINUS:
								op = PLUS;
								break;
							default:
								op = p1->token.operatr;
								break;
							}
							break;
						}
					}
				}
				if (op == TIMES || op == DIVIDE || op == POWER || IS_FUNCTION(op)) {
					b1 = trhs;
					op = PLUS;
					for (p1 = b1; p1 < ep; p1++)
						p1->level++;
				}
				if (!g_of_f(op, b1, trhs, &n_trhs, tlhs, &n_tlhs))
					return false;
				goto simp_again;
			} else if (p1->level == 1 && p1->kind == OPERATOR) {
				op = p1->token.operatr;
				b1 = p1 + 1;
			}
		}
	}
	if (uf_flag) {
		simps_side(trhs, &n_trhs, zsolve);
	}
left_again:
	worked = true;
	uf_flag = false;
see_work:
	if (found_var(trhs, n_trhs, v)) {
		/* solve variable in RHS */
		debug_string(1, _("Solve variable moved back to RHS, quitting solve routine."));
		return false;
	}
	/* See if we have solved the equation. */
	if (se_compare(wantp, wantn, tlhs, n_tlhs, &diff_sign) && !diff_sign) {
		if (zsolve) {
			debug_string(1, "Simplifying the zero solve until there are no more divides:");
zero_simp:
			list_tdebug(2);
			uf_power(trhs, &n_trhs);
			do {
				do {
					simp_ssub(trhs, &n_trhs, 0L, 0.0, false, true, 4);
				} while (uf_power(trhs, &n_trhs));
			} while (super_factor(trhs, &n_trhs, 1));
			list_tdebug(1);
			ep = &trhs[n_trhs];
			op = 0;
			for (p1 = trhs + 1; p1 < ep; p1 += 2) {
				if (p1->level == 1) {
					op = p1->token.operatr;
					if (op == DIVIDE) {
						goto no_simp;
					}
					if (op != TIMES) {
						break;
					}
				}
			}
			switch (op) {
			case TIMES:
				for (p1 = trhs; p1 < ep;) {
					b1 = p1;
					for (;; p1++) {
						if (p1 >= ep || (p1->kind == OPERATOR && p1->level == 1)) {
							blt(b1 + 1, p1, (char *) ep - (char *) p1);
							n_trhs -= p1 - (b1 + 1);
							*b1 = one_token;
							goto zero_simp;
						}
						if (p1->kind != CONSTANT && p1->kind != OPERATOR
						    && (p1->kind != VARIABLE || (p1->token.variable & VAR_MASK) > SIGN)) {
							break;
						}
					}
					p1 = b1;
					for (p1++; p1 < ep && p1->level > 1; p1 += 2)
						;
#if	DEBUG
					if (p1 != ep && (p1->kind != OPERATOR || p1->token.operatr != TIMES)) {
						error_bug("Operator mix up in zero_simp.");
					}
#endif
					if ((p1 - 2) > b1) {
						p1 -= 2;
						if (p1->token.operatr == POWER && p1->level == 2
						    /* && ((p1 - 2) <= b1 || (p1 - 2)->token.operatr != POWER || (p1 - 2)->level != 3) */) {
							p1++;
							if (p1->level == 2 && p1->kind == CONSTANT && p1->token.constant > 0.0) {
								p1->token.constant = 1.0;
								goto zero_simp;
							}
							p1++;
						} else
							p1 += 2;
					}
					p1++;
				}
				break;
			case POWER:
/*				if ((p1 - 2) <= trhs || (p1 - 2)->token.operatr != POWER || (p1 - 2)->level != 2) { */
					p1++;
					if (p1->level == 1 && p1->kind == CONSTANT && p1->token.constant > 0.0) {
						n_trhs -= 2;
						goto zero_simp;
					}
/*				} */
				break;
			}
			debug_string(1, _("Solve for zero completed:"));
		} else {
			debug_string(1, _("Solve completed:"));
		}
		list_tdebug(1);
		blt(leftp, tlhs, n_tlhs * sizeof(*leftp));
		*leftnp = n_tlhs;
		blt(rightp, trhs, n_trhs * sizeof(*rightp));
		*rightnp = n_trhs;
		return success;
	}
	/* Move what we don't want in the LHS to the RHS. */
	found_count = 0;
	need_flip = 0;
	found = 0;
	op = 0;
	ep = &tlhs[n_tlhs];
	for (b1 = p1 = tlhs;; p1++) {
		if (p1 >= ep || (p1->level == 1 && p1->kind == OPERATOR)) {
			if (!found) {
				if ((p1 < ep || found_count || zsolve || n_tlhs > 1 || tlhs[0].kind != CONSTANT)
				    && (p1 - b1 != 1 || b1->kind != CONSTANT || b1->token.constant != 1.0
				    || p1 >= ep || p1->token.operatr != DIVIDE)) {
					if (op == 0) {
						for (;; p1++) {
							if (p1 >= ep) {
								op = PLUS;
								break;
							}
							if (p1->level == 1 && p1->kind == OPERATOR) {
								switch (p1->token.operatr) {
								case TIMES:
								case DIVIDE:
									op = TIMES;
									break;
								case PLUS:
								case MINUS:
									op = PLUS;
									break;
								default:
									op = p1->token.operatr;
									break;
								}
								break;
							}
						}
					}
					if (zsolve) {
						if (p1 < ep) {
							switch (op) {
							case PLUS:
							case MINUS:
							case DIVIDE:
								break;
							default:
								goto fin1;
							}
						} else {
							if (op != DIVIDE) {
								b1 = tlhs;
								op = PLUS;
								for (p1 = b1; p1 < ep; p1++)
									p1->level++;
							}
						}
					}
					if (!g_of_f(op, b1, tlhs, &n_tlhs, trhs, &n_trhs))
						return false;
					list_tdebug(2);
					if (uf_flag) {
						simp_loop(tlhs, &n_tlhs);
					} else {
						simps_side(tlhs, &n_tlhs, zsolve);
					}
					simps_side(trhs, &n_trhs, zsolve);
					list_tdebug(1);
					goto see_work;
				}
			} else if (op == DIVIDE) {
				need_flip += found;
			}
			if (p1 >= ep) {
				if (found_count == 0) { /* if solve variable no longer in LHS */
					if (found_var(trhs, n_trhs, v)) {
						/* solve variable in RHS */
						debug_string(1, _("Solve variable moved back to RHS, quitting solve routine."));
						return false;
					}
					/* The following code determines if we have an identity: */
					calc_simp(tlhs, &n_tlhs);
					calc_simp(trhs, &n_trhs);
					if (se_compare(tlhs, n_tlhs, trhs, n_trhs, &diff_sign) && !diff_sign) {
						error(_("This equation is an identity."));
						debug_string(0, _("That is, the LHS is identical to the RHS."));
						return -1;
					}
					found = false;
					for (i = 0; i < n_tlhs; i += 2) {
						if (tlhs[i].kind == VARIABLE && tlhs[i].token.variable > IMAGINARY) {
							found = true;
							break;
						}
					}
					for (i = 0; i < n_trhs; i += 2) {
						if (trhs[i].kind == VARIABLE && trhs[i].token.variable > IMAGINARY) {
							found = true;
							break;
						}
					}
					if (lost_factor)
						return false;	/* it might be 0 */
					if (removed) {		/* the other factor is never 0, so this is the only solution */
						*leftnp = *rightnp = 0;
						put_variable(leftp, leftnp, v, 1);
						put_constant(rightp, rightnp, 0.0, 1);
						return ONLY_ZERO;
					}
					if (found) {
						error(_("This equation is independent of the solve variable."));
					} else {
						error(_("There are no possible values for the solve variable."));
					}
					return -2;
				}
				zflag = (n_trhs == 1 && trhs[0].kind == CONSTANT && trhs[0].token.constant == 0.0);
				if (zflag) {
					/* overwrite -0.0 */
					trhs[0].token.constant = 0.0;
				}
				if (need_flip >= found_count) {
					if (!flip(tlhs, &n_tlhs, trhs, &n_trhs))
						return false;
					list_tdebug(2);
					simps_side(tlhs, &n_tlhs, zsolve);
					simps_side(trhs, &n_trhs, zsolve);
					list_tdebug(1);
					goto left_again;
				}
				if (worked && !uf_flag) {
					worked = false;
					debug_string(1, _("Unfactoring..."));
					partial_flag = false;
					uf_simp(tlhs, &n_tlhs);
					partial_flag = true;
					factorv(tlhs, &n_tlhs, v);
					list_tdebug(1);
					uf_flag = true;
					goto see_work;
				}
				if (uf_flag) {
					simps_side(tlhs, &n_tlhs, zsolve);
					uf_flag = false;
					goto see_work;
				}
				op = 0;
				b1 = tlhs;
				for (i = 1; i < n_tlhs; i += 2) {
					if (tlhs[i].level == 1) {
						op_kind = tlhs[i].token.operatr;
						if (op_kind == TIMES || op_kind == DIVIDE) {
							if (op == 0) {
								op = TIMES;
							}
						} else {
							op = op_kind;
							break;
						}
						if (zflag) {
							if (op_kind == DIVIDE
							    || (tlhs[i+1].kind == VARIABLE && tlhs[i+1].token.variable == v
							    && (tlhs[i+1].level == 1
							    || (tlhs[i+1].level == 2 && tlhs[i+2].token.operatr == POWER
							    && tlhs[i+3].level == 2 && tlhs[i+3].kind == CONSTANT && tlhs[i+3].token.constant > 0.0)))) {
								op = op_kind;
								b1 = &tlhs[i+1];
								if (op_kind == DIVIDE)
									break;
							}
						} else {
							if (op_kind == DIVIDE) {
								for (j = i + 2; j < n_tlhs && tlhs[j].level > 1; j += 2) {
									if (tlhs[j].level == 2) {
										op_kind = tlhs[j].token.operatr;
										if (op_kind == PLUS || op_kind == MINUS) {
											op = DIVIDE;
											b1 = &tlhs[i+1];
										}
										break;
									}
								}
							}
						}
					}
				}
				if ((zflag && zero_solved && op == TIMES
				    && b1[0].kind == VARIABLE && b1[0].token.variable == v
				    && (b1[0].level == 1 || (b1[0].level == 2 && b1[1].token.operatr == POWER
				    && b1[2].level == 2 && b1[2].kind == CONSTANT && b1[2].token.constant > 0.0)))
				    || op == DIVIDE) {
					if (op == TIMES) {
						qtries = 0;	/* might be quadratic after removing solution */
						success = 2;
						removed = (v != V_SUBST);	/* no power is 0 */
						if (v != V_SUBST && v != V_SINE && v != V_COSINE) {
#if	!SILENT
							fprintf(gfp, _("Removing possible solution: \""));
							list_proc(b1, 1, false);
							fprintf(gfp, " = 0\".\n");
#else
							warning(_("Possible solution 0 for the solve variable was removed."));
#endif
						}
					} else {
						debug_string(1, _("Juggling..."));
						uf_flag = true;
					}
					if (!g_of_f(op, b1, tlhs, &n_tlhs, trhs, &n_trhs))
						return false;
					goto simp_again;
				}
				b1 = NULL;
				for (i = 1; i < n_tlhs; i += 2) {
					if (tlhs[i].token.operatr == POWER
					    && tlhs[i+1].level == tlhs[i].level
					    && tlhs[i+1].kind == CONSTANT
					    && fabs(tlhs[i+1].token.constant) < 1.0) {
						if (!f_to_fraction(tlhs[i+1].token.constant, &numerator, &denominator)
						    || fabs(numerator) != 1.0 || denominator < 2.0) {
							continue;
						}
						for (j = i - 1; j >= 0 && tlhs[j].level >= tlhs[i].level; j--) {
							if (tlhs[j].kind == VARIABLE && tlhs[j].token.variable == v) {
								if (b1) {
									if (fabs(b1->token.constant) < fabs(tlhs[i+1].token.constant)) {
										b1 = &tlhs[i+1];
									}
								} else {
									b1 = &tlhs[i+1];
								}
								break;
							}
						}
					}
				}
				if (b1 && zero_solved) {
					inc_count++;
					if (inc_count > MAX_RAISE_POWER)
						return false;
					zero_solved = false;
					qtries = 0;
					if (!increase(b1->token.constant, v)) {
						return false;
					}
					uf_flag = true;
					goto simp_again;
				}
				if (qtries) {
					return false;
				}
				*leftnp = n_tlhs;
				blt(leftp, tlhs, n_tlhs * sizeof(*leftp));
				*rightnp = n_trhs;
				blt(rightp, trhs, n_trhs * sizeof(*rightp));
				if (solve_recurse(&zero_token, 1, leftp, leftnp, rightp, rightnp) <= 0)
					return false;
				solve_variable = v;
				if (zero_solved) {
					qtries++;
				}
				zero_solved = true;
				if (poly_solve(v)) {
					goto left_again;
				} else {
					goto simp_again;
				}
			} else {
fin1:
				found = 0;
				op = p1->token.operatr;
				b1 = p1 + 1;
			}
		} else if (p1->kind == VARIABLE) {
			if (v == p1->token.variable) {
				found_count++;
				found++;
			}
		}
	}
}

/*
 * Isolate (solve for) the expression containing variable "v" raised to the power of "d",
 * then raise both sides of the equation to the power of 1/d.
 *
 * Return true if successful.
 */
static int
increase (double d, long v)
{
	int		flag, foundp, found2;
#if	LIBRARY
	int		i;
#endif
	int		len1, len2;
	int		op;
	token_type	*b1, *p1, *p2;
	token_type	*ep;

#if	!SILENT
	if (debug_level >= 0) {
		fprintf(gfp, _("Raising both equation sides to the power of %.*g and expanding...\n"), precision, 1.0 / d);
	}
#endif
	list_tdebug(2);
	partial_flag = false;
	ufactor(tlhs, &n_tlhs);
	partial_flag = true;
/*	symb_flag = symblify; */
	simp_ssub(tlhs, &n_tlhs, v, d, true, false, 2);
	simp_ssub(tlhs, &n_tlhs, 0L, 1.0, true, true, 2);
/*	symb_flag = false; */
	list_tdebug(1);

isolate:
	ep = &tlhs[n_tlhs];
	len2 = len1 = 0;
	foundp = false;
	for (p1 = tlhs + 1;; p1 += 2) {
		if (p1 >= ep) {
			return 2;	/* power not found */
		}
		if (p1->level == 1) {
			break;
		}
		if (p1->token.operatr == POWER
		    && (p1 + 1)->level == p1->level
		    && (p1 + 1)->kind == CONSTANT
		    && (p1 + 1)->token.constant == d) {
			flag = false;
			for (b1 = p1 - 1;; b1--) {
				if (b1->level < p1->level) {
					b1++;
					break;
				}
				if (b1->kind == VARIABLE && b1->token.variable == v) {
					flag = true;
				}
				if (b1 == tlhs)
					break;
			}
			if (flag || v == 0) {
				foundp = true;
				len1 = max(len1, p1 - b1);
			}
		}
	}
	found2 = false;
	for (p2 = p1 + 2;; p2 += 2) {
		if (p2 >= ep) {
			break;
		}
		if (p2->token.operatr == POWER
		    && (p2 + 1)->level == p2->level
		    && (p2 + 1)->kind == CONSTANT
		    && (p2 + 1)->token.constant == d) {
			flag = false;
			for (b1 = p2 - 1;; b1--) {
				if (b1->level < p2->level) {
					b1++;
					break;
				}
				if (b1->kind == VARIABLE && b1->token.variable == v) {
					flag = true;
				}
				if (b1 == tlhs)
					break;
			}
			if (flag || v == 0) {
				found2 = true;
				len2 = max(len2, p2 - b1);
			}
		}
	}
	if (foundp && found2) {
		if (len2 > len1)
			foundp = false;
	}
	b1 = p1 + 1;
	op = p1->token.operatr;
	if (op == POWER && b1->level == 1 && b1->kind == CONSTANT && b1->token.constant == d) {
		return(g_of_f(POWER, b1, tlhs, &n_tlhs, trhs, &n_trhs));
	}
	if (!foundp) {
		b1 = tlhs;
		if (p1 - b1 == 1 && p1->token.operatr == DIVIDE
		    && b1->kind == CONSTANT && b1->token.constant == 1.0) {
			if (!flip(tlhs, &n_tlhs, trhs, &n_trhs))
				return false;
			goto end;
		}
		switch (p1->token.operatr) {
		case TIMES:
		case DIVIDE:
			op = TIMES;
			break;
		case PLUS:
		case MINUS:
			op = PLUS;
			break;
		default:
			op = p1->token.operatr;
			break;
		}
	}
	if (op == TIMES && v && (b1 == tlhs || (b1 - 1)->token.operatr == TIMES)) {	/* both sides are divided by it */
		for (p2 = b1 + 1; p2 < ep && p2->level > 1; p2++)
			;
		if (found_var(b1, p2 - b1, v)) {
			lost_factor |= is_zero(trhs, n_trhs);
#if	LIBRARY
			if (n_divisors < ARR_CNT(divisors)) {
				i = divisors[n_divisors++] = next_espace();
				n_lhs[i] = n_rhs[i] = 0;
				put_expression(lhs[i], &n_lhs[i], b1, p2 - b1, 1);
				put_constant(rhs[i], &n_rhs[i], 0.0, 1);
			}
#endif
		}
	}
	if (!g_of_f(op, b1, tlhs, &n_tlhs, trhs, &n_trhs))
		return false;
end:
	list_tdebug(2);
	simp_loop(tlhs, &n_tlhs);
	simp_loop(trhs, &n_trhs);
	list_tdebug(1);
	goto isolate;
}

/* ---------------- solving by substitution ---------------- */

#define	SHORT_SIZE	200	/* maximum number of tokens in a part of an equation that is set aside */

typedef struct {
	token_type	p[2 * SHORT_SIZE + 20];		/* two parts can be combined */
	int		n;
} short_type;

static int
set_aside (short_type *sp, token_type *p, int n)
{
	if (n > SHORT_SIZE)
		return false;
	blt(sp->p, p, n * sizeof(token_type));
	sp->n = n;
	return true;
}

/*
 * Return true if the first expression is a multiple of the second, which is stored in "*ratiop".
 * Uses tlhs[], the expressions may not be there.
 */
static int
get_ratio (token_type *p1, int n1, token_type *p2, int n2, double *ratiop)
{
	n_tlhs = 0;
	put_expression(tlhs, &n_tlhs, p1, n1, 2);
	put_operator(tlhs, &n_tlhs, DIVIDE, 1);
	put_expression(tlhs, &n_tlhs, p2, n2, 2);
	mid_simp_side(tlhs, &n_tlhs);
	return get_constant(tlhs, n_tlhs, ratiop) && isfinite(*ratiop) && *ratiop != 0.0;
}

/*
 * Make integers without a common factor from all ratios, by dividing them by "*unitp".
 *
 * Return false if this is not possible with small ones.
 */
static int
make_integers (double *ratios, int n, double *unitp)
{
	double	numerator, denominator, common = 1.0, divisor = 0.0;
	int	i, negative = 0;

	for (i = 0; i < n; i++) {
		if (!f_to_fraction(ratios[i], &numerator, &denominator) || denominator > 1000.0)
			return false;
		common *= denominator / gcd(common, denominator);
		if (common > 1000.0)
			return false;
	}
	for (i = 0; i < n; i++) {
		ratios[i] = my_round(ratios[i] * common);
		if (fabs(ratios[i]) > 1000.0)
			return false;
		divisor = gcd(divisor, ratios[i]);
		negative += (ratios[i] < 0.0);
	}
	if (negative == n)
		divisor = -divisor;
	for (i = 0; i < n; i++)
		ratios[i] /= divisor;
	*unitp = divisor / common;
	return true;
}

/*
 * Expand an equation side, including divisions of sums.
 * If "powers" is true, also expand a^(b + c) to a^b*a^c.
 */
static void
expand_side (token_type *equation, int *np, int powers)
{
	partial_flag = false;
	uf_tsimp(equation, np);
	partial_flag = true;
	if (powers) {
		uf_allpower(equation, np);
		elim_loop(equation, np);
	}
}

/*
 * Make the left side the difference of both, expanded.
 */
static void
make_difference (token_type *leftp, int *leftnp, token_type *rightp, int rightn, int powers)
{
	int	i;

	for (i = 0; i < *leftnp; i++)
		leftp[i].level++;
	put_operator(leftp, leftnp, MINUS, 1);
	put_expression(leftp, leftnp, rightp, rightn, 2);
	expand_side(leftp, leftnp, powers);
}

/*
 * Append an expression at "level", with +1 or -1 for the sign variable "sign".
 */
static void
put_branch (token_type *equation, int *np, short_type *p, long sign, double d, int level)
{
	int	i = *np;

	put_expression(equation, np, p->p, p->n, level);
	for (; i < *np; i += 2) {
		if (equation[i].kind == VARIABLE && equation[i].token.variable == sign) {
			equation[i].kind = CONSTANT;
			equation[i].token.constant = d;
		}
	}
}

/*
 * The equation is kernel = right side, where the kernel is b^x. If the right side has two values y1 and y2 with y1*y2 = -1,
 * because of a sign variable, the equation comes from a hyperbolic sine: b^x-b^-x = y1+y2 for both of them.
 * Then make it x = asinh((y1+y2)/2)/ln(b), which is exact for large negative numbers, too, and always real.
 * With y1*y2 = -e^t, it is x = (asinh((y1+y2)/2/e^(t/2))+t/2)/ln(b).
 *
 * Return true if this was done.
 */
static int
use_asinh (short_type *kernel, token_type *leftp, int *leftnp, token_type *rightp, int *rightnp)
{
	short_type	right, t;
	token_type	*p;
	long		sign = 0;
	int		i, loc, en, n;

	if (*rightnp > SHORT_SIZE / 2 || !set_aside(&right, rightp, *rightnp))
		return false;
	for (i = 0; i < right.n; i += 2) {		/* the one of the quadratic formula is the last one */
		if (right.p[i].kind == VARIABLE && (right.p[i].token.variable & VAR_MASK) == SIGN)
			sign = max(sign, right.p[i].token.variable);
	}
	if (sign == 0)
		return false;
	en = next_espace();
	n_lhs[en] = 0;				/* nothing below needs another one */
	p = lhs[en];
	n = 0;
	put_constant(p, &n, -1.0, 1);
	put_operator(p, &n, TIMES, 1);
	put_branch(p, &n, &right, sign, 1.0, 2);
	put_operator(p, &n, TIMES, 1);
	put_branch(p, &n, &right, sign, -1.0, 2);
	expand_side(p, &n, true);
	partial_flag = false;			/* also multiply out what was in the root, like (y-b)^2 */
	uf_simp(p, &n);
	partial_flag = true;
	simpa_side(p, &n, true, false);
	t.n = 0;
	if (n == 1 && p[0].kind == CONSTANT && p[0].token.constant == 1.0) {
		put_constant(t.p, &t.n, 0.0, 1);
	} else if (n <= SHORT_SIZE && (i = exponent_of_e(p, 0, n, &loc)) != 0) {	/* e^t or 1/e^t */
		put_expression(t.p, &t.n, &p[loc], n - loc, 2);
		put_operation(t.p, &t.n, TIMES, i, 1);
	}
	if (t.n == 0)
		return false;
	*leftnp = 0;				/* the kernel is b, the power operator, and x */
	i = outer_operator(kernel->p, 0, kernel->n);
	put_expression(leftp, leftnp, &kernel->p[i+1], kernel->n - (i + 1), 1);
	*rightnp = 0;
	put_branch(rightp, rightnp, &right, sign, 1.0, 6);
	put_operator(rightp, rightnp, PLUS, 5);
	put_branch(rightp, rightnp, &right, sign, -1.0, 6);
	put_operation(rightp, rightnp, DIVIDE, 2.0, 4);
	put_operator(rightp, rightnp, DIVIDE, 4);
	put_variable(rightp, rightnp, V_E, 5);
	put_operator(rightp, rightnp, POWER, 5);
	put_expression(rightp, rightnp, t.p, t.n, 7);
	put_operation(rightp, rightnp, DIVIDE, 2.0, 6);
	put_operation(rightp, rightnp, ARCSINH, 1.0, 3);
	put_operator(rightp, rightnp, PLUS, 2);
	put_expression(rightp, rightnp, t.p, t.n, 4);
	put_operation(rightp, rightnp, DIVIDE, 2.0, 3);
	put_operator(rightp, rightnp, DIVIDE, 1);
	put_expression(rightp, rightnp, kernel->p, i, 3);
	put_operation(rightp, rightnp, LOGARITHM, 1.0, 2);
	return true;
}

/*
 * The same, but errors and too much effort only mean that it didn't work: the equation is solved already.
 */
static int
try_asinh (short_type *kernel, token_type *leftp, int *leftnp, token_type *rightp, int *rightnp)
{
	const unsigned long	limit = work_limit;
	jmp_buf			save_save;
	int			i, rv = false;

	blt(save_save, jmp_save, sizeof(jmp_save));
	if (limit == 0 || work_done + METHOD_WORK / 10 < limit)
		work_limit = work_done + METHOD_WORK / 10;
	if ((i = setjmp(jmp_save)) == 0)
		rv = use_asinh(kernel, leftp, leftnp, rightp, rightnp);
	i = (i == 13 && work_done <= work_limit);	/* aborted */
	work_limit = limit;
	partial_flag = true;
	blt(jmp_save, save_save, sizeof(jmp_save));
	if (i)
		longjmp(jmp_save, 13);
	return rv;
}

/*
 * If the solve variable is only in exponents, and these are multiples of each other,
 * replace all these powers with powers of V_SUBST. For example, e^(2*x) + e^-x becomes t^2 + t^-1.
 * What V_SUBST stands for is stored in "kernel".
 *
 * Return true if successful.
 */
static int
substitute_powers (long v, token_type *leftp, int *leftnp, token_type *rightp, int *rightnp, short_type *kernel)
{
	short_type	base, exponent;
	double		ratios[MAX_PARTS], d1, d2, unit;
	token_type	*p;
	int		side, i, k, start, end, count, diff_sign, n = 0, *np;

	for (side = 0; side < 2; side++) {
		p = side ? rightp : leftp;
		np = side ? rightnp : leftnp;
		expand_side(p, np, true);
		count = 0;
		for (i = 1; i < *np; i += 2) {
			if (p[i].token.operatr != POWER || !get_operands(p, *np, i, &start, &end)
			    || (k = found_var(&p[i+1], end - (i + 1), v)) == 0)
				continue;
			count += k;
			if (n >= MAX_PARTS)
				return false;
			if (n == 0) {
				if (!set_aside(&base, &p[start], i - start) || !set_aside(&exponent, &p[i+1], end - (i + 1)))
					return false;
				ratios[0] = 1.0;
			} else {
				if (!get_ratio(&p[i+1], end - (i + 1), exponent.p, exponent.n, &ratios[n]))
					return false;
				if (!se_compare(&p[start], i - start, base.p, base.n, &diff_sign) || diff_sign) {
/* powers of different numbers, like 2^x and 4^x: */
					if (!get_constant(&p[start], i - start, &d1) || !get_constant(base.p, base.n, &d2)
					    || !(d1 > 0.0) || !(d2 > 0.0) || d1 == 1.0 || d2 == 1.0)
						return false;
					ratios[n] *= log(d1) / log(d2);
				}
			}
			n++;
			i = end - 2;
		}
		if (count != found_var(p, *np, v))
			return false;
	}
	if (n < 2 || !make_integers(ratios, n, &unit))
		return false;
	n = 0;
	for (side = 0; side < 2; side++) {
		p = side ? rightp : leftp;
		np = side ? rightnp : leftnp;
		for (i = 1; i < *np; i += 2) {
			if (p[i].token.operatr != POWER || !get_operands(p, *np, i, &start, &end)
			    || !found_var(&p[i+1], end - (i + 1), v))
				continue;
			count = 0;
			put_variable(scratch, &count, V_SUBST, 1);
			put_operation(scratch, &count, POWER, ratios[n++], 1);
			replace_part(p, np, start, end, count);
			i = start + 1;
		}
	}
	f_to_fraction(unit, &d1, &d2);
	kernel->n = 0;
	put_expression(kernel->p, &kernel->n, base.p, base.n, 2);
	put_operator(kernel->p, &kernel->n, POWER, 1);
	put_expression(kernel->p, &kernel->n, exponent.p, exponent.n, 3);
	put_operation(kernel->p, &kernel->n, TIMES, d1, 2);
	put_operation(kernel->p, &kernel->n, DIVIDE, d2, 2);
	return true;
}

/*
 * Solve a*u^f(x) = b*w^g(x) by taking the logarithm of both sides: f(x)*ln(u) - g(x)*ln(w) = ln(b/a).
 *
 * Return true if the equation has this form, it is replaced then.
 */
static int
take_logarithms (long v, token_type *leftp, int *leftnp, token_type *rightp, int *rightnp)
{
	part_type	terms[MAX_PARTS], factors[MAX_PARTS], *fp;
	int		i, j, n, loc, inverse, found = false;

	make_difference(leftp, leftnp, rightp, *rightnp, true);
	if (split_parts(leftp, 0, *leftnp, PLUS, MINUS, terms) != 2)
		return false;
	n_tlhs = n_trhs = 0;
	put_constant(tlhs, &n_tlhs, 0.0, 1);
	put_constant(trhs, &n_trhs, (terms[1].op == PLUS) ? -1.0 : 1.0, 2);
	for (i = 0; i < 2; i++) {
		n = split_parts(leftp, terms[i].start, terms[i].end, TIMES, DIVIDE, factors);
		if (n == 0)
			return false;
		for (j = 0; j < n; j++) {
			fp = &factors[j];
			inverse = (i == 1) != (fp->op == DIVIDE);
			if (!found_var(&leftp[fp->start], fp->end - fp->start, v)) {
				put_operator(trhs, &n_trhs, inverse ? TIMES : DIVIDE, 2);
				put_expression(trhs, &n_trhs, &leftp[fp->start], fp->end - fp->start, 4);
				continue;
			}
			loc = outer_operator(leftp, fp->start, fp->end);
			if (loc == 0 || leftp[loc].token.operatr != POWER || found_var(&leftp[fp->start], loc - fp->start, v))
				return false;
			put_operator(tlhs, &n_tlhs, inverse ? MINUS : PLUS, 1);
			put_expression(tlhs, &n_tlhs, &leftp[loc+1], fp->end - (loc + 1), 4);
			put_operator(tlhs, &n_tlhs, TIMES, 2);
			put_expression(tlhs, &n_tlhs, &leftp[fp->start], loc - fp->start, 4);
			put_operation(tlhs, &n_tlhs, LOGARITHM, 1.0, 3);
			found = true;
		}
	}
	if (!found)
		return false;
	put_operation(trhs, &n_trhs, LOGARITHM, 1.0, 1);
	blt(leftp, tlhs, n_tlhs * sizeof(token_type));
	*leftnp = n_tlhs;
	blt(rightp, trhs, n_trhs * sizeof(token_type));
	*rightnp = n_trhs;
	return true;
}

/*
 * Return true if 0 < x^d is the same as 0 < x, which is not so for even powers like x^2 and x^(2/3).
 */
int
keeps_sign (double d)
{
	double	numerator, denominator;

	return !f_to_fraction(d, &numerator, &denominator) || fmod(numerator, 2.0) != 0.0;
}

/*
 * Split the logarithms with variable "v", or all of them if that is 0, so that the relation stays real for
 * the same values: a constant factor off, like ln(-2*a) into ln(2)+ln(-1*a), ln(1/a) into -ln(a), and ln(a^k)
 * into k*ln(a), unless k is an even power. Other factors stay together, because ln(a*b) is not ln(a)+ln(b)
 * if both are negative. For factors that are known to be positive, see is_positive(), this is no matter:
 * each gets a logarithm of its own, and so does its base if it is an even power.
 *
 * Return true if something was split.
 */
int
split_logarithms (long v, token_type *p, int *np)
{
	part_type	factors[MAX_PARTS];
	char		kinds[MAX_PARTS];	/* of the factors: 0 a number, 1 known to be positive, 2 any other */
	double		c;
	int		i, j, k, n, start, end, loc, others, positives, first, level, count = 0, modified = false;

	for (i = 1; i < *np; i += 2) {
		if (p[i].token.operatr != LOGARITHM || !get_operands(p, *np, i, &start, &end)
		    || (v && !found_var(&p[start], i - start, v)))
			continue;
		n = 0;
		put_constant(scratch, &n, 0.0, 1);
		k = split_parts(p, start, i, TIMES, DIVIDE, factors);
		if (k > 1) {
			for (j = others = positives = 0, first = -1, c = 1.0; j < k; j++) {
				kinds[j] = 0;
				if (factors[j].end == factors[j].start + 1 && p[factors[j].start].kind == CONSTANT) {
					c = (factors[j].op == DIVIDE) ? c / p[factors[j].start].token.constant : c * p[factors[j].start].token.constant;
				} else if (is_positive(&p[factors[j].start], factors[j].end - factors[j].start)) {
					kinds[j] = 1;
					positives += (factors[j].op == DIVIDE) ? 2 : 1;		/* 1/a is something to split */
				} else {
					kinds[j] = 2;
					others++;
					first = (first < 0) ? j : first;
				}
			}
			if (others == 0 && (c < 0.0 || (fabs(c) == 1.0 && positives < 2)))
				continue;	/* never real, or a single factor */
			if (fabs(c) == 1.0 && positives == 0 && (others > 1 || factors[first].op != DIVIDE))
				continue;	/* nothing to split, like ln(-1*a) or ln(a*b) */
			if (fabs(c) != 1.0) {
				put_operator(scratch, &n, PLUS, 1);
				put_constant(scratch, &n, fabs(c), 3);
				put_operation(scratch, &n, LOGARITHM, 1.0, 2);
			}
			for (j = 0; j < k; j++) {
				if (kinds[j] == 1) {
					put_operator(scratch, &n, (factors[j].op == DIVIDE) ? MINUS : PLUS, 1);
					put_expression(scratch, &n, &p[factors[j].start], factors[j].end - factors[j].start, 3);
					put_operation(scratch, &n, LOGARITHM, 1.0, 2);
				}
			}
			if (others) {
				put_operator(scratch, &n, (others == 1 && factors[first].op == DIVIDE) ? MINUS : PLUS, 1);
				level = 3;
				if (c < 0.0) {
					put_constant(scratch, &n, -1.0, 3);
					put_operator(scratch, &n, TIMES, 3);
					level = 4;
				}
				for (j = first; j < k; j++) {
					if (kinds[j] != 2)
						continue;
					if (others == 1) {
						put_expression(scratch, &n, &p[factors[j].start], factors[j].end - factors[j].start, level);
						break;
					}
					if (j == first && factors[j].op == DIVIDE)
						put_constant(scratch, &n, 1.0, level);
					if (j != first || factors[j].op == DIVIDE)
						put_operator(scratch, &n, factors[j].op, level);
					put_expression(scratch, &n, &p[factors[j].start], factors[j].end - factors[j].start, level + 1);
				}
				put_operation(scratch, &n, LOGARITHM, 1.0, 2);
			}
			start = factors[0].start;
		} else {
			loc = outer_operator(p, start, i);
			if (loc == 0 || p[loc].token.operatr != POWER || found_var(&p[loc+1], i - (loc + 1), v))
				continue;
/* An even power can be that of a negative number. Any other one cannot if the relation is to be real, and v is in */
/* a relation that is. Without v nothing is known about that: then a variable in the exponent may be an even number. */
			if (!is_positive(&p[start], loc - start)
			    && ((i == loc + 2 && p[loc+1].kind == CONSTANT) ? !keeps_sign(p[loc+1].token.constant) : (v == 0)))
				continue;
			put_operator(scratch, &n, PLUS, 1);
			put_expression(scratch, &n, &p[loc+1], i - (loc + 1), 3);
			put_operator(scratch, &n, TIMES, 2);
			put_expression(scratch, &n, &p[start], loc - start, 4);
			put_operation(scratch, &n, LOGARITHM, 1.0, 3);
		}
		replace_part(p, np, start, i + 2, n);
		modified = true;
		if (++count > 100)
			break;
		i = -1;			/* again from the start, the new logarithms might be split too */
	}
	return modified;
}

/*
 * Solve a*ln(f(x)) + b*ln(g(x)) = c, where b is a multiple of a, by raising e to the power of both sides:
 * f(x)*g(x)^(b/a) = e^(c/a).
 *
 * Return true if the equation has this form, it is replaced then.
 */
static int
combine_logarithms (long v, token_type *leftp, int *leftnp, token_type *rightp, int *rightnp)
{
	part_type	terms[MAX_PARTS], factors[MAX_PARTS], *fp;
	short_type	first, coefficient;
	double		ratios[MAX_PARTS], unit;
	int		logs[MAX_PARTS];		/* the location of the logarithm in each term, or 0 */
	int		i, j, n, n_factors, start, end, n_logs = 0;

	make_difference(leftp, leftnp, rightp, *rightnp, false);
	*rightnp = 0;			/* so that the equation is still right if this fails */
	put_constant(rightp, rightnp, 0.0, 1);
	n = split_parts(leftp, 0, *leftnp, PLUS, MINUS, terms);
	for (i = 0; i < n; i++) {
		logs[i] = 0;
		if (!found_var(&leftp[terms[i].start], terms[i].end - terms[i].start, v))
			continue;
		n_factors = split_parts(leftp, terms[i].start, terms[i].end, TIMES, DIVIDE, factors);
		n_tlhs = 0;
		put_constant(tlhs, &n_tlhs, 1.0, 1);
		for (j = 0; j < n_factors; j++) {
			fp = &factors[j];
			if (found_var(&leftp[fp->start], fp->end - fp->start, v)) {
				if (logs[i] || fp->op == DIVIDE)
					return false;
				logs[i] = outer_operator(leftp, fp->start, fp->end);
				if (logs[i] == 0 || (leftp[logs[i]].token.operatr != LOGARITHM && leftp[logs[i]].token.operatr != ARCSINH))
					return false;
			} else {
				put_operator(tlhs, &n_tlhs, fp->op, 1);
				put_expression(tlhs, &n_tlhs, &leftp[fp->start], fp->end - fp->start, 3);
			}
		}
		if (!logs[i] || !set_aside(&coefficient, tlhs, n_tlhs))
			return false;
		if (n_logs == 0)
			first = coefficient;
		if (!get_ratio(coefficient.p, coefficient.n, first.p, first.n, &ratios[n_logs]))
			return false;
		if (terms[i].op == MINUS)
			ratios[n_logs] = -ratios[n_logs];
		n_logs++;
	}
	if (n_logs < 2 || !make_integers(ratios, n_logs, &unit))
		return false;
	n_tlhs = n_trhs = 0;
	put_constant(tlhs, &n_tlhs, 1.0, 1);
	put_variable(trhs, &n_trhs, V_E, 1);
	put_operator(trhs, &n_trhs, POWER, 1);
	put_constant(trhs, &n_trhs, 0.0, 3);
	n_logs = 0;
	for (i = 0; i < n; i++) {
		if (logs[i]) {
			get_operands(leftp, *leftnp, logs[i], &start, &end);
			put_operator(tlhs, &n_tlhs, TIMES, 1);
			if (leftp[logs[i]].token.operatr == ARCSINH)
				put_with_root(tlhs, &n_tlhs, &leftp[start], logs[i] - start, PLUS, 3);
			else
				put_expression(tlhs, &n_tlhs, &leftp[start], logs[i] - start, 4);
			put_operation(tlhs, &n_tlhs, POWER, ratios[n_logs++], 2);
		} else {
			put_operator(trhs, &n_trhs, (terms[i].op == PLUS) ? MINUS : PLUS, 3);
			put_expression(trhs, &n_trhs, &leftp[terms[i].start], terms[i].end - terms[i].start, 5);
		}
	}
	put_operator(trhs, &n_trhs, DIVIDE, 2);
	put_expression(trhs, &n_trhs, first.p, first.n, 4);
	put_operation(trhs, &n_trhs, DIVIDE, unit, 2);
	blt(leftp, tlhs, n_tlhs * sizeof(token_type));
	*leftnp = n_tlhs;
	blt(rightp, trhs, n_trhs * sizeof(token_type));
	*rightnp = n_trhs;
	return true;
}

/*
 * Split an angle into the sum of the terms with variable "v", and the rest.
 *
 * Return false if it is too large.
 */
static int
split_angle (token_type *p, int n, long v, short_type *variable, short_type *rest)
{
	part_type	terms[MAX_PARTS];
	int		i, n_terms, *np;

	n_trhs = 0;
	put_expression(trhs, &n_trhs, p, n, 1);
	expand_side(trhs, &n_trhs, false);
	if (n_trhs > SHORT_SIZE / 2)
		return false;
	n_terms = split_parts(trhs, 0, n_trhs, PLUS, MINUS, terms);
	variable->n = rest->n = 0;
	put_constant(variable->p, &variable->n, 0.0, 1);
	put_constant(rest->p, &rest->n, 0.0, 1);
	for (i = 0; i < n_terms; i++) {
		p = &trhs[terms[i].start];
		n = terms[i].end - terms[i].start;
		np = found_var(p, n, v) ? &variable->n : &rest->n;
		put_operator(found_var(p, n, v) ? variable->p : rest->p, np, terms[i].op, 1);
		put_expression(found_var(p, n, v) ? variable->p : rest->p, np, p, n, 3);
	}
	return n_terms > 0;
}

/*
 * Append the sine or cosine of "k" times an angle, "k" is an integer,
 * as a polynomial of the sine and cosine of the angle itself.
 */
static void
put_multiple_angle (token_type *equation, int *np, int k, int op, int level)
{
	int	i;
	double	d = 1.0;	/* the binomial coefficient */

	if (k < 0) {
		k = -k;
		if (op == SINE)
			d = -1.0;
	}
	put_constant(equation, np, 0.0, level);
	for (i = 0; i <= k; i++) {
		if ((i & 1) == (op == SINE)) {
			put_operator(equation, np, (i & 2) ? MINUS : PLUS, level);
			put_constant(equation, np, d, level + 1);
			put_operator(equation, np, TIMES, level + 1);
			put_variable(equation, np, V_SINE, level + 2);
			put_operation(equation, np, POWER, i, level + 2);
			put_operator(equation, np, TIMES, level + 1);
			put_variable(equation, np, V_COSINE, level + 2);
			put_operation(equation, np, POWER, k - i, level + 2);
		}
		d = d * (k - i) / (i + 1);
	}
}

/*
 * Append the angles of all sines, cosines, and tangents with variable "v" to "ratios", as multiples of the first one.
 * If "split" is true, this is only for the terms with the variable, see split_angle().
 *
 * Return false if the variable is anywhere else, or if they are no multiples. "*no_multiplep" is set to true then.
 */
static int
get_angles (long v, token_type *p, int n, int split, short_type *first, double *ratios, int *n_ratiosp, int *no_multiplep)
{
	short_type	variable, rest;
	int		i, start, end, count = 0;

	for (i = n - 2; i > 0; i -= 2) {	/* a function comes after its operand */
		if (!IS_ANGLE(p[i].token.operatr) || !get_operands(p, n, i, &start, &end) || !found_var(&p[start], i - start, v))
			continue;
		count += found_var(&p[start], i - start, v);
		if (*n_ratiosp >= MAX_PARTS)
			return false;
		if (!(split ? split_angle(&p[start], i - start, v, &variable, &rest) : set_aside(&variable, &p[start], i - start)))
			return false;
		if (*n_ratiosp == 0)
			*first = variable;
		if (!get_ratio(variable.p, variable.n, first->p, first->n, &ratios[(*n_ratiosp)++])) {
			*no_multiplep = true;
			return false;
		}
		i = start + 1;
	}
	return count == found_var(p, n, v);
}

/*
 * Replace the same functions with V_SINE and V_COSINE of a single angle, "*ratiosp" is increased.
 */
static void
replace_angles (long v, token_type *p, int *np, int split, double **ratiosp)
{
	short_type	variable, rest;
	int		i, k, op, start, end, n;

	for (i = *np - 2; i > 0; i -= 2) {
		op = p[i].token.operatr;
		if (!IS_ANGLE(op) || !get_operands(p, *np, i, &start, &end) || !found_var(&p[start], i - start, v))
			continue;
		if (split)
			split_angle(&p[start], i - start, v, &variable, &rest);
		k = (int) *(*ratiosp)++;
		n = 0;
		put_constant(scratch, &n, 0.0, 1);
		for (; op; op = (op == TANGENT) ? COSINE : 0) {
/* sin(k*a+b) = sin(k*a)*cos(b)+cos(k*a)*sin(b), cos(k*a+b) = cos(k*a)*cos(b)-sin(k*a)*sin(b), tan(x) = sin(x)/cos(x): */
			put_operator(scratch, &n, (n > 1) ? DIVIDE : PLUS, (n > 1) ? 2 : 1);
			put_multiple_angle(scratch, &n, k, (op == COSINE) ? COSINE : SINE, 5);
			if (split) {
				put_operator(scratch, &n, TIMES, 4);
				put_expression(scratch, &n, rest.p, rest.n, 6);
				put_operation(scratch, &n, COSINE, 1.0, 5);
				put_operator(scratch, &n, (op == COSINE) ? MINUS : PLUS, 3);
				put_multiple_angle(scratch, &n, k, (op == COSINE) ? SINE : COSINE, 5);
				put_operator(scratch, &n, TIMES, 4);
				put_expression(scratch, &n, rest.p, rest.n, 6);
				put_operation(scratch, &n, SINE, 1.0, 5);
			}
		}
		replace_part(p, np, start, end, n);
		i = start + 1;
	}
}

/*
 * If the solve variable is only in sines, cosines, and tangents of angles that are multiples of each other,
 * except for a constant difference, replace all of these with V_SINE and V_COSINE of a single angle,
 * which is stored in "angle".
 *
 * Return true if successful.
 */
static int
substitute_angles (long v, token_type *leftp, int *leftnp, token_type *rightp, int *rightnp, short_type *angle)
{
	short_type	first;
	double		ratios[MAX_PARTS], *ratiop = ratios, numerator, denominator, unit;
	int		i, n, split, no_multiple;

/* Try multiples of the whole angles first, then only of the part with the variable: */
	for (split = false;; split = true) {
		n = 0;
		no_multiple = false;
		if (get_angles(v, leftp, *leftnp, split, &first, ratios, &n, &no_multiple)
		    && get_angles(v, rightp, *rightnp, split, &first, ratios, &n, &no_multiple))
			break;
		if (split || !no_multiple)
			return false;
	}
	if (n < 2 || !make_integers(ratios, n, &unit))
		return false;
	for (i = 0; i < n; i++) {
		if (fabs(ratios[i]) > 4.0)
			return false;
	}
	replace_angles(v, leftp, leftnp, split, &ratiop);
	replace_angles(v, rightp, rightnp, split, &ratiop);
	f_to_fraction(unit, &numerator, &denominator);
	angle->n = 0;
	put_expression(angle->p, &angle->n, first.p, first.n, 3);
	put_operation(angle->p, &angle->n, TIMES, numerator, 2);
	put_operation(angle->p, &angle->n, DIVIDE, denominator, 2);
	return true;
}

/*
 * Append 1+v^2 or 1-v^2.
 */
static void
put_one_and_square (token_type *equation, int *np, int op, long v, int level)
{
	put_constant(equation, np, 1.0, level);
	put_operator(equation, np, op, level);
	put_variable(equation, np, v, level + 1);
	put_operation(equation, np, POWER, 2.0, level + 1);
}

/*
 * Replace even powers of V_SINE or V_COSINE, which is in "from", with powers of (1-to^2), or (1+to^2) if "op" is PLUS.
 */
static void
replace_even_powers (token_type *equation, int *np, long from, int op, long to, double power)
{
	int	i, n;

	for (i = 0; i < *np; i += 2) {
		if (equation[i].kind != VARIABLE || equation[i].token.variable != from || i + 1 >= *np
		    || equation[i+1].token.operatr != POWER || equation[i+1].level != equation[i].level
		    || equation[i+2].level != equation[i].level || equation[i+2].kind != CONSTANT
		    || !always_positive(equation[i+2].token.constant))
			continue;
		equation[i+2].token.constant *= power / 2.0;
		n = 0;
		put_one_and_square(scratch, &n, op, to, 2);
		replace_part(equation, np, i, i + 1, n);
		i += n - 1;
	}
}

/*
 * Return true if the equation, of which the right side is zero, holds for these values of V_SINE and V_COSINE,
 * whatever the values of the other variables are.
 */
static int
holds_at_angle (token_type *leftp, int leftn, double sine, double cosine)
{
	sampler_type	s;
	approx_type	root;
	int		i, en, result, passed = 0;

	en = next_espace();
	blt(lhs[en], leftp, leftn * sizeof(token_type));
	n_lhs[en] = leftn;
	rhs[en][0] = zero_token;
	n_rhs[en] = 1;
	s.values[0].v = V_SINE;
	s.values[1].v = V_COSINE;
	s.n_values = 2;
	if (start_samples(&s, en, 2)) {
		root.value = sine;
		s.values[1].d.value = cosine;
		root.error = s.values[1].d.error = 0.0;
		for (i = 0; i < 40 && next_sample(&s); i++) {
			result = test_root(en, root, s.values, s.n_values);
			if (result == ROOT_FAILS) {
				passed = 0;
				break;
			}
			passed += (result == ROOT_HOLDS || result == ROOT_LIKELY);
		}
	}
	n_lhs[en] = 0;
	n_rhs[en] = 0;
	return passed >= 4;
}

/*
 * Replace V_SINE and V_COSINE with the sine and cosine of an angle.
 */
static void
put_angle (token_type *equation, int *np, short_type *angle)
{
	int	n = 0;

	put_expression(scratch, &n, angle->p, angle->n, 2);
	put_operation(scratch, &n, SINE, 1.0, 1);
	subst_var_with_exp(equation, np, scratch, n, V_SINE);
	scratch[n-2].token.operatr = COSINE;
	subst_var_with_exp(equation, np, scratch, n, V_COSINE);
}

/*
 * Forget all other solutions except the first "n".
 */
static void
free_solutions (int n)
{
	while (n_other_solutions > n) {
		n_other_solutions--;
		n_lhs[other_solutions[n_other_solutions]] = 0;
		n_rhs[other_solutions[n_other_solutions]] = 0;
	}
}

/*
 * Solve another equation for variable "v", of which the right side is zero, and store the solution.
 * If "angle" is not NULL, V_SINE and V_COSINE are the sine and cosine of it.
 *
 * For the return value see solve_sub().
 */
static int
add_solution (long v, token_type *p, int n, short_type *angle)
{
	token_type	want;
	int		en, rv, this_one = n_other_solutions, outer_inexact = solved_inexact;

	if (n_other_solutions >= ARR_CNT(other_solutions))
		return false;
	en = next_espace();
	other_strict[n_other_solutions] = other_inexact[n_other_solutions] = false;
	other_solutions[n_other_solutions++] = en;
	n_lhs[en] = n_rhs[en] = 0;
	put_expression(lhs[en], &n_lhs[en], p, n, 1);
	put_constant(rhs[en], &n_rhs[en], 0.0, 1);
	if (angle)
		put_angle(lhs[en], &n_lhs[en], angle);
	want.level = 1;
	want.kind = VARIABLE;
	want.token.variable = v;
	solved_inexact = false;
	rv = solve_sub(&want, 1, lhs[en], &n_lhs[en], rhs[en], &n_rhs[en]);
	other_inexact[this_one] = solved_inexact;
	solved_inexact = outer_inexact;
	if (rv <= 0) {
		free_solutions(n_other_solutions - 1);
	} else if (rv > 1) {		/* the solution 0 was removed */
		if (n_other_solutions >= ARR_CNT(other_solutions))
			return false;
		en = next_espace();
		other_strict[n_other_solutions] = other_inexact[n_other_solutions] = false;
		other_solutions[n_other_solutions++] = en;
		n_lhs[en] = n_rhs[en] = 0;
		put_variable(lhs[en], &n_lhs[en], v, 1);
		put_constant(rhs[en], &n_rhs[en], 0.0, 1);
	}
	return rv;
}

/*
 * Try the roots of a factor that both sides were divided by, which is in equation space "en", see increase().
 */
static void
solve_divisor (long v, int en)
{
	int	i, old_n = n_other_solutions;

	add_solution(v, lhs[en], n_lhs[en], NULL);
/* Where the factor is 0, the equation holds only if the other side is 0 too. For some values it always is, */
/* so a root that fits at a few points is not enough here: */
	for (i = old_n; i < n_other_solutions; i++)
		other_strict[i] = true;
}

/*
 * Return true if an expression is the constant 0.
 */
static int
is_zero (token_type *p, int n)
{
	return n == 1 && p[0].kind == CONSTANT && p[0].token.constant == 0.0;
}

/*
 * Get the factors with variable "v" that might make a product zero, without their constant exponents.
 * If "v" is V_SINE, the ones with V_COSINE are included.
 *
 * Return the number of factors.
 */
static int
zero_factors (token_type *p, int n, long v, part_type *factors)
{
	int	i, loc, start, end, n_factors = 0;

	n = split_parts(p, 0, n, TIMES, DIVIDE, factors);
	for (i = 0; i < n; i++) {
		start = factors[i].start;
		end = factors[i].end;
		loc = outer_operator(p, start, end);
		if (loc && p[loc].token.operatr == POWER) {
			if (loc == end - 2 && p[loc+1].kind == CONSTANT) {
				if (p[loc+1].token.constant <= 0.0)
					continue;
				end = loc;
			} else if (!found_var(&p[start], loc - start, v)) {
				continue;		/* e^x is never zero */
			}
		}
		if (factors[i].op == DIVIDE || !(found_var(&p[start], end - start, v)
		    || (v == V_SINE && found_var(&p[start], end - start, V_COSINE))))
			continue;
		factors[n_factors].start = start;
		factors[n_factors++].end = end;
	}
	return n_factors;
}

/*
 * Remove everything except one part of an expression.
 */
static void
keep_part (token_type *p, int *np, part_type *part)
{
	*np = part->end - part->start;
	blt(p, &p[part->start], *np * sizeof(token_type));
}

/*
 * If all terms of a sum have the factor "v", put it in front. The simplification doesn't always do that, for example because of 2^.5.
 */
static void
extract_factor (token_type *p, int *np, long v)
{
	part_type	terms[MAX_PARTS], factors[MAX_PARTS];
	int		locs[MAX_PARTS];
	int		i, j, k, n_terms;

	n_terms = split_parts(p, 0, *np, PLUS, MINUS, terms);
	if (n_terms < 2)
		return;
	for (i = 0; i < n_terms; i++) {
		locs[i] = -1;
		for (j = split_parts(p, terms[i].start, terms[i].end, TIMES, DIVIDE, factors) - 1; j >= 0; j--) {
			k = factors[j].start;
			if (factors[j].op == TIMES && p[k].kind == VARIABLE && p[k].token.variable == v
			    && (factors[j].end == k + 1 || (factors[j].end == k + 3 && p[k+1].token.operatr == POWER
			    && p[k+2].kind == CONSTANT && p[k+2].token.constant > 1.0)))
				locs[i] = k;
		}
		if (locs[i] < 0)
			return;
	}
	for (i = 0; i < n_terms; i++) {
		k = locs[i];
		if (k + 1 < terms[i].end && p[k+1].token.operatr == POWER && p[k+1].level == p[k].level) {
			p[k+2].token.constant -= 1.0;
		} else {
			p[k].kind = CONSTANT;
			p[k].token.constant = 1.0;
		}
	}
	for (i = 0; i < *np; i++)
		p[i].level++;
	put_operator(p, np, TIMES, 1);
	put_variable(p, np, v, 1);
	simp_loop(p, np);
}

/*
 * Simplify an expression that is equal to zero to the numerator of a single fraction, with its factors.
 */
static void
make_numerator (token_type *p, int *np)
{
	part_type	factors[MAX_PARTS];
	int		i;

	simple_frac_side(p, np);
	for (i = split_parts(p, 0, *np, TIMES, DIVIDE, factors) - 1; i >= 0; i--) {
		if (factors[i].op == DIVIDE)
			set_part(p, np, factors[i].start, factors[i].end, 1.0);
	}
	simpa_side(p, np, true, false);
	extract_factor(p, np, V_SINE);
	extract_factor(p, np, V_COSINE);
}

/*
 * Solve a product that is equal to zero. Each of its factors might be zero, the first ones are stored as other solutions.
 * "angle" is as in add_solution().
 *
 * For the return value see solve_sub(), 0 if it is no product, or a factor can't be solved.
 */
static int
solve_product (long v, token_type *leftp, int *leftnp, token_type *rightp, int *rightnp, short_type *angle)
{
	part_type	factors[MAX_PARTS];
	int		i, n, old_n = n_other_solutions;
#if	LIBRARY
	int		rv;
#endif

	n = zero_factors(leftp, *leftnp, angle ? V_SINE : v, factors);
	if (n < 2)
		return false;
	for (i = 0; i < n; i++) {
#if	LIBRARY
		rv = add_solution(v, &leftp[factors[i].start], factors[i].end - factors[i].start, angle);
		if (rv == 0 || rv == -1)
			return false;
#else
		add_solution(v, &leftp[factors[i].start], factors[i].end - factors[i].start, angle);
#endif
	}
	if (n_other_solutions <= old_n)
		return false;
	n = other_solutions[--n_other_solutions];
	solved_inexact = other_inexact[n_other_solutions];
	blt(leftp, lhs[n], n_lhs[n] * sizeof(token_type));
	*leftnp = n_lhs[n];
	blt(rightp, rhs[n], n_rhs[n] * sizeof(token_type));
	*rightnp = n_rhs[n];
	n_lhs[n] = n_rhs[n] = 0;
#if	!LIBRARY
	free_solutions(old_n);
	warning(_("The equation is a product, other solutions where another factor is zero were removed."));
#endif
	return true;
}

/*
 * If variable "v" is only raised to constant fractions in an expression, like in x+x^(1/3), replace it with V_SUBST^l,
 * where l is the least common denominator, so that it is a polynomial in V_SUBST, which stands for v^(1/l).
 *
 * Return l, 1 if there is nothing to replace, 0 if v is used in other ways too.
 */
static int
substitute_roots (long v, token_type *p, int *np)
{
	double	numerator, denominator;
	int	i, n, l = 1;

	if (found_var(p, *np, V_SUBST))
		return 0;
	for (i = 0; i < *np; i += 2) {
		if (p[i].kind != VARIABLE || p[i].token.variable != v)
			continue;
		if (i + 2 < *np && p[i+1].level == p[i].level && p[i+1].token.operatr == POWER) {
			if (p[i+2].level != p[i].level || p[i+2].kind != CONSTANT
			    || !f_to_fraction(p[i+2].token.constant, &numerator, &denominator) || denominator > 12.0)
				return 0;
			l = (int) (l * denominator / gcd((double) l, denominator));
		}
	}
	if (l == 1)
		return 1;
	for (i = *np - 1; i >= 0; i--) {
		if (p[i].kind != VARIABLE || p[i].token.variable != v)
			continue;
		if (i + 2 < *np && p[i+1].level == p[i].level && p[i+1].token.operatr == POWER) {
			p[i].token.variable = V_SUBST;
			p[i+2].token.constant = my_round(p[i+2].token.constant * l);
		} else {
			n = 0;
			put_variable(scratch, &n, V_SUBST, 1);
			put_operation(scratch, &n, POWER, (double) l, 1);
			replace_part(p, np, i, i + 1, n);
		}
	}
	return l;
}

/*
 * Split a polynomial equation into factors, see polynomial_factors(), and solve each like solve_product().
 * For the return value see solve_sub(), 0 if there are no factors.
 */
static int
solve_factors (long v, token_type *leftp, int *leftnp, token_type *rightp, int *rightnp)
{
	token_type	root[3];
	int		ens[MAX_FACTORS];
	char		inexact[MAX_FACTORS];
	int		i, k, n, l, en, failed = false, old_n = n_other_solutions;
#if	LIBRARY
	int		rv;
#endif

	en = next_espace();
	n_lhs[en] = n_rhs[en] = 0;
	put_expression(lhs[en], &n_lhs[en], leftp, *leftnp, 2);
	put_operator(lhs[en], &n_lhs[en], MINUS, 1);
	put_expression(lhs[en], &n_lhs[en], rightp, *rightnp, 2);
	l = substitute_roots(v, lhs[en], &n_lhs[en]);
	n = l ? polynomial_factors(lhs[en], n_lhs[en], (l > 1) ? V_SUBST : v, ens, inexact, ARR_CNT(ens)) : 0;
	n_lhs[en] = 0;
	if (n == 0)
		return false;
	if (l > 1) {			/* V_SUBST is v^(1/l) */
		root[0].level = root[1].level = root[2].level = 1;
		root[0].kind = VARIABLE;
		root[0].token.variable = v;
		root[1].kind = OPERATOR;
		root[1].token.operatr = POWER;
		root[2].kind = CONSTANT;
		root[2].token.constant = 1.0 / l;
		for (i = 0; i < n; i++)
			subst_var_with_exp(lhs[ens[i]], &n_lhs[ens[i]], root, 3, V_SUBST);
	}
	debug_string(1, _("Solving each factor of the polynomial."));
	for (i = 0; i < n; i++) {
		if (!failed) {
			k = n_other_solutions;
#if	LIBRARY
			rv = add_solution(v, lhs[ens[i]], n_lhs[ens[i]], NULL);
			failed = (rv == 0 || rv == -1);	/* all roots or none */
#else
			add_solution(v, lhs[ens[i]], n_lhs[ens[i]], NULL);
#endif
			for (; k < n_other_solutions; k++)
				other_inexact[k] |= inexact[i];
		}
		n_lhs[ens[i]] = n_rhs[ens[i]] = 0;
	}
	if (failed || n_other_solutions <= old_n) {
		free_solutions(old_n);
		return false;
	}
	n = other_solutions[--n_other_solutions];
	solved_inexact = other_inexact[n_other_solutions];
	blt(leftp, lhs[n], n_lhs[n] * sizeof(token_type));
	*leftnp = n_lhs[n];
	blt(rightp, rhs[n], n_rhs[n] * sizeof(token_type));
	*rightnp = n_rhs[n];
	n_lhs[n] = n_rhs[n] = 0;
#if	!LIBRARY
	free_solutions(old_n);
	warning(_("The equation is a polynomial, other solutions where another factor is zero were removed."));
#endif
	return true;
}

/*
 * Return true if there is V_SINE or V_COSINE in this part of an expression.
 */
static int
has_angle (token_type *p, int start, int end)
{
	return found_var(&p[start], end - start, V_SINE) || found_var(&p[start], end - start, V_COSINE);
}

/*
 * If all of V_SINE and V_COSINE are in one part of the equation, like in y = (a*sin(x)+b*cos(x))^2,
 * solve for the smallest such part, which becomes the left side then.
 *
 * Return false if that fails.
 */
static int
isolate_angle (token_type *leftp, int *leftnp, token_type *rightp, int *rightnp)
{
	token_type	*p = leftp, want;
	short_type	part;
	int		*np = leftnp;
	int		i, level, start = 0, end, part_start, part_end;

	if (!has_angle(leftp, 0, *leftnp)) {
		p = rightp;
		np = rightnp;
	} else if (has_angle(rightp, 0, *rightnp)) {
		return true;
	}
	for (end = *np; end > start + 1; start = part_start, end = part_end) {
		level = min_level(&p[start], end - start);
		part_start = start;
		for (i = start + 1; i < end && (p[i].level > level || !has_angle(p, part_start, i)); i += 2) {
			if (p[i].level == level)
				part_start = i + 1;
		}
		part_end = min(i, end);
		if (part_end < end && has_angle(p, part_end + 1, end))
			break;		/* they are in several parts here */
	}
	if (end - start == *np || end - start > ARR_CNT(part.p))
		return true;
	part.n = end - start;
	blt(part.p, &p[start], part.n * sizeof(token_type));
	want.level = 1;
	want.kind = VARIABLE;
	want.token.variable = V_SUBST;
	i = 0;
	put_variable(scratch, &i, V_SUBST, 1);
	replace_part(p, np, start, end, i);
	if (solve_recurse(&want, 1, leftp, leftnp, rightp, rightnp) <= 0)
		return false;
	*leftnp = 0;
	put_expression(leftp, leftnp, part.p, part.n, 1);
	return true;
}

/*
 * Return the number of factors V_SINE and V_COSINE of a term, or -1 if they are in something else than a product.
 */
static int
angle_degree (token_type *p, part_type *term)
{
	part_type	factors[MAX_PARTS];
	int		i, n, start, end, degree = 0;

	n = split_parts(p, term->start, term->end, TIMES, DIVIDE, factors);
	for (i = 0; i < n; i++) {
		start = factors[i].start;
		end = factors[i].end;
		if (!has_angle(p, start, end))
			continue;
		if (factors[i].op != DIVIDE && end == start + 1)
			degree++;
		else if (factors[i].op != DIVIDE && end == start + 3 && p[start+1].token.operatr == POWER
		    && p[start+2].kind == CONSTANT && p[start+2].token.constant > 0.0 && p[start+2].token.constant < 100.0
		    && fmod(p[start+2].token.constant, 1.0) == 0.0)
			degree += p[start+2].token.constant;
		else
			return -1;
	}
	return n > 0 ? degree : -1;
}

/*
 * Replace V_SINE with 2*t/(1+t^2) and V_COSINE with (1-t^2)/(1+t^2) in an expanded sum that is equal to zero,
 * where t is V_SUBST, the tangent of half the angle. The sum is multiplied by the denominator.
 *
 * Return false if that is not possible.
 */
static int
put_half_angle (token_type *p, int *np)
{
	part_type	terms[MAX_PARTS];
	int		degrees[MAX_PARTS];
	int		i, j, n, n_terms, max_degree = 0;

	n_terms = split_parts(p, 0, *np, PLUS, MINUS, terms);
	for (i = 0; i < n_terms; i++) {
		degrees[i] = angle_degree(p, &terms[i]);
		if (degrees[i] < 0)
			return false;
		max_degree = max(max_degree, degrees[i]);
	}
	for (i = n_terms - 1; i >= 0; i--) {
		if (degrees[i] == max_degree)
			continue;
		n = 0;
		put_expression(scratch, &n, &p[terms[i].start], terms[i].end - terms[i].start, 2);
		for (j = degrees[i]; j < max_degree; j++) {
			put_operator(scratch, &n, TIMES, 1);
			put_one_and_square(scratch, &n, PLUS, V_SUBST, 2);
		}
		replace_part(p, np, terms[i].start, terms[i].end, n);
	}
	n = 0;
	put_one_and_square(scratch, &n, MINUS, V_SUBST, 1);
	subst_var_with_exp(p, np, scratch, n, V_COSINE);
	n = 0;
	put_constant(scratch, &n, 2.0, 1);
	put_operator(scratch, &n, TIMES, 1);
	put_variable(scratch, &n, V_SUBST, 1);
	subst_var_with_exp(p, np, scratch, n, V_SINE);
	return n_terms > 0;
}

/*
 * Solve an equation with sines and cosines, see substitute_angles(), for a function of the angle.
 * There are four ways to get rid of all others:
 *	1: sin(a), with cos(a)^2 = 1-sin(a)^2
 *	2: cos(a), with sin(a)^2 = 1-cos(a)^2
 *	3: t = tan(a), with sin(a) = t*cos(a) and cos(a)^2 = 1/(1+t^2)
 *	4: t = tan(a/2), with sin(a) = 2*t/(1+t^2) and cos(a) = (1-t^2)/(1+t^2), this always works
 * With the first three, an odd power of the other function remains, unless that cancels out.
 * The tangent is infinite at one angle, so this might be another solution.
 * If successful, the left side is the function of the angle, and the right side does not contain it.
 *
 * Return true if successful.
 */
static int
solve_for_angle (int way, long v, token_type *leftp, int *leftnp, token_type *rightp, int *rightnp)
{
	static const int	functions[] = { 0, SINE, COSINE, TANGENT, TANGENT };
	part_type		factors[MAX_PARTS];
	short_type		angle;
	token_type		want;
	int			i, n, rv, more = 0;	/* a function that solves the equation if it is zero */

	if (!substitute_angles(v, leftp, leftnp, rightp, rightnp, &angle) || !isolate_angle(leftp, leftnp, rightp, rightnp))
		return false;
	make_difference(leftp, leftnp, rightp, *rightnp, true);
	*rightnp = 0;
	put_constant(rightp, rightnp, 0.0, 1);
	make_numerator(leftp, leftnp);
	n = zero_factors(leftp, *leftnp, V_SINE, factors);
	if (n != 1)
		return way == 1 && solve_product(v, leftp, leftnp, rightp, rightnp, &angle);
	keep_part(leftp, leftnp, factors);
	expand_side(leftp, leftnp, true);
	want.level = 1;
	want.kind = VARIABLE;
	want.token.variable = (way == 1) ? V_SINE : (way == 2) ? V_COSINE : V_SUBST;
	n = 0;
	switch (way) {
	case 1:
		replace_even_powers(leftp, leftnp, V_COSINE, MINUS, V_SINE, 1.0);
		break;
	case 2:
		replace_even_powers(leftp, leftnp, V_SINE, MINUS, V_COSINE, 1.0);
		break;
	case 3:
		if (holds_at_angle(leftp, *leftnp, 1.0, 0.0))
			more = COSINE;
		put_variable(scratch, &n, V_SUBST, 1);
		put_operator(scratch, &n, TIMES, 1);
		put_variable(scratch, &n, V_COSINE, 1);
		subst_var_with_exp(leftp, leftnp, scratch, n, V_SINE);
		expand_side(leftp, leftnp, true);	/* (t*cos(a))^2 as well */
		replace_even_powers(leftp, leftnp, V_COSINE, PLUS, V_SUBST, -1.0);
/* A common factor cos(a) isn't zero, except in the case above: */
		simpa_side(leftp, leftnp, true, false);
		for (i = zero_factors(leftp, *leftnp, V_COSINE, factors) - 1; i >= 0; i--) {
			if (factors[i].end == factors[i].start + 1)
				set_part(leftp, leftnp, factors[i].start, factors[i].end, 1.0);
		}
		break;
	default:
		if (holds_at_angle(leftp, *leftnp, 0.0, -1.0))
			more = SINE;
		if (!put_half_angle(leftp, leftnp))
			return false;
		break;
	}
	expand_side(leftp, leftnp, false);
/* It must not be divided by something with the other function, that might be zero: */
	if ((way != 1 && found_var(leftp, *leftnp, V_SINE)) || (way != 2 && found_var(leftp, *leftnp, V_COSINE))
	    || !found_var(leftp, *leftnp, want.token.variable))
		return false;
	rv = solve_recurse(&want, 1, leftp, leftnp, rightp, rightnp);
	if (rv <= 0)
		return false;
/* The substitution makes long terms, of which something like (y^2)^.5 may remain if these are simplified: */
	simpa_repeat_side(rightp, rightnp, false, false);
	*leftnp = 0;
	put_expression(leftp, leftnp, angle.p, angle.n, 3);
	put_operation(leftp, leftnp, DIVIDE, (way == 4) ? 2.0 : 1.0, 2);
	put_operation(leftp, leftnp, functions[way], 1.0, 1);
#if	LIBRARY
	if (rv > 1 && add_solution(v, leftp, *leftnp, NULL) <= 0)	/* the solution 0 was removed */
		return false;
	want.token.variable = (more == SINE) ? V_SINE : V_COSINE;
	if (more && add_solution(v, &want, 1, &angle) <= 0)
		return false;
#else
	if (rv > 1 || more)
		warning(_("Possible solutions where the sine or cosine is zero were removed."));
#endif
	return true;
}

/*
 * Append the factors of a term without variable "v" to a sum that is set aside.
 *
 * Return false if that gets too large.
 */
static int
add_coefficient (short_type *sum, token_type *p, part_type *term, part_type *factors, int n, long v)
{
	int	i;

	if (sum->n + (term->end - term->start) + 4 > ARR_CNT(sum->p))
		return false;
	put_operator(sum->p, &sum->n, term->op, 1);
	put_constant(sum->p, &sum->n, 1.0, 2);
	for (i = 0; i < n; i++) {
		if (found_var(&p[factors[i].start], factors[i].end - factors[i].start, v))
			continue;
		put_operator(sum->p, &sum->n, factors[i].op, 2);
		put_expression(sum->p, &sum->n, &p[factors[i].start], factors[i].end - factors[i].start, 3);
	}
	return true;
}

/*
 * If a factor is b^(c*x) with x for variable "v", set k to c*ln(b), so that it is e^(k*x): for 1/b^(c*x) it is negative.
 * If "self" is true, the factor has to be x^(c*x) instead, and k is c.
 *
 * Return false if it is something else, or too large.
 */
static int
get_exponent (token_type *p, part_type *factor, long v, int self, short_type *k)
{
	part_type	parts[MAX_PARTS];
	int		i, n, loc, found = false;

	loc = outer_operator(p, factor->start, factor->end);
	if (loc == 0 || p[loc].token.operatr != POWER || 2 * (factor->end - factor->start) + 8 > ARR_CNT(k->p))
		return false;
	if (self ? (loc != factor->start + 1 || p[factor->start].kind != VARIABLE || p[factor->start].token.variable != v)
	    : found_var(&p[factor->start], loc - factor->start, v))
		return false;
	k->n = 0;
	put_constant(k->p, &k->n, (factor->op == DIVIDE) ? -1.0 : 1.0, 2);
	n = split_parts(p, loc + 1, factor->end, TIMES, DIVIDE, parts);
	for (i = 0; i < n; i++) {
		if (!found_var(&p[parts[i].start], parts[i].end - parts[i].start, v)) {
			put_operator(k->p, &k->n, parts[i].op, 2);
			put_expression(k->p, &k->n, &p[parts[i].start], parts[i].end - parts[i].start, 3);
		} else if (found || parts[i].op == DIVIDE || parts[i].end != parts[i].start + 1) {
			return false;
		} else {
			found = true;
		}
	}
	if (!self && (p[factor->start].kind != VARIABLE || p[factor->start].token.variable != V_E || loc != factor->start + 1)) {
		put_operator(k->p, &k->n, TIMES, 2);
		put_expression(k->p, &k->n, &p[factor->start], loc - factor->start, 4);
		put_operation(k->p, &k->n, LOGARITHM, 1.0, 3);
	}
	return found;
}

/*
 * Make k*x*ln(x) - ln(b/a) of a*x^(k*x) - b, with x for variable "v", which is in only one of the terms.
 *
 * Return true if the expression has this form.
 */
static int
log_of_self_power (long v, token_type *p, int *np)
{
	part_type	terms[MAX_PARTS], factors[MAX_PARTS];
	short_type	k;
	int		i, j, n, n_terms, power = -1;

	n_terms = split_parts(p, 0, *np, PLUS, MINUS, terms);
	for (i = -1, j = 0; j < n_terms; j++) {
		if (found_var(&p[terms[j].start], terms[j].end - terms[j].start, v)) {
			if (i >= 0)
				return false;
			i = j;
		}
	}
	if (i < 0 || n_terms < 2)
		return false;
	n = split_parts(p, terms[i].start, terms[i].end, TIMES, DIVIDE, factors);
	for (j = 0; j < n; j++) {
		if (!found_var(&p[factors[j].start], factors[j].end - factors[j].start, v))
			continue;
		if (power >= 0 || !get_exponent(p, &factors[j], v, true, &k))
			return false;
		power = j;
	}
	if (power < 0)
		return false;
	n_tlhs = 0;
	put_expression(tlhs, &n_tlhs, k.p, k.n, 3);
	put_operator(tlhs, &n_tlhs, TIMES, 2);
	put_variable(tlhs, &n_tlhs, v, 2);
	put_operator(tlhs, &n_tlhs, TIMES, 2);
	put_variable(tlhs, &n_tlhs, v, 4);
	put_operation(tlhs, &n_tlhs, LOGARITHM, 1.0, 3);
	put_operator(tlhs, &n_tlhs, MINUS, 1);
	put_constant(tlhs, &n_tlhs, 0.0, 5);
	for (j = 0; j < n_terms; j++) {
		if (j != i) {
			put_operator(tlhs, &n_tlhs, (terms[j].op == terms[i].op) ? MINUS : PLUS, 5);
			put_expression(tlhs, &n_tlhs, &p[terms[j].start], terms[j].end - terms[j].start, 6);
		}
	}
	for (j = 0; j < n; j++) {
		if (j != power) {
			put_operator(tlhs, &n_tlhs, (factors[j].op == TIMES) ? DIVIDE : TIMES, 4);
			put_expression(tlhs, &n_tlhs, &p[factors[j].start], factors[j].end - factors[j].start, 5);
		}
	}
	put_operation(tlhs, &n_tlhs, LOGARITHM, 1.0, 2);
	blt(p, tlhs, n_tlhs * sizeof(token_type));
	*np = n_tlhs;
	return true;
}

/*
 * Append the solution of m*e^(k*x) + b*x + s = 0 to an expression, which is -s/b - w(m*k/b*e^(-k*s/b))/k,
 * or with "sign" 1 instead of -1 that of (b*x + s)*e^(k*x) + m = 0, which is -s/b + w(-m*k/b*e^(k*s/b))/k.
 * "op" is the branch of the Lambert W function, and "level" that of the expression.
 */
static void
put_lambert (token_type *p, int *np, int level, int op, double sign, short_type *m, short_type *b, short_type *s, short_type *k)
{
	put_constant(p, np, -1.0, level + 1);
	put_operator(p, np, TIMES, level + 1);
	put_expression(p, np, s->p, s->n, level + 2);
	put_operator(p, np, DIVIDE, level + 1);
	put_expression(p, np, b->p, b->n, level + 2);
	put_operator(p, np, PLUS, level);
	put_constant(p, np, sign, level + 1);
	put_operator(p, np, TIMES, level + 1);
	put_constant(p, np, -sign, level + 3);
	put_operator(p, np, TIMES, level + 3);
	put_expression(p, np, m->p, m->n, level + 4);
	put_operator(p, np, TIMES, level + 3);
	put_expression(p, np, k->p, k->n, level + 4);
	put_operator(p, np, DIVIDE, level + 3);
	put_expression(p, np, b->p, b->n, level + 4);
	put_operator(p, np, TIMES, level + 3);
	put_variable(p, np, V_E, level + 4);
	put_operator(p, np, POWER, level + 4);
	put_constant(p, np, sign, level + 5);
	put_operator(p, np, TIMES, level + 5);
	put_expression(p, np, k->p, k->n, level + 6);
	put_operator(p, np, TIMES, level + 5);
	put_expression(p, np, s->p, s->n, level + 6);
	put_operator(p, np, DIVIDE, level + 5);
	put_expression(p, np, b->p, b->n, level + 6);
	put_operation(p, np, op, 1.0, level + 2);
	put_operator(p, np, DIVIDE, level + 1);
	put_expression(p, np, k->p, k->n, level + 2);
}

/*
 * Solve what the Lambert W function is made for, with x for variable "v" and any a, b, c and k without it:
 * (a*x + b)*e^(k*x) = c, and a*e^(k*x) = b*x + c. If x is in logarithms, like in a*ln(x) = b*x + c
 * and x*ln(x) = c, it is solved for ln(x) in the same way, and x^x = c is x*ln(x) = ln(c).
 *
 * Return true if the equation has this form, it is solved then.
 */
static int
solve_lambert (long v, token_type *leftp, int *leftnp, token_type *rightp, int *rightnp)
{
	part_type	terms[MAX_PARTS], factors[MAX_PARTS];
	short_type	sums[4];	/* what the terms are multiplied by: those without x, with x, with e^(k*x), and with both */
	short_type	k, this_k, *m, *b, *s;
	long		x = v;
	double		ratio, sign;
	int		i, j, n, n_factors, linear, power, level;

	make_difference(leftp, leftnp, rightp, *rightnp, true);
	if (log_of_self_power(v, leftp, leftnp) | split_logarithms(v, leftp, leftnp))
		expand_side(leftp, leftnp, true);
	for (i = 1; i < *leftnp; i += 2) {
		if (leftp[i].token.operatr == LOGARITHM && leftp[i-1].kind == VARIABLE && leftp[i-1].token.variable == v
		    && (i == 1 || leftp[i-2].level < leftp[i].level)) {
			n = 0;
			put_variable(scratch, &n, V_LOG, 1);
			replace_part(leftp, leftnp, i - 1, i + 2, n);
			x = V_LOG;
		}
	}
	if (x == V_LOG) {			/* all other x are e^ln(x) */
		n = 0;
		put_variable(scratch, &n, V_E, 1);
		put_operator(scratch, &n, POWER, 1);
		put_variable(scratch, &n, V_LOG, 1);
		if (subst_var_with_exp(leftp, leftnp, scratch, n, v)) {
			simp_loop(leftp, leftnp);
			expand_side(leftp, leftnp, true);
		}
	}
	k.n = 0;
	for (i = 0; i < 4; i++) {
		sums[i].n = 0;
		put_constant(sums[i].p, &sums[i].n, 0.0, 1);
	}
	n = split_parts(leftp, 0, *leftnp, PLUS, MINUS, terms);
	if (n == 0)
		return false;
	for (i = 0; i < n; i++) {
		n_factors = split_parts(leftp, terms[i].start, terms[i].end, TIMES, DIVIDE, factors);
		if (n_factors == 0)
			return false;
		linear = power = 0;
		for (j = 0; j < n_factors; j++) {
			if (!found_var(&leftp[factors[j].start], factors[j].end - factors[j].start, x))
				continue;
			if (factors[j].end == factors[j].start + 1) {
				if (linear || factors[j].op == DIVIDE)
					return false;
				linear = 1;
			} else {
				if (power || !get_exponent(leftp, &factors[j], x, false, &this_k))
					return false;
				power = 1;
				if (k.n == 0)
					k = this_k;
				else if (!get_ratio(this_k.p, this_k.n, k.p, k.n, &ratio) || ratio != 1.0)
					return false;
			}
		}
		if (!add_coefficient(&sums[linear + 2 * power], leftp, &terms[i], factors, n_factors, x))
			return false;
	}
/* A sum without terms is the 0 it started with. */
	if (sums[3].n > 1 && sums[1].n == 1 && sums[0].n > 1) {		/* (b*x + s)*e^(k*x) + m = 0 */
		sign = 1.0;
		m = &sums[0];
		b = &sums[3];
		s = &sums[2];
	} else if (sums[2].n > 1 && sums[1].n > 1 && sums[3].n == 1) {	/* m*e^(k*x) + b*x + s = 0 */
		sign = -1.0;
		m = &sums[2];
		b = &sums[1];
		s = &sums[0];
	} else {
		return false;
	}
	level = (x == V_LOG) ? 2 : 1;
#if	LIBRARY
	n = 0;
	put_variable(scratch, &n, v, 2);
	put_operator(scratch, &n, MINUS, 1);
	if (x == V_LOG) {
		put_variable(scratch, &n, V_E, 2);
		put_operator(scratch, &n, POWER, 2);
	}
	put_lambert(scratch, &n, level + 1, LAMBERTWM1, sign, m, b, s, &k);
	add_solution(v, scratch, n, NULL);
#else
	warning(_("There may be another solution, with the lower branch of the Lambert W function."));
#endif
	*leftnp = 0;
	put_variable(leftp, leftnp, v, 1);
	*rightnp = 0;
	if (x == V_LOG) {
		put_variable(rightp, rightnp, V_E, 1);
		put_operator(rightp, rightnp, POWER, 1);
	}
	put_lambert(rightp, rightnp, level, LAMBERTW, sign, m, b, s, &k);
	return true;
}

/*
 * Try to solve an equation for variable "v" in one of the ways above, which transform it.
 * "method" is from 1 to SOLVE_METHODS. For the return value see solve_sub(), 0 if this way is not possible.
 */
static int
solve_by_method (int method, long v, token_type *leftp, int *leftnp, token_type *rightp, int *rightnp)
{
	part_type	factors[MAX_PARTS];
	short_type	kernel;
	token_type	want;
	int		i, j, rv;

	want.level = 1;
	want.kind = VARIABLE;
	want.token.variable = V_SUBST;
	switch (method) {
	case 9:
		return solve_factors(v, leftp, leftnp, rightp, rightnp);
	case 10:
		return solve_lambert(v, leftp, leftnp, rightp, rightnp);
	case 1:
/* There is no product in y = f(x), so don't waste time with it: */
		if ((!found_var(leftp, *leftnp, v) && !is_zero(leftp, *leftnp))
		    || (!found_var(rightp, *rightnp, v) && !is_zero(rightp, *rightnp)))
			return false;
		if (!is_zero(rightp, *rightnp) || zero_factors(leftp, *leftnp, v, factors) < 2) {
			for (i = 0; i < *leftnp; i++)
				leftp[i].level++;
			put_operator(leftp, leftnp, MINUS, 1);
			put_expression(leftp, leftnp, rightp, *rightnp, 2);
			simpa_side(leftp, leftnp, true, false);
			*rightnp = 0;
			put_constant(rightp, rightnp, 0.0, 1);
		}
		return solve_product(v, leftp, leftnp, rightp, rightnp, NULL);
	case 2:
		if (!substitute_powers(v, leftp, leftnp, rightp, rightnp, &kernel))
			return false;
		debug_string(1, _("Substituting the powers:"));
		rv = solve_recurse(&want, 1, leftp, leftnp, rightp, rightnp);
		if (rv <= 0)
			return rv;
		if (!try_asinh(&kernel, leftp, leftnp, rightp, rightnp)) {
			blt(leftp, kernel.p, kernel.n * sizeof(token_type));
			*leftnp = kernel.n;
		}
		break;
	case 3:
		if (!take_logarithms(v, leftp, leftnp, rightp, rightnp))
			return false;
		break;
	case 4:
		i = expand_asinh(leftp, leftnp);
		i |= expand_asinh(rightp, rightnp);
		j = split_logarithms(v, leftp, leftnp);
		j |= split_logarithms(v, rightp, rightnp);
		if (!i && !combine_logarithms(v, leftp, leftnp, rightp, rightnp) && !j)
			return false;
		break;
	default:
		if (!solve_for_angle(method - 4, v, leftp, leftnp, rightp, rightnp))
			return false;
		break;
	}
	want.token.variable = v;
	return solve_sub(&want, 1, leftp, leftnp, rightp, rightnp);
}

/*
 * Quadratic and biquadratic solve routine.
 * Solves any equation of the form "0 = ax^(2n)+bx^n+c" for "x^n",
 * where "x" is an expression containing the solve variable,
 * and "n" is a constant.  Uses the quadratic formula.
 *
 * The equation to solve is in tlhs and trhs, it must already be solved for zero.
 *
 * Return true if successful, with solved equation in tlhs and trhs.
 */
static int
poly_solve (
    long v	/* solve variable */
)
{
	int		i, j, k;
	token_type	*p1, *p2, *ep;
	token_type	*x1p = NULL, *x2p;
	token_type	*a1p = NULL, *a2p = NULL, *a2ep = NULL;
	token_type	*b1p, *b2p, *b2ep;
	token_type	*x1tp, *a1tp;
	token_type	x1_storage[100];
	int		op, op2, opx1, opx2;
	int		found, diff_sign;
	int		len, alen, blen, aloc, nx1;
	double		high_power = 0.0;

	debug_string(1, _("Checking if equation is a polynomial equation:"));
#if	DEBUG
	if (n_tlhs != 1 || tlhs[0].kind != CONSTANT || tlhs[0].token.constant != 0.0) {
		error_bug("poly_solve() called without a zero-solved equation!");
	}
#endif
	uf_simp(trhs, &n_trhs);
	while (factor_plus(trhs, &n_trhs, v, 0.0)) {
		simp_loop(trhs, &n_trhs);
	}
	list_tdebug(1);

	found = false;
	op = 0;
	ep = &trhs[n_trhs];
	for (x1tp = p1 = trhs;; p1++) {
		if (p1 >= ep || (p1->level == 1 && p1->kind == OPERATOR)) {
			if (p1 < ep) {
				switch (p1->token.operatr) {
				case PLUS:
				case MINUS:
					break;
				default:
					return false;
				}
			}
			if (op == TIMES || op == DIVIDE) {
				found = false;
				op2 = 0;
				for (a1tp = p2 = x1tp;; p2++) {
					if (p2 >= p1)
						break;
					if (p2->level == 2) {
						if (p2->kind == OPERATOR) {
							x1tp = p2 + 1;
							op2 = p2->token.operatr;
							found = false;
						}
					} else {
						if (p2->kind == OPERATOR) {
							if (p2->level == 3 && p2->token.operatr == POWER) {
								if (found && (op2 == TIMES || op2 == 0)
								    && (p2 + 1)->level == 3
								    && (p2 + 1)->kind == CONSTANT
								    && (p2 + 1)->token.constant > high_power) {
									high_power = (p2 + 1)->token.constant;
									x1p = x1tp;
									a1p = a1tp;
									a2p = p2 + 2;
									a2ep = p1;
								}
							}
						} else if (p2->kind == VARIABLE && p2->token.variable == v) {
							found = true;
						}
					}
				}
			} else if (op == POWER && found && (p1 - 1)->level == 2
			    && (p1 - 1)->kind == CONSTANT && (p1 - 1)->token.constant > high_power) {
				high_power = (p1 - 1)->token.constant;
				a1p = x1p = x1tp;
				a2p = p1;
				a2ep = a2p;
			}
			if (p1 >= ep) {
				break;
			}
		}
		if (p1->level == 1) {
			if (p1->kind == OPERATOR) {
				op = 0;
				x1tp = p1 + 1;
				found = false;
			}
		} else {
			if (p1->kind == OPERATOR) {
				if (p1->level == 2) {
					op = p1->token.operatr;
				}
			} else if (op == 0 && p1->kind == VARIABLE && p1->token.variable == v) {
				found = true;
			}
		}
	}
	if (high_power == 0.0 || x1p == NULL)
		return false;
#if	!SILENT
	if (debug_level >= 0) {
		list_var(v, 0);
		fprintf(gfp, _("Equation is a degree %.*g polynomial equation in %s.\n"), precision, high_power, var_str);
	}
#endif
	if (a1p > trhs && (a1p - 1)->token.operatr == MINUS)
		opx1 = MINUS;
	else
		opx1 = PLUS;
	if (high_power == 2.0) {
		nx1 = (a2p - x1p) - 2;
		if (nx1 > ARR_CNT(x1_storage))
			return false;
		blt(x1_storage, x1p, nx1 * sizeof(token_type));
	} else {
		nx1 = (a2p - x1p);
		if (nx1 > ARR_CNT(x1_storage))
			return false;
		blt(x1_storage, x1p, nx1 * sizeof(token_type));
		x1_storage[nx1-1].token.constant /= 2.0;
	}
	opx2 = 0;
	op = 0;
	for (x2p = p1 = trhs;; p1++) {
		if (p1 >= ep || (p1->level == 1 && p1->kind == OPERATOR)) {
			if (se_compare(x1_storage, nx1, x2p, p1 - x2p, &diff_sign)) {
				b1p = x2p;
				b2p = p1;
				b2ep = b2p;
				break;
			}
			if (op == TIMES || op == DIVIDE) {
				op2 = 0;
				for (b1p = p2 = x2p;; p2++) {
					if (p2 >= p1 || (p2->level == 2 && p2->kind == OPERATOR)) {
						if (op2 == 0 || op2 == TIMES) {
							if (se_compare(x1_storage, nx1, x2p, p2 - x2p, &diff_sign)) {
								b2p = p2;
								b2ep = p1;
								goto big_bbreak;
							}
						}
						if (p2 >= p1)
							break;
					}
					if (p2->level == 2 && p2->kind == OPERATOR) {
						x2p = p2 + 1;
						op2 = p2->token.operatr;
					}
				}
			}
			if (p1 >= ep)
				return false;
		}
		if (p1->level == 1) {
			if (p1->kind == OPERATOR) {
				op = 0;
				opx2 = p1->token.operatr;
				x2p = p1 + 1;
			}
		} else {
			if (p1->kind == OPERATOR && p1->level == 2) {
				op = p1->token.operatr;
			}
		}
	}
big_bbreak:
	switch (opx2) {
	case 0:
		opx2 = PLUS;
	case PLUS:
		if (diff_sign)
			opx2 = MINUS;
		break;
	case MINUS:
		if (diff_sign)
			opx2 = PLUS;
		break;
	default:
		return false;
	}
	blt(scratch, b1p, (char *) x2p - (char *) b1p);
	len = x2p - b1p;
	scratch[len].level = 7;
	scratch[len].kind = CONSTANT;
	if (opx2 == MINUS)
		scratch[len].token.constant = -1.0;
	else
		scratch[len].token.constant = 1.0;
	len++;
	blt(&scratch[len], b2p, (char *) b2ep - (char *) b2p);
	len += (b2ep - b2p);
	blen = len;
	j = min_level(scratch, len);
	j = 7 - j;
	for (i = 0; i < len; i++)
		scratch[i].level += j;
	scratch[len].level = 6;
	scratch[len].kind = OPERATOR;
	scratch[len].token.operatr = POWER;
	len++;
	scratch[len].level = 6;
	scratch[len].kind = CONSTANT;
	scratch[len].token.constant = 2.0;
	len++;
	scratch[len].level = 5;
	scratch[len].kind = OPERATOR;
	scratch[len].token.operatr = MINUS;
	len++;
	scratch[len].level = 6;
	scratch[len].kind = CONSTANT;
	scratch[len].token.constant = 4.0;
	len++;
	scratch[len].level = 6;
	scratch[len].kind = OPERATOR;
	scratch[len].token.operatr = TIMES;
	len++;
	aloc = len;
	blt(&scratch[len], a1p, (char *) x1p - (char *) a1p);
	len += (x1p - a1p);
	scratch[len].level = 7;
	scratch[len].kind = CONSTANT;
	if (opx1 == MINUS)
		scratch[len].token.constant = -1.0;
	else
		scratch[len].token.constant = 1.0;
	len++;
	blt(&scratch[len], a2p, (char *) a2ep - (char *) a2p);
	len += (a2ep - a2p);
	alen = len - aloc;
	j = min_level(&scratch[aloc], len - aloc);
	j = 7 - j;
	for (i = aloc; i < len; i++)
		scratch[i].level += j;
	scratch[len].level = 6;
	scratch[len].kind = OPERATOR;
	scratch[len].token.operatr = TIMES;
	len++;
	k = len;
	scratch[len] = zero_token;
	len++;
	for (p2 = p1 = trhs;; p1++) {
		if (p1 >= ep || (p1->level == 1 && p1->kind == OPERATOR)) {
			if (!((p2 <= x1p && p1 > x1p) || (p2 <= x2p && p1 > x2p))) {
				if (p2 == trhs) {
					scratch[len].level = 1;
					scratch[len].kind = OPERATOR;
					scratch[len].token.operatr = PLUS;
					len++;
				}
				blt(&scratch[len], p2, (char *) p1 - (char *) p2);
				len += (p1 - p2);
			}
			if (p1 >= ep)
				break;
			else
				p2 = p1;
		}
	}
	for (i = k; i < len; i++)
		scratch[i].level += 6;
	scratch[len].level = 4;
	scratch[len].kind = OPERATOR;
	scratch[len].token.operatr = POWER;
	len++;
	scratch[len].level = 4;
	scratch[len].kind = CONSTANT;
	scratch[len].token.constant = 0.5;
	len++;
	scratch[len].level = 3;
	scratch[len].kind = OPERATOR;
	scratch[len].token.operatr = TIMES;
	len++;
	scratch[len].level = 3;
	scratch[len].kind = VARIABLE;
	next_sign(&scratch[len].token.variable);
	len++;
	scratch[len].level = 2;
	scratch[len].kind = OPERATOR;
	scratch[len].token.operatr = MINUS;
	len++;
	if (len + blen + 3 + alen > n_tokens) {
		error_huge();
	}
	blt(&scratch[len], scratch, blen * sizeof(token_type));
	len += blen;
	scratch[len].level = 1;
	scratch[len].kind = OPERATOR;
	scratch[len].token.operatr = DIVIDE;
	len++;
	scratch[len].level = 2;
	scratch[len].kind = CONSTANT;
	scratch[len].token.constant = 2.0;
	len++;
	scratch[len].level = 2;
	scratch[len].kind = OPERATOR;
	scratch[len].token.operatr = TIMES;
	len++;
	blt(&scratch[len], &scratch[aloc], alen * sizeof(token_type));
	len += alen;
	if (found_var(scratch, len, v))
		return false;
	blt(tlhs, x1_storage, nx1 * sizeof(token_type));
	n_tlhs = nx1;
	simp_loop(tlhs, &n_tlhs);
	blt(trhs, scratch, len * sizeof(token_type));
	n_trhs = len;
	simp_loop(trhs, &n_trhs);
	list_tdebug(2);
	uf_tsimp(trhs, &n_trhs);	/* don't unfactor result so much, just unfactor what will be unfactored anyway */
	simps_side(trhs, &n_trhs, false);
	list_tdebug(1);
	debug_string(0, _("Equation was solved with the quadratic formula."));
	return true;
}

#if	LIBRARY
/*
 * Return true if there is an inverse sine, cosine or tangent of something with variable "v" in the expression.
 */
static int
has_inverse_angle (token_type *p, int n, long v)
{
	int	i, j;

	for (i = 1; i < n; i += 2) {
		if (!IS_ANGLE(inverse_function(p[i].token.operatr)))
			continue;
		for (j = i - 1; j > 0 && p[j-1].level > p[i].level; j -= 2)
			;
		if (found_var(&p[j], i - j, v))
			return true;
	}
	return false;
}
#endif

/*
 * This is the heart of Mathomatic solving:
 * It applies an identical mathematical operation to both sides of an equation.
 *
 * Solving in Mathomatic is almost entirely based on the rule:
 *	y = f(x)
 *	g(y) = g(f(x))
 * where f() and g() are any function, and:
 *	arcf(y) = arcf(f(x))
 *	arcf(y) = x
 * where arcf() is the inverse function of f().
 * An equality will remain an equality
 * when both sides of the equation are operated on by the same mathematical operation.
 * Some simplification is also necessary during solving, though it is not done in this routine.
 *
 * Apply the inverse of the operation "op" followed by expression "operandp",
 * which is somewhere in "side1p", to both sides of an equation,
 * which is "side1p" and "side2p".
 *
 * Return true unless something is wrong.
 */
static int
g_of_f (
    int op,			/* current operator */
    token_type *operandp,	/* operand pointer */
    token_type *side1p,		/* equation side pointer */
    int *side1np,		/* pointer to the length of "side1p" */
    token_type *side2p,		/* equation side pointer */
    int *side2np		/* pointer to the length of "side2p" */
)
{
	token_type	*p1, *p2, *ep;
	int		oldn, operandn;
#if	LIBRARY
	int		i;
#endif
	double		numerator, denominator;
	double		d1, d2;
	complexs	c1, c2;
	char		var_name_buf[MAX_VAR_LEN];

	oldn = *side1np;
	ep = &side1p[oldn];
	if (operandp < side1p || operandp >= ep) {
		error_bug("g_of_f() called with invalid operandp.");
	}
	if (*side1np == prev_n1 && *side2np == prev_n2) {
		if (++repeat_count >= 4) {
			debug_string(1, _("Infinite loop aborted in solve routine."));
			return false;
		}
	} else {
		prev_n1 = *side1np;
		prev_n2 = *side2np;
		repeat_count = 0;
	}
	switch (op) {
	case PLUS:
	case MINUS:
	case TIMES:
	case DIVIDE:
	case POWER:
	case MODULUS:
		break;
	default:
		if (!IS_FUNCTION(op))
			return false;
		break;
	}
	for (p1 = operandp + 1; p1 < ep; p1 += 2) {
		if (p1->level == 1) {
			if (p1->token.operatr == MODULUS)
				operandp = p1 + 1;
			else if (p1->token.operatr >= FACTORIAL)
				op = PLUS;
			else
				break;
		}
	}
	operandn = p1 - operandp;
	if (IS_FUNCTION(op) && op != LOGARITHM) {
		debug_string(1, _("Applying the inverse function to both equation sides:"));
		if (*side2np + 20 > n_tokens) {
			error_huge();
		}
		if (op == DIGAMMA)
			return false;		/* it has no inverse */
		*side1np = (operandp - 1) - side1p;
		if (op == ARCSINH) {
			make_sinh(side2p, side2np);
			return true;
		}
		if (op == LAMBERTW || op == LAMBERTWM1) {	/* w(u) = c is u = c*e^c, for a c that this branch has */
			operandn = *side2np;
			if (operandn > n_tokens)
				error_huge();
			blt(scratch, side2p, operandn * sizeof(token_type));
			*side2np = 0;
			put_expression(side2p, side2np, scratch, operandn, 2);
			put_operator(side2p, side2np, TIMES, 1);
			put_variable(side2p, side2np, V_E, 2);
			put_operator(side2p, side2np, POWER, 2);
			put_expression(side2p, side2np, scratch, operandn, 3);
			return true;
		}
		for (p2 = side2p; p2 < &side2p[*side2np]; p2++) {
			p2->level += 4;
		}
		put_operation(side2p, side2np, inverse_function(op), 1.0, 4);
/* All solutions within one period: +/-acos(y), and asin(y) or pi-asin(y), this is +/-(asin(y)-pi/2)+pi/2. */
		if (op == SINE) {
			put_operator(side2p, side2np, MINUS, 3);
			put_variable(side2p, side2np, V_PI, 4);
			put_operation(side2p, side2np, DIVIDE, 2.0, 4);
		}
		if (op == SINE || op == COSINE) {
			put_operator(side2p, side2np, TIMES, 2);
			put_variable(side2p, side2np, V_NULL, 2);
			next_sign(&side2p[*side2np-1].token.variable);
		}
		if (op == SINE) {
			put_operator(side2p, side2np, PLUS, 1);
			put_variable(side2p, side2np, V_PI, 2);
			put_operation(side2p, side2np, DIVIDE, 2.0, 2);
		}
#if	LIBRARY
/* 2*acos(x) goes from 0 to 2*pi, so the periods next to that are needed as well: */
		if (IS_ANGLE(op) && has_inverse_angle(side1p, *side1np, solve_variable)) {
			for (p2 = side2p; p2 < &side2p[*side2np]; p2++)
				p2->level++;
			for (i = 0; i < 2; i++) {
				put_operator(side2p, side2np, PLUS, 1);
				put_variable(side2p, side2np, V_NULL, 2);
				next_sign(&side2p[*side2np-1].token.variable);
				put_operator(side2p, side2np, TIMES, 2);
				put_variable(side2p, side2np, V_PI, 2);
				put_operation(side2p, side2np, DIVIDE, (op == TANGENT) ? 2.0 : 1.0, 2);
			}
		}
#endif
		return true;
	}
	if (op == LOGARITHM) {
		debug_string(1, _("Raising e to the power of both equation sides:"));
		if (*side2np + 2 > n_tokens) {
			error_huge();
		}
		blt(&side2p[2], side2p, *side2np * sizeof(token_type));
		*side2np += 2;
		for (p2 = &side2p[2]; p2 < &side2p[*side2np]; p2++) {
			p2->level++;
		}
		side2p[0].level = 1;
		side2p[0].kind = VARIABLE;
		side2p[0].token.variable = V_E;
		side2p[1].level = 1;
		side2p[1].kind = OPERATOR;
		side2p[1].token.operatr = POWER;
		*side1np = (operandp - 1) - side1p;
		return true;
	}
	if (op == POWER && operandp == side1p
	    && !(parse_complex(side2p, *side2np, &c1) && parse_complex(operandp, operandn, &c2))) {
/* The solve variable is in the exponent of u^x = y, so x = ln(y)/ln(u). */
		debug_string(1, _("Taking logarithm of both equation sides:"));
		if (*side2np + operandn + 5 > n_tokens) {
			error_huge();
		}
		for (p2 = side2p; p2 < &side2p[*side2np]; p2++) {
			p2->level += 2;
		}
		put_operation(side2p, side2np, LOGARITHM, 1.0, 2);
		put_operator(side2p, side2np, DIVIDE, 1);
		put_expression(side2p, side2np, operandp, operandn, 3);
		put_operation(side2p, side2np, LOGARITHM, 1.0, 2);
		blt(side1p, p1 + 1, (*side1np - (operandn + 1)) * sizeof(token_type));
		*side1np -= operandn + 1;
		return true;
	}
	if (op == POWER && operandp == side1p) {
		debug_string(1, _("Taking logarithm of both equation sides:"));
		errno = 0;
		c1 = complex_div(complex_log(c1), complex_log(c2));
		check_err();
		*side2np = 0;
		side2p[*side2np].level = 1;
		side2p[*side2np].kind = CONSTANT;
		side2p[*side2np].token.constant = c1.re;
		(*side2np)++;
		side2p[*side2np].level = 1;
		side2p[*side2np].kind = OPERATOR;
		side2p[*side2np].token.operatr = PLUS;
		(*side2np)++;
		side2p[*side2np].level = 2;
		side2p[*side2np].kind = CONSTANT;
		side2p[*side2np].token.constant = c1.im;
		(*side2np)++;
		side2p[*side2np].level = 2;
		side2p[*side2np].kind = OPERATOR;
		side2p[*side2np].token.operatr = TIMES;
		(*side2np)++;
		side2p[*side2np].level = 2;
		side2p[*side2np].kind = VARIABLE;
		side2p[*side2np].token.variable = IMAGINARY;
		(*side2np)++;

		blt(side1p, p1 + 1, (*side1np - (operandn + 1)) * sizeof(token_type));
		*side1np -= operandn + 1;
		return true;
	}
	if (op == MODULUS) {
		if (get_constant(side2p, *side2np, &d1) && get_constant(operandp, operandn, &d2)) {
			if (fabs(d1) >= fabs(d2)) {
				error(_("There are no possible solutions."));
				return false;
			}
		}
	}
#if	!SILENT
	if (debug_level > 0) {
		switch (op) {
		case PLUS:
			fprintf(gfp, _("Subtracting"));
			break;
		case MINUS:
			fprintf(gfp, _("Adding"));
			break;
		case TIMES:
			fprintf(gfp, _("Dividing both sides of the equation by"));
			break;
		case DIVIDE:
			fprintf(gfp, _("Multiplying both sides of the equation by"));
			break;
		case POWER:
			fprintf(gfp, _("Raising both sides of the equation to the power of"));
			break;
		case MODULUS:
			fprintf(gfp, _("Applying inverse modulus of"));
			break;
		}
		if (op == POWER && operandn == 1 && operandp->kind == CONSTANT) {
			fprintf(gfp, " %.*g:\n", precision, 1.0 / operandp->token.constant);
		} else {
			fprintf(gfp, " \"");
			if (op == POWER)
				fprintf(gfp, "1/(");
			list_proc(operandp, operandn, false);
			switch (op) {
			case PLUS:
				fprintf(gfp, _("\" from both sides of the equation:\n"));
				break;
			case MINUS:
			case MODULUS:
				fprintf(gfp, _("\" to both sides of the equation:\n"));
				break;
			case POWER:
				fprintf(gfp, ")");
			default:
				fprintf(gfp, "\":\n");
				break;
			}
		}
	}
#endif
	if (*side1np + operandn + 3 > n_tokens || *side2np + operandn + 5 > n_tokens) {
		error_huge();
	}
	if (min_level(side1p, oldn) <= 1) {
		for (p2 = side1p; p2 < ep; p2++)
			p2->level++;
	}
	ep = &side2p[*side2np];
	if (min_level(side2p, *side2np) <= 1) {
		for (p2 = side2p; p2 < ep; p2++)
			p2->level++;
	}
	p2 = &side1p[oldn];
	switch (op) {
	case MODULUS:
		p2->level = 1;
		p2->kind = OPERATOR;
		p2->token.operatr = PLUS;
		p2++;
		p2->level = 2;
		p2->kind = VARIABLE;
		snprintf(var_name_buf, sizeof(var_name_buf), "%s_any%.0d", V_INTEGER_PREFIX, last_int_var);
		if (parse_var(&p2->token.variable, var_name_buf) == NULL)
			return false;
		last_int_var++;
		if (last_int_var < 0) {
			last_int_var = 0;
		}
		p2++;
		p2->level = 2;
		p2->kind = OPERATOR;
		p2->token.operatr = TIMES;
		p2++;
		blt(p2, operandp, (char *) p1 - (char *) operandp);
		*side1np += 3 + operandn;
		break;
	case POWER:
		p2->level = 1;
		p2->kind = OPERATOR;
		p2->token.operatr = POWER;
		p2++;
		p2->level = 2;
		p2->kind = CONSTANT;
		p2->token.constant = 1.0;
		p2++;
		p2->level = 2;
		p2->kind = OPERATOR;
		p2->token.operatr = DIVIDE;
		p2++;
		blt(p2, operandp, (char *) p1 - (char *) operandp);
		*side1np += 3 + operandn;
		break;
	case TIMES:
		p2->level = 1;
		p2->kind = OPERATOR;
		p2->token.operatr = DIVIDE;
		p2++;
		blt(p2, operandp, (char *) p1 - (char *) operandp);
		*side1np += 1 + operandn;
		break;
	case DIVIDE:
		p2->level = 1;
		p2->kind = OPERATOR;
		p2->token.operatr = TIMES;
		p2++;
		blt(p2, operandp, (char *) p1 - (char *) operandp);
		*side1np += 1 + operandn;
		break;
	case PLUS:
		p2->level = 1;
		p2->kind = OPERATOR;
		p2->token.operatr = MINUS;
		p2++;
		blt(p2, operandp, (char *) p1 - (char *) operandp);
		*side1np += 1 + operandn;
		break;
	case MINUS:
		p2->level = 1;
		p2->kind = OPERATOR;
		p2->token.operatr = PLUS;
		p2++;
		blt(p2, operandp, (char *) p1 - (char *) operandp);
		*side1np += 1 + operandn;
		break;
	}
	blt(&side2p[*side2np], &side1p[oldn], (*side1np - oldn) * sizeof(*side1p));
	*side2np += *side1np - oldn;
	if (op == POWER && operandn == 1 && operandp->kind == CONSTANT) {
		f_to_fraction(operandp->token.constant, &numerator, &denominator);
		if (always_positive(numerator)) {
			ep = &side2p[*side2np];
			for (p2 = side2p; p2 < ep; p2++)
				p2->level++;
			p2->level = 1;
			p2->kind = OPERATOR;
			p2->token.operatr = TIMES;
			p2++;
			p2->level = 1;
			p2->kind = VARIABLE;
			next_sign(&p2->token.variable);
			*side2np += 2;
		}
	}
	if (op == POWER || op == MODULUS) {
		*side1np = (operandp - 1) - side1p;
	}
	return true;
}

/*
 * Take the reciprocal of both equation sides.
 *
 * Return true if successful.
 */
static int
flip (
    token_type *side1p,	/* equation side pointer */
    int *side1np,	/* pointer to equation side length */
    token_type *side2p,
    int *side2np
)
{
	token_type	*p1, *ep;

	debug_string(1, _("Taking the reciprocal of both sides of the equation..."));
	if (*side1np + 2 > n_tokens || *side2np + 2 > n_tokens) {
		error_huge();
	}
	ep = &side1p[*side1np];
	for (p1 = side1p; p1 < ep; p1++)
		p1->level++;
	ep = &side2p[*side2np];
	for (p1 = side2p; p1 < ep; p1++)
		p1->level++;
	blt(side1p + 2, side1p, *side1np * sizeof(*side1p));
	*side1np += 2;
	blt(side2p + 2, side2p, *side2np * sizeof(*side2p));
	*side2np += 2;

	*side1p = one_token;
	side1p++;
	side1p->level = 1;
	side1p->kind = OPERATOR;
	side1p->token.operatr = DIVIDE;

	*side2p = one_token;
	side2p++;
	side2p->level = 1;
	side2p->kind = OPERATOR;
	side2p->token.operatr = DIVIDE;
	return true;
}

static int	out_of_range;	/* set to true if a number got too large or too small in eval_operator() */

/*
 * Numerically evaluate one operator for eval_expr() below.
 *
 * The value is NaN if there is no real result.
 */
static approx_type
eval_operator (approx_type a, int op, approx_type b)
{
	approx_type	r;
	double		numerator, denominator, d;

	r.value = NAN;
	r.error = INFINITY;
	switch (op) {
	case PLUS:
		r.value = a.value + b.value;
		r.error = a.error + b.error;
		break;
	case MINUS:
		r.value = a.value - b.value;
		r.error = a.error + b.error;
		break;
	case TIMES:
		r.value = a.value * b.value;
		r.error = fabs(a.value) * b.error + fabs(b.value) * a.error + a.error * b.error;
		break;
	case DIVIDE:
	case IDIVIDE:
	case MODULUS:
		r.value = a.value / b.value;
		if (fabs(b.value) > b.error)
			r.error = (a.error + fabs(r.value) * b.error) / (fabs(b.value) - b.error);
		if (op == DIVIDE)
			break;
		d = r.value - floor(r.value);
		if (a.error + b.error > 0.0 && min(d, 1.0 - d) <= r.error + DBL_EPSILON * fabs(r.value))
			r.error = INFINITY;	/* too close to a jump */
		else
			r.error = 0.0;
		if (op == IDIVIDE) {
			r.value = trunc(r.value);
			break;
		}
		r.error += a.error + fabs(r.value) * b.error;
		r.value = fmod(a.value, b.value);
		if (modulus_mode && r.value < 0.0)
			r.value += fabs(b.value);
		if (modulus_mode == 1 && b.value < 0.0 && r.value > 0.0)
			r.value += b.value;
		break;
	case POWER:
		d = 1.0;
		if (a.value < 0.0 && fmod(b.value, 1.0) != 0.0) {
			if (f_to_fraction(b.value, &numerator, &denominator) && fmod(denominator, 2.0) == 1.0
#if	LIBRARY						/* matho_value() and the code are NaN for these */
			    && (fmod(numerator, 2.0) != 0.0 || denominator <= 3.0)
#endif
			    ) {
				/* odd roots of negative numbers are real */
				if (fmod(numerator, 2.0) != 0.0)
					d = -1.0;
				a.value = -a.value;
			} else if (-a.value <= a.error) {
				a.value = 0.0;		/* might be positive */
			} else {
				break;
			}
		}
		r.value = d * pow(a.value, b.value);
		if (fabs(a.value) > 2.0 * a.error) {
			r.error = 2.0 * fabs(r.value * b.value) * a.error / fabs(a.value);
			if (b.error > 0.0)
				r.error += fabs(r.value * log(fabs(a.value))) * b.error;
		} else if (b.value > 0.0) {
			r.error = pow(fabs(a.value) + a.error, b.value);
		}
		break;
	case FACTORIAL:
		r.value = tgamma(a.value + 1.0);
		r.error = 2.0 * fabs(r.value * log(fabs(a.value) + 2.0)) * a.error;
		break;
	case LOGARITHM:
		if (a.value > 0.0) {
			r.value = log(a.value);
			if (a.value > a.error)
				r.error = a.error / (a.value - a.error);
		}
		break;
	case NORMCDF:
		r.value = normal_below(a.value);
		d = max(fabs(a.value) - a.error, 0.0);		/* where the density is largest */
		r.error = a.error * exp(-0.5 * d * d) * 0.3989422804014327;
		break;
	case NORMINV:
		if (a.value > 0.0 && a.value < 1.0) {
			r.value = normal_inverse(a.value);
			d = min(a.value, 1.0 - a.value);
			if (d > 2.0 * a.error)			/* the density is at least halved there */
				r.error = 2.0 * a.error * exp(0.5 * r.value * r.value) * 2.506628274631;
		} else if (-a.value <= a.error && a.value - 1.0 <= a.error) {
			r.value = 0.0;				/* too close to 0 or 1 to know it */
		}
		break;
	case ARCSINH:
		r.value = asinh(a.value);
		d = max(fabs(a.value) - a.error, 0.0);
		r.error = a.error / sqrt(1.0 + d * d);
		break;
	case LAMBERTW:
	case LAMBERTWM1:
		d = a.value + exp(-1.0);			/* the distance to where the branches meet, with slope infinity */
		if (d <= a.error && d >= -a.error) {
			r.value = -1.0;
			r.error = sqrt(4.0 * M_E * a.error);
		} else if (d > 0.0 && (op == LAMBERTW || a.value + a.error < 0.0)) {
			r.value = function_value(op, a.value);
			r.error = 2.0 * a.error / fabs(a.value + exp(r.value));		/* the slope is 1/(a+e^w) */
			if (d < 4.0 * a.error)
				r.error = sqrt(4.0 * M_E * (d + a.error));
		}
		break;
	case DIGAMMA:
		d = max(a.error, 1e-6 * (1.0 + fabs(a.value)));
		if (a.value - d > 0.0 || floor(a.value - d) == floor(a.value + d)) {	/* no pole within reach */
			r.value = digamma_of(a.value);
			r.error = fabs(digamma_of(a.value + d) - digamma_of(a.value - d)) * a.error / d;
		}
		break;
	case SINE:
	case COSINE:
		r.value = function_value(op, a.value);
		r.error = a.error;
		break;
	case TANGENT:
		r.value = tan(a.value);
		d = 1.0 + r.value * r.value;		/* the slope */
		if (d * a.error < .1)			/* the pole is far enough away */
			r.error = 2.0 * d * a.error;
		break;
	case ARCSINE:
	case ARCCOSINE:
		if (fabs(a.value) <= 1.0 + a.error) {
			d = max(min(a.value, 1.0), -1.0);
			r.value = function_value(op, d);
			d = 1.0 - d * d;
			r.error = (d > 4.0 * a.error) ? 2.0 * a.error / sqrt(d) : 2.0 * sqrt(a.error);
		}
		break;
	case ARCTANGENT:
		r.value = atan(a.value);
		r.error = a.error;
		break;
	}
	r.error += 4.0 * DBL_EPSILON * fabs(r.value) + DBL_MIN;	/* DBL_MIN is for underflow */
	if (isnan(r.error))
		r.error = INFINITY;		/* 0 times infinity: nothing is known about it */
	if ((isinf(r.value) || (r.value == 0.0 && op >= TIMES && op <= POWER && op != MODULUS && op != IDIVIDE))
	    && isfinite(a.value) && isfinite(b.value) && a.value != 0.0 && (op == POWER || b.value != 0.0))
		out_of_range = true;
	return r;
}

/*
 * Numerically evaluate an expression in the real numbers.
 *
 * The value is NaN if there is no real result or a variable has no value.
 */
static approx_type
eval_expr (
    token_type *p1,		/* expression pointer */
    int n,			/* length of expression */
    var_value_type *values,	/* values of the variables */
    int n_values		/* number of values */
)
{
	int		i, start, op, level;
	approx_type	d, d2;

	if (n == 1) {
		d.value = NAN;
		d.error = INFINITY;
		if (p1->kind == CONSTANT) {
			d.value = p1->token.constant;
		} else if (p1->kind == VARIABLE && !var_is_const(p1->token.variable, &d.value)) {
			for (i = 0; i < n_values; i++) {
				if (values[i].v == p1->token.variable)
					return values[i].d;
			}
			return d;
		}
		d.error = (fmod(d.value, 1.0) == 0.0) ? 0.0 : DBL_EPSILON * fabs(d.value);
		return d;
	}
	level = min_level(p1, n);
	for (i = 1; i < n && p1[i].level > level; i += 2)
		;
	d = eval_expr(p1, i, values, n_values);
	while (i < n) {
		op = p1[i].token.operatr;
		start = i + 1;
		for (i += 2; i < n && p1[i].level > level; i += 2)
			;
		d2.value = d2.error = 0.0;
		if (op < FACTORIAL)
			d2 = eval_expr(&p1[start], i - start, values, n_values);
		d = eval_operator(d, op, d2);
	}
	return d;
}

/*
 * Return the size of the terms in an expression, as a measure for how close to zero it is.
 * This is the sum of the sizes for a sum, and the product of the sizes of its factors for a product.
 * It is 0 for something else, or if a factor is not known well enough, like in (x-1)/(x-1).
 */
static double
size_of_terms (token_type *p, int n, var_value_type *values, int n_values)
{
	part_type	parts[MAX_PARTS];
	approx_type	d;
	double		size = 0.0, factor;
	int		i, n_parts;

	n_parts = split_parts(p, 0, n, PLUS, MINUS, parts);
	if (n_parts > 1) {
		for (i = 0; i < n_parts; i++)
			size += fabs(eval_expr(&p[parts[i].start], parts[i].end - parts[i].start, values, n_values).value);
		return size;
	}
	n_parts = split_parts(p, 0, n, TIMES, TIMES, parts);
	for (i = 0; i < n_parts && n_parts > 1; i++) {
		d = eval_expr(&p[parts[i].start], parts[i].end - parts[i].start, values, n_values);
		factor = max(fabs(d.value), size_of_terms(&p[parts[i].start], parts[i].end - parts[i].start, values, n_values));
		if (!isfinite(factor) || !(d.error <= 1.0e-7 * factor))
			return 0.0;
		size = (i ? size : 1.0) * factor;
	}
	return size;
}

/*
 * Evaluate the difference of both sides of an equation with the solve variable,
 * which comes first in "values", set to "d".
 *
 * Return the size of both sides in "*sizep". If one is zero, that is the size of the terms of the other.
 */
static approx_type
eval_difference (int en, approx_type d, var_value_type *values, int n_values, double *sizep)
{
	approx_type	left, right;

	values[0].d = d;
	left = eval_expr(lhs[en], n_lhs[en], values, n_values);
	right = eval_expr(rhs[en], n_rhs[en], values, n_values);
	*sizep = fabs(left.value) + fabs(right.value);
	if (n_rhs[en] == 1 && rhs[en][0].kind == CONSTANT && rhs[en][0].token.constant == 0.0)
		*sizep = max(*sizep, size_of_terms(lhs[en], n_lhs[en], values, n_values));
	else if (n_lhs[en] == 1 && lhs[en][0].kind == CONSTANT && lhs[en][0].token.constant == 0.0)
		*sizep = max(*sizep, size_of_terms(rhs[en], n_rhs[en], values, n_values));
	return eval_operator(left, MINUS, right);
}

/*
 * Return true if the difference of both sides of an equation is about the same at four points near to
 * a root, two on each side, and that isn't zero. Then the root is wrong, although the difference
 * can't be calculated there, like that of 1/cos(x)+tan(x) = 1 at x = -pi/2.
 */
static int
has_limit (approx_type nearby[2][2], double size)
{
	double	limit = nearby[0][0].value;
	int	i;

	for (i = 0; i < 4; i++) {
		if (!(fabs(nearby[i/2][i%2].value - limit) + 100.0 * nearby[i/2][i%2].error <= .01 * fabs(limit)))
			return false;		/* also if it isn't a number */
	}
	return fabs(limit) > 1.0e-3 * size;
}

/*
 * Test if a number solves an equation, given the values of all other variables.
 *
 * Returns one of the ROOT_* values above.
 */
static int
test_root (int en, approx_type root, var_value_type *values, int n_values)
{
	approx_type	diff, near_root, nearby[2][2], *near_diff;
	double		size, sizes[2], ratio;
	int		i, j;
	int		result = ROOT_UNKNOWN, real = false, inexact, r;

	out_of_range = false;
	diff = eval_difference(en, root, values, n_values, &size);
	if (isfinite(diff.value) && diff.error <= .01 * size) {
		if (fabs(diff.value) <= 8.0 * diff.error)
			return (diff.error <= 1.0e-7 * size) ? ROOT_HOLDS : ROOT_LIKELY;
		return (fabs(diff.value) > 100.0 * diff.error && fabs(diff.value) > 1.0e-9 * size) ? ROOT_FAILS : ROOT_UNKNOWN;
	}
	if (diff.value == 0.0 && size == 0.0)
		return ROOT_LIKELY;
#if	LIBRARY
	inexact = (isfinite(diff.value) && fabs(diff.value) <= 8.0 * diff.error);	/* could be satisfied */
#else
	inexact = false;		/* remove_false_roots() is better off with a guess, it needs many failures */
#endif
/* Something like 0/0.  See if the difference goes to zero when approaching the root from each side: */
	for (i = 0; i < 2; i++) {
		for (j = 0; j < 2; j++) {
			near_root.value = root.value + (i ? 1 : -1) * (j ? 1.0e-7 : 1.0e-5) * max(fabs(root.value), 1.0e-3);
			near_root.error = 0.0;
			nearby[i][j] = eval_difference(en, near_root, values, n_values, &sizes[i]);
		}
	}
	if (inexact && root.error <= 1.0e-7 * max(fabs(root.value), 1.0e-3) && has_limit(nearby, .5 * (sizes[0] + sizes[1])))
		return ROOT_FAILS;
	for (i = 0; i < 2; i++) {
		near_diff = nearby[i];
		size = sizes[i];
		if (!isfinite(near_diff[0].value) || !isfinite(near_diff[1].value))
			continue;
		real = true;
		ratio = fabs(near_diff[1].value) / fabs(near_diff[0].value);
/* If one side is zero, the size of both is no measure. Then it has to be a lot closer to zero at the root. */
		if (ratio < .2 && (fabs(near_diff[1].value) <= 1.0e-3 * size
		    || (fabs(diff.value) <= 8.0 * diff.error && diff.error <= 1.0e-3 * fabs(near_diff[1].value))))
			r = ROOT_LIKELY;
		else if (ratio > .5 && !inexact && (root.error == 0.0 || fabs(root.value) > root.error)
		    && fabs(near_diff[1].value) > 100.0 * near_diff[1].error
		    && fabs(near_diff[1].value) > 1.0e-9 * size)
			r = ROOT_FAILS;
		else
			return ROOT_UNKNOWN;
		if (result && result != r)
			return ROOT_UNKNOWN;
		result = r;
	}
	if (!real)
		return out_of_range ? ROOT_UNKNOWN : ROOT_NOT_REAL;
	return result;
}

/*
 * Add the variables of an expression that need a value to "values".
 *
 * Return false if there are too many.
 */
static int
collect_vars (token_type *p1, int n, var_value_type *values, int *n_valuesp)
{
	int	i, j;

	for (i = 0; i < n; i += 2) {
		if (p1[i].kind != VARIABLE || p1[i].token.variable <= IMAGINARY)
			continue;
		for (j = 0; j < *n_valuesp && values[j].v != p1[i].token.variable; j++)
			;
		if (j < *n_valuesp)
			continue;
		if (j >= MAX_BRANCH_VARS)
			return false;
		values[j].v = p1[i].token.variable;
		values[j].d.value = values[j].d.error = 0.0;
		(*n_valuesp)++;
	}
	return true;
}

/*
 * Mark all variables of an expression that are part of an exponent.
 */
static void
mark_exponents (sampler_type *s, token_type *p1, int n)
{
	int	i, j, k;

	for (i = 1; i < n; i += 2) {
		if (p1[i].token.operatr != POWER)
			continue;
		for (j = i + 1; j < n && p1[j].level >= p1[i].level; j++) {
			if (p1[j].kind != VARIABLE)
				continue;
			for (k = 0; k < s->n_values; k++) {
				if (s->values[k].v == p1[j].token.variable)
					s->exponent[k] = true;
			}
		}
	}
}

#if	LIBRARY
/*
 * Collect the sizes of the constants of an expression, near which solutions might behave differently.
 */
static void
collect_constants (sampler_type *s, token_type *p1, int n)
{
	int	i, j;
	double	d;

	for (i = 0; i < n; i += 2) {
		if (p1[i].kind != CONSTANT || s->n_constants >= MAX_BRANCH_CONSTANTS)
			continue;
		if (i > 0 && p1[i-1].level == p1[i].level && p1[i-1].token.operatr == POWER)
			continue;
		d = fabs(p1[i].token.constant);
		if (d == 0.0 || d == 1.0 || d == 2.0 || !isfinite(d))
			continue;
		for (j = 0; j < s->n_constants && s->constants[j] != d; j++)
			;
		if (j >= s->n_constants)
			s->constants[s->n_constants++] = d;
	}
}
#endif

/*
 * Prepare for trying solutions of the equation in equation space "en".
 * The solve and sign variables have been stored in s->values[].
 *
 * Some solutions only work where the variables are in a certain relation, like y < 2*s.
 * To find these, every other point is one that has a solution: if the equation
 * is solved for some variable, that is calculated from random values of all others.
 *
 * Return false if there are too many variables.
 */
static int
start_samples (sampler_type *s, int en, int n_fixed)
{
	int	i;

	if (!collect_vars(lhs[en], n_lhs[en], s->values, &s->n_values)
	    || !collect_vars(rhs[en], n_rhs[en], s->values, &s->n_values))
		return false;
	memset(s->exponent, 0, sizeof(s->exponent));
	mark_exponents(s, lhs[en], n_lhs[en]);
	mark_exponents(s, rhs[en], n_rhs[en]);
	s->n_constants = 0;
#if	LIBRARY		/* two solutions might be equal there, so that the false one would work too */
	collect_constants(s, lhs[en], n_lhs[en]);
	collect_constants(s, rhs[en], n_rhs[en]);
#endif
	s->n_fixed = n_fixed;
	s->given = 0;
	s->given_p = NULL;
	s->given_n = 0;
	s->wanted = NAN;
	s->positive = true;
	s->count = 0;
	s->seed = 1;
	s->work = 0.0;
	for (i = n_fixed; i < s->n_values; i++) {
		if (n_lhs[en] == 1 && lhs[en][0].kind == VARIABLE && lhs[en][0].token.variable == s->values[i].v
		    && found_var(rhs[en], n_rhs[en], s->values[i].v) == 0) {
			s->given = i;
			s->given_p = rhs[en];
			s->given_n = n_rhs[en];
		} else if (n_rhs[en] == 1 && rhs[en][0].kind == VARIABLE && rhs[en][0].token.variable == s->values[i].v
		    && found_var(lhs[en], n_lhs[en], s->values[i].v) == 0) {
			s->given = i;
			s->given_p = lhs[en];
			s->given_n = n_lhs[en];
		}
	}
	return true;
}

/*
 * Set all variables but the sign variables to the values at the next point.
 *
 * Return false if enough points have been tried.
 */
static int
next_sample (sampler_type *s)
{
	int		i, k;
	double		d, scale = 1.0;
	approx_type	given;

	while (s->count < BRANCH_SAMPLES && s->work < BRANCH_WORK) {
		k = s->count++;
		s->positive = !(k & 1);
		s->wanted = NAN;
		for (i = 0; i < s->n_values; i++) {
			if (i > 0 && i < s->n_fixed)
				continue;
/* Reproducible pseudo-random numbers: from .05 to 20, from .001 to 100000, all of similar size, */
/* or like the constants of the equation, with either sign in every other sample: */
			s->seed = (s->seed * 1103515245UL + 12345UL) & 0x7fffffffUL;
			d = (double) (s->seed >> 8) / (double) (0x7fffffffUL >> 8);
			switch ((k / 4) % (s->n_constants ? 6 : 4)) {
			case 4:
				d *= 2.0 * s->constants[(s->seed >> 4) % s->n_constants];
				break;
			case 5:		/* close to it, on either side */
				d = ((s->seed & 0x80) ? 1.0 : -1.0) * .001 * pow(1.0e4, d);
				d = fabs(d + s->constants[(s->seed >> 4) % s->n_constants]);
				break;
			case 1:
				d = .001 * pow(1.0e8, d);
				break;
			case 3:
				if (i == 0)
					scale = .05 * pow(400.0, d);
				d = scale * (.25 + 2.0 * d);
				break;
			case 2:		/* a negative number to the power of D is real for integers only */
				d = .05 * pow(400.0, d);
				if (s->exponent[i] && ((s->seed >> 15) & 1))
					d = ceil(d);
				break;
			default:
				d = .05 * pow(400.0, d);
				break;
			}
			s->seed = (s->seed * 1103515245UL + 12345UL) & 0x7fffffffUL;
			if ((k & 1) && ((s->seed >> 16) & 1) && !is_positive_var(s->values[i].v))
				d = -d;
			if (is_integer_var(s->values[i].v))
				d = ceil(d);
			else if ((s->values[i].v & VAR_MASK) == SIGN)
				d = ((s->seed >> 17) & 1) ? 1.0 : -1.0;
			s->values[i].d.value = d;
			s->values[i].d.error = 0.0;
		}
		if (s->given && (k & 2)) {
			given = eval_expr(s->given_p, s->given_n, s->values, s->n_values);
			s->work += s->given_n;
			if (!isfinite(given.value) || (given.value <= 0.0 && is_positive_var(s->values[s->given].v)))
				continue;
			s->values[s->given].d.value = given.value;
			s->wanted = s->values[0].d.value;
		}
		return true;
	}
	return false;
}

/*
 * Replace sign*|u| with sign*u, which gives the same set of two solutions,
 * if this is the only place where sign variable "v" occurs.
 * The absolute value of "u" is stored as (u^2)^.5.
 *
 * Return true if the expression was modified.
 */
static int
remove_signed_abs (token_type *equation, int *np, long v)
{
	int	i, j, loc, start, end, level;
	double	d;

	if (found_var(equation, *np, v) != 1)
		return false;
	for (loc = 0; equation[loc].kind != VARIABLE || equation[loc].token.variable != v; loc += 2)
		;
	level = equation[loc].level;
/* find the product that contains the sign variable: */
	for (start = loc; start > 0 && equation[start-1].level >= level; start--)
		;
	for (end = loc + 1; end < *np && equation[end].level >= level; end++)
		;
	for (i = start + 1; i < end; i += 2) {
		if (equation[i].level == level && equation[i].token.operatr != TIMES && equation[i].token.operatr != DIVIDE)
			return false;
	}
/* look at each factor of the product: */
	for (i = start; i < end; i = j + 1) {
		for (j = i + 1; j < end && equation[j].level > level; j += 2)
			;
/* the factor is from i to j, it must end with ^even)^fraction */
		if (j - i < 5
		    || equation[j-2].token.operatr != POWER || equation[j-1].kind != CONSTANT
		    || equation[j-4].token.operatr != POWER || equation[j-3].kind != CONSTANT
		    || equation[j-1].level != equation[j-2].level
		    || equation[j-3].level != equation[j-4].level
		    || equation[j-4].level <= equation[j-2].level
		    || min_level(&equation[i], j - i - 2) != equation[j-4].level
		    || (j - i > 5 && min_level(&equation[i], j - i - 4) <= equation[j-4].level)
		    || fmod(equation[j-3].token.constant, 2.0) != 0.0)
			continue;
		d = equation[j-3].token.constant * equation[j-1].token.constant;
		if (fabs(fmod(d, 2.0)) != 1.0)
			continue;
		equation[j-3].token.constant = d;	/* u^1 will be simplified */
		blt(&equation[j-2], &equation[j], (*np - j) * sizeof(token_type));
		*np -= 2;
		return true;
	}
	return false;
}

#if	!LIBRARY
/*
 * Solving can produce roots that do not satisfy the original equation,
 * because both sides were multiplied by zero or raised to a power.
 * Try each combination of the sign variables in the solution at many points,
 * and set the sign variables to the values that are always needed.
 * A combination is only given up if it certainly fails, considering rounding errors,
 * at BRANCH_FAILURES points and works at none, while another one works.
 * The solution is in equation space "en", which is solved for variable "v".
 * The original equation is in equation space "orig".
 *
 * Return true if the solution was modified, it needs to be simplified then.
 */
int
remove_false_roots (int en, int orig, long v)
{
	sampler_type	s;
	long		signs[MAX_BRANCH_SIGNS];
	int		passed[1 << MAX_BRANCH_SIGNS], failed[1 << MAX_BRANCH_SIGNS], unknown[1 << MAX_BRANCH_SIGNS];
	int		n_signs = 0;
	int		i, j, k, n, all_on, all_off;
	int		equal[MAX_BRANCH_SIGNS], opposite[MAX_BRANCH_SIGNS];
	token_type	replacement[3];
	int		modified = false;
	approx_type	root;

	if (!solved_equation(en) || lhs[en][0].token.variable != v || n_lhs[orig] <= 0 || n_rhs[orig] <= 0)
		return false;
	for (i = 0; i < n_rhs[en]; i += 2) {
		if (rhs[en][i].kind != VARIABLE || (rhs[en][i].token.variable & VAR_MASK) != SIGN
		    || var_in_equation(orig, rhs[en][i].token.variable))
			continue;
		for (j = 0; j < n_signs && signs[j] != rhs[en][i].token.variable; j++)
			;
		if (j < n_signs)
			continue;
		if (n_signs >= MAX_BRANCH_SIGNS)
			return false;
		signs[n_signs++] = rhs[en][i].token.variable;
	}
	if (n_signs == 0)
		return false;
	for (j = 0; j < n_signs; j++) {
		while (remove_signed_abs(rhs[en], &n_rhs[en], signs[j]))
			modified = true;
	}
	s.n_values = 0;
	s.values[s.n_values++].v = v;
	for (j = 0; j < n_signs; j++) {
		s.values[s.n_values].d.error = 0.0;
		s.values[s.n_values++].v = signs[j];
	}
	if (!start_samples(&s, orig, 1 + n_signs) || !collect_vars(rhs[en], n_rhs[en], s.values, &s.n_values))
		return modified;
	n = 1 << n_signs;
	CLEAR_ARRAY(passed);
	CLEAR_ARRAY(failed);
	CLEAR_ARRAY(unknown);
	do {
/* Done when each combination is known to work or to fail: */
		for (j = 0; j < n && (passed[j] || (failed[j] >= BRANCH_FAILURES && failed[j] >= unknown[j])); j++)
			;
		if (j >= n || !next_sample(&s))
			break;
		for (j = 0; j < n; j++) {
			for (i = 0; i < n_signs; i++) {
				s.values[1+i].d.value = ((j >> i) & 1) ? 1.0 : -1.0;
			}
			root = eval_expr(rhs[en], n_rhs[en], s.values, s.n_values);
			s.work += n_rhs[en];
			if (!isfinite(root.value))
				continue;	/* no real solution at this point */
			s.work += n_lhs[orig] + n_rhs[orig];
			switch (test_root(orig, root, s.values, s.n_values)) {
			case ROOT_HOLDS:
			case ROOT_LIKELY:
				passed[j]++;
				break;
			case ROOT_FAILS:
				failed[j]++;
				break;
			case ROOT_UNKNOWN:
				unknown[j]++;
				break;
			}
		}
	} while (true);
	errno = 0;
	all_on = all_off = n - 1;
	for (i = 0; i < n_signs; i++) {
		equal[i] = opposite[i] = n - 1;
	}
	for (j = k = 0; j < n; j++) {
		if (passed[j] || failed[j] < BRANCH_FAILURES || failed[j] < unknown[j]) {
			all_on &= j;
			all_off &= ~j;
			for (i = 0; i < n_signs; i++) {
				equal[i] &= ((j >> i) & 1) ? j : ~j;
				opposite[i] &= ((j >> i) & 1) ? ~j : j;
			}
			k += (passed[j] != 0);
		}
	}
	if (k == 0)
		return modified;	/* nothing is known to be a solution */
	for (i = 0; i < n_signs; i++) {
/* Replace the sign variable by its value, or by a previous sign variable that always is the same or the opposite: */
		replacement[0] = one_token;
		k = 0;
		if ((all_on >> i) & 1) {
			k = 1;
		} else if ((all_off >> i) & 1) {
			k = -1;
		} else {
			for (j = 0; j < i && k == 0; j++) {
				if ((equal[i] >> j) & 1)
					k = 1;
				else if ((opposite[i] >> j) & 1)
					k = -1;
				if (k) {
					replacement[0].kind = VARIABLE;
					replacement[0].token.variable = signs[j];
				}
			}
		}
		if (k == 0)
			continue;
		replacement[0].level = (k < 0) ? 1 : 0;	/* relative to the variable */
		replacement[1].level = 1;
		replacement[1].kind = OPERATOR;
		replacement[1].token.operatr = TIMES;
		replacement[2] = one_token;
		replacement[2].level = 1;
		replacement[2].token.constant = -1.0;
		subst_var_with_exp(rhs[en], &n_rhs[en], replacement, (k < 0) ? 3 : 1, signs[i]);
		modified = true;
		debug_string(0, _("Removed a root that does not satisfy the original equation."));
	}
	return modified;
}
#endif

#if	LIBRARY

#define	MAX_ROOT_SIGNS	6	/* maximum number of sign variables handled in find_roots(), see MAX_ROOTS */
#define	ROOT_POINTS	100	/* number of points at which each root is tried */
#define	ROOT_PASSES	4	/* number of points at which a root has to be accurate to be trusted */

typedef struct {		/* the outcome of one attempt to solve an equation */
	int		en;		/* the equation */
	long		v;		/* the variable to solve for */
	int		simplify;	/* true to simplify the equation first */
	int		raw;		/* true if the solution shall not be simplified */
	int		result;		/* number of roots, or one of the ROOTS_* values */
	int		solved;		/* true if there was a solution, right or not */
	int		too_large;	/* true if the reason for the failure was the size of an expression */
	root_type	roots[MAX_ROOTS];
	int		n_roots;	/* same as the result, if that is a number of roots */
	int		tried;		/* number of points where the wanted value of the variable is known, */
	int		covered;	/* and where it is one of the roots */
} attempt_type;

/*
 * Add the solution in equation space "en" to the roots, unless it is there already.
 * The equation space is freed then.
 */
static void
add_root (attempt_type *a, int en)
{
	int	i;
	int	diff_sign;

	for (i = 0; i < a->n_roots; i++) {
		if (se_compare(rhs[a->roots[i].en], n_rhs[a->roots[i].en], rhs[en], n_rhs[en], &diff_sign) && !diff_sign)
			break;
	}
	if (i < a->n_roots || i >= MAX_ROOTS
	    || exp_contains_infinity(rhs[en], n_rhs[en]) || exp_contains_nan(rhs[en], n_rhs[en])) {
		n_lhs[en] = 0;
		n_rhs[en] = 0;
		return;
	}
	memset(&a->roots[i], 0, sizeof(a->roots[i]));
	a->roots[i].en = en;
	a->n_roots++;
}

/*
 * Split the solution in equation space "en" into its roots,
 * one for each combination of its sign variables.
 *
 * Return false if there are too many.
 */
static int
split_roots (attempt_type *a, int en)
{
	long	signs[MAX_ROOT_SIGNS];
	int	n_signs = 0;
	int	i, j, k;
	int	root_en;

	for (i = 0; i < n_rhs[en]; i += 2) {
		if (rhs[en][i].kind != VARIABLE || (rhs[en][i].token.variable & VAR_MASK) != SIGN)
			continue;
		for (j = 0; j < n_signs && signs[j] != rhs[en][i].token.variable; j++)
			;
		if (j < n_signs)
			continue;
		if (n_signs >= MAX_ROOT_SIGNS)
			return false;
		signs[n_signs++] = rhs[en][i].token.variable;
	}
	for (j = 0; j < n_signs; j++) {
		while (remove_signed_abs(rhs[en], &n_rhs[en], signs[j]))
			;
	}
	for (k = 0; k < (1 << n_signs); k++) {
		root_en = next_espace();
		copy_espace(en, root_en);
		for (i = 0; i < n_rhs[root_en]; i += 2) {
			if (rhs[root_en][i].kind != VARIABLE)
				continue;
			for (j = 0; j < n_signs; j++) {
				if (rhs[root_en][i].token.variable == signs[j]) {
					rhs[root_en][i].kind = CONSTANT;
					rhs[root_en][i].token.constant = ((k >> j) & 1) ? -1.0 : 1.0;
					break;
				}
			}
		}
		if (n_signs || found_var(rhs[root_en], n_rhs[root_en], IMAGINARY)) {
			simpa_repeat_side(rhs[root_en], &n_rhs[root_en], true, false);
		}
		if (found_var(rhs[root_en], n_rhs[root_en], IMAGINARY)) {
/* i*u^.5 is real for negative u, make it (-u)^.5: */
			simp_i(rhs[root_en], &n_rhs[root_en]);
		}
		add_root(a, root_en);
	}
	return true;
}

/*
 * Return true if root "a" should be preferred to "b". Differences that might be by chance don't count.
 */
static int
better_root (const root_type *a, const root_type *b)
{
	double	margin;

	margin = 3.0 * sqrt((double) (a->hits + b->hits));
	if (fabs((double) (a->hits - b->hits)) > margin)
		return a->hits > b->hits;
	margin = 3.0 * sqrt((double) (a->positive + b->positive));
	return a->positive - b->positive > margin;
}

/*
 * Return true if equation space "en" is solved for "v", in either direction.
 */
static int
is_solved_for (int en, long v)
{
	return (n_lhs[en] == 1 && lhs[en][0].kind == VARIABLE && lhs[en][0].token.variable == v && !found_var(rhs[en], n_rhs[en], v))
	    || (n_rhs[en] == 1 && rhs[en][0].kind == VARIABLE && rhs[en][0].token.variable == v && !found_var(lhs[en], n_lhs[en], v));
}

/*
 * Try each root at many points, and keep only those that work.
 * This also puts the root first that is needed most often if all variables are positive.
 */
static void
check_roots (attempt_type *a)
{
	sampler_type	s;
	approx_type	root[MAX_ROOTS];
	char		same[MAX_ROOTS][MAX_ROOTS], compared[MAX_ROOTS][MAX_ROOTS];
	root_type	*roots = a->roots;
	root_type	tmp;
	int		n_roots = a->n_roots;
	int		i, j, n, hit, trusted, real, points;
	int		outside[MAX_ROOTS];	/* number of points at which a root is negative, but the variable is not */
	double		wanted;

	memset(outside, 0, sizeof(outside));
	trusted = is_solved_for(a->en, a->v);	/* only simplified */
	a->n_roots = 0;
	s.n_values = 0;
	s.values[s.n_values++].v = a->v;
	if (!start_samples(&s, a->en, 1))
		error_huge();
	points = s.n_constants ? 3 * ROOT_POINTS : ROOT_POINTS;
	n = s.n_values;
	for (i = 0; i < n_roots; i++) {
/* a variable that is not in the equation, stands for any integer */
		if (!collect_vars(rhs[roots[i].en], n_rhs[roots[i].en], s.values, &s.n_values) || s.n_values > n)
			return;
	}
	memset(same, true, sizeof(same));
	memset(compared, false, sizeof(compared));
	for (;;) {
		for (i = 0; i < n_roots; i++) {
			n = roots[i].passed + roots[i].likely;
			if (roots[i].passed < points && roots[i].likely < 4 * points && (n || roots[i].failed < 4 * ROOT_POINTS || roots[i].failed < roots[i].unknown))
				break;
			if (n && s.given && roots[i].failed && !roots[i].found)
				break;
		}
		if (i >= n_roots || (s.n_values == 1 && s.count >= ROOT_POINTS / 2) || !next_sample(&s))
			break;		/* without other variables, all points are the same */
		wanted = s.wanted;
		hit = false;
		real = false;
		if (trusted) {
			if (n_lhs[a->en] == 1 && lhs[a->en][0].kind == VARIABLE && lhs[a->en][0].token.variable == a->v)
				real = !isnan(eval_expr(rhs[a->en], n_rhs[a->en], s.values, s.n_values).value);
			else
				real = !isnan(eval_expr(lhs[a->en], n_lhs[a->en], s.values, s.n_values).value);
		}
		for (i = 0; i < n_roots; i++) {
			n = roots[i].en;
			out_of_range = false;
			root[i] = eval_expr(rhs[n], n_rhs[n], s.values, s.n_values);
			s.work += n_rhs[n];
			if (real && isnan(root[i].value) && !out_of_range)
				roots[i].lost++;
			for (j = 0; j < i; j++) {
				if (isfinite(root[i].value) ? !(fabs(root[i].value - root[j].value) <= 8.0 * (root[i].error + root[j].error))
				    : isfinite(root[j].value))
					same[j][i] = false;
				else if (root[i].value == root[j].value
				    || root[i].error + root[j].error <= 1.0e-3 * (fabs(root[i].value) + fabs(root[j].value)))
					compared[j][i] = true;
			}
			if (fabs(root[i].value - wanted) <= 1.0e-6 * fabs(wanted) && root[i].error <= 1.0e-6 * fabs(wanted)) {
				roots[i].found++;
				hit = true;
			}
		}
		if (!isnan(wanted)) {
			a->tried++;
			a->covered += hit;
		}
		for (i = 0; i < n_roots; i++) {
			if (!isfinite(root[i].value))
				continue;	/* no real solution at this point */
			if (root[i].value < -8.0 * root[i].error && is_positive_var(a->v)) {	/* 0 may be a tiny number */
				outside[i]++;
				continue;
			}
			s.work += n_lhs[a->en] + n_rhs[a->en];
			switch (test_root(a->en, root[i], s.values, s.n_values)) {
			case ROOT_HOLDS:
				roots[i].passed++;
				if (s.positive && root[i].value > 0.0)
					roots[i].positive++;
				if (s.positive && (isnan(wanted) ? (s.given == 0 && root[i].value > 0.0)
				    : fabs(root[i].value - wanted) <= 8.0 * root[i].error + 1.0e-9 * fabs(wanted)))
					roots[i].hits++;
				break;
			case ROOT_LIKELY:
				roots[i].likely++;
				break;
			case ROOT_FAILS:
				roots[i].failed++;
				break;
			case ROOT_NOT_REAL:
				roots[i].not_real++;
				break;
			case ROOT_UNKNOWN:
				roots[i].unknown++;
				break;
			}
		}
	}
	errno = 0;
	for (i = 0; i < n_roots; i++) {
		if (found_var(rhs[roots[i].en], n_rhs[roots[i].en], IMAGINARY)
		    || exp_contains_infinity(rhs[roots[i].en], n_rhs[roots[i].en]))
			roots[i].lost++;
		roots[i].conditional = (roots[i].failed || roots[i].not_real || roots[i].lost || outside[i] || roots[i].inexact);
		for (j = 0; j < i && !(same[j][i] && compared[j][i]); j++)
			;
/* With large numbers, a false root might pass because it makes no difference, so it must have been wanted once: */
		if (j < i || (roots[i].strict && roots[i].failed) || (outside[i] && roots[i].passed + roots[i].likely == 0)
		    || !(trusted || (roots[i].passed >= ROOT_PASSES && (!s.given || !roots[i].failed || roots[i].found))
		    || (roots[i].failed == 0 && roots[i].passed + roots[i].likely >= ROOT_PASSES))) {
			n_lhs[roots[i].en] = 0;
			n_rhs[roots[i].en] = 0;
			continue;
		}
/* insertion sort, keeps the order if the difference might be by chance: */
		tmp = roots[i];
		for (j = a->n_roots++; j > 0 && better_root(&tmp, &roots[j-1]); j--)
			roots[j] = roots[j-1];
		roots[j] = tmp;
	}
}

/*
 * Return true if it is wrong that any value (ROOTS_ANY) or no value (ROOTS_NONE) solves the equation.
 */
static int
wrong_claim (const attempt_type *a, int claim)
{
	sampler_type	s;
	approx_type	root;
	int		n;

	s.n_values = 0;
	s.values[s.n_values++].v = a->v;
	if (!start_samples(&s, a->en, 1))
		error_huge();
	for (n = 0; n < 4 * ROOT_POINTS && next_sample(&s); n++) {
		root.value = s.values[0].d.value;
		root.error = 0.0;
		if (claim == ROOTS_NONE) {
/* a value that solves it, when most others don't, is a solution */
			if (isnan(s.wanted) || test_root(a->en, root, s.values, s.n_values) != ROOT_HOLDS)
				continue;
			root.value *= 1.5;
		}
		if (test_root(a->en, root, s.values, s.n_values) == ROOT_FAILS)
			return true;
		s.work += 2 * (n_lhs[a->en] + n_rhs[a->en]);
	}
	return false;
}

/*
 * Run a task that may fail. If "budget" is not 0, it is optional and may spend only that much additional
 * effort. Then it is no error to reach the effort limit, and the effort does not count.
 *
 * Return true if it was completed.
 */
static int
try_task (void (*task)(attempt_type *), attempt_type *a, unsigned long budget)
{
	jmp_buf		save_save;
	unsigned long	save_limit = work_limit;
	unsigned long	save_done = work_done;
	int		code, limited, mark = inferred_mark();

	if (budget && (work_limit == 0 || work_done + budget < work_limit))
		work_limit = work_done + budget;
	blt(save_save, jmp_save, sizeof(jmp_save));
	if ((code = setjmp(jmp_save)) == 0) {
		(*task)(a);
	}
	limited = (budget && work_limit && work_done > work_limit);
	work_limit = save_limit;
	if (limited)
		work_done = save_done;
	blt(jmp_save, save_save, sizeof(jmp_save));
	if (code) {
		a->too_large = (code == 3 || code == 14);
		partial_flag = true;	/* might have been changed temporarily */
		symb_flag = false;
		approximate_roots = false;
		forget_inferred(mark);
		if (code == 13 && !limited)
			longjmp(jmp_save, code);
	}
	return code == 0;
}

/*
 * Return the number of roots that fail or are not real somewhere. If the equation is solved already,
 * this is the number of wrong simplifications, for example if (a*b)^.5 became a^.5*b^.5 with a and b negative.
 * Without a single point that confirms it, a simplification is not trusted either.
 */
static int
failed_roots (const attempt_type *a)
{
	int	i, n = 0;

	for (i = 0; i < a->n_roots; i++)
		n += (a->roots[i].failed || a->roots[i].lost || (!a->raw && a->roots[i].passed + a->roots[i].likely == 0));
	return n;
}

/*
 * Solve the equation and check the roots.
 */
static void
solve_attempt (attempt_type *a)
{
	int		work, en, i, diff_sign;
	token_type	want;

	work = next_espace();
	copy_espace(a->en, work);
	repeat_flag = true;
	if (a->simplify) {
		simpa_repeat(work, false, false);
		if (se_compare(lhs[work], n_lhs[work], lhs[a->en], n_lhs[a->en], &diff_sign) && !diff_sign
		    && se_compare(rhs[work], n_rhs[work], rhs[a->en], n_rhs[a->en], &diff_sign) && !diff_sign)
			return;		/* same as without */
	}
	want.level = 1;
	want.kind = VARIABLE;
	want.token.variable = a->v;
	if (a->raw && is_solved_for(a->en, a->v)) {
		a->solved = true;
/* use the other side as it is */
		if (n_lhs[work] != 1 || lhs[work][0].kind != VARIABLE || lhs[work][0].token.variable != a->v) {
			blt(rhs[work], lhs[work], n_lhs[work] * sizeof(token_type));
			n_rhs[work] = n_lhs[work];
			lhs[work][0] = want;
			n_lhs[work] = 1;
		}
		simp_trivial(rhs[work], &n_rhs[work]);
		en = next_espace();
		copy_espace(work, en);
		if (is_rational_zero(rhs[en], n_rhs[en])) {	/* before anything is transformed, which can lose that */
			n_rhs[en] = 0;
			put_constant(rhs[en], &n_rhs[en], 0.0, 1);
		}
		simp_loop(rhs[en], &n_rhs[en]);
		add_root(a, en);
		check_roots(a);
		if (a->n_roots == 0 || failed_roots(a) || a->roots[0].passed + a->roots[0].likely == 0) {
			memset(a->roots, 0, sizeof(a->roots[0]));
			a->n_roots = a->tried = a->covered = 0;
			add_root(a, work);
			check_roots(a);
		}
		a->result = a->n_roots ? a->n_roots : ROOTS_FALSE;
		return;
	}
	n_other_solutions = 0;
	solved_inexact = false;
	i = solve_sub(&want, 1, lhs[work], &n_lhs[work], rhs[work], &n_rhs[work]);
	if (i <= 0) {
		if (i == ROOTS_UNSOLVED || !wrong_claim(a, i))
			a->result = i;
		return;
	}
	a->solved = true;
	if (a->raw)
		simp_loop(rhs[work], &n_rhs[work]);
	else
		simpa_repeat(work, true, false);
	if (!solved_equation(work) || lhs[work][0].token.variable != a->v || !split_roots(a, work))
		return;
	for (en = 0; en < a->n_roots; en++)
		a->roots[en].inexact = solved_inexact;
	if (i > 1) {
/* the solution 0 was removed while solving */
		en = next_espace();
		lhs[en][0] = want;
		n_lhs[en] = 1;
		rhs[en][0] = zero_token;
		n_rhs[en] = 1;
		add_root(a, en);
	}
	for (i = n_other_solutions - 1; i >= 0; i--) {
		simp_loop(rhs[other_solutions[i]], &n_rhs[other_solutions[i]]);
		en = a->n_roots;
		split_roots(a, other_solutions[i]);
		for (; en < a->n_roots; en++) {
			a->roots[en].strict = other_strict[i];
			a->roots[en].inexact = other_inexact[i];
		}
	}
	if (a->n_roots) {
		check_roots(a);
		a->result = a->n_roots ? a->n_roots : ROOTS_FALSE;
	}
}

/*
 * Simplify the roots as much as possible.
 */
static void
simplify_roots (attempt_type *a)
{
	int	i, en, inexact;

	repeat_flag = true;
	for (i = 0; i < a->n_roots; i++) {
		en = next_espace();
		copy_espace(a->roots[i].en, en);
		simpa_repeat_side(rhs[en], &n_rhs[en], false, false);
		inexact = a->roots[i].inexact;
		memset(&a->roots[i], 0, sizeof(a->roots[i]));
		a->roots[i].en = en;
		a->roots[i].inexact = inexact;
	}
	check_roots(a);
}

/*
 * Return the number of tokens in all roots.
 */
static int
roots_size (const attempt_type *a)
{
	int	i, n = 0;

	for (i = 0; i < a->n_roots; i++)
		n += n_rhs[a->roots[i].en];
	return n;
}

/*
 * Return the part of the points where the wanted value of the variable is known, at which it is one of the roots.
 * These are the same points for every attempt.
 */
static double
coverage (const attempt_type *a)
{
	sampler_type	s;
	approx_type	root;
	int		i, n = 0, covered = 0;

	s.n_values = 0;
	s.values[s.n_values++].v = a->v;
	if (!start_samples(&s, a->en, 1))
		return 0.0;
	while (n < 2 * ROOT_POINTS && next_sample(&s) && (s.given || s.count < ROOT_POINTS)) {
		if (isnan(s.wanted))
			continue;
		n++;
		for (i = 0; i < a->n_roots; i++) {
			root = eval_expr(rhs[a->roots[i].en], n_rhs[a->roots[i].en], s.values, s.n_values);
			s.work += n_rhs[a->roots[i].en];
			if (fabs(root.value - s.wanted) <= 1.0e-6 * fabs(s.wanted) && root.error <= 1.0e-6 * fabs(s.wanted)) {
				covered++;
				break;
			}
		}
	}
	return n ? (double) covered / n : 1.0;
}

/*
 * Return true if attempt "a" was more successful than attempt "b", or the same with less text.
 */
static int
better_attempt (const attempt_type *a, const attempt_type *b)
{
	double	d;

	if (a->n_roots == 0 || b->n_roots == 0)
		return a->n_roots > b->n_roots;
	if (is_solved_for(a->en, a->v) && failed_roots(a) != failed_roots(b))
		return failed_roots(a) < failed_roots(b);
	d = coverage(a) - coverage(b);
	if (fabs(d) > .02)
		return d > 0.0;
	return roots_size(a) < roots_size(b);
}

/*
 * Free all equation spaces except those of the equation and the roots.
 */
static void
keep_roots (const attempt_type *a)
{
	int	i, j;

	for (i = 0; i < n_equations; i++) {
		if (i == a->en)
			continue;
		for (j = 0; j < a->n_roots && a->roots[j].en != i; j++)
			;
		if (j >= a->n_roots) {
			n_lhs[i] = 0;
			n_rhs[i] = 0;
		}
	}
}

static void
start_attempt (attempt_type *a, int en, long v, int simplify)
{
	memset(a, 0, sizeof(*a));
	a->en = en;
	a->v = v;
	a->simplify = simplify;
	a->result = ROOTS_UNSOLVED;
}

/*
 * Solve the equation in equation space "en" for variable "v".
 * Every real root is stored in an equation space of its own.
 * All other equation spaces are lost.
 *
 * The symbolic verification of the solve command is not used here, because it only
 * accepts roots that hold for all values of the variables. Instead, the roots are tried
 * at many points, taking the rounding errors into account.
 *
 * Return the number of roots stored in roots[MAX_ROOTS], or one of the ROOTS_* values.
 */
int
find_roots (int en, long v, root_type *roots)
{
	attempt_type	best, other;
	unsigned long	start = work_done;
	int		too_large;

/* What is in a logarithm has to be positive for the equation to be real, so this is no assumption: */
	while (infer_positive(lhs[en], n_lhs[en]) | infer_positive(rhs[en], n_rhs[en]))
		;
/* First without simplifying the solution, which might take much longer. All else is only to get a better one. */
	start_attempt(&best, en, v, false);
	best.raw = true;
	if (!try_task(solve_attempt, &best, 0))
		best.n_roots = 0;
	too_large = best.too_large;
	keep_roots(&best);
	if (best.result == ROOTS_ANY || best.result == ROOTS_NONE)
		return best.result;
	if (best.solved) {
		start_attempt(&other, en, v, false);
		if (try_task(solve_attempt, &other, best.n_roots ? 10 * (work_done - start) + 100000 : 0)
		    && !better_attempt(&best, &other))
			best = other;
		too_large |= other.too_large;
		keep_roots(&best);
	}
/*
 * Some equations can only be solved after simplifying them, for others that makes it more difficult.
 * So use the better one of both results, unless the first is already as good as it gets.
 */
	if (best.n_roots == 0 || best.covered < best.tried || failed_roots(&best) || roots_size(&best) > n_lhs[en] + n_rhs[en]) {
		start_attempt(&other, en, v, true);
		if (!try_task(solve_attempt, &other, best.n_roots ? 10 * (work_done - start) + 10000 : 0))
			other.n_roots = 0;
		too_large |= other.too_large;
		if (best.n_roots == 0 && other.result != ROOTS_UNSOLVED)
			best.result = other.result;
		if (better_attempt(&other, &best))
			best = other;
		keep_roots(&best);
	}
	if (best.n_roots == 0) {
		if (too_large && best.result >= ROOTS_UNSOLVED)
			error_huge();
		return min(best.result, ROOTS_UNSOLVED);
	}
	if (best.simplify && best.covered < best.tried && !is_solved_for(en, v)) {
/* Simplifying might have split a root of a fraction, which makes it not real if both parts are negative. */
		start_attempt(&other, en, v, true);
		other.raw = true;
		if (try_task(solve_attempt, &other, 10 * (work_done - start) + 10000) && better_attempt(&other, &best))
			best = other;
		keep_roots(&best);
	}
	other = best;
	other.raw = false;
	other.tried = other.covered = 0;
/* Large fractions take that long to simplify, however little it was to solve for the variable: */
	if (try_task(simplify_roots, &other, 10 * (work_done - start) + 500000)
	    && other.n_roots >= best.n_roots && better_attempt(&other, &best))
		best = other;
	keep_roots(&best);
	memcpy(roots, best.roots, best.n_roots * sizeof(roots[0]));
	return best.n_roots;
}

#endif
