/* plrif.c: writing a program in Acorn's relocatable image format: see docs/acorn-relocatable-image-format.md */
#include <stdio.h>
#include <string.h>
#include "pl.h"

#define HEADER_SIZE 128
#define MAGIC 0x22331480u
#define NO_STATIC_BASE 0x876543		/* what Acorn's linker gives a module that doesn't say */

/* The program's parts, in the order of the file. Each is made on its own, as Panos may not have the memory for two copies */
static byte *module_kinds, *link_kinds, *module_table;
static word *places;			/* what is relocated: see add_place */
static word place_count;
static byte *memory[6];			/* the contents of three sections: PURE, READONLY and WRITEABLE */
static word sizes[6];			/* their sizes in the file */
static word counts[8];			/* of the places, by kind */
static word link_start;			/* where the link tables are, in READONLY */

/* ---- Deferred names ---- */

struct text {
	name_t name;
	word at;		/* in words */
	struct text *next;
};
static struct text *texts, **last_text = &texts;
static word names_size;

static word name_at(name_t name)
{
	struct text *t;

	for (t = texts; t; t = t->next)
		if (t->name == name)
			return t->at;
	t = *last_text = get_memory(sizeof *t);
	last_text = &t->next;
	t->name = name;
	t->at = names_size / 4;
	names_size += (name[0] + 4) & ~3u;
	if (names_size > 0x40000)
		fatal("the names of Panos's procedures take more than 256 KB");
	return t->at;
}

/* Acorn's linker has the names in the order of the commands that need them, a procedure's before its module's */
static void name_value(struct value *v)
{
	word at;

	if (v->kind != DEFERRED_PROCEDURE && v->kind != DEFERRED_DATA)
		return;
	at = name_at(v->name);
	v->word = name_at(v->module) << 16 | at;
}

/* ---- What the modules have ---- */

static void set_word(byte *p, word n)
{
	p[0] = n & 255;
	p[1] = n >> 8 & 255;
	p[2] = n >> 16 & 255;
	p[3] = n >> 24 & 255;
}

static void set_kind(byte *table, word index, int kind)
{
	int shift = (index & 1) * 4;

	table[index / 2] = (table[index / 2] & ~(15 << shift)) | kind << shift;
}

/* In one word: the kind from bit 28, the section in bit 27, and where it is in that */
#define PLACE_KIND(p) ((p) >> 28)
#define PLACE_SECTION(p) ((p) >> 27 & 1 ? WRITEABLE : READONLY)
#define PLACE_AT(p) ((p) & 0x7FFFFFF)

static void add_place(int section, word at, int kind)
{
	places[place_count++] = (word)kind << 28 | (word)(section == WRITEABLE) << 27 | at;
	counts[kind]++;
}

static void set_link(word index, const struct value *v)
{
	set_word(memory[READONLY] + link_start + 4 * index, v->word);
	set_kind(link_kinds, index, v->kind);
}

/* The static base, for each entry of a module with more than one */
static void set_base(struct module *m)
{
	struct reference ref;
	struct value v;
	int i, entry;

	rd_sb(&ref);
	if (ref.mode != REF_CONSTANT && ref.mode != REF_AREA && ref.mode != REF_ADDRESS)
		rd_bad("a static base is of an unknown kind");
	evaluate(m, &ref, &v);
	name_value(&v);
	for (i = 0; i < m->entries; i++) {
		entry = m->number - 1 + i;
		set_word(module_table + 16 * entry, v.word);
		set_kind(module_kinds, 4 * entry, v.kind);
	}
}

static void add_contents(struct module *m)
{
	struct reference ref;
	struct value v;
	struct area *a = NULL;
	byte *to;
	word at = 0, length, repeat, i;
	int command, n;

	rd_open(m);
	while ((command = rd_byte()) != AOF_END) {
		switch (command) {
		case AOF_POSITION:
			n = rd_disp();
			a = area_of(m, n);
			at = rd_disp();
			if (at > a->size)
				rd_bad("a place is outside its area");
			break;
		case AOF_STORE:
		case AOF_REPEAT:
		case AOF_RELOCATE:
			if (a == NULL)
				a = area_of(m, 1);
			repeat = command == AOF_REPEAT ? rd_disp() : 1;
			length = 4;
			if (command == AOF_RELOCATE)
				rd_reference(&ref);
			else
				length = rd_disp();
			if (length && repeat > (a->size - at) / length)
				rd_bad("there is more in an area than its size");
			if (a->block->section == UNINITIALISED)
				rd_bad("there is something in an area without contents");
			to = memory[a->block->section] + a->block->offset + a->offset + at;
			if (command == AOF_RELOCATE) {
				evaluate(m, &ref, &v);
				name_value(&v);
				if (v.kind != CONSTANT) {
					if (a->block->section == PURE)
						rd_bad("an address is in an area that may not have one");
					add_place(a->block->section, a->block->offset + a->offset + at, v.kind);
				}
				set_word(to, v.word);
			} else if (repeat == 0)
				rd_into(NULL, length);
			else {
				rd_into(to, length);
				if (length)
					for (i = 1; i < repeat; i++)
						memcpy(to + i * length, to, length);
			}
			at += repeat * length;
			break;
		case AOF_LINK:
			n = rd_signed();
			rd_reference(&ref);
			if (m->code >= 0) {
				evaluate(m, &ref, &v);
				name_value(&v);
				set_link(m->link_base + n, &v);
			}
			break;
		case AOF_HANDLER:
			memset(&ref, 0, sizeof ref);
			ref.mode = REF_LOCAL;
			ref.offset = rd_disp();
			if (m->code >= 0) {
				evaluate(m, &ref, &v);
				set_link(m->link_base - 1, &v);
			}
			break;
		case AOF_SB:
			if (m->code >= 0)
				set_base(m);
			else
				rd_skip(command);
			break;
		default:
			rd_skip(command);
		}
	}
}

