/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

int	cycle_a(void);
int	cycle_b(void);
int	cycle_ba(void);

int
cycle_b(void)
{

	return 2;
}

int
cycle_ba(void)
{

	return cycle_b() - cycle_a();
}
