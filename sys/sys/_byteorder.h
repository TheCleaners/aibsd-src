/*	$NetBSD$	*/

/*
 * Copyright (c) 1987, 1991, 1993
 *	The Regents of the University of California.  All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. Neither the name of the University nor the names of its contributors
 *    may be used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE REGENTS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE REGENTS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 *
 *	@(#)endian.h	8.1 (Berkeley) 6/11/93
 */

/*
 * Byte order alone: _BYTE_ORDER and the __ESWAPn() swaps, then the
 * network conversions in_addr_t, in_port_t, htonl(), htons(), ntohl()
 * and ntohs(), which <netinet/in.h> and <arpa/inet.h> need without the
 * rest of <sys/endian.h>.  The second part has its own guard: a strict
 * <endian.h> defines __BYTEORDER_NO_NET to leave it out, and a later
 * <arpa/inet.h> still gets it.
 */

#ifndef _SYS__BYTEORDER_H_
#define	_SYS__BYTEORDER_H_

#include <sys/featuretest.h>

#define	_LITTLE_ENDIAN	1234	/* LSB first: i386, vax */
#define	_BIG_ENDIAN	4321	/* MSB first: 68000, ibm, net */
#define	_PDP_ENDIAN	3412	/* LSB first in word, MSW first in long */

#include <machine/endian_machdep.h>

#ifndef _LOCORE

#include <sys/ansi.h>
#include <sys/cdefs.h>
#if defined(_NETBSD_SOURCE) || defined(_KERNEL) || defined(_STANDALONE)
#include <sys/stdint.h>
#else
#include <sys/_stdint.h>	/* the types; limits stay in <stdint.h> */
#endif

#if defined(_NETBSD_SOURCE) || defined(_KERNEL) || defined(_STANDALONE)
#include <machine/bswap.h>
#define	__ESWAP16(x)	bswap16(x)
#define	__ESWAP32(x)	bswap32(x)
#define	__ESWAP64(x)	bswap64(x)
#else	/* strict: no bswap16() and friends in the namespace */
#define	__ESWAP16(x)	__builtin_bswap16(x)
#define	__ESWAP32(x)	__builtin_bswap32(x)
#define	__ESWAP64(x)	__builtin_bswap64(x)
#endif

#endif /* !_LOCORE */
#endif /* !_SYS__BYTEORDER_H_ */

#if !defined(_SYS__BYTEORDER_NET_) && !defined(__BYTEORDER_NO_NET) && \
    !defined(_LOCORE)
#define	_SYS__BYTEORDER_NET_

#ifndef in_addr_t
typedef __in_addr_t	in_addr_t;
#define	in_addr_t	__in_addr_t
#endif

#ifndef in_port_t
typedef __in_port_t	in_port_t;
#define	in_port_t	__in_port_t
#endif

__BEGIN_DECLS
uint32_t htonl(uint32_t) __constfunc;
uint16_t htons(uint16_t) __constfunc;
uint32_t ntohl(uint32_t) __constfunc;
uint16_t ntohs(uint16_t) __constfunc;
__END_DECLS

/*
 * Macros for network/external number representation conversion.
 */
#if _BYTE_ORDER == _BIG_ENDIAN && !defined(__lint__)
#define	ntohl(x)	__CAST(uint32_t, (x))
#define	ntohs(x)	__CAST(uint16_t, (x))
#define	htonl(x)	__CAST(uint32_t, (x))
#define	htons(x)	__CAST(uint16_t, (x))
#else
#define	ntohl(x)	__ESWAP32(__CAST(uint32_t, (x)))
#define	ntohs(x)	__ESWAP16(__CAST(uint16_t, (x)))
#define	htonl(x)	__ESWAP32(__CAST(uint32_t, (x)))
#define	htons(x)	__ESWAP16(__CAST(uint16_t, (x)))
#endif

#endif /* !_SYS__BYTEORDER_NET_ */
