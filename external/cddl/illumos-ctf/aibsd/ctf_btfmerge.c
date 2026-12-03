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
 * Merge the CTF of many objects into one container with libbpf's BTF
 * deduplication.
 *
 * Every object carries its own copy of each header type it uses, and
 * types refer to each other in cycles, so deciding which are the same
 * is a graph problem.  libbpf's btf__dedup() solves it in close to
 * linear time.  So:
 *
 * 1. Translate each input container into one BTF, the types of input i
 *    numbered from a base of its own.  BTF can say everything C types in
 *    CTF say; where a field has no BTF counterpart it is kept in a way
 *    dedup compares (see ctf_btf_int(), ctf_btf_members()).
 * 2. For each function and data symbol of each input that has type
 *    data, add a BTF FUNC (of a FUNC_PROTO) or VAR with a name of our
 *    own ("c<n>", n indexing cbm_syms).  Names keep these apart through
 *    dedup, and afterwards they say where each symbol's type went.
 * 3. btf__dedup().
 * 4. Write the deduplicated types into a new version 3 container, then
 *    give each symbol of the output's symbol table the type of the
 *    input symbol it came from, matched by name and, for local
 *    symbols, by the file (STT_FILE) they belong to, with the rules of
 *    illumos's ctf_merge_symbol_match().
 */

#include <ctf_impl.h>
#include <libctf_impl.h>
#include <sys/debug.h>

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <bpf/btf.h>
#include <linux/btf.h>

#include "ctf_btfmerge.h"

typedef struct cbm_sym {
	const char *cs_name;		/* symbol name */
	const char *cs_file;		/* STT_FILE for local symbols */
	Elf64_Sym cs_sym;		/* the input's symbol */
	int cs_func;			/* function (or data object) */
	__u32 cs_type;			/* after dedup: FUNC_PROTO or type */
	struct cbm_sym *cs_next;	/* hash chain by name */
} cbm_sym_t;

typedef struct cbm {
	struct btf *cbm_btf;
	ctf_file_t *cbm_fp;		/* input being translated */
	long cbm_base;			/* BTF id of its type 1, less 1 */
	int cbm_err;

	cbm_sym_t *cbm_syms;
	size_t cbm_nsyms, cbm_asyms;
	cbm_sym_t **cbm_hash;		/* by name */
	size_t cbm_hashlen;

	ctf_file_t *cbm_out;
	ctf_id_t *cbm_map;		/* BTF id -> output CTF id */
	__u32 cbm_ntypes;		/* BTF types after dedup, plus 1 */

	char **cbm_rootnames;		/* named types seen, by namespace */
	size_t cbm_rootlen;
} cbm_t;

/* Output types not yet made. */
#define	CBM_NONE	((ctf_id_t)-2)
#define	CBM_UNTRANSLATED	"__ctf_untranslated"	/* see ctf_btf_type() */

static ulong_t
cbm_strhash(const char *s)
{
	ulong_t h = 5381;

	while (*s != '\0')
		h = h * 33 + (uchar_t)*s++;
	return (h);
}

static int
cbm_berr(cbm_t *c, int r, const char *what, const char *name)
{
	if (r < 0 && c->cbm_err == 0) {
		ctf_dprintf("btf: %s %s: %d\n", what, name != NULL ? name : "",
		    r);
		c->cbm_err = ECTF_CONVBKERR;
	}
	return (r);
}

static int
cbm_map(cbm_t *c, ctf_id_t t)
{
	return (t == 0 || t == CTF_ERR ? 0 : (int)(c->cbm_base + t));
}

/*
 * The writable BTF type with id: libbpf's types stay modifiable while
 * they are added to, and dedup compares exactly what is stored.
 */
static struct btf_type *
cbm_bt(cbm_t *c, int id)
{
	return ((struct btf_type *)(uintptr_t)btf__type_by_id(c->cbm_btf, id));
}

static const char *
cbm_rawname(ctf_file_t *fp, ctf_id_t id)
{
	ctf_file_t *f = fp;
	const void *tp = ctf_lookup_by_id(&f, id);
	const char *s;

	if (tp == NULL)
		return (NULL);
	s = ctf_strraw(f, ctf_tp_name(f, tp));
	return (s != NULL && *s != '\0' ? s : NULL);
}

