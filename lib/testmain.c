/*
 * Test program for the Mathomatic symbolic math library.
 *
 * Reads relations like "Y = A*X^2 + B" from standard input, one per line,
 * and solves each of them for all its variables.
 */

#include <stdio.h>
#include <string.h>
#include "mathomatic.h"

int
main(void)
{
	char			line[10000];
	matho_error		error;
	matho_relation		*relation;
	const matho_expression	*root;
	int			i;

	printf("Mathomatic library version %s\n", matho_version());
	printf("Enter relations, or press the EOF character (Control-D) to exit.\n");
	for (;;) {
		printf("-> ");
		fflush(stdout);
		if (fgets(line, sizeof(line), stdin) == NULL)
			break;
		line[strcspn(line, "\r\n")] = '\0';
		if (line[0] == '\0')
			continue;
		relation = matho_relation_new(line, NULL, &error);
		if (relation == NULL) {
			if (error.position >= 0)
				printf("%*s^\n", error.position + 3, "");
			printf("%s\n", error.message);
			continue;
		}
		for (i = 0; i < matho_variable_count(relation); i++) {
			root = matho_solve(relation, i, &error);
			if (root == NULL)
				printf("%s: %s\n", matho_variable_name(relation, i), error.message);
			for (; root; root = matho_next(root)) {
				printf("%s = %s%s\n", matho_variable_name(relation, i), matho_text(root),
				    matho_conditional(root) ? "\t(not for all values)" : "");
				printf("\t%s\n", matho_code(root, MATHO_C, NULL, &error));
			}
		}
		matho_relation_free(relation);
	}
	matho_cleanup();	/* not required, but helps to find memory leaks */
	printf("\n");
	return 0;
}
