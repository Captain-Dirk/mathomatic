/*
 * For each line of the input, an expression in X, A and B, print what the library makes of it:
 * the root of "Y = expression" for Y. Part of the comparison in compare.py, see TESTING.md.
 */

#include <stdio.h>
#include <string.h>
#include "mathomatic.h"

int
main(void)
{
	static const char	*const names[] = { "Y", "X", "A", "B", NULL };
	char			line[4000], relation[4100];
	matho_error		error;
	matho_relation		*r;
	const matho_expression	*root;

	while (fgets(line, sizeof(line), stdin)) {
		line[strcspn(line, "\n")] = '\0';
		snprintf(relation, sizeof(relation), "Y=%s", line);
		r = matho_relation_new(relation, names, &error);
		root = matho_solve(r, 0, &error);
		printf("%s\n", root ? matho_text(root) : "ERROR");
		matho_relation_free(r);
	}
	return 0;
}
