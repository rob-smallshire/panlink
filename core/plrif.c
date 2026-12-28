/* plrif.c: writing a program in Acorn's relocatable image format: see acorn-relocatable-image-format.md in ns32k-research */
#include <string.h>
#include "pl.h"

#define HEADER_SIZE 128
#define MAGIC 0x22331480u
#define NO_STATIC_BASE 0x876543		/* what Acorn's linker gives a module that doesn't say */

struct place {
	int kind;
	word at;		/* in its section */
	int section;
};

static struct place *places;
static word place_count, place_room;
static word counts[8];

static struct value *links;		/* of all the modules */
static struct value *bases;		/* the static base of each entry of the module table */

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
		if (t->name[0] == name[0] && memcmp(t->name, name, name[0] + 1) == 0)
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

static void add_place(int section, word at, int kind)
{
	struct place *new;

	if (place_count == place_room) {
		place_room = place_room ? place_room * 2 : 256;
		new = get_memory(place_room * sizeof *places);
		if (place_count)
			memcpy(new, places, place_count * sizeof *places);
		places = new;
	}
	places[place_count].kind = kind;
	places[place_count].section = section;
	places[place_count++].at = at;
	counts[kind]++;
}

/* The static base, for each entry of a module with more than one */
static void set_base(struct module *m, struct reader *r)
{
	struct reference ref;
	struct value v;
	int i;

	ref.mode = rd_byte(r);
	ref.area = ref.mode == REF_AREA ? (int)rd_disp(r) : 0;
	ref.offset = rd_signed(r);
	ref.module = ref.name = NULL;
	if (ref.mode == REF_ADDRESS) {
		ref.module = rd_name(r);
		ref.name = rd_name(r);
	} else if (ref.mode != REF_CONSTANT && ref.mode != REF_AREA)
		rd_bad(r, "a static base is of an unknown kind");
	evaluate(m, &ref, &v);
	name_value(&v);
	for (i = 0; i < m->entries; i++)
		bases[m->number - 1 + i] = v;
}

static void add_contents(struct module *m, byte *const memory[])
{
	struct reader r;
	struct reference ref;
	struct value v;
	struct area *a = NULL;
	const byte *data;
	word at = 0, length, repeat, i;
	int command, n;

	rd_open(&r, m);
	while ((command = rd_byte(&r)) != AOF_END) {
		switch (command) {
		case AOF_POSITION:
			n = rd_disp(&r);
			a = area_of(m, &r, n);
			at = rd_disp(&r);
			if (at > a->size)
				rd_bad(&r, "a place is outside its area");
			break;
		case AOF_STORE:
		case AOF_REPEAT:
		case AOF_RELOCATE:
			if (a == NULL)
				a = area_of(m, &r, 1);
			repeat = command == AOF_REPEAT ? rd_disp(&r) : 1;
			data = NULL;
			length = 4;
			if (command == AOF_RELOCATE)
				rd_reference(&r, &ref);
			else
				data = rd_bytes(&r, &length);
			if (length && repeat > (a->size - at) / length)
				rd_bad(&r, "there is more in an area than its size");
			if (a->block->section == UNINITIALISED)
				rd_bad(&r, "there is something in an area without contents");
			if (data == NULL) {
				evaluate(m, &ref, &v);
				name_value(&v);
				if (v.kind != CONSTANT) {
					if (a->block->section == PURE)
						rd_bad(&r, "an address is in an area that may not have one");
					add_place(a->block->section, a->block->offset + a->offset + at, v.kind);
				}
				set_word(memory[a->block->section] + a->block->offset + a->offset + at, v.word);
				at += 4;
			} else
				for (i = 0; i < repeat; i++) {
					memcpy(memory[a->block->section] + a->block->offset + a->offset + at, data, length);
					at += length;
				}
			break;
		case AOF_LINK:
			n = rd_signed(&r);
			rd_reference(&r, &ref);
			if (m->code >= 0) {
				evaluate(m, &ref, &links[m->link_base + n]);
				name_value(&links[m->link_base + n]);
			}
			break;
		case AOF_HANDLER:
			ref.mode = REF_LOCAL;
			ref.offset = rd_disp(&r);
			if (m->code >= 0)
				evaluate(m, &ref, &links[m->link_base - 1]);
			break;
		case AOF_SB:
			if (m->code >= 0)
				set_base(m, &r);
			else
				rd_skip(&r, command);
			break;
		default:
			rd_skip(&r, command);
		}
	}
}

