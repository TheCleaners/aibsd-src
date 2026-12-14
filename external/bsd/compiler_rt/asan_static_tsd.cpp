/*
 * Copyright (c) 2026 The aiBSD contributors
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Linked into the static ASan runtime, whose asan_rtl.cpp is compiled
 * with -DPlatformTSDDtor=NetBSDStaticTSDDtor, so that this is the
 * destructor of ASan's per-thread state.
 *
 * Linked statically on NetBSD, ASan keeps that state in a C++
 * thread_local object (asan_posix.cpp), since pthread keys cannot be
 * used that early, and the object's destructor runs the TSD
 * destructor.  exit() runs the main thread's thread_local destructors
 * before the atexit handlers, LeakSanitizer's check among them, which
 * then no longer found the main thread: it skipped the main stack and
 * TLS as roots and reported everything reachable only from them as
 * leaked.  Leave the main thread registered, as a pthread key (the TSD
 * of every other ASan configuration) would: exit() runs no TSD
 * destructors.
 */

#include "asan/asan_internal.h"
#include "asan/asan_thread.h"

namespace __asan {

void NetBSDStaticTSDDtor(void *tsd) {
  if (static_cast<AsanThreadContext *>(tsd)->tid == kMainTid)
    return;
  PlatformTSDDtor(tsd);
}

}  // namespace __asan
