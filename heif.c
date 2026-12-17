/*
 * Copyright (c) 2026, Eric M. Johnston <emj@postal.net>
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
 * 3. All advertising materials mentioning features or use of this software
 *    must display the following acknowledgement:
 *      This product includes software developed by Eric M. Johnston.
 * 4. Neither the name of the author nor the names of any co-contributors
 *    may be used to endorse or promote products derived from this software
 *    without specific prior written permission.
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
 * This module finds the Exif item in a HEIF file (ISO/IEC 23008-12; HEIC,
 * AVIF, and the like).  It walks the top-level boxes to the meta box, reads
 * that into memory, looks up the Exif item in iinf and its location in
 * iloc, and reads it.  The item must be a single extent in the file itself,
 * and file offsets are kept to 31 bits so they fit a long.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>

#include "heif.h"
#include "exif.h"


#define HEIF_MAXMETA	0x400000	/* Largest meta box we'll read. */
#define HEIF_MAXEXIF	0x400000	/* Largest Exif item we'll read. */
#define HEIF_MAXPOS	0x7fffffff	/* Largest file offset. */


/*
 * Warn about a malformed or an unsupported file.  The results suit both
 * heifexif() and the functions that search the meta box.
 */
static int
bad(void)
{

	exifwarn("invalid HEIF format");
	return (EXIF_STAT_ERR);
}


static int
unsupp(void)
{

	exifwarn("unsupported HEIF layout");
	return (EXIF_STAT_DONE);
}


static u_int32_t
be16(const unsigned char *b)
{

	return ((b[0] << 8) | b[1]);
}


static u_int32_t
be32(const unsigned char *b)
{

	return (((u_int32_t)b[0] << 24) | (b[1] << 16) | (b[2] << 8) | b[3]);
}


/*
 * Read an iloc field of size 0, 4, or 8 bytes.  Returns -1 if the value
 * won't fit in 32 bits.
 */
static int
ilocval(const unsigned char *b, int size, u_int32_t *v)
{

	*v = 0;
	if (size == 4)
		*v = be32(b);
	else if (size == 8) {
		if (be32(b))
			return (-1);
		*v = be32(b + 4);
	}
	return (0);
}


/*
 * Parse the header of the box at b[off] in a container that ends at end
 * (off <= end).  Sets its type, the offset of its body, and the offset of
 * the next box.  Returns -1 if the box doesn't fit.
 */
static int
boxhdr(const unsigned char *b, u_int32_t off, u_int32_t end,
    const unsigned char **type, u_int32_t *body, u_int32_t *next)
{
	u_int32_t size;

	if (end - off < 8)
		return (-1);
	size = be32(b + off);
	if (size < 8 || size > end - off)
		return (-1);

	*type = b + off + 4;
	*body = off + 8;
	*next = off + size;
	return (0);
}


/*
 * Find the first box of a type among the boxes in b[off] to b[end].
 * Returns 1 and its body's bounds if found, 0 if not, -1 if malformed.
 */
static int
findbox(const unsigned char *b, u_int32_t off, u_int32_t end,
    const char *type, u_int32_t *body, u_int32_t *bend)
{
	const unsigned char *t;

	while (off < end) {
		if (boxhdr(b, off, end, &t, body, bend))
			return (-1);
		if (!memcmp(t, type, 4))
			return (1);
		off = *bend;
	}
	return (0);
}


/*
 * Find the ID of the Exif item in the iinf box body b[off] to b[end].
 * Returns 1 if found, 0 if not, -1 if malformed.
 */
static int
exifitem(const unsigned char *b, u_int32_t off, u_int32_t end, u_int32_t *id)
{
	const unsigned char *t;
	u_int32_t body, next, idlen;

	/* Version and flags, then a 16- (v0) or 32-bit entry count. */

	if (end - off < 4)
		return (-1);
	off += b[off] ? 8 : 6;
	if (off > end)
		return (-1);

	/* Item info entries (only v2 and v3 have an item type). */

	while (off < end) {
		if (boxhdr(b, off, end, &t, &body, &next))
			return (-1);
		off = next;

		if (memcmp(t, "infe", 4) || next - body < 4)
			continue;
		if (b[body] != 2 && b[body] != 3)
			continue;

		/* Version/flags, ID, protection index, item type. */

		idlen = b[body] == 2 ? 2 : 4;
		if (next - body < 4 + idlen + 2 + 4)
			return (-1);
		if (!memcmp(b + body + 4 + idlen + 2, "Exif", 4)) {
			*id = idlen == 2 ? be16(b + body + 4) :
			    be32(b + body + 4);
			return (1);
		}
	}
	return (0);
}


/*
 * Find the file location of item id in the iloc box body b[off] to b[end].
 * Returns 1 if found, 0 if not found or unsupported, -1 if malformed.
 */