/*
 * CTF integers carry an offset and a width in bits (bit-fields are
 * integers "unsigned int:3"); BTF's integer encoding has the same
 * fields, which btf__add_int() leaves at 0 and the byte size.  Set them.
 */
static int
ctf_btf_int(cbm_t *c, const char *name, const ctf_encoding_t *e)
{
	size_t sz = (e->cte_bits + 7) / 8;
	struct btf_type *t;
	int id;

	sz = sz <= 1 ? 1 : sz <= 2 ? 2 : sz <= 4 ? 4 : sz <= 8 ? 8 : 16;
	id = btf__add_int(c->cbm_btf, name != NULL ? name : "int", sz, 0);
	if (id < 0 || e->cte_bits > 255)
		return (id < 0 ? id : -EINVAL);
	t = cbm_bt(c, id);
	*(__u32 *)(t + 1) = ((e->cte_format & 0x0f) << 24) |
	    ((e->cte_offset & 0xff) << 16) | (e->cte_bits & 0xff);
	return (id);
}

/*
 * BTF floats are only a name and a size, any size we need, though
 * btf__add_float() checks for the usual ones.
 */
static int
ctf_btf_float(cbm_t *c, const char *name, ssize_t size)
{
	int id = btf__add_float(c->cbm_btf, name != NULL ? name : "float", 8);

	if (id >= 0)
		cbm_bt(c, id)->size = size;
	return (id);
}

typedef struct {
	cbm_t *cm_c;
	int cm_id;
} cbm_memb_t;

/*
 * Members keep their bit offset whole and their width in their integer
 * type, the original BTF encoding of bit-fields (no kind_flag):
 * btf__add_field() would put widths in the offset's top byte, which
 * limits offsets to 2^24 bits.
 */
static int
ctf_btf_member(const char *name, ctf_id_t type, ulong_t off, void *arg)
{
	cbm_memb_t *cm = arg;
	cbm_t *c = cm->cm_c;
	const struct btf_type *t;
	struct btf_member *m;

	if (cbm_berr(c, btf__add_field(c->cbm_btf,
	    name != NULL && *name != '\0' ? name : NULL,
	    cbm_map(c, type), 0, 0), "member", name) < 0)
		return (0);
	t = btf__type_by_id(c->cbm_btf, cm->cm_id);
	m = (struct btf_member *)(uintptr_t)(btf_members(t) + btf_vlen(t) - 1);
	m->offset = off;
	return (0);
}

static int
ctf_btf_enumval(const char *name, int value, void *arg)
{
	cbm_t *c = arg;

	(void) cbm_berr(c, btf__add_enum_value(c->cbm_btf, name, value),
	    "enumerator", name);
	return (0);
}

static int
ctf_btf_func_proto(cbm_t *c, const ctf_funcinfo_t *fi, const ctf_id_t *argv)
{
	int id;
	uint_t i;

	id = btf__add_func_proto(c->cbm_btf, cbm_map(c, fi->ctc_return));
	if (id < 0)
		return (id);
	for (i = 0; i < fi->ctc_argc; i++)
		if (btf__add_func_param(c->cbm_btf, NULL,
		    cbm_map(c, argv[i])) < 0)
			return (-EINVAL);
	if ((fi->ctc_flags & CTF_FUNC_VARARG) &&
	    btf__add_func_param(c->cbm_btf, NULL, 0) < 0)
		return (-EINVAL);
	return (id);
}

/*
 * Translate type id of the current input.  Each CTF type becomes exactly
 * one BTF type, so that ids map by adding cbm_base; a type that fails
 * becomes a placeholder.
 */
