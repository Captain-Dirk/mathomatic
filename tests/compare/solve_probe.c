/*
 * For each line "relation|variable" of the input, print the roots that the library has for the variable.
 * A third part, "relation|variable|A,B", names the variables that are positive.
 * Part of the comparison in compare.py, see TESTING.md.
 */

#include <stdio.h>
#include <string.h>
#include "mathomatic.h"

int
main(void)
{
	char			line[4000], *variable, *positive, *cp;
	const char		*name;
	matho_error		error;
	matho_relation		*r;
	const matho_expression	*root;
	size_t			len;
	int			i, v;

	while (fgets(line, sizeof(line), stdin)) {
		line[strcspn(line, "\n")] = '\0';
		if ((variable = strchr(line, '|')) == NULL)
			continue;
		*variable++ = '\0';
		if ((positive = strchr(variable, '|')) != NULL)
			*positive++ = '\0';
		printf("%s  for %s:\n", line, variable);
		r = matho_relation_new(line, NULL, &error);
		if (r == NULL) {
			printf("   status %d: %s\n", error.status, error.message);
			continue;
		}
		for (i = 0, v = -1; i < matho_variable_count(r); i++) {
			name = matho_variable_name(r, i);
			len = strlen(name);
			if (strcmp(name, variable) == 0)
				v = i;
			for (cp = positive; cp && (cp = strstr(cp, name)) != NULL; cp++) {
				if ((cp == positive || cp[-1] == ',') && (cp[len] == '\0' || cp[len] == ','))
					matho_positive(r, i, 1);
			}
		}
		root = matho_solve(r, v, &error);
		if (root == NULL)
			printf("   status %d: %s\n", error.status, error.message);
		for (; root; root = matho_next(root))
			printf("   %s%s\n", matho_text(root), matho_conditional(root) ? "   [conditional]" : "");
		matho_relation_free(r);
	}
	return 0;
}
