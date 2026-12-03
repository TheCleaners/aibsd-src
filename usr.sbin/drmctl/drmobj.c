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
 * DRM objects through the mode-setting ioctls: resources, connectors,
 * modes and properties.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/ioctl.h>

#include <ctype.h>
#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "drmctl.h"

/* Linux's connector type names, so outputs are called the same.  */
static const char *const conn_types[] = {
	"Unknown", "VGA", "DVI-I", "DVI-D", "DVI-A", "Composite", "SVIDEO",
	"LVDS", "Component", "DIN", "DP", "HDMI-A", "HDMI-B", "TV", "eDP",
	"Virtual", "DSI", "DPI", "Writeback", "SPI", "USB",
};

int
drm_ioctl_try(struct drmdev *d, unsigned long req, void *arg)
{
	int ret;

	do
		ret = ioctl(d->fd, req, arg);
	while (ret == -1 && (errno == EINTR || errno == EAGAIN));
	return ret;
}

void
drm_ioctl(struct drmdev *d, unsigned long req, void *arg, const char *what)
{

	if (drm_ioctl_try(d, req, arg) == -1)
		err(EXIT_FAILURE, "%s: %s", d->path, what);
}

static void *
xcalloc(size_t n, size_t sz)
{
	void *p;

	/* One extra element so that a count of zero still allocates.  */
	if ((p = calloc(n + 1, sz)) == NULL)
		err(EXIT_FAILURE, "calloc");
	return p;
}

static void
conn_get(struct drmdev *d, uint32_t id, struct drmconn *c)
{
	struct drm_mode_get_connector gc;
	const char *tn;

	/*
	 * The first call counts, the second fills; the driver may probe
	 * the output (and read its EDID) on the first.
	 */
	memset(&gc, 0, sizeof(gc));
	gc.connector_id = id;
	drm_ioctl(d, DRM_IOCTL_MODE_GETCONNECTOR, &gc, "GETCONNECTOR");
	c->modes = xcalloc(gc.count_modes, sizeof(*c->modes));
	c->encoders = xcalloc(gc.count_encoders, sizeof(*c->encoders));
	gc.modes_ptr = (uintptr_t)c->modes;
	gc.encoders_ptr = (uintptr_t)c->encoders;
	gc.count_props = 0;
	drm_ioctl(d, DRM_IOCTL_MODE_GETCONNECTOR, &gc, "GETCONNECTOR");

	c->id = id;
	c->type = gc.connector_type;
	c->type_id = gc.connector_type_id;
	c->status = gc.connection;
	c->encoder = gc.encoder_id;
	c->mm_width = gc.mm_width;
	c->mm_height = gc.mm_height;
	c->nmodes = gc.count_modes;
	c->nencoders = gc.count_encoders;
	tn = c->type < __arraycount(conn_types) ? conn_types[c->type] :
	    "Unknown";
	snprintf(c->name, sizeof(c->name), "%s-%u", tn, c->type_id);
}