static void
ctf_btf_type(cbm_t *c, ctf_id_t id)
{
	ctf_file_t *fp = c->cbm_fp;
	const char *name = cbm_rawname(fp, id);
	struct btf *b = c->cbm_btf;
	ctf_encoding_t e;
	ctf_arinfo_t a;
	ctf_funcinfo_t fi;
	ctf_id_t *argv;
	cbm_memb_t cm;
	int kind = ctf_type_kind(fp, id), r = -EINVAL;

	switch (kind) {
	case CTF_K_INTEGER:
		if (ctf_type_encoding(fp, id, &e) == 0)
			r = ctf_btf_int(c, name, &e);
		break;
	case CTF_K_FLOAT:
		r = ctf_btf_float(c, name, ctf_type_size(fp, id));
		break;
	case CTF_K_POINTER:
		r = btf__add_ptr(b, cbm_map(c, ctf_type_reference(fp, id)));
		break;
	case CTF_K_ARRAY:
		if (ctf_array_info(fp, id, &a) == 0)
			r = btf__add_array(b, cbm_map(c, a.ctr_index),
			    cbm_map(c, a.ctr_contents), a.ctr_nelems);
		break;
	case CTF_K_FUNCTION:
		if (ctf_func_info_by_id(fp, id, &fi) != 0)
			break;
		argv = calloc(fi.ctc_argc + 1, sizeof (ctf_id_t));
		if (argv == NULL)
			break;
		if (ctf_func_args_by_id(fp, id, fi.ctc_argc, argv) == 0)
			r = ctf_btf_func_proto(c, &fi, argv);
		free(argv);
		break;
	case CTF_K_STRUCT:
	case CTF_K_UNION:
		r = kind == CTF_K_STRUCT ?
		    btf__add_struct(b, name, ctf_type_size(fp, id)) :
		    btf__add_union(b, name, ctf_type_size(fp, id));
		if (r < 0)
			break;
		cm.cm_c = c;
		cm.cm_id = r;
		(void) ctf_member_iter(fp, id, ctf_btf_member, &cm);
		break;
	case CTF_K_ENUM:
		r = btf__add_enum(b, name, 4);
		if (r < 0)
			break;
		(void) ctf_enum_iter(fp, id, ctf_btf_enumval, c);
		cbm_bt(c, r)->size = ctf_type_size(fp, id);
		break;
	case CTF_K_FORWARD: {
		ctf_file_t *f = fp;
		const void *tp = ctf_lookup_by_id(&f, id);
		uint_t fk = tp != NULL ? ctf_tp_type(f, tp) : CTF_K_STRUCT;

		r = btf__add_fwd(b, name != NULL ? name : "",
		    fk == CTF_K_UNION ? BTF_FWD_UNION :
		    fk == CTF_K_ENUM ? BTF_FWD_ENUM : BTF_FWD_STRUCT);
		break;
	}
	case CTF_K_TYPEDEF:
		r = btf__add_typedef(b, name != NULL ? name : "",
		    cbm_map(c, ctf_type_reference(fp, id)));
		break;
	case CTF_K_VOLATILE:
		r = btf__add_volatile(b, cbm_map(c, ctf_type_reference(fp, id)));
		break;
	case CTF_K_CONST:
		r = btf__add_const(b, cbm_map(c, ctf_type_reference(fp, id)));
		break;
	case CTF_K_RESTRICT:
		r = btf__add_restrict(b, cbm_map(c, ctf_type_reference(fp, id)));
		break;
	default:
		break;
	}

	if (r < 0) {
		/*
		 * Keep the ids aligned: a typedef of void stands in, and
		 * becomes no type (0) in the output.  CTF_K_UNKNOWN, which
		 * older converters write for types they could not convert,
		 * is expected; illumos's merge drops those too.
		 */
		if (kind != CTF_K_UNKNOWN)
			ctf_dprintf("btf: type %ld kind %d %s not translated\n",
			    (long)id, kind, name != NULL ? name : "");
		(void) btf__add_typedef(b, CBM_UNTRANSLATED, 0);
	}
}

static int
cbm_addsym(cbm_t *c, const Elf64_Sym *symp, const char *file,
    const char *name, int func, __u32 btfid)
{
	cbm_sym_t *s;

	if (c->cbm_nsyms == c->cbm_asyms) {
		size_t n = c->cbm_asyms == 0 ? 4096 : c->cbm_asyms * 2;
		cbm_sym_t *v = realloc(c->cbm_syms, n * sizeof (*v));

		if (v == NULL)
			return (ENOMEM);
		c->cbm_syms = v;
		c->cbm_asyms = n;
	}
	s = &c->cbm_syms[c->cbm_nsyms++];
	s->cs_name = name;
	s->cs_file = ELF64_ST_BIND(symp->st_info) == STB_LOCAL ? file : NULL;
	s->cs_sym = *symp;
	s->cs_func = func;
	s->cs_type = btfid;	/* until dedup: the FUNC or VAR */
	s->cs_next = NULL;
	return (0);
}

/*
 * Record each symbol of an input that has type data, as a uniquely
 * named BTF FUNC or VAR.
 */
