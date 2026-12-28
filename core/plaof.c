/* plaof.c: reading Acorn object files */
#include "pl.h"

void rd_bad(const struct reader *r, const char *why)
{
	fatal("%s: %s, at byte %u", r->file->filename, why, r->at);
}

static const byte *take(struct reader *r, word length)
{
	const byte *p = r->file->data + r->at;

	if (length > r->end - r->at)
		rd_bad(r, "the object file is cut short");
	r->at += length;
	return p;
}

int rd_byte(struct reader *r)
{
	return *take(r, 1);
}

word rd_word(struct reader *r)
{
	const byte *p = take(r, 4);

	return p[0] | (word)p[1] << 8 | (word)p[2] << 16 | (word)p[3] << 24;
}

/* A number of 1, 2, 4 or 5 bytes, which isn't quite as in instructions */
static word disp(struct reader *r, int *bits)
{
	word first = rd_byte(r);
	const byte *p;

	if (first < 0x80) {
		*bits = 7;
		return first;
	}
	if (first < 0xC0) {
		*bits = 14;
		return (first & 0x3F) << 8 | (word)rd_byte(r);
	}
	if (first < 0xE0) {
		*bits = 29;
		p = take(r, 3);
		return (first & 0x1F) << 24 | (word)p[0] << 16 | (word)p[1] << 8 | p[2];
	}
	if (first != 0xE0)
		rd_bad(r, "a number is wrong");
	*bits = 32;
	return rd_word(r);
}

word rd_disp(struct reader *r)
{
	int bits;

	return disp(r, &bits);
}

int rd_signed(struct reader *r)
{
	int bits;
	word n = disp(r, &bits);

	if (bits < 32 && n >> (bits - 1))
		n |= ~(word)0 << bits;
	return (int)n;
}

name_t rd_name(struct reader *r)
{
	name_t name = r->file->data + r->at;

	take(r, rd_byte(r));
	return name;
}

const byte *rd_bytes(struct reader *r, word *length)
{
	*length = rd_disp(r);
	return take(r, *length);
}

void rd_reference(struct reader *r, struct reference *ref)
{
	ref->mode = rd_byte(r);
	ref->offset = 0;
	ref->area = 0;
	ref->module = ref->name = NULL;
	if (ref->mode == 2 || ref->mode > REF_AREA_END)
		rd_bad(r, "a reference is of an unknown kind");
	if (ref->mode != REF_PROCEDURE)
		ref->offset = rd_signed(r);
	if (ref->mode == REF_AREA || ref->mode == REF_LENGTH || ref->mode == REF_AREA_END)
		ref->area = rd_disp(r);
	if (ref->mode == REF_ADDRESS || ref->mode == REF_PROCEDURE) {
		ref->module = rd_name(r);
		ref->name = rd_name(r);
	}
}

int rd_symbol(struct reader *r, struct symbol *s)
{
	int type = rd_byte(r);
	word length;

	s->type = type & 127;
	if (s->type > SYM_CODE)
		rd_bad(r, "a symbol is of an unknown type");
	s->offset = rd_signed(r);
	s->area = s->type == SYM_DATA ? (int)rd_disp(r) : 0;
	s->name = rd_name(r);
	if (type & 128)
		rd_bytes(r, &length);
	return type;
}

/* The area of a define-SB command comes before its offset */
static void skip_sb(struct reader *r)
{
	int mode = rd_byte(r);

	if (mode == REF_AREA)
		rd_disp(r);
	rd_signed(r);
	if (mode == REF_ADDRESS) {
		rd_name(r);
		rd_name(r);
	}
}

