/*
 * Example of using the Mathomatic symbolic math library.
 * Solves a relation for each of its variables and displays the solutions,
 * also as C code and as a number.
 */

#include <stdio.h>
#include "mathomatic.h"

int
main(void)
{
	static const char	*const names[] = { "F", "S", "R", "T", NULL };	/* the variables that may be used */
	static const char	*const code_names[] = { "x[0]", "x[1]", "x[2]", "x[3]" };
	static const double	values[] = { 105.0, 100.0, 0.05, 0.9758 };	/* in the same order */
	matho_error		error;
	matho_relation		*relation;
	const matho_expression	*root;
	int			i;

	relation = matho_relation_new("F = S*exp(R*T)", names, &error);
	if (relation == NULL) {
		printf("Error at position %d: %s\n", error.position, error.message);
		return 1;
	}
	for (i = 0; i < matho_variable_count(relation); i++) {
		root = matho_solve(relation, i, &error);
		if (root == NULL)
			printf("%s: %s\n", names[i], error.message);
		for (; root; root = matho_next(root)) {
			printf("%s = %s\n", names[i], matho_text(root));
			printf("\tx[%d] = %s;\n", i, matho_code(root, MATHO_C, code_names, NULL));
			printf("\t%g\n", matho_value(root, values));
		}
	}
	matho_relation_free(relation);
	return 0;
}
