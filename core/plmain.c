/* plmain.c: panlink's command line, files, memory and messages */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pl.h"

#define VERSION "0.1.0"

int errors;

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

/* Memory is cleared, and never given back */
void *get_memory(size_t size)
{
	void *p = calloc(1, size ? size : 1);

	if (p == NULL) {
		fputs("panlink: there isn't enough memory\n", stderr);
		exit(2);
	}
	return p;
}

const char *text(name_t name)
{
	static char buffers[4][258];
	static int next;
	char *p = buffers[next++ & 3];
	int i;

	if (name[0] == 0)
		return "a module without a name";
	for (i = 0; i < name[0]; i++)
		p[i] = name[i + 1] < ' ' || name[i + 1] > '~' ? '?' : name[i + 1];
	p[i] = 0;
	return p;
}

void fatal(const char *format, ...)
{
	va_list arguments;

	va_start(arguments, format);
	fputs("panlink: ", stderr);
	vfprintf(stderr, format, arguments);
	putc('\n', stderr);
	va_end(arguments);
	exit(1);
}

void error(const char *format, ...)
{
	va_list arguments;

	va_start(arguments, format);
	fputs("panlink: ", stderr);
	vfprintf(stderr, format, arguments);
	putc('\n', stderr);
	va_end(arguments);
	errors++;
}

void warning(const char *format, ...)
{
	va_list arguments;

	va_start(arguments, format);
	fputs("panlink: warning: ", stderr);
	vfprintf(stderr, format, arguments);
	putc('\n', stderr);
	va_end(arguments);
}

static struct file *read_file(const char *filename, int library)
{
	struct file *f = get_memory(sizeof *f);
	FILE *stream = fopen(filename, "rb");
	size_t room = 65536, n;
	byte *more;

	if (stream == NULL)
		fatal("can't open %s", filename);
	f->filename = filename;
	f->library = library;
	f->data = get_memory(room);
	while ((n = fread(f->data + f->length, 1, room - f->length, stream)) > 0) {
		f->length += n;
		if (f->length == room) {
			if ((more = realloc(f->data, room *= 2)) == NULL)
				fatal("there isn't enough memory for %s", filename);
			f->data = more;
		}
	}
	if (ferror(stream))
		fatal("can't read %s", filename);
	fclose(stream);
	return f;
}

/* FILE.aof gives FILE.rif, in the same directory */
static char *default_output(const char *object)
{
	char *name = get_memory(strlen(object) + 5), *dot, *slash;

	strcpy(name, object);
	dot = strrchr(name, '.');
	slash = strrchr(name, '/');
	if (dot && dot > name && (slash == NULL || dot > slash + 1))
		*dot = 0;
	return strcat(name, ".rif");
}

int main(int argc, char **argv)
{
	const char *output = NULL, *map = NULL, **objects = get_memory(argc * sizeof *objects), **libraries = get_memory(argc * sizeof *libraries);
	struct file **files = get_memory(argc * sizeof *files);
	int i, count = 0, object_count = 0, library_count = 0;
	size_t length;
	byte *image;
	FILE *stream;

	for (i = 1; i < argc; i++) {
		const char *a = argv[i];

		if (strcmp(a, "-h") == 0 || strcmp(a, "--help") == 0) {
			fputs(usage, stdout);
			fputs(advice, stdout);
			return 0;
		}
		if (strcmp(a, "-V") == 0 || strcmp(a, "--version") == 0) {
			puts("panlink " VERSION);
			return 0;
		}
		if (strcmp(a, "-o") == 0 || strcmp(a, "-l") == 0 || strcmp(a, "-m") == 0) {
			if (++i == argc)
				fatal("%s needs a file name after it", a);
			if (a[1] == 'o')
				output = argv[i];
			else if (a[1] == 'm')
				map = argv[i];
			else
				libraries[library_count++] = argv[i];
		} else if (a[0] == '-')
			fatal("there is no option %s; panlink -h lists them", a);
		else
			objects[object_count++] = a;
	}
	if (object_count == 0) {
		fputs(usage, stderr);
		fputs(advice, stderr);
		return 2;
	}
	if (output == NULL)
		output = default_output(objects[0]);
	for (i = 0; i < object_count + library_count; i++) {
		files[count] = i < object_count ? read_file(objects[i], 0) : read_file(libraries[i - object_count], 1);
		add_file(files[count++]);
	}
	link_all();
	image = errors ? NULL : make_image(&length);
	if (errors) {
		fprintf(stderr, "panlink: %d error%s, so there is no %s\n", errors, errors == 1 ? "" : "s", output);
		return 1;
	}
	for (i = 0; i < object_count; i++)
		if (!files[i]->used)
			warning("nothing in %s is used", files[i]->filename);
	if ((stream = fopen(output, "wb")) == NULL)
		fatal("can't create %s", output);
	if (fwrite(image, 1, length, stream) != length || fclose(stream) != 0) {
		remove(output);
		fatal("can't write %s", output);
	}
	if (map) {
		if ((stream = fopen(map, "w")) == NULL)
			fatal("can't create %s", map);
		write_map(stream);
		if (ferror(stream) | fclose(stream))
			fatal("can't write %s", map);
	}
	return 0;
}
