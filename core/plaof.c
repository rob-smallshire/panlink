/* plaof.c: reading Acorn object files */
#include <stdio.h>
#include <string.h>
#include "pl.h"

/*
 * The files are read twice, as Panos may not have the memory for them: first all of each, for its modules' areas, symbols
 * and references, and then the modules that are in the program, for their contents. One file is open at a time.
 */
static const struct file *file;
static FILE *stream;
static byte buffer[16384];
static const byte *next = buffer, *end = buffer;	/* what is left in the buffer */
static word buffer_end;		/* where in the file the buffer's contents end */

/* Where in the file the next byte is */
#define PLACE (buffer_end - (word)(end - next))

void rd_bad(const char *why)
{
	fatal("%s: %s, at byte %u", file->filename, why, PLACE);
}

void rd_close(void)
{
	if (stream)
		fclose(stream);
	stream = NULL;
	file = NULL;
}

static void open_file(const struct file *f)
{
	rd_close();
	file = f;
	if ((stream = fopen(f->filename, "rb")) == NULL)
		fatal("can't open %s", f->filename);
	next = end = buffer;
	buffer_end = 0;
}

/* Reads more, after what is left in the buffer. Returns 0 at the end of the file */
static int fill(void)
{
	size_t left = end - next;
	size_t n;

	memmove(buffer, next, left);
	next = buffer;
	n = fread(buffer + left, 1, sizeof buffer - left, stream);
	if (ferror(stream))
		fatal("can't read %s", file->filename);
	end = buffer + left + n;
	buffer_end += n;
	return n > 0;
}

/* The next bytes, up to 256. They are there until the next call */
static const byte *take(word length)
{
	const byte *p;

	while ((word)(end - next) < length)
		if (!fill())
			rd_bad("the object file is cut short");
	p = next;
	next += length;
	return p;
}

int rd_byte(void)
{
	return next < end ? *next++ : *take(1);
}

/* There are so many of these that a call matters on the 32016 */
#define BYTE() (next < end ? *next++ : *take(1))

/* To nowhere, if that is NULL */
void rd_into(byte *to, word length)
{
	word some;

	while (length > 0) {
		if (next == end && !fill())
			rd_bad("the object file is cut short");
		some = end - next;
		if (some > length)
			some = length;
		if (to) {
			memcpy(to, next, some);
			to += some;
		}
		next += some;
		length -= some;
	}
}

static word rd_word(void)
{
	const byte *p = take(4);

	return p[0] | (word)p[1] << 8 | (word)p[2] << 16 | (word)p[3] << 24;
}

/* A number of 1, 2, 4 or 5 bytes, which isn't quite as in instructions */
static word disp(int *bits)
{
	word first = BYTE();
	const byte *p;

	if (first < 0x80) {
		*bits = 7;
		return first;
	}
	if (first < 0xC0) {
		*bits = 14;
		return (first & 0x3F) << 8 | (word)BYTE();
	}
	if (first < 0xE0) {
		*bits = 29;
		p = take(3);
		return (first & 0x1F) << 24 | (word)p[0] << 16 | (word)p[1] << 8 | p[2];
	}
	if (first != 0xE0)
		rd_bad("a number is wrong");
	*bits = 32;
	return rd_word();
}

word rd_disp(void)
{
	int bits;

	if (next < end && *next < 0x80)		/* most of them */
		return *next++;
	return disp(&bits);
}

int rd_signed(void)
{
	int bits;
	word n = disp(&bits);

	if (bits < 32 && n >> (bits - 1))
		n |= ~(word)0 << bits;
	return (int)n;
}

static name_t rd_name(void)
{
	word length = BYTE();

	next--;
	return intern(take(length + 1));
}

static void skip_name(void)
{
	take(BYTE());
}

static void skip_bytes(void)
{
	rd_into(NULL, rd_disp());
}

void rd_reference(struct reference *ref)
{
	ref->mode = BYTE();
	ref->offset = 0;
	ref->area = 0;
	ref->module = ref->name = NULL;
	if (ref->mode == 2 || ref->mode > REF_AREA_END)
		rd_bad("a reference is of an unknown kind");
	if (ref->mode != REF_PROCEDURE)
		ref->offset = rd_signed();
	if (ref->mode == REF_AREA || ref->mode == REF_LENGTH || ref->mode == REF_AREA_END)
		ref->area = rd_disp();
	if (ref->mode == REF_ADDRESS || ref->mode == REF_PROCEDURE) {
		ref->module = rd_name();
		ref->name = rd_name();
	}
}

/* The area of a define-SB command comes before its offset */
void rd_sb(struct reference *ref)
{
	ref->mode = BYTE();
	ref->area = ref->mode == REF_AREA ? (int)rd_disp() : 0;
	ref->offset = rd_signed();
	ref->module = ref->name = NULL;
	if (ref->mode == REF_ADDRESS) {
		ref->module = rd_name();
		ref->name = rd_name();
	}
}

static void rd_symbol(struct symbol *s)
{
	int type = BYTE();

	s->type = type & 127;
	if (s->type > SYM_CODE)
		rd_bad("a symbol is of an unknown type");
	s->offset = rd_signed();
	s->area = s->type == SYM_DATA ? (int)rd_disp() : 0;
	s->name = rd_name();
	if (type & 128)
		skip_bytes();
}

