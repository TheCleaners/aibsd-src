/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors.
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#ifndef _I915_I915_TRACE_NOGPL_H_
#define _I915_I915_TRACE_NOGPL_H_

/*
 * i915's tracepoints in a build without GPL code (MKDRM_GPL=no, options
 * DRM_NO_GPL), included into every i915 source before any other.
 *
 * i915's three tracepoint headers (i915_trace.h, intel_uncore_trace.h,
 * display/intel_display_trace.h) are GPL only.  Its sources include
 * them by name from their own directories, where no include path can
 * put another file first (and clang has no -I-), so they are still read
 * -- for the headers they include -- but define nothing: their event
 * definitions expand to nothing (LINUX_TRACEPOINTS_ELSEWHERE,
 * <linux/tracepoint.h>), and the tracepoints are these, the ones i915's
 * own sources call.  Tracing is not offered on NetBSD, so each takes
 * any arguments, evaluates none, and does nothing, as the GPL build's
 * (empty inline functions from <linux/tracepoint.h>) do.
 */

#define	LINUX_TRACEPOINTS_ELSEWHERE	1

static inline void
__i915_notrace(int dummy, ...)
{
	(void)dummy;
}

/* Never called: the arguments count as used and are not evaluated.  */
#define	__I915_NOTRACE(...)						      \
	do {								      \
		if (0)							      \
			__i915_notrace(0, ##__VA_ARGS__);		      \
	} while (0)

#define	trace_g4x_wm(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_i915_context_create(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_i915_context_free(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_i915_gem_evict(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_i915_gem_evict_node(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_i915_gem_evict_vm(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_i915_gem_object_clflush(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_i915_gem_object_create(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_i915_gem_object_destroy(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_i915_gem_object_fault(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_i915_gem_object_pread(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_i915_gem_object_pwrite(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_i915_gem_shrink(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_i915_ppgtt_create(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_i915_ppgtt_release(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_i915_reg_rw(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_i915_request_add(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_i915_request_execute(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_i915_request_guc_submit(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_i915_request_in(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_i915_request_out(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_i915_request_queue(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_i915_request_retire(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_i915_request_submit(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_i915_request_wait_begin(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_i915_request_wait_end(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_i915_vma_bind(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_i915_vma_unbind(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_intel_context_ban(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_intel_context_create(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_intel_context_deregister(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_intel_context_deregister_done(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_intel_context_do_pin(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_intel_context_do_unpin(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_intel_context_fence_release(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_intel_context_free(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_intel_context_register(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_intel_context_reset(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_intel_context_sched_disable(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_intel_context_sched_done(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_intel_context_sched_enable(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_intel_context_set_prio(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_intel_context_steal_guc_id(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_intel_cpu_fifo_underrun(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_intel_crtc_flip_done(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_intel_crtc_vblank_work_end(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_intel_crtc_vblank_work_start(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_intel_fbc_activate(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_intel_fbc_deactivate(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_intel_fbc_nuke(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_intel_frontbuffer_flush(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_intel_frontbuffer_invalidate(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_intel_memory_cxsr(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_intel_pch_fifo_underrun(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_intel_pipe_crc(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_intel_pipe_disable(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_intel_pipe_enable(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_intel_pipe_scaler_update_arm(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_intel_pipe_update_end(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_intel_pipe_update_start(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_intel_pipe_update_vblank_evaded(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_intel_plane_async_flip(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_intel_plane_disable_arm(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_intel_plane_scaler_update_arm(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_intel_plane_update_arm(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_intel_plane_update_noarm(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_intel_scaler_disable_arm(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_vlv_fifo_size(...)	__I915_NOTRACE(__VA_ARGS__)
#define	trace_vlv_wm(...)	__I915_NOTRACE(__VA_ARGS__)

#endif	/* _I915_I915_TRACE_NOGPL_H_ */