void
drm_open(struct drmdev *d, const char *path)
{
	struct drm_set_client_cap cap;
	struct drm_mode_get_plane_res pr;
	struct drm_version v;
	uint32_t i;

	memset(d, 0, sizeof(*d));
	d->path = path;
	if ((d->fd = open(path, O_RDWR | O_CLOEXEC)) == -1)
		err(EXIT_FAILURE, "%s", path);

	memset(&v, 0, sizeof(v));
	v.name = d->driver;
	v.name_len = sizeof(d->driver) - 1;
	drm_ioctl(d, DRM_IOCTL_VERSION, &v, "VERSION");

	/* Primary and cursor planes are listed only to clients that ask.  */
	memset(&cap, 0, sizeof(cap));
	cap.capability = DRM_CLIENT_CAP_UNIVERSAL_PLANES;
	cap.value = 1;
	(void)drm_ioctl_try(d, DRM_IOCTL_SET_CLIENT_CAP, &cap);

	memset(&d->res, 0, sizeof(d->res));
	if (drm_ioctl_try(d, DRM_IOCTL_MODE_GETRESOURCES, &d->res) == -1) {
		if (errno == EOPNOTSUPP || errno == EINVAL)
			errx(EXIT_FAILURE, "%s: %s does no mode setting",
			    path, d->driver);
		err(EXIT_FAILURE, "%s: GETRESOURCES", path);
	}
	d->crtcs = xcalloc(d->res.count_crtcs, sizeof(uint32_t));
	d->conns = xcalloc(d->res.count_connectors, sizeof(uint32_t));
	d->encs = xcalloc(d->res.count_encoders, sizeof(uint32_t));
	d->res.crtc_id_ptr = (uintptr_t)d->crtcs;
	d->res.connector_id_ptr = (uintptr_t)d->conns;
	d->res.encoder_id_ptr = (uintptr_t)d->encs;
	d->res.count_fbs = 0;
	drm_ioctl(d, DRM_IOCTL_MODE_GETRESOURCES, &d->res, "GETRESOURCES");

	d->conn = xcalloc(d->res.count_connectors, sizeof(*d->conn));
	for (i = 0; i < d->res.count_connectors; i++)
		conn_get(d, d->conns[i], &d->conn[i]);

	memset(&pr, 0, sizeof(pr));
	if (drm_ioctl_try(d, DRM_IOCTL_MODE_GETPLANERESOURCES, &pr) == 0) {
		d->planes = xcalloc(pr.count_planes, sizeof(uint32_t));
		pr.plane_id_ptr = (uintptr_t)d->planes;
		drm_ioctl(d, DRM_IOCTL_MODE_GETPLANERESOURCES, &pr,
		    "GETPLANERESOURCES");
		d->nplanes = pr.count_planes;
	}
}

struct drmconn *
drm_conn_lookup(struct drmdev *d, const char *name)
{
	uint32_t i;
	char *end;
	unsigned long id;

	for (i = 0; i < d->res.count_connectors; i++)
		if (strcasecmp(d->conn[i].name, name) == 0)
			return &d->conn[i];
	id = strtoul(name, &end, 10);
	if (*name != '\0' && *end == '\0')
		for (i = 0; i < d->res.count_connectors; i++)
			if (d->conn[i].id == id)
				return &d->conn[i];
	return NULL;
}

/* The first connected output that has modes.  */
struct drmconn *
drm_conn_default(struct drmdev *d)
{
	uint32_t i;

	for (i = 0; i < d->res.count_connectors; i++)
		if (d->conn[i].status == 1 && d->conn[i].nmodes > 0)
			return &d->conn[i];
	return NULL;
}

int
drm_crtc_index(struct drmdev *d, uint32_t crtc)
{
	uint32_t i;

	for (i = 0; i < d->res.count_crtcs; i++)
		if (d->crtcs[i] == crtc)
			return (int)i;
	return -1;
}

/*
 * The CRTC to drive a connector with: the one it is on now, else the
 * first its encoders can use that no other connector is using.
 */
uint32_t
drm_conn_crtc(struct drmdev *d, const struct drmconn *c)
{
	struct drm_mode_get_encoder ge;
	uint32_t busy = 0, i, j;

	if (c->encoder != 0) {
		memset(&ge, 0, sizeof(ge));
		ge.encoder_id = c->encoder;
		drm_ioctl(d, DRM_IOCTL_MODE_GETENCODER, &ge, "GETENCODER");
		if (ge.crtc_id != 0)
			return ge.crtc_id;
	}
	for (i = 0; i < d->res.count_connectors; i++) {
		if (&d->conn[i] == c || d->conn[i].encoder == 0)
			continue;
		memset(&ge, 0, sizeof(ge));
		ge.encoder_id = d->conn[i].encoder;
		if (drm_ioctl_try(d, DRM_IOCTL_MODE_GETENCODER, &ge) == 0 &&
		    ge.crtc_id != 0 && drm_crtc_index(d, ge.crtc_id) >= 0)
			busy |= 1u << drm_crtc_index(d, ge.crtc_id);
	}
	for (j = 0; j < c->nencoders; j++) {
		memset(&ge, 0, sizeof(ge));
		ge.encoder_id = c->encoders[j];
		drm_ioctl(d, DRM_IOCTL_MODE_GETENCODER, &ge, "GETENCODER");
		for (i = 0; i < d->res.count_crtcs && i < 32; i++)
			if ((ge.possible_crtcs & (1u << i)) &&
			    (busy & (1u << i)) == 0)
				return d->crtcs[i];
	}
	errx(EXIT_FAILURE, "%s: no free CRTC", c->name);
}