void rd_skip(int command)
{
	struct reference ref;
	int n;

	switch (command) {
	case AOF_AREA:
		take(5);
		rd_disp();
		skip_name();
		break;
	case AOF_SYMBOL:
		n = BYTE();
		rd_signed();
		if ((n & 127) == SYM_DATA)
			rd_disp();
		skip_name();
		if (n & 128)
			skip_bytes();
		break;
	case AOF_POSITION:
		rd_disp();
		rd_disp();
		break;
	case AOF_REPEAT:
		rd_disp();
		skip_bytes();
		break;
	case AOF_STORE:
	case AOF_NOPS:
	case AOF_TYPES:
		skip_bytes();
		break;
	case AOF_CHECK:
		BYTE();
		skip_name();
		skip_name();
		skip_bytes();
		break;
	case AOF_NOP:
		break;
	case AOF_COMMENT:
		skip_name();
		break;
	case AOF_SB:
		rd_sb(&ref);
		break;
	case AOF_ENTRY:
	case AOF_HANDLER:
		rd_disp();
		break;
	default:
		rd_bad("a command is unknown");
	}
}

void rd_open(const struct module *m)
{
	if (file != m->file)
		open_file(m->file);
	if (m->start <= buffer_end && m->start >= buffer_end - (word)(end - buffer))
		next = end - (buffer_end - m->start);
	else {
		if (fseek(stream, (long)m->start, SEEK_SET) != 0)
			fatal("can't read %s", file->filename);
		next = end = buffer;
		buffer_end = m->start;
	}
}

/* ---- What is in a module ---- */

/* These grow to what the largest module needs, and are copied for each */
static struct area *areas;
static struct need *needs;
static word area_room, need_room;

static void add_area(struct module *m)
{
	struct area *a;

	areas = grow(areas, m->area_count, &area_room, sizeof *areas);
	a = &areas[m->area_count++];
	a->flags = rd_word();
	a->align = BYTE();
	a->size = rd_disp();
	a->name = rd_name();
	a->block = NULL;
	a->offset = 0;
	if (a->align > MOST_ALIGNMENT)
		rd_bad("an area's alignment is too large");
	if (a->size > MOST_MEMORY)
		rd_bad("an area is larger than the 32016's memory");
	if (a->flags & AREA_CODE) {
		if (m->code >= 0)
			rd_bad("a module has two code areas");
		m->code = m->area_count - 1;
	}
}

static void add_need(struct module *m, const struct reference *ref)
{
	if (ref->name && is_new_need(m, ref->module, ref->name)) {
		needs = grow(needs, m->need_count, &need_room, sizeof *needs);
		needs[m->need_count].module = ref->module;
		needs[m->need_count++].name = ref->name;
	}
}

static void scan(struct module *m)
{
	struct reference ref;
	struct symbol s;
	int command, n;

	memset(&s, 0, sizeof s);
	s.module = m;
	m->code = -1;
	while ((command = BYTE()) != AOF_END)
		switch (command) {
		case AOF_AREA:
			add_area(m);
			break;
		case AOF_SYMBOL:
			rd_symbol(&s);
			add_symbol(&s);
			break;
		case AOF_ENTRY:
			s.type = SYM_CODE;
			s.area = 0;
			s.offset = rd_disp();
			s.name = intern((const byte *)"\4$GO$");
			add_symbol(&s);
			break;
		case AOF_LINK:
			n = rd_signed();
			if (n >= -4 && n < 0)
				rd_bad("a reserved link is used");
			if (n < -MOST_LINKS || n >= MOST_LINKS)
				rd_bad("a link's number is too large");
			if (n < m->low)
				m->low = n;
			if (n >= m->high)
				m->high = n + 1;
			rd_reference(&ref);
			add_need(m, &ref);
			break;
		case AOF_RELOCATE:
			m->relocations++;
			rd_reference(&ref);
			add_need(m, &ref);
			break;
		case AOF_SB:
			rd_sb(&ref);
			add_need(m, &ref);
			break;
		default:
			rd_skip(command);
		}
	m->areas = get_memory(m->area_count * sizeof *areas);
	if (m->area_count)
		memcpy(m->areas, areas, m->area_count * sizeof *areas);
	m->needs = get_memory(m->need_count * sizeof *needs);
	if (m->need_count)
		memcpy(m->needs, needs, m->need_count * sizeof *needs);
	add_module(m);
}

void add_file(struct file *f)
{
	struct module *m;
	word start, length;
	int command;

	open_file(f);
	if (!fill())
		fatal("%s is empty", f->filename);
	while (next < end || fill()) {
		start = PLACE;
		length = 0;
		if ((command = BYTE()) == AOF_FILE_END)
			break;
		if (command != AOF_HEADER || rd_word() != AOF_MAGIC)
			rd_bad(start ? "there isn't another object here" : "this isn't an Acorn object file");
		m = get_memory(sizeof *m);
		m->file = f;
		m->flags = BYTE();
		if (m->flags & MOD_PACKED)
			length = rd_disp();
		m->name = rd_name();
		skip_name();		/* the time */
		if (m->flags & MOD_SOURCE)
			skip_name();
		skip_name();		/* what made it */
		if (m->flags & MOD_LANGUAGE)
			rd_disp();
		m->start = PLACE;
		scan(m);
		if (length && PLACE - start != length)
			rd_bad("a module's length is wrong");
	}
}
