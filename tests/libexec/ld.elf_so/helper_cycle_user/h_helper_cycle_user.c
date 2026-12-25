/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

int	cycle_ab(void);
int	cycle_ba(void);
int	cycle_user(void);

int
cycle_user(void)
{

	return 10 * cycle_ab() + cycle_ba();
}
