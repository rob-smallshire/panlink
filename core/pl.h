/* pl.h: what the files of panlink share. Portable C89; int has 32 bits. */
#ifndef PL_H
#define PL_H

#include <stddef.h>

typedef unsigned char byte;
typedef unsigned int word;

#define PANLINK_VERSION "0.2.0"

#define MOST_MEMORY 0x1000000u		/* that the 32016 can address */
#define MOST_ALIGNMENT 10		/* 1024 bytes */
#define MOST_LINKS 0x40000		/* of a module: what a displacement in an instruction can reach is far less */

/* Commands of an object file */
enum { AOF_HEADER = 1, AOF_END, AOF_FILE_END, AOF_AREA, AOF_SYMBOL, AOF_POSITION, AOF_STORE, AOF_REPEAT, AOF_LINK, AOF_CHECK,
	AOF_RELOCATE, AOF_NOP, AOF_NOPS, AOF_COMMENT, AOF_SB, AOF_ENTRY, AOF_HANDLER, AOF_TYPES };
#define AOF_MAGIC 0x32456250u
/* a module's flags */
enum { MOD_PACKED = 1, MOD_CASE = 2, MOD_LANGUAGE = 8, MOD_SOURCE = 16, MOD_DEFERRED = 32 };
/* an area's flags */
enum { AREA_READONLY = 1, AREA_PIC = 2, AREA_SHARED = 4, AREA_CODE = 8, AREA_COMMON = 16, AREA_COMDEF = 32, AREA_NOINIT = 64 };
/* types of symbols */
enum { SYM_ABSOLUTE, SYM_DATA, SYM_CODE };
/* modes of a link or a relocation */
enum { REF_CONSTANT = 0, REF_AREA = 1, REF_ADDRESS = 3, REF_PROCEDURE = 4, REF_LOCAL = 5, REF_LENGTH = 6, REF_AREA_END = 7 };
/* kinds of a word in an image. 2 to 5 are the sections, too */
enum { CONSTANT, PROCEDURE, PURE, READONLY, WRITEABLE, UNINITIALISED, DEFERRED_PROCEDURE, DEFERRED_DATA };

/* A name: its length, and then its characters. There is only one of each, so that equal names are at the same address */
typedef const byte *name_t;

struct file {
	const char *filename;
	int library;
	int used;
};

struct area {
	word flags;
	int align;		/* as a power of 2 */
	word size;
	name_t name;
	struct block *block;	/* where it goes */
	word offset;		/* in that */
};

/* Something that a module refers to. Its module's name may be empty */
struct need {
	name_t module, name;
};

struct module {
	struct file *file;
	word start;		/* where its commands are in the file: after the header */
	name_t name;
	int flags;
	int loaded;
	int area_count;
	struct area *areas;	/* the first is areas[0], for tag 1 */
	int need_count;
	struct need *needs;
	word relocations;	/* how many there are */
	int code;		/* the index of its code area, or -1 */
	int low, high;		/* the first link, and the one after the last. Those from -4 to -1 are reserved */
	int number;		/* its first entry in the module table, from 1 */
	int entries;		/* more than 1 if it has over 64 KB of code */
	word link_base;		/* in words, from the start of all link tables */
	struct module *next;
};

struct symbol {
	name_t name;
	struct module *module;
	int type;
	int area;
	int offset;
	int reported;		/* as defined by others too: 1 in a warning, 2 in an error */
	struct symbol *next;	/* with the same hash */
};

/* Areas that are together: those with the same flags, or a common area */
struct block {
	word flags;
	name_t name;		/* if it is common */
	int align;
	word size;
	int section;
	word offset;		/* in the section */
	struct block *next;
};

/* A link, or a double word to relocate */
struct reference {
	int mode;
	int offset;
	int area;
	name_t module, name;
};

/* What a word of the image is */
struct value {
	int kind;
	word word;
	name_t module, name;
};

/* plaof.c: reading object files. One is open at a time */
int rd_byte(void);
word rd_disp(void);
int rd_signed(void);
void rd_into(byte *, word length);
void rd_reference(struct reference *);
void rd_sb(struct reference *);		/* its mode may be any number */
void rd_skip(int command);		/* one that the caller has no use for */
void rd_bad(const char *why);
void rd_open(const struct module *);	/* to read its commands */
void rd_close(void);
void add_file(struct file *);		/* notes what is in all its modules */

/* pllink.c: which modules are in the program, and where */
extern struct module *modules;
extern struct block *blocks;
extern word sections[6];		/* their sizes */
extern struct symbol entry_symbol;
extern word link_count;
extern int module_count;		/* entries in the module table */
void add_symbol(const struct symbol *);
void add_module(struct module *);
int is_new_need(const struct module *, name_t module, name_t name);
void link_all(void);
#define HASHES 1024
extern struct symbol *symbols[HASHES];
name_t intern(const byte *);		/* the one copy of a name */
void evaluate(struct module *, const struct reference *, struct value *);
struct area *area_of(const struct module *, int tag);
word descriptor(const struct module *, word offset);
void check_procedure(const struct module *, word offset, name_t);

/* plrif.c: making the image, and then writing it. The first finds what is wrong with the program */
void make_image(void);
void write_image(void *stream);		/* a FILE */

/* plmap.c */
void write_map(void *stream);		/* a FILE */

/* plrun.c: messages, memory, and all of it together */
extern int errors;
void *get_memory(size_t);		/* cleared, and never given back */
void *grow(void *list, word count, word *room, size_t size);	/* room for one more in a list */
void fatal(const char *format, ...);
void error(const char *format, ...);
void warning(const char *format, ...);
const char *text(name_t);		/* for a message: there are four buffers */
int link_files(struct file *files[], int count, const char *output, const char *map);	/* map may be NULL. Returns errors */

#endif
