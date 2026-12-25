/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Writes a letter for each constructor and destructor of a program, in
 * the order in which they run.
 */

#include <stdlib.h>
#include <unistd.h>

static void
say(char c)
{

	if (write(STDOUT_FILENO, &c, 1) != 1)
		_exit(1);
}

#define	CTOR(name, c, ...)						      \
static void __attribute__((__constructor__ __VA_ARGS__))		      \
name(void)								      \
{									      \
									      \
	say(c);								      \
}
#define	DTOR(name, c, ...)						      \
static void __attribute__((__destructor__ __VA_ARGS__))			      \
name(void)								      \
{									      \
									      \
	say(c);								      \
}

CTOR(ctor, 'c')
CTOR(ctor_200, 'b', (200))
CTOR(ctor_101, 'a', (101))
DTOR(dtor, 'C')
DTOR(dtor_200, 'B', (200))
DTOR(dtor_101, 'A', (101))

static void
handler(void)
{

	say('x');
}

int
main(void)
{

	if (atexit(handler) == -1)
		return 1;
	say('m');
	return 0;
}
