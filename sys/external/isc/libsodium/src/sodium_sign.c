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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHORS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHORS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * What Ed25519 signature verification (crypto_sign/ed25519/ref10/open.c)
 * needs beyond the files built for libsodium: libsodium's verify.c and
 * sign.c bring more than that and clash with the kernel's stand-ins.
 * _crypto_sign_ed25519_ref10_hinit is libsodium's (ISC licence), from
 * crypto_sign/ed25519/ref10/sign.c.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/types.h>
#include <lib/libkern/libkern.h>

#include "crypto_hash_sha512.h"

int	crypto_verify_32(const unsigned char *, const unsigned char *);
void	_crypto_sign_ed25519_ref10_hinit(crypto_hash_sha512_state *, int);

int
crypto_verify_32(const unsigned char *x, const unsigned char *y)
{

	/* 0 if equal, -1 if not, as crypto_verify_16. */
	return consttime_memequal(x, y, 32) - 1;
}

void
_crypto_sign_ed25519_ref10_hinit(crypto_hash_sha512_state *hs, int prehashed)
{
	static const unsigned char DOM2PREFIX[32 + 2] = {
		'S', 'i', 'g', 'E', 'd', '2', '5', '5', '1', '9', ' ',
		'n', 'o', ' ',
		'E', 'd', '2', '5', '5', '1', '9', ' ',
		'c', 'o', 'l', 'l', 'i', 's', 'i', 'o', 'n', 's', 1, 0
	};

	crypto_hash_sha512_init(hs);
	if (prehashed)
		crypto_hash_sha512_update(hs, DOM2PREFIX, sizeof DOM2PREFIX);
}