static int
ctf_btf_symbol(const Elf64_Sym *symp, ulong_t idx, const char *file,
    const char *name, boolean_t primary, void *arg)
{
	cbm_t *c = arg;
	ctf_file_t *fp = c->cbm_fp;
	char vname[32];
	ctf_funcinfo_t fi;
	ctf_id_t *argv, t;
	int id, err, local = ELF64_ST_BIND(symp->st_info) == STB_LOCAL;

	(void) snprintf(vname, sizeof (vname), "c%zu", c->cbm_nsyms);

	if (ELF64_ST_TYPE(symp->st_info) == STT_FUNC) {
		if (ctf_func_info(fp, idx, &fi) != 0)
			return (0);
		if ((argv = calloc(fi.ctc_argc + 1, sizeof (ctf_id_t))) == NULL)
			return (ENOMEM);
		if (ctf_func_args(fp, idx, fi.ctc_argc, argv) != 0) {
			free(argv);
			return (0);
		}
		id = ctf_btf_func_proto(c, &fi, argv);
		free(argv);
		if (id < 0 || (id = btf__add_func(c->cbm_btf, vname,
		    local ? BTF_FUNC_STATIC : BTF_FUNC_GLOBAL, id)) < 0)
			return (cbm_berr(c, id, "function", name), 0);
		err = cbm_addsym(c, symp, file, name, 1, id);
	} else {
		if ((t = ctf_lookup_by_symbol(fp, idx)) == CTF_ERR)
			return (0);
		if ((id = btf__add_var(c->cbm_btf, vname,
		    local ? BTF_VAR_STATIC : BTF_VAR_GLOBAL_ALLOCATED,
		    cbm_map(c, t))) < 0)
			return (cbm_berr(c, id, "object", name), 0);
		err = cbm_addsym(c, symp, file, name, 0, id);
	}
	return (err);
}

/*
 * After dedup, find our FUNCs and VARs and note the type each refers
 * to; hash the symbols by name.
 */
static int
cbm_collect(cbm_t *c)
{
	__u32 i, n = btf__type_cnt(c->cbm_btf);
	size_t k;

	for (i = 1; i < n; i++) {
		const struct btf_type *t = btf__type_by_id(c->cbm_btf, i);
		const char *nm;

		if (!btf_is_func(t) && !btf_is_var(t))
			continue;
		nm = btf__name_by_offset(c->cbm_btf, t->name_off);
		if (nm == NULL || nm[0] != 'c')
			continue;
		k = strtoul(nm + 1, NULL, 10);
		VERIFY(k < c->cbm_nsyms);
		c->cbm_syms[k].cs_type = t->type;
	}

	for (c->cbm_hashlen = 1024; c->cbm_hashlen < c->cbm_nsyms;)
		c->cbm_hashlen *= 2;
	if ((c->cbm_hash = calloc(c->cbm_hashlen, sizeof (cbm_sym_t *))) ==
	    NULL)
		return (ENOMEM);
	/* Insert in reverse, so that chains keep input order. */
	for (k = c->cbm_nsyms; k-- > 0;) {
		cbm_sym_t *s = &c->cbm_syms[k];
		ulong_t h = cbm_strhash(s->cs_name) & (c->cbm_hashlen - 1);

		s->cs_next = c->cbm_hash[h];
		c->cbm_hash[h] = s;
	}
	return (0);
}

/*
 * A name is visible (a root type) the first time it is seen in its
 * namespace; later types of the same name are kept, not visible, as in
 * the converter's output.  Bit-field integers ("unsigned int:3") are
 * never visible.
 */
static uint_t
cbm_root(cbm_t *c, int ns, const char *name)
{
	char key[2];
	ulong_t h;
	char **e;

	if (name == NULL || *name == '\0')
		return (CTF_ADD_ROOT);
	if (strchr(name, ':') != NULL)
		return (CTF_ADD_NONROOT);
	key[0] = '0' + ns;
	key[1] = '\0';
	h = (cbm_strhash(name) * 31 + ns) & (c->cbm_rootlen - 1);
	for (e = &c->cbm_rootnames[h]; *e != NULL;
	    e = &c->cbm_rootnames[h = (h + 1) & (c->cbm_rootlen - 1)]) {
		if ((*e)[0] == key[0] && strcmp(*e + 1, name) == 0)
			return (CTF_ADD_NONROOT);
	}
	if ((*e = malloc(strlen(name) + 2)) == NULL)
		return (CTF_ADD_ROOT);
	(*e)[0] = key[0];
	(void) strcpy(*e + 1, name);
	return (CTF_ADD_ROOT);
}

