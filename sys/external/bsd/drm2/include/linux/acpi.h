/*	$NetBSD: acpi.h,v 1.11 2024/04/16 14:34:03 riastradh Exp $	*/

/*-
 * Copyright (c) 2013 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Taylor R. Campbell.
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
 * THIS SOFTWARE IS PROVIDED BY THE NETBSD FOUNDATION, INC. AND CONTRIBUTORS
 * ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
 * TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION OR CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#ifndef _LINUX_ACPI_H_
#define _LINUX_ACPI_H_

#include <linux/device_netbsd.h>	/* struct device is Linux's */

/*
 * Whether the kernel has ACPI: acpica(4) in a kernel build; in a module
 * build, which cannot know, the ports whose GENERIC kernels have it.
 */
#ifdef _KERNEL_OPT
#include "acpica.h"
#if NACPICA > 0
#define	LINUX_ACPI		1
#endif
#elif defined(__x86_64__) || defined(__i386__) || defined(__aarch64__)
#define	LINUX_ACPI		1
#endif

/*
 * The core of DRM is built without CONFIG_ACPI (amdgpu has it, see
 * kconfig_amdgpu.h), so this header must not define it: it offers
 * ACPICA's types and calls under their Linux names, and the Linux
 * ACPI bus glue (linux_acpi.c), where the kernel has ACPI.
 */
#ifdef LINUX_ACPI

#include <dev/acpi/acpivar.h>

#include <linux/types.h>
#include <linux/printk.h>
#include <linux/slab.h>
#include <linux/uuid.h>

typedef ACPI_HANDLE acpi_handle;
typedef ACPI_OBJECT_TYPE acpi_object_type;
typedef ACPI_SIZE acpi_size;
typedef ACPI_STATUS acpi_status;
typedef char *acpi_string;

/*
 * Linux runs ACPICA through acpisrc, which spells its structures' members
 * in lower case (obj->integer.value); NetBSD's ACPICA keeps ACPICA's
 * own spelling (obj->Integer.Value).  Linux code gets twins of the
 * structures it touches, with its member names and ACPICA's layout
 * (checked below), under the same tags: the tags are renamed, never
 * the members.  The calls cast between the two.
 */
union linux_acpi_object {
	acpi_object_type	type;
	struct {
		acpi_object_type	type;
		uint64_t		value;
	} integer;
	struct {
		acpi_object_type	type;
		uint32_t		length;
		char			*pointer;
	} string;
	struct {
		acpi_object_type	type;
		uint32_t		length;
		uint8_t			*pointer;
	} buffer;
	struct {
		acpi_object_type	type;
		uint32_t		count;
		union linux_acpi_object	*elements;
	} package;
	struct {
		acpi_object_type	type;
		acpi_object_type	actual_type;
		acpi_handle		handle;
	} reference;
	struct {
		acpi_object_type	type;
		uint32_t		proc_id;
		ACPI_IO_ADDRESS		pblk_address;
		uint32_t		pblk_length;
	} processor;
	struct {
		acpi_object_type	type;
		uint32_t		system_level;
		uint32_t		resource_order;
	} power_resource;
};

struct linux_acpi_object_list {
	uint32_t		count;
	union linux_acpi_object	*pointer;
};

struct linux_acpi_buffer {
	acpi_size		length;
	void			*pointer;
};

struct linux_acpi_table_header {
	char			signature[ACPI_NAMESEG_SIZE];
	uint32_t		length;
	uint8_t			revision;
	uint8_t			checksum;
	char			oem_id[ACPI_OEM_ID_SIZE];
	char			oem_table_id[ACPI_OEM_TABLE_ID_SIZE];
	uint32_t		oem_revision;
	char			asl_compiler_id[ACPI_NAMESEG_SIZE];
	uint32_t		asl_compiler_revision;
};

#define	LINUX_ACPI_SAME(T, t, M, m)					      \
	__CTASSERT(offsetof(T, M) == offsetof(t, m) &&			      \
	    sizeof(((T *)0)->M) == sizeof(((t *)0)->m))

__CTASSERT(sizeof(ACPI_OBJECT) == sizeof(union linux_acpi_object));
LINUX_ACPI_SAME(ACPI_OBJECT, union linux_acpi_object, Type, type);
LINUX_ACPI_SAME(ACPI_OBJECT, union linux_acpi_object, Integer.Value,
    integer.value);
LINUX_ACPI_SAME(ACPI_OBJECT, union linux_acpi_object, String.Length,
    string.length);
LINUX_ACPI_SAME(ACPI_OBJECT, union linux_acpi_object, String.Pointer,
    string.pointer);
LINUX_ACPI_SAME(ACPI_OBJECT, union linux_acpi_object, Buffer.Length,
    buffer.length);
