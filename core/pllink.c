/* pllink.c: which modules are in the program, where everything goes, and what a reference means */
#include <string.h>
#include "pl.h"

struct module *modules;
struct block *blocks;
word sections[6];
struct symbol entry_symbol;
word link_count;
int module_count;

static struct module **last_module = &modules;
struct symbol *symbols[HASHES];

/* ---- Names ---- */

static int lower(int c)
{
	return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

static int hash(name_t name)
{
	word h = 0;
	int i;

	for (i = 1; i <= name[0]; i++)
		h = h * 31 + lower(name[i]);
	return h % HASHES;
}

/* Capital letters are the same as small ones, unless either module says that they aren't */
static int same_name(name_t a, name_t b, int exact)
{
	int i;

	if (a[0] != b[0])
		return 0;
	if (exact)
		return memcmp(a, b, a[0] + 1) == 0;
	for (i = 1; i <= a[0]; i++)
		if (lower(a[i]) != lower(b[i]))
			return 0;
	return 1;
}

void add_module(struct module *m)
{
	*last_module = m;
	last_module = &m->next;
}

/* Symbols are kept in the order of the files */
void add_symbol(const struct symbol *s)
{
	struct symbol **p = &symbols[hash(s->name)];
	struct symbol *new = get_memory(sizeof *new);

	*new = *s;
	new->next = NULL;
	while (*p)
		p = &(*p)->next;
	*p = new;
}

static int matches(const struct module *from, name_t module, name_t name, const struct symbol *s)
{
	int exact = (from->flags | s->module->flags) & MOD_CASE;

	return same_name(name, s->name, exact) && (module == NULL || module[0] == 0 || same_name(module, s->module->name, exact));
}

/*
 * The symbol that a reference is to, or NULL. A module's own comes first, as with Acorn's linker; then one with the
 * same capitals, so that a program's "stop" doesn't get the calls of Panos's "Stop"; then one of the objects', so that
 * a program can replace what a library has. Of equals, one that is in the program already is better, and then the
 * first in the files.
 */
static struct symbol *find(const struct module *from, name_t module, name_t name)
{
	struct symbol *s, *best = NULL;
	int rank, best_rank = -1;

	for (s = symbols[hash(name)]; s; s = s->next) {
		if (!matches(from, module, name, s))
			continue;
		if (s->module == from)
			return s;
		rank = same_name(name, s->name, 1) * 4 + !s->module->file->library * 2 + s->module->loaded;
		if (rank > best_rank) {
			best = s;
			best_rank = rank;
		}
	}
	return best;
}

/* Acorn's linker refuses a reference that could be to two modules of the program, whichever files they are in */
static void check_ambiguous(const struct module *from, name_t module, name_t name, struct symbol *s)
{
	struct symbol *t;
	int exact = same_name(name, s->name, 1), wrong;

	if (s->module == from)
		return;
	for (t = symbols[hash(s->name)]; t; t = t->next) {
		if (t == s || !t->module->loaded || !matches(from, module, name, t))
			continue;
		if (exact && !same_name(name, t->name, 1))
			continue;
		wrong = !exact || (!s->module->file->library && !t->module->file->library);
		if (s->reported > wrong)
			return;
		s->reported = wrong + 1;
		if (wrong)
			error("%s is defined twice: by %s in %s, and by %s in %s", text(name), text(s->module->name),
			    s->module->file->filename, text(t->module->name), t->module->file->filename);
		else
			warning("%s is that of %s in %s, though %s in %s has one too", text(s->name), text(s->module->name),
			    s->module->file->filename, text(t->module->name), t->module->file->filename);
		return;
	}
}

/* ---- Which modules ---- */

static struct module **waiting;		/* those whose references haven't been followed */
static int waiting_count;

static void load(struct module *m)
{
	if (m->loaded)
		return;
	m->loaded = 1;
	m->file->used = 1;
	waiting[waiting_count++] = m;
}

static void need(const struct module *from, name_t module, name_t name)
{
	struct symbol *s = find(from, module, name);

	if (s)
		load(s->module);
	else
		error("%s is not defined, for %s in %s", text(name), text(from->name), from->file->filename);
}

/* A common area that is defined in some module needs that */
static void need_common(const struct area *wanted)
{
	struct module *m, *first = NULL;
	int i;

	for (m = modules; m; m = m->next)
		for (i = 0; i < m->area_count; i++)
			if ((m->areas[i].flags & AREA_COMDEF) && same_name(wanted->name, m->areas[i].name, 0)) {
				if (m->loaded)
					return;
				if (first == NULL)
					first = m;
			}
	if (first)
		load(first);
}

static void follow(struct module *m)
{
	struct reader r;
	struct reference ref;
	int command, i, n;

	m->low = m->high = 0;
	for (i = 0; i < m->area_count; i++)
		if ((m->areas[i].flags & (AREA_COMMON | AREA_COMDEF)) == AREA_COMMON)
			need_common(&m->areas[i]);
	rd_open(&r, m);
	while ((command = rd_byte(&r)) != AOF_END) {
		if (command == AOF_LINK || command == AOF_RELOCATE) {
			if (command == AOF_LINK) {
				n = rd_signed(&r);
				if (n >= -4 && n < 0)
					rd_bad(&r, "a reserved link is used");
				if (n < -MOST_LINKS || n >= MOST_LINKS)
					rd_bad(&r, "a link's number is too large");
				if (n < m->low)
					m->low = n;
				if (n >= m->high)
					m->high = n + 1;
			}
			rd_reference(&r, &ref);
			if (ref.name)
				need(m, ref.module, ref.name);
		} else if (command == AOF_SB) {
			struct reader sb = r;

			if (rd_byte(&sb) == REF_ADDRESS) {
				rd_signed(&sb);
				ref.module = rd_name(&sb);
				need(m, ref.module, rd_name(&sb));
			}
			rd_skip(&r, command);
		} else
			rd_skip(&r, command);
	}
}

static void choose_modules(void)
{
	static struct module nobody;
	struct module *m;
	struct symbol *s;
	int count = 0;

	for (m = modules; m; m = m->next)
		count++;
	waiting = get_memory(count * sizeof *waiting + 1);
	if ((s = find(&nobody, NULL, (name_t)"\4$GO$")) == NULL)
		fatal("no module says where the program starts. A C program needs C's library, and Pascal's");
	entry_symbol = *s;
	check_procedure(s->module, s->offset, NULL);
	load(s->module);
	while (waiting_count > 0)
		follow(waiting[--waiting_count]);
}

/* ---- Where they go ---- */

static word round_up(word n, int align)
{
	word unit = (word)1 << align;

	return (n + unit - 1) & ~(unit - 1);
}

static int section_of(word flags)
{
	if (flags & AREA_READONLY)
		return flags & AREA_PIC ? PURE : READONLY;
	return flags & AREA_NOINIT ? UNINITIALISED : WRITEABLE;
}

/* The flags that say nothing about where an area goes are left out */
static struct block *block_for(const struct area *a)
{
	struct block **p, *b;
	word flags = a->flags & (AREA_READONLY | AREA_PIC | AREA_SHARED | AREA_CODE | AREA_COMMON | AREA_NOINIT);

	for (p = &blocks; (b = *p) != NULL; p = &b->next) {
		if (a->flags & AREA_COMMON) {
			if (b->name && same_name(b->name, a->name, 0)) {
				if (!(flags & AREA_NOINIT))	/* one module gives it contents */
					b->section = section_of(flags);
				return b;
			}
		} else if (b->name == NULL && b->flags == flags && b->align == a->align)
			return b;
	}
	b = *p = get_memory(sizeof *b);
	b->flags = flags;
	b->align = a->align;
	b->name = flags & AREA_COMMON ? a->name : NULL;
	b->section = section_of(flags);
	return b;
}

static void place(struct module *m)
{
	struct area *a;
	struct block *b;
	int i;

	for (i = 0; i < m->area_count; i++) {
		a = &m->areas[i];
		b = a->block = block_for(a);
		if (a->align > b->align)
			b->align = a->align;
		if (b->name) {
			if (a->size > b->size)
				b->size = a->size;
		} else {
			a->offset = round_up(b->size, a->align);
			b->size = a->offset + a->size;
		}
		if (b->size > MOST_MEMORY)
			fatal("the program is larger than the 32016's memory");
	}
	if (m->code >= 0) {
		m->number = module_count + 1;
		m->entries = m->areas[m->code].size == 0 ? 1 : ((m->areas[m->code].size - 1) >> 16) + 1;
		module_count += m->entries;
		if (m->low == 0)
			m->low = -4;		/* those before the links that begin at -5 are part of the table */
		m->link_base = link_count - m->low;
		link_count += (m->high - m->low + 1) & ~1;	/* a table begins at a multiple of 8 bytes */
	}
}

void link_all(void)
{
	struct module *m;
	struct block *b;
	int align;

	choose_modules();
	if (errors)
		return;
	for (m = modules; m; m = m->next)
		if (m->loaded && !(m->flags & MOD_DEFERRED))
			place(m);
	/* The largest alignment comes first, so that little is lost */
	for (align = MOST_ALIGNMENT; align >= 0; align--)
		for (b = blocks; b; b = b->next) {
			if (b->align != align)
				continue;
			b->offset = round_up(sections[b->section], b->align);
			sections[b->section] = b->offset + b->size;
			if (sections[b->section] > MOST_MEMORY)
				fatal("the program is larger than the 32016's memory");
		}
	sections[WRITEABLE] = round_up(sections[WRITEABLE], 4);		/* as Acorn's linker does */
}

/* ---- What a reference means ---- */

struct area *area_of(const struct module *m, const struct reader *r, int tag)
{
	if (tag < 1 || tag > m->area_count)
		rd_bad(r, "there is no such area");
	return &m->areas[tag - 1];
}

void check_procedure(const struct module *m, word offset, name_t name)
{
	if (m->code < 0 || offset >= m->areas[m->code].size)
		error("%s in %s has a procedure outside its code%s%s", text(m->name), m->file->filename, name ? ": " : "", name ? text(name) : "");
}

/* Of a procedure of the program: where it is in its module's code, and which entry of the module table has that */
word descriptor(const struct module *m, word offset)
{
	return (offset & 0xFFFF) << 16 | (m->number + (offset >> 16));
}

static void in_area(const struct area *a, word offset, struct value *v)
{
	v->kind = a->block->section;
	v->word = a->block->offset + a->offset + offset;
}

void evaluate(struct module *m, const struct reference *ref, struct value *v)
{
	const struct area *a;
	struct symbol *s;
	struct reader r;

	rd_open(&r, m);
	v->kind = CONSTANT;
	v->word = ref->offset;
	switch (ref->mode) {
	case REF_AREA:
		in_area(area_of(m, &r, ref->area), ref->offset, v);
		break;
	case REF_LENGTH:
	case REF_AREA_END:
		a = area_of(m, &r, ref->area);
		if (ref->mode == REF_AREA_END)
			in_area(a, ref->offset, v);
		v->word += a->block->name ? a->block->size : a->size;
		break;
	case REF_LOCAL:
		check_procedure(m, ref->offset, NULL);
		v->kind = PROCEDURE;
		v->word = descriptor(m, ref->offset);
		break;
	case REF_ADDRESS:
	case REF_PROCEDURE:
		s = find(m, ref->module, ref->name);
		check_ambiguous(m, ref->module, ref->name, s);
		if (s->module->flags & MOD_DEFERRED) {
			v->kind = ref->mode == REF_PROCEDURE ? DEFERRED_PROCEDURE : DEFERRED_DATA;
			v->module = s->module->name;
			v->name = s->name;
			if (ref->offset)
				error("%s in %s adds a number to %s, which is not known until the program is loaded", text(m->name),
				    m->file->filename, text(ref->name));
		} else if (ref->mode == REF_PROCEDURE) {
			if (s->type != SYM_CODE) {
				error("%s in %s calls %s, which is not a procedure", text(m->name), m->file->filename, text(ref->name));
				break;
			}
			check_procedure(s->module, s->offset, s->name);
			v->kind = PROCEDURE;
			v->word = descriptor(s->module, s->offset);
		} else if (s->type == SYM_ABSOLUTE)
			v->word += s->offset;
		else {
			rd_open(&r, s->module);
			in_area(area_of(s->module, &r, s->type == SYM_CODE ? s->module->code + 1 : s->area), s->offset + ref->offset, v);
		}
	}
}