enum { CBM_NS_STRUCT = 1, CBM_NS_UNION, CBM_NS_ENUM, CBM_NS_OTHER };

static ctf_id_t cbm_make(cbm_t *, __u32);

static ctf_id_t
cbm_ref(cbm_t *c, __u32 id)
{
	return (id == 0 ? 0 : cbm_make(c, id));
}

static ushort_t
cbm_fpformat(const char *name, size_t size)
{
	int cplx = name != NULL && strstr(name, "omplex") != NULL;
	int imag = name != NULL && strstr(name, "maginary") != NULL;

	if (cplx)
		return (size <= 8 ? CTF_FP_CPLX : size <= 16 ? CTF_FP_DCPLX :
		    CTF_FP_LDCPLX);
	if (imag)
		return (size <= 4 ? CTF_FP_IMAGRY : size <= 8 ? CTF_FP_DIMAGRY :
		    CTF_FP_LDIMAGRY);
	return (size <= 4 ? CTF_FP_SINGLE : size <= 8 ? CTF_FP_DOUBLE :
	    CTF_FP_LDOUBLE);
}

/*
 * Make the output type for BTF type id, and those it needs, once.
 * Structs and unions have been made (without members) already, so
 * recursion only follows references, which do not form cycles.
 */
static ctf_id_t
cbm_make(cbm_t *c, __u32 id)
{
	const struct btf_type *t = btf__type_by_id(c->cbm_btf, id);
	const char *name = btf__name_by_offset(c->cbm_btf, t->name_off);
	ctf_file_t *out = c->cbm_out;
	ctf_id_t r = CTF_ERR, ref;
	ctf_encoding_t e;
	ctf_arinfo_t a;
	ctf_funcinfo_t fi;
	ctf_id_t *argv;
	__u32 v;
	int i;

	if (c->cbm_map[id] != CBM_NONE)
		return (c->cbm_map[id]);
	if (name != NULL && *name == '\0')
		name = NULL;

	switch (btf_kind(t)) {
	case BTF_KIND_INT:
		v = *(const __u32 *)(t + 1);
		e.cte_format = BTF_INT_ENCODING(v);
		e.cte_offset = BTF_INT_OFFSET(v);
		e.cte_bits = BTF_INT_BITS(v);
		r = ctf_add_integer(out, cbm_root(c, CBM_NS_OTHER, name),
		    name, &e);
		break;
	case BTF_KIND_FLOAT:
		e.cte_format = cbm_fpformat(name, t->size);
		e.cte_offset = 0;
		e.cte_bits = t->size * NBBY;
		r = ctf_add_float(out, cbm_root(c, CBM_NS_OTHER, name), name,
		    &e);
		break;
	case BTF_KIND_PTR:
		ref = cbm_ref(c, t->type);
		r = ctf_add_pointer(out, CTF_ADD_ROOT, NULL, ref);
		break;
	case BTF_KIND_ARRAY: {
		const struct btf_array *ba = btf_array(t);

		a.ctr_contents = cbm_ref(c, ba->type);
		a.ctr_index = cbm_ref(c, ba->index_type);
		a.ctr_nelems = ba->nelems;
		r = ctf_add_array(out, CTF_ADD_ROOT, &a);
		break;
	}
	case BTF_KIND_TYPEDEF:
		if (t->type == 0 && name != NULL &&
		    strcmp(name, CBM_UNTRANSLATED) == 0) {
			r = 0;
			break;
		}
		ref = cbm_ref(c, t->type);
		r = ctf_add_typedef(out, cbm_root(c, CBM_NS_OTHER, name),
		    name, ref);
		break;
	case BTF_KIND_VOLATILE:
		ref = cbm_ref(c, t->type);
		r = ctf_add_volatile(out, CTF_ADD_ROOT, NULL, ref);
		break;
	case BTF_KIND_CONST:
		ref = cbm_ref(c, t->type);
		r = ctf_add_const(out, CTF_ADD_ROOT, NULL, ref);
		break;
	case BTF_KIND_RESTRICT:
		ref = cbm_ref(c, t->type);
		r = ctf_add_restrict(out, CTF_ADD_ROOT, NULL, ref);
		break;
	case BTF_KIND_FUNC_PROTO: {
		const struct btf_param *p = btf_params(t);
		int n = btf_vlen(t);

		fi.ctc_return = cbm_ref(c, t->type);
		fi.ctc_flags = 0;
		if (n > 0 && p[n - 1].type == 0) {
			fi.ctc_flags |= CTF_FUNC_VARARG;
			n--;
		}
		fi.ctc_argc = n;
		if ((argv = calloc(n + 1, sizeof (ctf_id_t))) == NULL)
			break;
		for (i = 0; i < n; i++)
			argv[i] = cbm_ref(c, p[i].type);
		r = ctf_add_funcptr(out, CTF_ADD_ROOT, &fi, argv);
		free(argv);
		break;
	}
	case BTF_KIND_ENUM:
		if (btf_vlen(t) == 0) {
			r = ctf_add_forward(out, cbm_root(c, CBM_NS_ENUM, name),
			    name, CTF_K_ENUM);
			break;
		}
		r = ctf_add_enum(out, cbm_root(c, CBM_NS_ENUM, name), name,
		    t->size);
		if (r == CTF_ERR)
			break;
		for (i = 0; i < btf_vlen(t); i++) {
			const struct btf_enum *be = btf_enum(t) + i;

			if (ctf_add_enumerator(out, r, btf__name_by_offset(
			    c->cbm_btf, be->name_off), be->val) != 0)
				ctf_dprintf("enumerator: %s\n",
				    ctf_errmsg(ctf_errno(out)));
		}
		break;
	case BTF_KIND_FWD:
		r = btf_kflag(t) ?
		    ctf_add_forward(out, cbm_root(c, CBM_NS_UNION, name),
		    name, CTF_K_UNION) :
		    ctf_add_forward(out, cbm_root(c, CBM_NS_STRUCT, name),
		    name, CTF_K_STRUCT);
		break;
	case BTF_KIND_STRUCT:
	case BTF_KIND_UNION:
		/* Made before; see ctf_btf_merge(). */
	default:
		break;
	}

	if (r == CTF_ERR) {
		ctf_dprintf("ctf: BTF type %u kind %u %s: %s\n", id,
		    btf_kind(t), name != NULL ? name : "",
		    ctf_errmsg(ctf_errno(out)));
		if (c->cbm_err == 0)
			c->cbm_err = ctf_errno(out);
		r = 0;
	}
	c->cbm_map[id] = r;
	return (r);
}