LINUX_ACPI_SAME(ACPI_OBJECT, union linux_acpi_object, Buffer.Pointer,
    buffer.pointer);
LINUX_ACPI_SAME(ACPI_OBJECT, union linux_acpi_object, Package.Count,
    package.count);
LINUX_ACPI_SAME(ACPI_OBJECT, union linux_acpi_object, Package.Elements,
    package.elements);
LINUX_ACPI_SAME(ACPI_OBJECT, union linux_acpi_object, Reference.ActualType,
    reference.actual_type);
LINUX_ACPI_SAME(ACPI_OBJECT, union linux_acpi_object, Reference.Handle,
    reference.handle);
LINUX_ACPI_SAME(ACPI_OBJECT, union linux_acpi_object, Processor.ProcId,
    processor.proc_id);
LINUX_ACPI_SAME(ACPI_OBJECT, union linux_acpi_object, Processor.PblkAddress,
    processor.pblk_address);
LINUX_ACPI_SAME(ACPI_OBJECT, union linux_acpi_object, Processor.PblkLength,
    processor.pblk_length);
LINUX_ACPI_SAME(ACPI_OBJECT, union linux_acpi_object,
    PowerResource.SystemLevel, power_resource.system_level);
LINUX_ACPI_SAME(ACPI_OBJECT, union linux_acpi_object,
    PowerResource.ResourceOrder, power_resource.resource_order);

__CTASSERT(sizeof(ACPI_OBJECT_LIST) == sizeof(struct linux_acpi_object_list));
LINUX_ACPI_SAME(ACPI_OBJECT_LIST, struct linux_acpi_object_list, Count,
    count);
LINUX_ACPI_SAME(ACPI_OBJECT_LIST, struct linux_acpi_object_list, Pointer,
    pointer);

__CTASSERT(sizeof(ACPI_BUFFER) == sizeof(struct linux_acpi_buffer));
LINUX_ACPI_SAME(ACPI_BUFFER, struct linux_acpi_buffer, Length, length);
LINUX_ACPI_SAME(ACPI_BUFFER, struct linux_acpi_buffer, Pointer, pointer);

__CTASSERT(sizeof(ACPI_TABLE_HEADER) ==
    sizeof(struct linux_acpi_table_header));
LINUX_ACPI_SAME(ACPI_TABLE_HEADER, struct linux_acpi_table_header,
    Signature, signature);
LINUX_ACPI_SAME(ACPI_TABLE_HEADER, struct linux_acpi_table_header,
    Length, length);
LINUX_ACPI_SAME(ACPI_TABLE_HEADER, struct linux_acpi_table_header,
    Revision, revision);
LINUX_ACPI_SAME(ACPI_TABLE_HEADER, struct linux_acpi_table_header,
    Checksum, checksum);
LINUX_ACPI_SAME(ACPI_TABLE_HEADER, struct linux_acpi_table_header,
    OemId, oem_id);
LINUX_ACPI_SAME(ACPI_TABLE_HEADER, struct linux_acpi_table_header,
    OemTableId, oem_table_id);
LINUX_ACPI_SAME(ACPI_TABLE_HEADER, struct linux_acpi_table_header,
    OemRevision, oem_revision);
LINUX_ACPI_SAME(ACPI_TABLE_HEADER, struct linux_acpi_table_header,
    AslCompilerId, asl_compiler_id);
LINUX_ACPI_SAME(ACPI_TABLE_HEADER, struct linux_acpi_table_header,
    AslCompilerRevision, asl_compiler_revision);

/* The FADT, as far as Linux code reads it (acpi_gbl_FADT below).  */
struct linux_acpi_table_fadt {
	struct linux_acpi_table_header	header;
	uint8_t		linux_unused[offsetof(ACPI_TABLE_FADT, Flags) -
			    sizeof(ACPI_TABLE_HEADER)];
	uint32_t	flags;
};
LINUX_ACPI_SAME(ACPI_TABLE_FADT, struct linux_acpi_table_fadt, Header, header);
LINUX_ACPI_SAME(ACPI_TABLE_FADT, struct linux_acpi_table_fadt, Flags, flags);

#undef	LINUX_ACPI_SAME

/* From here on, Linux code's ACPICA structures are the twins.  */
#define	acpi_object		linux_acpi_object
#define	acpi_object_list	linux_acpi_object_list
#define	acpi_buffer		linux_acpi_buffer
#define	acpi_table_header	linux_acpi_table_header
#define	acpi_table_fadt		linux_acpi_table_fadt
#define	acpi_gbl_FADT		\
	(*(const struct linux_acpi_table_fadt *)&AcpiGbl_FADT)

