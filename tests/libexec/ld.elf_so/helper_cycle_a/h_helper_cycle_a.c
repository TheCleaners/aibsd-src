/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

int	cycle_a(void);
int	cycle_ab(void);
int	cycle_b(void);

int
cycle_a(void)
{

	return 1;
}

int
cycle_ab(void)
{

	return cycle_a() + cycle_b();
}