/* Its entries in the module table, but for the static base */
static void set_entries(const struct module *m)
{
	const struct area *code = &m->areas[m->code];
	word entry;
	int n;

	for (n = 0; n < m->entries; n++) {
		entry = m->number - 1 + n;
		set_word(module_table + 16 * entry, NO_STATIC_BASE);
		set_word(module_table + 16 * entry + 4, link_start + 4 * m->link_base);
		set_word(module_table + 16 * entry + 8, code->block->offset + code->offset + ((word)n << 16));
		set_kind(module_kinds, 4 * entry + 1, READONLY);
		set_kind(module_kinds, 4 * entry + 2, code->block->section);
	}
}

/* ---- The image ---- */

static word round_16(word n)
{
	return (n + 15) & ~15u;
}

static word module_kinds_size(void)
{
	return (module_count + 1) / 2 * 4;
}

static word link_kinds_size(void)
{
	return (link_count + 7) / 8 * 4;
}

void make_image(void)
{
	struct module *m;
	word relocations = 0;
	int section;

	if (module_count > 4096)
		fatal("the program has %d modules, and Panos can't have more than 4096", module_count);
	link_start = (sections[READONLY] + 3) & ~3u;
	sizes[PURE] = round_16(sections[PURE]);
	sizes[READONLY] = round_16(link_start + 4 * link_count);
	sizes[WRITEABLE] = round_16(sections[WRITEABLE]);
	for (section = PURE; section <= WRITEABLE; section++)
		memory[section] = get_memory(sizes[section]);
	module_kinds = get_memory(module_kinds_size());
	link_kinds = get_memory(link_kinds_size());
	module_table = get_memory(16 * module_count);
	for (m = modules; m; m = m->next)
		if (m->loaded && !(m->flags & MOD_DEFERRED))
			relocations += m->relocations;
	places = get_memory(relocations * sizeof *places);
	name_at(intern((const byte *)""));	/* so that no name is at 0 */
	for (m = modules; m; m = m->next)
		if (m->loaded && !(m->flags & MOD_DEFERRED)) {
			if (m->number)
				set_entries(m);
			add_contents(m);
		}
}

static void write_word(word n, FILE *stream)
{
	byte bytes[4];

	set_word(bytes, n);
	fwrite(bytes, 1, 4, stream);
}

void write_image(void *to)
{
	FILE *stream = to;
	byte header[HEADER_SIZE], padded[260];
	struct text *t;
	word i, start[6];
	int kind, section;

	start[PURE] = HEADER_SIZE + module_kinds_size() + link_kinds_size() + 4 * place_count + names_size + 16 * module_count;
	start[READONLY] = start[PURE] + sizes[PURE];
	start[WRITEABLE] = start[READONLY] + sizes[READONLY];

	memset(header, 0, sizeof header);
	set_word(header, MAGIC);
	set_word(header + 4, descriptor(entry_symbol.module, entry_symbol.offset));
	set_word(header + 8, module_count);
	set_word(header + 12, link_count);
	for (kind = 1; kind <= 7; kind++)
		set_word(header + 12 + 4 * kind, counts[kind]);
	set_word(header + 44, names_size);
	set_word(header + 48, sections[PURE]);
	set_word(header + 52, link_start);
	set_word(header + 56, sections[WRITEABLE]);
	set_word(header + 60, sections[UNINITIALISED]);
	fwrite(header, 1, HEADER_SIZE, stream);
	fwrite(module_kinds, 1, module_kinds_size(), stream);
	fwrite(link_kinds, 1, link_kinds_size(), stream);

	/* A list for each kind. They were found in the order of the modules, which is that of the areas in a block */
	for (kind = 1; kind <= 7; kind++)
		for (i = 0; counts[kind] && i < place_count; i++)
			if (PLACE_KIND(places[i]) == (word)kind)
				write_word(start[PLACE_SECTION(places[i])] + PLACE_AT(places[i]), stream);

	for (t = texts; t; t = t->next) {
		memset(padded, 0, sizeof padded);
		memcpy(padded, t->name, t->name[0] + 1);
		fwrite(padded, 1, (t->name[0] + 4) & ~3u, stream);
	}
	fwrite(module_table, 16, module_count, stream);
	for (section = PURE; section <= WRITEABLE; section++)
		fwrite(memory[section], 1, sizes[section], stream);
}