static int
exifloc(const unsigned char *b, u_int32_t off, u_int32_t end, u_int32_t id,
    u_int32_t *loc, u_int32_t *len)
{
	int v, osz, lsz, bsz, isz;
	u_int32_t n, i, idlen, item, cm, dri, base, ecnt, esz, eoff, elen;

	if (end - off < 6)
		return (-1);
	v = b[off];
	if (v > 2)
		return (unsupp());
	osz = b[off + 4] >> 4;
	lsz = b[off + 4] & 0x0f;
	bsz = b[off + 5] >> 4;
	isz = v ? b[off + 5] & 0x0f : 0;
	if ((osz && osz != 4 && osz != 8) || (lsz && lsz != 4 && lsz != 8) ||
	    (bsz && bsz != 4 && bsz != 8) || (isz && isz != 4 && isz != 8))
		return (-1);
	off += 6;

	idlen = v < 2 ? 2 : 4;
	if (end - off < idlen)
		return (-1);
	n = idlen == 2 ? be16(b + off) : be32(b + off);
	off += idlen;
	esz = isz + osz + lsz;

	/* Each item takes at least 6 bytes, so the box bounds the loop. */

	for (i = 0; i < n; i++) {

		/* ID, construction method, data ref., base, extent count. */

		if (end - off < idlen + (v ? 2 : 0) + 2 + bsz + 2)
			return (-1);
		item = idlen == 2 ? be16(b + off) : be32(b + off);
		off += idlen;
		cm = 0;
		if (v) {
			cm = be16(b + off) & 0x0f;
			off += 2;
		}
		dri = be16(b + off);
		off += 2;
		if (ilocval(b + off, bsz, &base))
			base = HEIF_MAXPOS + 1U;
		off += bsz;
		ecnt = be16(b + off);
		off += 2;

		if (ecnt * esz > end - off)
			return (-1);
		if (item != id) {
			off += ecnt * esz;
			continue;
		}

		/* One extent in this file, within our limits. */

		if (cm || dri || ecnt != 1 ||
		    ilocval(b + off + isz, osz, &eoff) ||
		    ilocval(b + off + isz + osz, lsz, &elen) ||
		    base > HEIF_MAXPOS || eoff > HEIF_MAXPOS - base ||
		    !elen || elen > HEIF_MAXEXIF ||
		    elen > HEIF_MAXPOS - base - eoff)
			return (unsupp());
		*loc = base + eoff;
		*len = elen;
		return (1);
	}
	return (0);
}


/*
 * Find the Exif item's location in the meta box body m.
 * Returns 1 if found, 0 if not found or unsupported, -1 if malformed.
 */
static int
metaexif(const unsigned char *m, u_int32_t mlen, u_int32_t *loc,
    u_int32_t *len)
{
	int r;
	u_int32_t off, end, id;

	/* The meta box is a full box: version and flags precede children. */

	if (mlen < 4)
		return (-1);
	if ((r = findbox(m, 4, mlen, "iinf", &off, &end)) <= 0)
		return (r);
	if ((r = exifitem(m, off, end, &id)) <= 0)
		return (r);
	if ((r = findbox(m, 4, mlen, "iloc", &off, &end)) <= 0)
		return (r);
	return (exifloc(m, off, end, id, loc, len));
}


/*
 * Find the Exif data in a HEIF file, for exifread().  hdr holds the 8
 * bytes already read: the first box's size and type.
 */
int
heifexif(FILE *fp, const unsigned char *hdr, unsigned char **buf,
    unsigned int *len, long *pos)
{
	unsigned char h[16], *b;
	u_int32_t cur, size, hlen, loc, l, toff;
	size_t n;
	int r, meta;

	/*
	 * Walk the top-level boxes to meta.  Each box advances cur by at
	 * least 8 bytes or ends the walk.
	 */

	memcpy(h, hdr, 8);
	for (cur = 0;; cur += size) {
		meta = !memcmp(h + 4, "meta", 4);
		size = be32(h);
		hlen = 8;

		/* Size 0 runs to end of file; size 1 has a 64-bit size next. */

		if (!size)
			return (meta ? unsupp() : EXIF_STAT_DONE);
		if (size == 1) {
			if (fread(h + 8, 1, 8, fp) != 8)
				return (bad());
			if (be32(h + 8))
				return (unsupp());
			size = be32(h + 12);
			hlen = 16;
		}
		if (size < hlen)
			return (bad());
		if (size > HEIF_MAXPOS - cur)
			return (unsupp());
		if (meta)
			break;

		if (exifskip(fp, size - hlen))
			return (EXIF_STAT_DONE);
		if ((n = fread(h, 1, 8, fp)) != 8)
			return (n ? bad() : EXIF_STAT_DONE);
	}

	/* Read the meta box and find the Exif item's location in it. */

	l = size - hlen;
	if (l > HEIF_MAXMETA)
		return (unsupp());
	if (!(b = (unsigned char *)malloc(l ? l : 1)))
		exifdie((const char *)strerror(errno));
	loc = 0;
	r = fread(b, 1, l, fp) == l ? metaexif(b, l, &loc, &l) : -1;
	free(b);
	if (r < 0)
		return (bad());
	if (!r)
		return (EXIF_STAT_DONE);
	cur += size;

	/* Move to the Exif item. */

	if (loc >= cur) {
		if (exifskip(fp, loc - cur))
			return (bad());
	} else if (fseek(fp, (long)loc, SEEK_SET)) {
		exifwarn("can't seek back to HEIF Exif data on this input");
		return (EXIF_STAT_ERR);
	}

	/* It starts with the offset to the TIFF header that follows. */

	if (!(b = (unsigned char *)malloc(l)))
		exifdie((const char *)strerror(errno));
	if (fread(b, 1, l, fp) != l || l < 4 || (toff = be32(b)) > l - 4) {
		free(b);
		return (bad());
	}
	*len = l - 4 - toff;
	memmove(b, b + 4 + toff, *len);
	*buf = b;
	*pos = (long)(loc + 4 + toff);
	return (EXIF_STAT_TIFF);
}
