/*
 * Copyright (c) 2026 The aiBSD contributors
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Linked into the sanitizer runtimes that intercept pthread_create and
 * pthread_join (TSan, ASan, LSan, MSan; those of TSan, ASan and LSan
 * also intercept pthread_detach: SANITIZER_THR_DETACH).
 *
 * <pthread.h> renames pthread_join and pthread_detach, and
 * pthread_create under _NETBSD_PTHREAD_CREATE_WEAK, to libc's
 * __libc_thr_* entry points, which libpthread overrides, so programs
 * call those names.  The runtimes intercept only the pthread_* names
 * (and, upstream, __libc_thr_once, __libc_thr_keycreate and a few
 * others): without these, TSan saw no join and reported every joined
 * thread as leaked, ASan and LSan lost track of thread exits, MSan left
 * a joined thread's result poisoned.
 *
 * Each forwards to the runtime's own interceptor for the pthread_*
 * name, by a tail call, so that reports name pthread_create as
 * upstream's tests expect.  The interceptors are found by symbol
 * preemption; none needs the libc function itself (REAL()).
 */

#include "interception/interception.h"

#if SANITIZER_NETBSD
extern "C" {
int WRAP(pthread_create)(void *, void *, void *(*)(void *), void *);
int WRAP(pthread_join)(void *, void **);
#ifdef SANITIZER_THR_DETACH
int WRAP(pthread_detach)(void *);
#endif
}

INTERCEPTOR(int, __libc_thr_create, void *th, void *attr,
            void *(*callback)(void *), void *param) {
  return WRAP(pthread_create)(th, attr, callback, param);
}

INTERCEPTOR(int, __libc_thr_join, void *th, void **ret) {
  return WRAP(pthread_join)(th, ret);
}

#ifdef SANITIZER_THR_DETACH
INTERCEPTOR(int, __libc_thr_detach, void *th) {
  return WRAP(pthread_detach)(th);
}
#endif
#endif  // SANITIZER_NETBSD