/*
 * ACPICA calls under their Linux names, on the twins.  The strings are
 * const as Linux code passes them (NetBSD compiles with -Wwrite-strings;
 * ACPICA does not write them).
 */
static inline acpi_status
acpi_get_name(acpi_handle handle, uint32_t nametype, struct acpi_buffer *ret)
{
	return AcpiGetName(handle, nametype, (ACPI_BUFFER *)ret);
}

static inline acpi_status
acpi_get_handle(acpi_handle parent, const char *pathname,
    acpi_handle *handlep)
{
	return AcpiGetHandle(parent, __UNCONST(pathname), handlep);
}

static inline acpi_status
acpi_get_table(const char *signature, uint32_t instance,
    struct acpi_table_header **tablep)
{
	return AcpiGetTable(__UNCONST(signature), instance,
	    (ACPI_TABLE_HEADER **)tablep);
}

static inline void
acpi_put_table(struct acpi_table_header *table)
{
	AcpiPutTable((ACPI_TABLE_HEADER *)table);
}

static inline const char *
acpi_format_exception(acpi_status status)
{
	return AcpiFormatException(status);
}

/* Messages about an ACPI object.  */
#define	acpi_handle_err(h, fmt, ...)					      \
	do { (void)(h); pr_err(fmt, ##__VA_ARGS__); } while (0)
#define	acpi_handle_warn(h, fmt, ...)					      \
	do { (void)(h); pr_warn(fmt, ##__VA_ARGS__); } while (0)
#define	acpi_handle_info(h, fmt, ...)					      \
	do { (void)(h); pr_info(fmt, ##__VA_ARGS__); } while (0)
#define	acpi_handle_debug(h, fmt, ...)					      \
	do { (void)(h); pr_debug(fmt, ##__VA_ARGS__); } while (0)

/*
 * On Linux, ACPICA allocates with kmalloc, so drivers free the results
 * of ACPI methods with kfree or ACPI_FREE, as it suits them.  Here
 * ACPICA allocates with malloc(9): the calls below hand Linux code a
 * kmalloc copy instead, and ACPI_FREE is kfree, as on Linux.
 */
#undef	ACPI_FREE
#define	ACPI_FREE(p)		kfree(p)

#define	acpi_evaluate_object	linux_acpi_evaluate_object
#define	acpi_evaluate_dsm	linux_acpi_evaluate_dsm
#define	acpi_evaluate_dsm_typed	linux_acpi_evaluate_dsm_typed
#define	acpi_check_dsm		linux_acpi_check_dsm

/* A package for the fourth _DSM argument.  */
#define	ACPI_INIT_DSM_ARGV4(cnt, eles)					      \
{									      \
	.package.type = ACPI_TYPE_PACKAGE,				      \
	.package.count = (cnt),						      \
	.package.elements = (eles)					      \
}

acpi_status acpi_evaluate_object(acpi_handle, const char *,
    struct acpi_object_list *, struct acpi_buffer *);
union acpi_object *acpi_evaluate_dsm(acpi_handle, const guid_t *,
    uint64_t, uint64_t, union acpi_object *);
union acpi_object *acpi_evaluate_dsm_typed(acpi_handle, const guid_t *,
    uint64_t, uint64_t, union acpi_object *, acpi_object_type);
bool acpi_check_dsm(acpi_handle, const guid_t *, uint64_t, uint64_t);

struct device;
struct acpi_device;		/* an acpi_devnode; see linux_acpi.c */

/*
 * A device's ACPI node and its handle.  ACPICA's handle type is also
 * spelled ACPI_HANDLE (Linux's ACPICA spells it acpi_handle), so the
 * macro is function-like: ACPICA's casts, (ACPI_HANDLE) x, are not
 * followed by a parenthesis and keep the type.
 */
#define	ACPI_COMPANION(dev)	linux_acpi_companion(dev)
#define	ACPI_HANDLE(dev)	linux_acpi_handle(dev)

struct acpi_device *linux_acpi_companion(struct device *);
acpi_handle linux_acpi_handle(struct device *);

#include <acpi/acpi_bus.h>

void	linux_acpi_init(void);
void	linux_acpi_fini(void);
bool	linux_acpi_listening(void);

#else	/* !LINUX_ACPI */

typedef void *acpi_handle;	/* as ACPICA's ACPI_HANDLE */

struct acpi_device;

#define	ACPI_COMPANION(dev)	((void)(dev), (struct acpi_device *)NULL)
#define	ACPI_HANDLE(dev)	((void)(dev), (acpi_handle)NULL)

#endif	/* LINUX_ACPI */

/* Linux's ACPI AC adapter driver: the class of its bus events.  */
#define	ACPI_AC_CLASS		"ac_adapter"

#endif  /* _LINUX_ACPI_H_ */