/*
 * The rules of illumos's ctf_merge_symbol_match(): an exact match is a
 * global of the same name, or a local of the same name and file; a weak
 * symbol matches the strong one it aliases.  Fuzzy matches are used
 * only when there is no exact one.
 */
static boolean_t
cbm_match(const cbm_sym_t *s, const char *file, const Elf64_Sym *symp,
    boolean_t *fuzzy)
{
	uint_t sbind = ELF64_ST_BIND(symp->st_info);
	uint_t cbind = ELF64_ST_BIND(s->cs_sym.st_info);

	*fuzzy = B_FALSE;
	if (sbind == STB_GLOBAL && cbind == STB_GLOBAL)
		return (B_TRUE);
	if (sbind == STB_GLOBAL)
		return (B_FALSE);
	if (cbind == STB_LOCAL && sbind == STB_LOCAL && s->cs_file != NULL &&
	    file != NULL && strcmp(s->cs_file, file) == 0)
		return (B_TRUE);
	if (sbind == STB_WEAK && cbind != STB_WEAK &&
	    ELF64_ST_TYPE(symp->st_info) == ELF64_ST_TYPE(s->cs_sym.st_info) &&
	    symp->st_value == s->cs_sym.st_value &&
	    symp->st_size == s->cs_sym.st_size &&
	    symp->st_shndx == s->cs_sym.st_shndx) {
		if (cbind == STB_GLOBAL)
			return (B_TRUE);
		if (cbind == STB_LOCAL && s->cs_file != NULL &&
		    file != NULL && strcmp(s->cs_file, file) == 0) {
			*fuzzy = B_TRUE;
			return (B_TRUE);
		}
	}
	if (cbind == STB_GLOBAL || (cbind == STB_WEAK && sbind == STB_WEAK)) {
		*fuzzy = B_TRUE;
		return (B_TRUE);
	}
	return (B_FALSE);
}

