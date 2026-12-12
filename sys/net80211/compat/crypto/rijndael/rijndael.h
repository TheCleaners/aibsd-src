/*	$NetBSD$	*/

/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The aiBSD contributors.
 * All rights reserved.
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

/*
 * FreeBSD's rijndael(9) interface over NetBSD's aes(9), which picks a
 * constant-time implementation (AES-NI, ARMv8 AES, or bitsliced
 * software) at boot.  The 802.11 ciphers (CCMP, GCMP) use single-block
 * encryption only.
 */

#ifndef _NET80211_COMPAT_CRYPTO_RIJNDAEL_RIJNDAEL_H_
#define _NET80211_COMPAT_CRYPTO_RIJNDAEL_RIJNDAEL_H_

#include <sys/types.h>
#include <sys/systm.h>

#include <crypto/aes/aes.h>

#define	RIJNDAEL_MAXKC		(256 / 32)
#define	RIJNDAEL_MAXKB		(256 / 8)
#define	RIJNDAEL_MAXNR		14

typedef struct {
	struct aesenc	enc;
	struct aesdec	dec;
	uint32_t	nr;		/* number of rounds; 0: no key */
} rijndael_ctx;

static __inline int
rijndael_set_key(rijndael_ctx *ctx, const u_char *key, int bits)
{

	switch (bits) {
	case 128:
		ctx->nr = aes_setenckey128(&ctx->enc, key);
		(void)aes_setdeckey128(&ctx->dec, key);
		break;
	case 192:
		ctx->nr = aes_setenckey192(&ctx->enc, key);
		(void)aes_setdeckey192(&ctx->dec, key);
		break;
	case 256:
		ctx->nr = aes_setenckey256(&ctx->enc, key);
		(void)aes_setdeckey256(&ctx->dec, key);
		break;
	default:
		ctx->nr = 0;
		return -1;
	}
	return 0;
}

static __inline void
rijndael_encrypt(const rijndael_ctx *ctx, const u_char *src, u_char *dst)
{

	KASSERT(ctx->nr != 0);
	aes_enc(&ctx->enc, src, dst, ctx->nr);
}

static __inline void
rijndael_decrypt(const rijndael_ctx *ctx, const u_char *src, u_char *dst)
{

	KASSERT(ctx->nr != 0);
	aes_dec(&ctx->dec, src, dst, ctx->nr);
}

#endif /* _NET80211_COMPAT_CRYPTO_RIJNDAEL_RIJNDAEL_H_ */