/*
 * Exact refresh rate: pixel clock (kHz) over the total frame size,
 * doubled for interlaced and halved for doublescan modes.
 */
double
drm_mode_refresh(const struct drm_mode_modeinfo *m)
{
	double r;

	if (m->htotal == 0 || m->vtotal == 0)
		return m->vrefresh;
	r = m->clock * 1000.0 / ((double)m->htotal * m->vtotal);
	if (m->flags & DRM_MODE_FLAG_INTERLACE)
		r *= 2;
	if (m->flags & DRM_MODE_FLAG_DBLSCAN)
		r /= 2;
	return r;
}

/*
 * A mode by index ("3"), size ("1920x1080"), size and refresh
 * ("1920x1080@50"), or "preferred".  Drivers list the better variant
 * of a size first, so a size alone takes the first match.
 */
const struct drm_mode_modeinfo *
drm_mode_lookup(const struct drmconn *c, const char *spec)
{
	unsigned long w, h, r = 0, idx;
	char *end;
	uint32_t i;

	if (c->nmodes == 0)
		return NULL;
	if (spec == NULL || strcmp(spec, "preferred") == 0) {
		for (i = 0; i < c->nmodes; i++)
			if (c->modes[i].type & DRM_MODE_TYPE_PREFERRED)
				return &c->modes[i];
		return &c->modes[0];
	}
	idx = strtoul(spec, &end, 10);
	if (*spec != '\0' && *end == '\0')
		return idx < c->nmodes ? &c->modes[idx] : NULL;
	w = strtoul(spec, &end, 10);
	if (*end != 'x')
		return NULL;
	h = strtoul(end + 1, &end, 10);
	if (*end == '@')
		r = strtoul(end + 1, &end, 10);
	if (*end == 'i')
		end++;		/* "1920x1080i" names an interlaced mode */
	if (*end != '\0')
		return NULL;
	for (i = 0; i < c->nmodes; i++) {
		const struct drm_mode_modeinfo *m = &c->modes[i];

		if (m->hdisplay != w || m->vdisplay != h)
			continue;
		if (r != 0 && m->vrefresh != r)
			continue;
		if (strchr(spec, 'i') != NULL &&
		    (m->flags & DRM_MODE_FLAG_INTERLACE) == 0)
			continue;
		return m;
	}
	return NULL;
}

/*
 * Objects for properties: a connector name ("DP-1"), crtcN or planeN
 * (by index, as `drmctl list' numbers them), or an object ID.
 */
int
drm_obj_lookup(struct drmdev *d, const char *name, struct drmobj *o)
{
	struct drmconn *c;
	unsigned long n;
	char *end;
	const char *num;

	memset(o, 0, sizeof(*o));
	strlcpy(o->name, name, sizeof(o->name));
	if ((c = drm_conn_lookup(d, name)) != NULL) {
		o->id = c->id;
		o->type = DRM_MODE_OBJECT_CONNECTOR;
		strlcpy(o->name, c->name, sizeof(o->name));
		return 0;
	}
	if (strncasecmp(name, "crtc", 4) == 0) {
		num = name + 4;
		n = strtoul(num, &end, 10);
		if (*num == '\0' || *end != '\0' || n >= d->res.count_crtcs)
			return -1;
		o->id = d->crtcs[n];
		o->type = DRM_MODE_OBJECT_CRTC;
		return 0;
	}
	if (strncasecmp(name, "plane", 5) == 0) {
		num = name + 5;
		n = strtoul(num, &end, 10);
		if (*num == '\0' || *end != '\0' || n >= d->nplanes)
			return -1;
		o->id = d->planes[n];
		o->type = DRM_MODE_OBJECT_PLANE;
		return 0;
	}
	return -1;
}

struct propinfo {
	struct drm_mode_get_property	gp;
	uint64_t			*values;
	struct drm_mode_property_enum	*enums;
};

