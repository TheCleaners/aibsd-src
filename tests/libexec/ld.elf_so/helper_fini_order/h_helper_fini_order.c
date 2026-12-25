/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Tells the program about each initialization and termination function,
 * in the order in which they run.
 */

void	fini_order_log(char);
void	helper_init(void);
void	helper_fini(void);

#define	CTOR(name, c, ...)						      \
static void __attribute__((__constructor__ __VA_ARGS__))		      \
name(void)								      \
{									      \
									      \
	fini_order_log(c);						      \
}
#define	DTOR(name, c, ...)						      \
static void __attribute__((__destructor__ __VA_ARGS__))			      \
name(void)								      \
{									      \
									      \
	fini_order_log(c);						      \
}

CTOR(ctor, 'c')
CTOR(ctor_200, 'b', (200))
CTOR(ctor_101, 'a', (101))
DTOR(dtor, 'C')
DTOR(dtor_200, 'B', (200))
DTOR(dtor_101, 'A', (101))

/* DT_INIT */
void
helper_init(void)
{

	fini_order_log('i');
}

/* DT_FINI */
void
helper_fini(void)
{

	fini_order_log('I');
}
