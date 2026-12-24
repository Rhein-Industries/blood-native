/* What the C library of Visual Studio has and that of MinGW-w64 does not, for a program that Blood
 * translated for the former. */
#include <stdlib.h>
char ***__p__environ(void) { return &_environ; }
