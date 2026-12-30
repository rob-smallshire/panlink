/*
 * plpanos.c: panlink's command line on Panos, which is like that of Acorn's linker:
 *
 *	panlink main,screen pcc,c,pas -image game
 *
 * Panos keeps the type of a file at the end of its name: main-aof, c-lib, game-rif.
 */
#include <ctype.h>
#include <dirent.h>
#define PROCEDURE PANOS_PROCEDURE	/* pl.h has another */
#include <panos.h>
#undef PROCEDURE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../core/pl.h"

#define LINE 1000
#define NAME 256

static const char keys[] = "Object/? Library/? VIA/K Image/K Map/P Biglink/S HELP/S IDentify/S";

static const char usage[] =
    "panlink OBJECT,... LIBRARY,... [-image PROGRAM] [-map [MAP]] [-via LIST]\n"
    "\n"
    "Links object files to a program for Panos. Types can be left out:\n"
    "\n"
    "  OBJECT,...    object files (-aof). There may be wild-cards: p*\n"
    "  LIBRARY,...   libraries (-lib), in the order to search them. They are\n"
    "                looked for as named, then with Link$Lib, then in PanosLib\n"
    "  -image        the name of the program (-rif), if not the first object's\n"
    "  -map          also write a map of the program (-map)\n"
    "  -via          a file (-lnk) with the names of more object files\n"
    "  -identify     print the version\n";
static const char advice[] =
    "\n"
    "For a program in C, compiled by PCC:\n"
    "\n"
    "  panlink hello pcc,c,pas\n"
    "\n"
    "Leave out pcc if Acorn's cc compiled it. Libraries in Link$Lib_List,\n"
    "which is Panos, are searched too.\n";

static struct file **files;
static word file_count, file_room;

static void panos_error(int error)
{
	char text[LINE + 1], facility[2][100];
	unsigned length = 0, n;

	if (GetErrorMessage(facility[0], 100, &n, facility[1], 100, &n, text, LINE, &length, error) < 0)
		length = 0;
	text[length] = 0;
	fatal("%s", length ? text : "Panos doesn't accept the command");
}

static char *copy(const char *a, const char *b)
{
	char *name = get_memory(strlen(a) + strlen(b) + 1);

	return strcat(strcpy(name, a), b);
}

/* The last part of a file's name, after its device and directories */
static const char *leaf(const char *name)
{
	const char *p, *last = name;

	for (p = name; *p; p++)
		if (*p == '.' || *p == ':')
			last = p + 1;
	return last;
}

/* The name with its type, if it hasn't one */
static char *typed(const char *name, const char *type)
{
	return copy(name, strchr(leaf(name), '-') ? "" : type);
}

/* The name with another type */
static char *retyped(const char *name, const char *type)
{
	char *stem = copy(name, ""), *hyphen = strchr(leaf(stem), '-');

	if (hyphen)
		*hyphen = 0;
	return copy(stem, type);
}

static int exists(const char *name)
{
	struct FileData data;
	struct BTim date;

	return GetFileInformation(&data, &date, name, strlen(name)) == 1;
}

static void new_file(const char *name, int library)
{
	struct file *f = get_memory(sizeof *f);
	word i;

	for (i = 0; i < file_count; i++)	/* such as Panos-lib, from Link$Lib_List too */
		if (library && files[i]->library && strcmp(files[i]->filename, name) == 0)
			return;
	f->filename = name;
	f->library = library;
	files = grow(files, file_count, &file_room, sizeof *files);
	files[file_count++] = f;
}

/* ---- Objects ---- */

/* * is any characters, and ? is one */
static int matches(const char *wild, const char *name)
{
	for (; *wild; wild++, name++) {
		if (*wild == '*') {
			do
				if (matches(wild + 1, name))
					return 1;
			while (*name++);
			return 0;
		}
		if (*name == 0 || (*wild != '?' && tolower(*wild) != tolower(*name)))
			return 0;
	}
	return *name == 0;
}

static int by_name(const void *a, const void *b)
{
	return strcmp((*(struct file *const *)a)->filename, (*(struct file *const *)b)->filename);
}

