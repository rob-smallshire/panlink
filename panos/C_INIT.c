/*
 * The start of panlink on Panos. A module of this name takes the place of the one in PCC's library, which has Panos divide the
 * command line into words, and refuses options that it doesn't know. panlink has Panos decode its own, in plpanos.c.
 */
void _initio(const char *, const char *, const char *);

int _ieee;
int _argc = 1;
char *_argv[2] = { "panlink", 0 };

void _init(void)
{
	_initio("Input:", "Output:", "Error:");
}