static void
prop_get(struct drmdev *d, uint32_t id, struct propinfo *pi)
{

	memset(pi, 0, sizeof(*pi));
	pi->gp.prop_id = id;
	drm_ioctl(d, DRM_IOCTL_MODE_GETPROPERTY, &pi->gp, "GETPROPERTY");
	pi->values = xcalloc(pi->gp.count_values, sizeof(uint64_t));
	pi->enums = xcalloc(pi->gp.count_enum_blobs, sizeof(*pi->enums));
	pi->gp.values_ptr = (uintptr_t)pi->values;
	/* For blob properties the count is of blobs, not enums: skip.  */
	if (pi->gp.flags & DRM_MODE_PROP_BLOB)
		pi->gp.count_enum_blobs = 0;
	pi->gp.enum_blob_ptr = (uintptr_t)pi->enums;
	drm_ioctl(d, DRM_IOCTL_MODE_GETPROPERTY, &pi->gp, "GETPROPERTY");
}

static void
prop_free(struct propinfo *pi)
{

	free(pi->values);
	free(pi->enums);
}

static uint32_t
prop_type(const struct propinfo *pi)
{

	return pi->gp.flags & (DRM_MODE_PROP_LEGACY_TYPE |
	    DRM_MODE_PROP_EXTENDED_TYPE);
}

static void
prop_print_value(const struct propinfo *pi, uint64_t v)
{
	uint32_t i;
	bool first = true;

	switch (prop_type(pi)) {
	case DRM_MODE_PROP_ENUM:
		for (i = 0; i < pi->gp.count_enum_blobs; i++)
			if (pi->enums[i].value == v) {
				printf("%s", pi->enums[i].name);
				return;
			}
		printf("%" PRIu64, v);
		return;
	case DRM_MODE_PROP_BITMASK:
		for (i = 0; i < pi->gp.count_enum_blobs; i++)
			if (v & (1ULL << pi->enums[i].value)) {
				printf("%s%s", first ? "" : "|",
				    pi->enums[i].name);
				first = false;
			}
		if (first)
			printf("0");
		return;
	case DRM_MODE_PROP_SIGNED_RANGE:
		printf("%" PRId64, (int64_t)v);
		return;
	case DRM_MODE_PROP_BLOB:
		if (v == 0)
			printf("none");
		else
			printf("blob %" PRIu64, v);
		return;
	case DRM_MODE_PROP_OBJECT:
		if (v == 0)
			printf("none");
		else
			printf("object %" PRIu64, v);
		return;
	default:
		printf("%" PRIu64, v);
		return;
	}
}

static void
prop_print_domain(FILE *fp, const struct propinfo *pi)
{
	uint32_t i;

	switch (prop_type(pi)) {
	case DRM_MODE_PROP_RANGE:
		if (pi->gp.count_values == 2)
			fprintf(fp, " [%" PRIu64 "..%" PRIu64 "]", pi->values[0],
			    pi->values[1]);
		break;
	case DRM_MODE_PROP_SIGNED_RANGE:
		if (pi->gp.count_values == 2)
			fprintf(fp, " [%" PRId64 "..%" PRId64 "]",
			    (int64_t)pi->values[0], (int64_t)pi->values[1]);
		break;
	case DRM_MODE_PROP_ENUM:
	case DRM_MODE_PROP_BITMASK:
		fprintf(fp, " {");
		for (i = 0; i < pi->gp.count_enum_blobs; i++)
			fprintf(fp, "%s%s", i ? ", " : "", pi->enums[i].name);
		fprintf(fp, "}");
		break;
	}
	if (pi->gp.flags & DRM_MODE_PROP_IMMUTABLE)
		fprintf(fp, " (read-only)");
	if (pi->gp.flags & DRM_MODE_PROP_ATOMIC)
		fprintf(fp, " (atomic)");
}

struct objprops {
	uint32_t	count;
	uint32_t	*ids;
	uint64_t	*values;
};

static int
obj_props(struct drmdev *d, const struct drmobj *o, struct objprops *op)
{
	struct drm_mode_obj_get_properties gp;

	memset(&gp, 0, sizeof(gp));
	gp.obj_id = o->id;
	gp.obj_type = o->type;
	if (drm_ioctl_try(d, DRM_IOCTL_MODE_OBJ_GETPROPERTIES, &gp) == -1)
		return -1;
	op->ids = xcalloc(gp.count_props, sizeof(uint32_t));
	op->values = xcalloc(gp.count_props, sizeof(uint64_t));
	gp.props_ptr = (uintptr_t)op->ids;
	gp.prop_values_ptr = (uintptr_t)op->values;
	drm_ioctl(d, DRM_IOCTL_MODE_OBJ_GETPROPERTIES, &gp,
	    "OBJ_GETPROPERTIES");
	op->count = gp.count_props;
	return 0;
}