static int
cbm_outsym(const Elf64_Sym *symp, ulong_t idx, const char *file,
    const char *name, boolean_t primary, void *arg)
{
	cbm_t *c = arg;
	ctf_file_t *out = c->cbm_out;
	int func = ELF64_ST_TYPE(symp->st_info) == STT_FUNC;
	ulong_t h = cbm_strhash(name) & (c->cbm_hashlen - 1);
	cbm_sym_t *s, *match = NULL;
	boolean_t fuzzy;
	ctf_funcinfo_t fi;
	ctf_id_t *argv;
	int i;

	for (s = c->cbm_hash[h]; s != NULL; s = s->cs_next) {
		if (s->cs_func != func || strcmp(s->cs_name, name) != 0 ||
		    !cbm_match(s, file, symp, &fuzzy))
			continue;
		match = s;
		if (!fuzzy)
			break;
	}
	if (match == NULL)
		return (0);

	if (!func) {
		if (ctf_add_object(out, idx, cbm_ref(c, match->cs_type)) != 0)
			ctf_dprintf("object %s: %s\n", name,
			    ctf_errmsg(ctf_errno(out)));
		return (0);
	} else {
		const struct btf_type *t = btf__type_by_id(c->cbm_btf,
		    match->cs_type);
		const struct btf_param *p = btf_params(t);
		int n = btf_vlen(t);

		fi.ctc_return = cbm_ref(c, t->type);
		fi.ctc_flags = 0;
		if (n > 0 && p[n - 1].type == 0) {
			fi.ctc_flags |= CTF_FUNC_VARARG;
			n--;
		}
		fi.ctc_argc = n;
		if ((argv = calloc(n + 1, sizeof (ctf_id_t))) == NULL)
			return (ENOMEM);
		for (i = 0; i < n; i++)
			argv[i] = cbm_ref(c, p[i].type);
		if (ctf_add_function(out, idx, &fi, argv) != 0)
			ctf_dprintf("function %s: %s\n", name,
			    ctf_errmsg(ctf_errno(out)));
		free(argv);
	}
	return (0);
}

static void
cbm_fini(cbm_t *c)
{
	size_t i;

	btf__free(c->cbm_btf);
	free(c->cbm_syms);
	free(c->cbm_hash);
	free(c->cbm_map);
	if (c->cbm_rootnames != NULL) {
		for (i = 0; i < c->cbm_rootlen; i++)
			free(c->cbm_rootnames[i]);
		free(c->cbm_rootnames);
	}
}

