/* plmain.c: panlink's command line, on modern computers. That for Panos is in panos/plpanos.c */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pl.h"

/* In two, since C89 promises only 509 characters */
static const char usage[] =
    "usage: panlink [-o OUTPUT] OBJECT ... [-l LIBRARY] ...\n"
    "\n"
    "Links Acorn 32000 object files (-aof) to a program for Panos (-rif).\n"
    "\n"
    "  -o OUTPUT    the name of the program. Otherwise it is that of the first object, with .rif\n"
    "  -l LIBRARY   take what is needed from this library. They are searched in order, after the objects\n"
    "  -m MAP       write a map to this file: where every module, area and symbol is\n"
    "  -V           print the version\n"
    "\n";
static const char advice[] =
    "A C program needs Acorn's libraries C, Pas and Panos, from the directory PanosLib of Panos's disc.\n";

/* FILE.aof gives FILE.rif, in the same directory */
static char *default_output(const char *object)
{
	char *name = get_memory(strlen(object) + 5), *dot, *slash;

	strcpy(name, object);
	dot = strrchr(name, '.');
	slash = strrchr(name, '/');
#ifdef _WIN32
	if (strrchr(name, '\\') > slash)
		slash = strrchr(name, '\\');
#endif
	if (dot && dot > name && (slash == NULL || dot > slash + 1))
		*dot = 0;
	return strcat(name, ".rif");
}

int main(int argc, char **argv)
{
	const char *output = NULL, *map = NULL;
	struct file **files = get_memory(argc * sizeof *files), **objects = files, **libraries = get_memory(argc * sizeof *libraries), *f;
	int i, object_count = 0, library_count = 0;

	for (i = 1; i < argc; i++) {
		const char *a = argv[i];

		if (strcmp(a, "-h") == 0 || strcmp(a, "--help") == 0) {
			fputs(usage, stdout);
			fputs(advice, stdout);
			return 0;
		}
		if (strcmp(a, "-V") == 0 || strcmp(a, "--version") == 0) {
			puts("panlink " PANLINK_VERSION);
			return 0;
		}
		if (strcmp(a, "-o") == 0 || strcmp(a, "-l") == 0 || strcmp(a, "-m") == 0) {
			if (++i == argc)
				fatal("%s needs a file name after it", a);
			if (a[1] == 'o') {
				output = argv[i];
				continue;
			}
			if (a[1] == 'm') {
				map = argv[i];
				continue;
			}
		} else if (a[0] == '-')
			fatal("there is no option %s; panlink -h lists them", a);
		f = get_memory(sizeof *f);
		f->filename = argv[i];
		if ((f->library = a[0] == '-') != 0)
			libraries[library_count++] = f;
		else
			objects[object_count++] = f;
	}
	if (object_count == 0) {
		fputs(usage, stderr);
		fputs(advice, stderr);
		return 2;
	}
	if (output == NULL)
		output = default_output(objects[0]->filename);
	for (i = 0; i < library_count; i++)
		files[object_count + i] = libraries[i];
	return link_files(files, object_count + library_count, output, map) != 0;
}
