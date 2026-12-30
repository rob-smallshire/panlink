/* plrun.c: messages, memory, and the steps of linking */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pl.h"

int errors;

static void *allocate(size_t size)
{
	void *p = calloc(1, size);

	if (p == NULL) {
		fputs("panlink: there isn't enough memory\n", stderr);
		exit(2);
	}
	return p;
}

/* There are thousands of small pieces, so they share larger ones. 0 gives each its own, to check what uses them */
#ifndef PIECE
#define PIECE 8000
#endif

void *get_memory(size_t size)
{
	static char *next;
	static size_t left;
	void *p;

	size = size ? (size + 7) & ~(size_t)7 : 8;
	if (size > PIECE / 8)
		return allocate(size);
	if (size > left)
		next = allocate(left = PIECE);
	p = next;
	next += size;
	left -= size;
	return p;
}

void *grow(void *list, word count, word *room, size_t size)
{
	if (count == *room) {
		*room = count ? count * 2 : 64;
		if ((list = realloc(list, *room * size)) == NULL)
			fatal("there isn't enough memory");
	}
	return list;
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

int link_files(struct file *files[], int count, const char *output, const char *map)
{
	FILE *stream;
	int i;

	for (i = 0; i < count; i++)
		add_file(files[i]);
	link_all();
	if (!errors)
		make_image();
	rd_close();
	if (errors) {
		fprintf(stderr, "panlink: %d error%s, so there is no %s\n", errors, errors == 1 ? "" : "s", output);
		return errors;
	}
	for (i = 0; i < count; i++)
		if (!files[i]->used && !files[i]->library)
			warning("nothing in %s is used", files[i]->filename);
	if ((stream = fopen(output, "wb")) == NULL)
		fatal("can't create %s", output);
	write_image(stream);
	if (ferror(stream) | fclose(stream)) {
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