void rd_skip(struct reader *r, int command)
{
	struct reference ref;
	struct symbol s;
	word length;

	switch (command) {
	case AOF_AREA:
		rd_word(r);
		rd_byte(r);
		rd_disp(r);
		rd_name(r);
		break;
	case AOF_SYMBOL:
		rd_symbol(r, &s);
		break;
	case AOF_POSITION:
		rd_disp(r);
		rd_disp(r);
		break;
	case AOF_REPEAT:
		rd_disp(r);
		rd_bytes(r, &length);
		break;
	case AOF_STORE:
	case AOF_NOPS:
	case AOF_TYPES:
		rd_bytes(r, &length);
		break;
	case AOF_LINK:
		rd_signed(r);
		rd_reference(r, &ref);
		break;
	case AOF_CHECK:
		rd_byte(r);
		rd_name(r);
		rd_name(r);
		rd_bytes(r, &length);
		break;
	case AOF_RELOCATE:
		rd_reference(r, &ref);
		break;
	case AOF_NOP:
		break;
	case AOF_COMMENT:
		rd_name(r);
		break;
	case AOF_SB:
		skip_sb(r);
		break;
	case AOF_ENTRY:
	case AOF_HANDLER:
		rd_disp(r);
		break;
	default:
		rd_bad(r, "a command is unknown");
	}
}

void rd_open(struct reader *r, const struct module *m)
{
	r->file = m->file;
	r->at = m->start;
	r->end = m->end;
}

/* Areas, symbols and the entry are needed of every module, to choose from. */
static void scan(struct reader *r, struct module *m)
{
	static struct area areas[1000];
	struct reader first = *r;
	static struct symbol s;
	struct area *a;
	int command, i;

	m->code = -1;
	while ((command = rd_byte(r)) != AOF_END) {
		if (command == AOF_AREA) {
			if (m->area_count == sizeof areas / sizeof areas[0])
				rd_bad(r, "a module has more than 1000 areas");
			a = &areas[m->area_count++];
			a->flags = rd_word(r);
			a->align = rd_byte(r);
			a->size = rd_disp(r);
			a->name = rd_name(r);
			a->block = NULL;
			a->offset = 0;
			if (a->align > MOST_ALIGNMENT)
				rd_bad(r, "an area's alignment is too large");
			if (a->size > MOST_MEMORY)
				rd_bad(r, "an area is larger than the 32016's memory");
			if (a->flags & AREA_CODE) {
				if (m->code >= 0)
					rd_bad(r, "a module has two code areas");
				m->code = m->area_count - 1;
			}
		} else
			rd_skip(r, command);
	}
	m->end = r->at;
	m->areas = get_memory(m->area_count * sizeof *m->areas + 1);
	for (i = 0; i < m->area_count; i++)
		m->areas[i] = areas[i];
	add_module(m);
	first.end = m->end;
	while ((command = rd_byte(&first)) != AOF_END) {
		if (command == AOF_SYMBOL) {
			rd_symbol(&first, &s);
			s.module = m;
			add_symbol(&s);
		} else if (command == AOF_ENTRY) {
			s.type = SYM_CODE;
			s.area = 0;
			s.offset = rd_disp(&first);
			s.name = (name_t)"\4$GO$";
			s.module = m;
			add_symbol(&s);
		} else
			rd_skip(&first, command);
	}
}

/* Notes the modules of a file. Its data must stay. */
void add_file(struct file *f)
{
	struct reader r;
	struct module *m;
	word start, length;
	int command;

	r.file = f;
	r.at = 0;
	r.end = f->length;
	if (r.end == 0)
		fatal("%s is empty", f->filename);
	while (r.at < r.end) {
		start = r.at;
		length = 0;
		if ((command = rd_byte(&r)) == AOF_FILE_END)
			break;
		if (command != AOF_HEADER || rd_word(&r) != AOF_MAGIC)
			rd_bad(&r, start ? "there isn't another object here" : "this isn't an Acorn object file");
		m = get_memory(sizeof *m);
		m->file = f;
		m->flags = rd_byte(&r);
		if (m->flags & MOD_PACKED)
			length = rd_disp(&r);
		m->name = rd_name(&r);
		rd_name(&r);		/* the time */
		if (m->flags & MOD_SOURCE)
			rd_name(&r);
		rd_name(&r);		/* what made it */
		if (m->flags & MOD_LANGUAGE)
			rd_disp(&r);
		m->start = r.at;
		scan(&r, m);
		if (length && r.at - start != length)
			rd_bad(&r, "a module's length is wrong");
	}
}
