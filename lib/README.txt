                       Mathomatic Symbolic Math Library
                       --------------------------------

This directory contains the interface "mathomatic.h", its implementation
"lib.c", and the programs "example.c" and "testmain.c" for the Mathomatic
symbolic math library. With this library any C or C++ program can read
relations between real variables, and solve them for each variable.

Mathomatic is released under the GNU Lesser General Public License, so that
even closed-source software can make use of it. The interface in this
directory, and all else that was added since version 17, is under the
Zero-Clause BSD license, see the file "COPYING.0BSD".

The following reads a relation and solves it for the variable with number 2:

    const char *names[] = { "F", "S", "R", "T", NULL };
    matho_error error;
    matho_relation *relation;
    const matho_expression *root;

    relation = matho_relation_new("F = S*exp(R*T)", names, &error);
    if (relation == NULL)
        printf("%s\n", error.message);
    for (root = matho_solve(relation, 2, &error); root; root = matho_next(root))
        printf("R = %s\n", matho_text(root));
    matho_relation_free(relation);

This displays:

	R = ln(F/S)/T

A solution can also be converted to C, Java, or Python source code with
matho_code(), or calculated with matho_value(). If there is no formula for a
variable, matho_root() finds the value numerically with Newton's method, from
matho_residual() and its matho_derivative(). Several relations are solved
together with matho_solve_system(). All functions are described in the file
"mathomatic.h" and the man page "mathomatic.3".

What a program can rely on:

 - The library writes nothing to stdout, stderr, or any other file, installs
   no signal handlers, never calls exit(3), and doesn't depend on the locale.
 - Input that is not completely understood is an error with a message and the
   position in the text. A list of the allowed variables can be given.
 - All roots were checked numerically. If a root satisfies the relation only
   for some values of the other variables, matho_conditional() tells so.
 - All results stay valid until the relation they belong to is freed.
 - The effort of each call is limited, see matho_limit(). The same input has
   the same outcome on every computer.

There is only one symbolic math engine per process, because most of its data
is global. So only one thread at a time may call a function with a
"matho_error" argument. Results can be used by any thread at any time.

The Mathomatic commands are not available in this library, they are only in
the interactive program.

To compile the library and its test program, type "make" while in this "lib"
directory. This will create the static library "libmathomatic.a" and the test
executable "testmain", which reads relations and solves them for all their
variables. "make example" creates the example program.

To do a system install of the development library "libmathomatic.a", the C
header file "mathomatic.h", and the man page, type:

	make flush
	make
	sudo make install

and enter your password. Link your program with "libmathomatic.a" by using
"-lmathomatic -lm" at the end of the ld linker command line.

For a shared library, compile all source files except "main.c" with
-DLIBRARY=1 -DSHARED_LIB=1. Only the functions in "mathomatic.h" are exported
if gcc's option -fvisibility=hidden is used.

"../tests/lib_test.sh" compiles and tests the library. It solves typical and
random relations, checks every root and the generated code numerically, and
fails if the score is worse than the one recorded in "../tests/lib_score.txt".

Please define the C preprocessor name HANDHELD=1 when compiling this library
for handheld computing devices and other small computing devices, for reduced
memory usage.

Please read the file "../README.txt" for more developer information.