/* Print an object's properties, or one of them, with their domains.  */
void
drm_print_props(struct drmdev *d, const struct drmobj *o, const char *only,
    const char *indent)
{
	struct objprops op;
	struct propinfo pi;
	uint32_t i;
	bool found = false;

	if (obj_props(d, o, &op) == -1) {
		warn("%s: properties", o->name);
		return;
	}
	for (i = 0; i < op.count; i++) {
		prop_get(d, op.ids[i], &pi);
		if (only != NULL && strcasecmp(only, pi.gp.name) != 0) {
			prop_free(&pi);
			continue;
		}
		found = true;
		printf("%s%s: ", indent, pi.gp.name);
		prop_print_value(&pi, op.values[i]);
		prop_print_domain(stdout, &pi);
		printf("\n");
		prop_free(&pi);
	}
	if (only != NULL && !found)
		warnx("%s: no property `%s'", o->name, only);
	free(op.ids);
	free(op.values);
}

static int
prop_parse(const struct propinfo *pi, const char *s, uint64_t *v)
{
	char *copy, *tok, *end;
	uint32_t i;
	bool ok;

	switch (prop_type(pi)) {
	case DRM_MODE_PROP_ENUM:
		for (i = 0; i < pi->gp.count_enum_blobs; i++)
			if (strcasecmp(pi->enums[i].name, s) == 0) {
				*v = pi->enums[i].value;
				return 0;
			}
		return -1;
	case DRM_MODE_PROP_BITMASK:
		/* Names joined with `|' or `,': "rotate-90|reflect-x".  */
		*v = 0;
		if ((copy = strdup(s)) == NULL)
			err(EXIT_FAILURE, "strdup");
		for (tok = strtok(copy, "|,"); tok != NULL;
		    tok = strtok(NULL, "|,")) {
			ok = false;
			for (i = 0; i < pi->gp.count_enum_blobs; i++)
				if (strcasecmp(pi->enums[i].name, tok) == 0) {
					*v |= 1ULL << pi->enums[i].value;
					ok = true;
				}
			if (!ok) {
				free(copy);
				return -1;
			}
		}
		free(copy);
		return 0;
	case DRM_MODE_PROP_SIGNED_RANGE:
		errno = 0;
		*v = (uint64_t)strtoll(s, &end, 0);
		if (errno || *s == '\0' || *end != '\0')
			return -1;
		if (pi->gp.count_values == 2 &&
		    ((int64_t)*v < (int64_t)pi->values[0] ||
		     (int64_t)*v > (int64_t)pi->values[1]))
			return -1;
		return 0;
	default:
		errno = 0;
		*v = strtoull(s, &end, 0);
		if (errno || *s == '\0' || *end != '\0')
			return -1;
		if (prop_type(pi) == DRM_MODE_PROP_RANGE &&
		    pi->gp.count_values == 2 &&
		    (*v < pi->values[0] || *v > pi->values[1]))
			return -1;
		return 0;
	}
}

int
drm_set_prop(struct drmdev *d, const struct drmobj *o, const char *name,
    const char *value)
{
	struct drm_mode_obj_set_property sp;
	struct objprops op;
	struct propinfo pi;
	uint32_t i;
	uint64_t v;

	if (obj_props(d, o, &op) == -1)
		err(EXIT_FAILURE, "%s: properties", o->name);
	for (i = 0; i < op.count; i++) {
		prop_get(d, op.ids[i], &pi);
		if (strcasecmp(name, pi.gp.name) != 0) {
			prop_free(&pi);
			continue;
		}
		if (pi.gp.flags & DRM_MODE_PROP_IMMUTABLE)
			errx(EXIT_FAILURE, "%s: %s is read-only", o->name,
			    pi.gp.name);
		if (prop_parse(&pi, value, &v) == -1) {
			fprintf(stderr, "%s: %s: bad value `%s'; one of",
			    getprogname(), pi.gp.name, value);
			prop_print_domain(stderr, &pi);
			fprintf(stderr, "\n");
			exit(EXIT_FAILURE);
		}
		memset(&sp, 0, sizeof(sp));
		sp.value = v;
		sp.prop_id = op.ids[i];
		sp.obj_id = o->id;
		sp.obj_type = o->type;
		drm_ioctl(d, DRM_IOCTL_MODE_OBJ_SETPROPERTY, &sp,
		    "OBJ_SETPROPERTY");
		prop_free(&pi);
		return 0;
	}
	errx(EXIT_FAILURE, "%s: no property `%s'", o->name, name);
}