/* ---- The image ---- */

static word round_16(word n)
{
	return (n + 15) & ~15u;
}

static void set_kind(byte *table, word index, int kind)
{
	table[index / 2] |= kind << (index & 1) * 4;
}

byte *make_image(size_t *length)
{
	byte *memory[6], *image, *p, *start[6];
	word i, pure = round_16(sections[PURE]), link_start = (sections[READONLY] + 3) & ~3u;
	word readonly = round_16(link_start + 4 * link_count), writeable = round_16(sections[WRITEABLE]);
	word module_kinds = (module_count + 1) / 2 * 4, link_kinds = (link_count + 7) / 8 * 4, prefix, *next_place;
	struct module *m;
	struct text *t;
	int kind, n;

	if (module_count > 4096)
		fatal("the program has %d modules, and Panos can't have more than 4096", module_count);
	memory[PURE] = get_memory(pure + readonly + writeable + 1);
	memory[READONLY] = memory[PURE] + pure;
	memory[WRITEABLE] = memory[READONLY] + readonly;
	links = get_memory(link_count * sizeof *links + 1);
	bases = get_memory(module_count * sizeof *bases + 1);
	for (n = 0; n < module_count; n++)
		bases[n].word = NO_STATIC_BASE;
	name_at((name_t)"");		/* so that no name is at 0 */
	for (m = modules; m; m = m->next)
		if (m->loaded && !(m->flags & MOD_DEFERRED))
			add_contents(m, memory);
	if (errors)
		return NULL;
	for (i = 0; i < link_count; i++)
		set_word(memory[READONLY] + link_start + 4 * i, links[i].word);

	prefix = HEADER_SIZE + module_kinds + link_kinds + 4 * place_count + names_size + 16 * module_count;
	*length = prefix + pure + readonly + writeable;
	image = get_memory(*length);
	set_word(image, MAGIC);
	set_word(image + 4, descriptor(entry_symbol.module, entry_symbol.offset));
	set_word(image + 8, module_count);
	set_word(image + 12, link_count);
	for (kind = 1; kind <= 7; kind++)
		set_word(image + 12 + 4 * kind, counts[kind]);
	set_word(image + 44, names_size);
	set_word(image + 48, sections[PURE]);
	set_word(image + 52, link_start);
	set_word(image + 56, sections[WRITEABLE]);
	set_word(image + 60, sections[UNINITIALISED]);

	p = image + HEADER_SIZE + module_kinds;
	for (i = 0; i < link_count; i++)
		set_kind(p, i, links[i].kind);
	p += link_kinds;

	/* the places, a list for each kind. They are found in the order of the modules, which is that of the areas in a block */
	start[PURE] = image + prefix;
	start[READONLY] = start[PURE] + pure;
	start[WRITEABLE] = start[READONLY] + readonly;
	next_place = get_memory(8 * sizeof *next_place);
	for (kind = 2; kind <= 7; kind++)
		next_place[kind] = next_place[kind - 1] + counts[kind - 1];
	for (i = 0; i < place_count; i++)
		set_word(p + 4 * next_place[places[i].kind]++, start[places[i].section] - image + places[i].at);
	p += 4 * place_count;

	for (t = texts; t; t = t->next)
		memcpy(p + 4 * t->at, t->name, t->name[0] + 1);
	p += names_size;
	for (m = modules; m; m = m->next)
		if (m->loaded && m->number)
			for (n = 0; n < m->entries; n++) {
				const struct area *code = &m->areas[m->code];
				int entry = m->number - 1 + n;

				set_word(p + 16 * entry, bases[entry].word);
				set_word(p + 16 * entry + 4, link_start + 4 * m->link_base);
				set_word(p + 16 * entry + 8, code->block->offset + code->offset + ((word)n << 16));
				set_kind(image + HEADER_SIZE, 4 * entry, bases[entry].kind);
				set_kind(image + HEADER_SIZE, 4 * entry + 1, READONLY);
				set_kind(image + HEADER_SIZE, 4 * entry + 2, code->block->section);
			}
	memcpy(image + prefix, memory[PURE], pure + readonly + writeable);
	return image;
}