int
ctf_btf_merge(ctf_file_t **inputs, uint_t ninputs, int ofd, const char *label,
    ctf_file_t **outp)
{
	cbm_t c;
	uint_t i;
	__u32 id;
	ctf_id_t tid;
	int err;

	memset(&c, 0, sizeof (c));
	if ((c.cbm_btf = btf__new_empty()) == NULL)
		return (ENOMEM);

	/* 1, 2: translate the inputs' types, then their symbols. */
	for (i = 0; i < ninputs; i++) {
		c.cbm_fp = inputs[i];
		c.cbm_base = (long)btf__type_cnt(c.cbm_btf) - 1;
		for (tid = 1; tid <= (ctf_id_t)inputs[i]->ctf_typemax; tid++)
			ctf_btf_type(&c, tid);
		VERIFY(btf__type_cnt(c.cbm_btf) - 1 ==
		    (__u32)(c.cbm_base + inputs[i]->ctf_typemax));
		if (inputs[i]->ctf_symtab.cts_data != NULL &&
		    (err = ctf_symtab_iter(inputs[i], ctf_btf_symbol, &c)) != 0)
			goto out;
	}
	c.cbm_fp = NULL;
	ctf_dprintf("btf: %u types from %u inputs, %zu symbols\n",
	    btf__type_cnt(c.cbm_btf) - 1, ninputs, c.cbm_nsyms);

	/* 3 */
	if ((err = btf__dedup(c.cbm_btf, NULL)) != 0) {
		err = -err;
		goto out;
	}
	c.cbm_ntypes = btf__type_cnt(c.cbm_btf);
	ctf_dprintf("btf: %u types after dedup\n", c.cbm_ntypes - 1);
	if ((err = cbm_collect(&c)) != 0)
		goto out;

	/* 4: the types. */
	if ((c.cbm_out = ctf_fdcreate(ofd, &err)) == NULL)
		goto out;
	if (ninputs > 0)
		(void) ctf_setmodel(c.cbm_out, ctf_getmodel(inputs[0]));
	if ((c.cbm_map = malloc(c.cbm_ntypes * sizeof (ctf_id_t))) == NULL) {
		err = ENOMEM;
		goto out;
	}
	for (c.cbm_rootlen = 1024; c.cbm_rootlen < c.cbm_ntypes * 2;)
		c.cbm_rootlen *= 2;
	if ((c.cbm_rootnames = calloc(c.cbm_rootlen, sizeof (char *))) ==
	    NULL) {
		err = ENOMEM;
		goto out;
	}
	c.cbm_map[0] = 0;
	for (id = 1; id < c.cbm_ntypes; id++)
		c.cbm_map[id] = CBM_NONE;

	/* Structs and unions first, so that references can find them. */
	for (id = 1; id < c.cbm_ntypes; id++) {
		const struct btf_type *t = btf__type_by_id(c.cbm_btf, id);
		const char *name = btf__name_by_offset(c.cbm_btf, t->name_off);
		ctf_id_t r;

		if (!btf_is_composite(t))
			continue;
		if (name != NULL && *name == '\0')
			name = NULL;
		r = btf_is_struct(t) ?
		    ctf_add_struct(c.cbm_out,
		    cbm_root(&c, CBM_NS_STRUCT, name), name) :
		    ctf_add_union(c.cbm_out,
		    cbm_root(&c, CBM_NS_UNION, name), name);
		if (r == CTF_ERR || ctf_set_size(c.cbm_out, r, t->size) != 0) {
			err = ctf_errno(c.cbm_out);
			goto out;
		}
		c.cbm_map[id] = r;
	}
	for (id = 1; id < c.cbm_ntypes; id++) {
		const struct btf_type *t = btf__type_by_id(c.cbm_btf, id);

		if (!btf_is_func(t) && !btf_is_var(t))
			(void) cbm_make(&c, id);
	}
	if (c.cbm_err != 0) {
		err = c.cbm_err;
		goto out;
	}

	/*
	 * Members are added once the types are committed: ctf_add_member()
	 * looks up its member's size and alignment.
	 */
	if (ctf_update(c.cbm_out) != 0) {
		err = ctf_errno(c.cbm_out);
		goto out;
	}
	for (id = 1; id < c.cbm_ntypes; id++) {
		const struct btf_type *t = btf__type_by_id(c.cbm_btf, id);
		const struct btf_member *m;
		int j;

		if (!btf_is_composite(t))
			continue;
		m = btf_members(t);
		for (j = 0; j < btf_vlen(t); j++, m++) {
			const char *mn = btf__name_by_offset(c.cbm_btf,
			    m->name_off);

			if (ctf_add_member(c.cbm_out, c.cbm_map[id],
			    mn != NULL && *mn != '\0' ? mn : NULL,
			    cbm_ref(&c, m->type), m->offset) != 0) {
				err = ctf_errno(c.cbm_out);
				ctf_dprintf("member %s: %s\n", mn,
				    ctf_errmsg(err));
				goto out;
			}
		}
		/* ctf_add_member() sets the size to the last member's end. */
		if (ctf_set_size(c.cbm_out, c.cbm_map[id], t->size) != 0) {
			err = ctf_errno(c.cbm_out);
			goto out;
		}
	}
	if (ctf_update(c.cbm_out) != 0) {
		err = ctf_errno(c.cbm_out);
		goto out;
	}

	if (label != NULL && ctf_add_label(c.cbm_out, label,
	    LCTF_INDEX_TO_TYPE(c.cbm_out, c.cbm_out->ctf_typemax, 0), 0) != 0) {
		err = ctf_errno(c.cbm_out);
		goto out;
	}

	/* 4: the symbols. */
	if (c.cbm_out->ctf_symtab.cts_data != NULL &&
	    (err = ctf_symtab_iter(c.cbm_out, cbm_outsym, &c)) != 0)
		goto out;
	if (ctf_update(c.cbm_out) != 0) {
		err = ctf_errno(c.cbm_out);
		goto out;
	}

	*outp = c.cbm_out;
	c.cbm_out = NULL;
	err = 0;
out:
	if (c.cbm_out != NULL)
		ctf_close(c.cbm_out);
	cbm_fini(&c);
	return (err);
}