/* A property's ID and current value by name; -1 if the object has none.  */
int
drm_find_prop(struct drmdev *d, const struct drmobj *o, const char *name,
    uint32_t *idp, uint64_t *valuep)
{
	struct objprops op;
	struct propinfo pi;
	uint32_t i;
	int ret = -1;

	if (obj_props(d, o, &op) == -1)
		return -1;
	for (i = 0; i < op.count && ret == -1; i++) {
		prop_get(d, op.ids[i], &pi);
		if (strcmp(pi.gp.name, name) == 0) {
			*idp = op.ids[i];
			*valuep = op.values[i];
			ret = 0;
		}
		prop_free(&pi);
	}
	free(op.ids);
	free(op.values);
	return ret;
}

/* Set a property by ID, without the name and value checks of set.  */
int
drm_set_prop_id(struct drmdev *d, const struct drmobj *o, uint32_t prop,
    uint64_t value)
{
	struct drm_mode_obj_set_property sp;

	memset(&sp, 0, sizeof(sp));
	sp.value = value;
	sp.prop_id = prop;
	sp.obj_id = o->id;
	sp.obj_type = o->type;
	return drm_ioctl_try(d, DRM_IOCTL_MODE_OBJ_SETPROPERTY, &sp);
}

/* A blob from data; its ID, or 0 if the driver refuses.  */
uint32_t
drm_create_blob(struct drmdev *d, const void *data, size_t len)
{
	struct drm_mode_create_blob cb;

	memset(&cb, 0, sizeof(cb));
	cb.data = (uintptr_t)data;
	cb.length = (uint32_t)len;
	if (drm_ioctl_try(d, DRM_IOCTL_MODE_CREATEPROPBLOB, &cb) == -1)
		return 0;
	return cb.blob_id;
}

void
drm_destroy_blob(struct drmdev *d, uint32_t id)
{
	struct drm_mode_destroy_blob db;

	if (id == 0)
		return;
	memset(&db, 0, sizeof(db));
	db.blob_id = id;
	(void)drm_ioctl_try(d, DRM_IOCTL_MODE_DESTROYPROPBLOB, &db);
}

uint32_t
drm_find_prop_blob(struct drmdev *d, const struct drmobj *o, const char *name)
{
	struct objprops op;
	struct propinfo pi;
	uint32_t i, blob = 0;

	if (obj_props(d, o, &op) == -1)
		return 0;
	for (i = 0; i < op.count && blob == 0; i++) {
		prop_get(d, op.ids[i], &pi);
		if (strcmp(pi.gp.name, name) == 0 &&
		    prop_type(&pi) == DRM_MODE_PROP_BLOB)
			blob = (uint32_t)op.values[i];
		prop_free(&pi);
	}
	free(op.ids);
	free(op.values);
	return blob;
}

void *
drm_get_blob(struct drmdev *d, uint32_t id, uint32_t *len)
{
	struct drm_mode_get_blob gb;
	void *data;

	memset(&gb, 0, sizeof(gb));
	gb.blob_id = id;
	drm_ioctl(d, DRM_IOCTL_MODE_GETPROPBLOB, &gb, "GETPROPBLOB");
	data = xcalloc(gb.length, 1);
	gb.data = (uintptr_t)data;
	drm_ioctl(d, DRM_IOCTL_MODE_GETPROPBLOB, &gb, "GETPROPBLOB");
	*len = gb.length;
	return data;
}

void
drm_master(struct drmdev *d, bool on)
{

	if (on) {
		if (drm_ioctl_try(d, DRM_IOCTL_SET_MASTER, NULL) == -1)
			err(EXIT_FAILURE, "%s: cannot become DRM master "
			    "(is a display server running?)", d->path);
	} else
		(void)drm_ioctl_try(d, DRM_IOCTL_DROP_MASTER, NULL);
}
