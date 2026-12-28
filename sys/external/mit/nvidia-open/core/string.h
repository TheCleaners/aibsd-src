/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#ifndef NVIDIA_CORE_STRING_H
#define	NVIDIA_CORE_STRING_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif
int	memcmp(const void *, const void *, size_t);
void	*memcpy(void *, const void *, size_t);
void	*memmove(void *, const void *, size_t);
void	*memset(void *, int, size_t);
int	strcmp(const char *, const char *);
size_t	strlen(const char *);
int	strncmp(const char *, const char *, size_t);
char	*strncpy(char *, const char *, size_t);
#ifdef __cplusplus
}
#endif

#endif
