/* plmap.c: a map of the program */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pl.h"

static const char *const section_names[] = { "", "", "pure", "read-only", "writeable", "uninitialised" };

static int by_name(const void *a, const void *b)
{
	const struct symbol *s = *(struct symbol *const *)a, *t = *(struct symbol *const *)b;
	int n = s->name[0] < t->name[0] ? s->name[0] : t->name[0], order = memcmp(s->name + 1, t->name + 1, n);

	if (order == 0)
		order = s->name[0] - t->name[0];
	return order ? order : s->module->number - t->module->number;
}

static void map_symbols(FILE *stream)
{
	struct symbol *s, **list;
	const struct area *a;
	int count = 0, i, area;

	for (i = 0; i < HASHES; i++)
		for (s = symbols[i]; s; s = s->next)
			count++;
	list = get_memory(count * sizeof *list + 1);
	count = 0;
	for (i = 0; i < HASHES; i++)
		for (s = symbols[i]; s; s = s->next)
			if (s->module->loaded && !(s->module->flags & MOD_DEFERRED))
				list[count++] = s;
	qsort(list, count, sizeof *list, by_name);
	fprintf(stream, "\nSymbols\n\n");
	for (i = 0; i < count; i++) {
		s = list[i];
		area = s->type == SYM_CODE ? s->module->code : s->area - 1;
		if (s->type == SYM_ABSOLUTE)
			fprintf(stream, "%-13s %08X", "constant", (word)s->offset);
		else if (area < 0 || area >= s->module->area_count)
			continue;
		else {
			a = &s->module->areas[area];
			fprintf(stream, "%-13s   %06X", section_names[a->block->section], a->block->offset + a->offset + s->offset);
		}
		fprintf(stream, "  %-32s %s\n", text(s->name), text(s->module->name));
	}
}

void write_map(void *to)
{
	FILE *stream = to;
	struct module *m;
	const struct area *a;
	int i;

	fprintf(stream, "Sections\n\n");
	for (i = PURE; i <= UNINITIALISED; i++)
		fprintf(stream, "%-13s   %06X\n", section_names[i], sections[i]);
	fprintf(stream, "%-13s   %06X  %d links\n", "link tables", 4 * link_count, (int)link_count);
	fprintf(stream, "\nModules, with where their areas are in the sections\n");
	for (m = modules; m; m = m->next) {
		if (!m->loaded || (m->flags & MOD_DEFERRED))
			continue;
		fprintf(stream, "\n%s, in %s", text(m->name), m->file->filename);
		if (m->number)
			fprintf(stream, ": number %d", m->number);
		putc('\n', stream);
		for (i = 0; i < m->area_count; i++) {
			a = &m->areas[i];
			fprintf(stream, "%-13s   %06X  size %06X  %s%s\n", section_names[a->block->section], a->block->offset + a->offset,
			    a->size, a->flags & AREA_CODE ? "code" : a->flags & AREA_COMMON ? "common " : "data",
			    a->flags & AREA_COMMON ? text(a->name) : "");
		}
	}
	map_symbols(stream);
}