static void add_objects(const char *given)
{
	char *name = typed(given, "-aof"), *directory;
	const char *wild = leaf(name);
	struct dirent *entry;
	word first = file_count;
	DIR *dir;

	if (strpbrk(wild, "*?") == NULL) {
		new_file(name, 0);
		return;
	}
	directory = copy(name, "");
	directory[wild - name] = 0;
	if ((dir = opendir(*directory ? directory : "@")) == NULL)
		fatal("can't read the directory of %s", name);
	while ((entry = readdir(dir)) != NULL)
		if (entry->d_type == DT_REG && matches(wild, entry->d_name))
			new_file(copy(directory, entry->d_name), 0);
	closedir(dir);
	if (file_count == first)
		fatal("no file matches %s", name);
	qsort(files + first, file_count - first, sizeof *files, by_name);
}

/* Names, separated by commas, spaces or new lines */
static void add_list(const char *given)
{
	char *filename = typed(given, "-lnk"), name[NAME];
	FILE *stream = fopen(filename, "r");
	int c, length = 0;

	if (stream == NULL)
		fatal("can't open %s", filename);
	do {
		c = getc(stream);
		if (c != EOF && c != ',' && c > ' ') {
			if (length == NAME - 1)
				fatal("a name in %s is too long", filename);
			name[length++] = c;
		} else if (length) {
			name[length] = 0;
			length = 0;
			add_objects(name);
		}
	} while (c != EOF);
	fclose(stream);
}

/* ---- Libraries ---- */

static char *global_string(const char *name)
{
	char value[LINE + 1];
	unsigned length;

	if (GetGlobalString(value, LINE, &length, name, strlen(name)) < 0 || length > LINE)
		return NULL;
	value[length] = 0;
	return copy(value, "");
}

/* As Acorn's linker finds it, and also in PanosLib without having to be told */
static void add_library(const char *given)
{
	char *name = typed(given, "-lib"), *other;

	if (!exists(name) && leaf(given) == given) {
		if ((other = global_string(copy("Link$Lib:", retyped(given, "")))) != NULL && exists(other = typed(other, "-lib")))
			name = other;
		else if (exists(other = copy("PanosLib:", name)))
			name = other;
		else
			fatal("there is no library %s here or in PanosLib", name);
	}
	new_file(name, 1);
}

/* ---- The command ---- */

/* The nth value of an argument, or NULL if there aren't so many */
static char *argument(int handle, const char *key, unsigned n)
{
	char value[LINE + 1];
	unsigned count, length;
	int result = GetNumberOfValues(&count, key, strlen(key), handle);

	if (result < 0)
		panos_error(result);
	if (n > count)
		return NULL;
	result = GetStringArg(value, LINE, &length, key, strlen(key), n, handle);
	if (result < 0)
		panos_error(result);
	value[length] = 0;
	return copy(value, "");
}

static int given(int handle, const char *key)
{
	int present, result = GetPresence(&present, key, strlen(key), handle);

	if (result < 0)
		panos_error(result);
	return present & 1;
}

int main(void)
{
	char line[LINE + 1], *name, *output, *map = NULL, *next;
	unsigned length, i;
	int handle, result;

	length = Arguments(line, LINE);
	result = DecodeInit(&handle, keys, sizeof keys - 1, line, length);
	if (result < 0)
		panos_error(result);
	if (given(handle, "HELP")) {
		fputs(usage, stdout);
		fputs(advice, stdout);
		return 0;
	}
	if (given(handle, "IDentify")) {
		puts("panlink " PANLINK_VERSION);
		return 0;
	}
	for (i = 1; (name = argument(handle, "Object", i)) != NULL; i++)
		add_objects(name);
	if ((name = argument(handle, "VIA", 1)) != NULL)
		add_list(name);
	if (file_count == 0) {
		fputs("panlink: there are no object files. panlink -help explains\n", stderr);
		return 2;
	}
	output = argument(handle, "Image", 1);
	output = output ? typed(output, "-rif") : retyped(files[0]->filename, "-rif");
	if (given(handle, "Map")) {
		map = argument(handle, "Map", 1);
		map = map ? typed(map, "-map") : retyped(output, "-map");
	}
	for (i = 1; (name = argument(handle, "Library", i)) != NULL; i++)
		add_library(name);
	if ((name = global_string("Link$Lib_List")) != NULL)
		for (name = strtok(name, ", "); name; name = next) {
			next = strtok(NULL, ", ");
			add_library(name);
		}
	DecodeEnd(handle);
	return link_files(files, file_count, output, map) != 0;
}
