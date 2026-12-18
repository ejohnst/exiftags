/*
 * Copyright (c) 2001-2007, Eric M. Johnston <emj@postal.net>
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
 * Utilities for dealing with Exif data.
 *
 */

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <ctype.h>
#include <errno.h>

#include "exif.h"
#include "exifint.h"
#include "jpeg.h"
#include "heif.h"
#include "raw.h"


/*
 * Some global variables we all need.
 */

int debug;
const char *progname;
unsigned int exifnprops;


/*
 * Logging and error functions.
 */
void
exifdie(const char *msg)
{

	fprintf(stderr, "%s: %s\n", progname, msg);
	exit(1);
}

void
exifwarn(const char *msg)
{

	fprintf(stderr, "%s: %s\n", progname, msg);
}

void
exifwarn2(const char *msg1, const char *msg2)
{

	fprintf(stderr, "%s: %s (%s)\n", progname, msg1, msg2);
}


/*
 * Find the next block of Exif data in an image file.  On EXIF_STAT_TIFF
 * or EXIF_STAT_DUP, *buf is a malloc'd copy of the TIFF block (header
 * onward), *len its length, and *pos the file offset of its first byte
 * (-1 if the stream can't tell).  Set first on the first call for each
 * file.  Files may hold more than one block; call until the result isn't
 * positive.
 */
int
exifread(FILE *fp, int first, unsigned char **buf, unsigned int *len,
    long *pos)
{
	static enum { IMG_JPEG, IMG_HEIF, IMG_TIFF, IMG_RAW } fmt;
	unsigned char hdr[8];
	size_t n;

	if (!first) {
		if (fmt == IMG_RAW)
			return (rawexif(fp, NULL, 0, buf, len, pos));
		if (fmt != IMG_JPEG)
			return (EXIF_STAT_DONE);
		return (jpegexif(fp, NULL, 0, buf, len, pos));
	}

	/*
	 * Identify the format by content; new formats go here.  Anything
	 * unrecognized goes to jpeg.c, which searches for a start of image.
	 * The bytes read so far are passed along.
	 */

	n = fread(hdr, 1, sizeof(hdr), fp);
	if (n >= 2 && hdr[0] == JPEG_M_BEG && hdr[1] == JPEG_M_SOI)
		fmt = IMG_JPEG;
	else if (n == sizeof(hdr) && !memcmp(hdr + 4, "ftyp", 4))
		fmt = IMG_HEIF;		/* ISO base media: HEIC, AVIF... */
	else if (n >= 4 && (!memcmp(hdr, "II*\0", 4) ||
	    !memcmp(hdr, "MM\0*", 4)))
		fmt = IMG_TIFF;		/* TIFF, and raw formats built on it. */
	else if (rawknown(hdr, n))
		fmt = IMG_RAW;
	else
		fmt = IMG_JPEG;

	if (fmt == IMG_HEIF)
		return (heifexif(fp, hdr, buf, len, pos));
	if (fmt == IMG_RAW)
		return (rawexif(fp, hdr, n, buf, len, pos));

	/*
	 * A TIFF file is one block: its IFDs and their values can lie
	 * anywhere in it, often after the image.
	 */

	if (fmt == IMG_TIFF) {
		if (exifslurp(fp, hdr, n, buf, len))
			return (EXIF_STAT_ERR);
		*pos = ftell(fp) == -1 ? -1 : 0;
		return (EXIF_STAT_TIFF);
	}
	return (jpegexif(fp, hdr, n, buf, len, pos));
}


/*
 * Read the rest of a stream into memory, for formats whose offsets can lead
 * anywhere in the file.  hdr holds the n bytes already read.  Returns -1
 * if the file is too large.
 */
int
exifslurp(FILE *fp, const unsigned char *hdr, size_t n, unsigned char **buf,
    unsigned int *len)
{
	unsigned char *b, *nb;
	size_t size;

	b = NULL;
	for (size = 0x10000;; size *= 2) {
		if (!(nb = (unsigned char *)realloc(b, size)))
			exifdie((const char *)strerror(errno));
		b = nb;
		if (hdr) {
			memcpy(b, hdr, n);
			hdr = NULL;
		}
		n += fread(b + n, 1, size - n, fp);
		if (n < size)
			break;
		if (size >= EXIF_MAXTIFF) {
			exifwarn("TIFF too large");
			free(b);
			return (-1);
		}
	}

	if (ferror(fp)) {
		exifwarn2("can't read file", (const char *)strerror(errno));
		free(b);
		return (-1);
	}

	*buf = b;
	*len = (unsigned int)n;
	return (0);
}


/*
 * Skip n bytes of a stream, seeking if it's seekable and otherwise
 * reading and discarding.  Returns -1 if the stream ends first; on a
 * seekable stream that only shows at the next read.
 */
int
exifskip(FILE *fp, u_int32_t n)
{
	char b[4096];
	size_t l;

	if (n <= 0x7fffffff && ftell(fp) != -1)
		return (fseek(fp, (long)n, SEEK_CUR) ? -1 : 0);

	while (n) {
		l = n < sizeof(b) ? n : sizeof(b);
		if (fread(b, 1, l, fp) != l)
			return (-1);
		n -= l;
	}
	return (0);
}


/*
 * Sanity check a tag's count & value when used as an offset within
 * the TIFF.  Checks for overflows.  Returns 0 if OK; !0 if not OK.
 */
int
offsanity(struct exifprop *prop, u_int16_t size, struct ifd *dir)
{
	u_int32_t tifflen;
	const char *name;

	/* XXX Hrm.  Should be OK with 64-bit addresses. */
	tifflen = dir->md.etiff - dir->md.btiff;
	if (prop->name)
		name = prop->name;
	else
		name = "Unknown";

	if (!prop->count) {
		if (prop->value > tifflen) {
			exifwarn2("invalid field offset", name);
			prop->lvl = ED_BAD;
			return (1);
		}
		return (0);
	}

	/* Does count * size overflow? */

	if (size > (u_int32_t)(-1) / prop->count) {
		exifwarn2("invalid field count", name);
		prop->lvl = ED_BAD;
		return (1);
	}

	/* Does count * size + value overflow? */

	if ((u_int32_t)(-1) - prop->value < prop->count * size) {
		exifwarn2("invalid field offset", name);
		prop->lvl = ED_BAD;
		return (1);
	}

	/* Is the offset valid? */

	if (prop->value + prop->count * size > tifflen) {
		exifwarn2("invalid field offset", name);
		prop->lvl = ED_BAD;
		return (1);
	}

	return (0);
}


/*
 * Sanity check count items of the given size at an offset within the
 * TIFF.  For use where there's no IFD, or where what's read doesn't
 * follow the tag's own type and count (as in maker notes).  Returns 0 if
 * OK; !0 if not OK.
 */
int
rangesanity(u_int32_t offset, u_int32_t count, u_int32_t size,
    struct tiffmeta *md)
{
	u_int32_t tifflen = md->etiff - md->btiff;

	return (offset > tifflen ||
	    (size && count > (tifflen - offset) / size));
}


/*
 * Read an unsigned 2-byte int from the buffer.
 */
u_int16_t
exif2byte(unsigned char *b, enum byteorder o)
{

	if (o == BIG)
		return ((b[0] << 8) | b[1]);
	else
		return ((b[1] << 8) | b[0]);
}


/*
 * Read a signed 2-byte int from the buffer.
 */
int16_t
exif2sbyte(unsigned char *b, enum byteorder o)
{

	if (o == BIG)
		return ((b[0] << 8) | b[1]);
	else
		return ((b[1] << 8) | b[0]);
}


/*
 * Read an unsigned 4-byte int from the buffer.
 */
u_int32_t
exif4byte(unsigned char *b, enum byteorder o)
{

	if (o == BIG)
		return (((u_int32_t)b[0] << 24) | (b[1] << 16) | (b[2] << 8) |
		    b[3]);
	else
		return (((u_int32_t)b[3] << 24) | (b[2] << 16) | (b[1] << 8) |
		    b[0]);
}


/*
 * Write an unsigned 4-byte int to a buffer.
 */
void
byte4exif(u_int32_t n, unsigned char *b, enum byteorder o)
{
	int i;

	if (o == BIG)
		for (i = 0; i < 4; i++)
			b[3 - i] = (unsigned char)((n >> (i * 8)) & 0xff);
	else
		for (i = 0; i < 4; i++)
			b[i] = (unsigned char)((n >> (i * 8)) & 0xff);
}


/*
 * Read a signed 4-byte int from the buffer.
 */
int32_t
exif4sbyte(unsigned char *b, enum byteorder o)
{

	return ((int32_t)exif4byte(b, o));
}


/*
 * Lookup and allocate description for a value.
 */
char *
finddescr(struct descrip *table, u_int16_t val)
{
	int i;
	char *c;

	for (i = 0; table[i].val != -1 && table[i].val != val; i++);
	if (!(c = (char *)malloc(strlen(table[i].descr) + 1)))
		exifdie((const char *)strerror(errno));
	strcpy(c, table[i].descr);
	return (c);
}


/*
 * Lookup and append description for a value.
 * Doesn't do anything if the value is unknown; first adds ", " if dest
 * contains a value; returns number of bytes added.  len is total size
 * of destination buffer.
 */
int
catdescr(char *c, struct descrip *table, u_int16_t val, int len)
{
	int i, l;

	l = 0;
	len -= 1;
	c[len] = '\0';

	for (i = 0; table[i].val != -1 && table[i].val != val; i++);
	if (table[i].val == -1)
		return (0);

	if (strlen(c)) {
		strncat(c, ", ", len - strlen(c));
		l += 2;
	}
	strncat(c, table[i].descr, len - strlen(c));
	l += strlen(table[i].descr);
	return (l);
}


/*
 * Lookup a property entry belonging to a particular set of tags.
 */
struct exifprop *
findprop(struct exifprop *prop, struct exiftag *tagset, u_int16_t tag)
{

	for (; prop && (prop->tagset != tagset || prop->tag != tag ||
	    prop->lvl == ED_BAD); prop = prop->next);
	return (prop);
}


/*
 * Lookup the UTC offset or sub-seconds property that goes with a timestamp
 * tag.
 */
struct exifprop *
exiftspart(struct exifprop *props, u_int16_t tag, int part)
{
	static const u_int16_t ts[3][3] = {
		{ EXIF_T_DATETIME, EXIF_T_OFFSETTIME, EXIF_T_SUBSEC },
		{ EXIF_T_DATETIMEORIG, EXIF_T_OFFSETTIMEORIG,
		    EXIF_T_SUBSECORIG },
		{ EXIF_T_DATETIMEDIGI, EXIF_T_OFFSETTIMEDIGI,
		    EXIF_T_SUBSECDIGI },
	};
	int i;

	for (i = 0; i < 3; i++)
		if (ts[i][0] == tag)
			return (findprop(props, tags, ts[i][part]));
	return (NULL);
}


/*
 * Write a timestamp tag's value to b in ISO 8601 style, with the
 * sub-seconds and UTC offset the file records for it: e.g.,
 * "2023-10-29 10:13:29.200-04:00".  If not NULL, ts and off stand in for
 * the file's timestamp and offset.  b must hold EXIF_ISOTIMELEN bytes.
 * Returns 0 on success, 1 if the timestamp isn't a valid date and time.
 */
int
exifisotime(char *b, struct exifprop *props, u_int16_t tag, const char *ts,
    const char *off)
{
	int y, mo, d, h, mi, s, n, l;
	struct exifprop *p;

	if (!ts && (p = findprop(props, tags, tag)))
		ts = p->str;
	if (!ts || sscanf(ts, "%d:%d:%d %d:%d:%d", &y, &mo, &d, &h, &mi,
	    &s) != 6 || y < 0 || y > 9999 || mo < 1 || mo > 12 || d < 1 ||
	    d > 31 || h < 0 || h > 23 || mi < 0 || mi > 59 || s < 0 || s > 60)
		return (1);
	n = snprintf(b, EXIF_ISOTIMELEN, "%04d-%02d-%02d %02d:%02d:%02d",
	    y, mo, d, h, mi, s);

	/* Sub-seconds are the digits of a decimal fraction. */

	if ((p = exiftspart(props, tag, EXIF_TS_SUBSEC)) && p->str &&
	    (l = (int)strspn(p->str, "0123456789")))
		n += snprintf(b + n, EXIF_ISOTIMELEN - n, ".%.*s",
		    l > 9 ? 9 : l, p->str);

	/* An offset that isn't known is left blank. */

	if (!off && (p = exiftspart(props, tag, EXIF_TS_OFFSET)))
		off = p->str;
	if (off && (off[0] == '+' || off[0] == '-') &&
	    isdigit((unsigned char)off[1]) && isdigit((unsigned char)off[2]) &&
	    off[3] == ':' && isdigit((unsigned char)off[4]) &&
	    isdigit((unsigned char)off[5]))
		snprintf(b + n, EXIF_ISOTIMELEN - n, "%.6s", off);

	return (0);
}


/*
 * Allocate memory for an Exif property.  A scan gets EXIF_MAXPROPS of
 * them, which bounds the work a file can demand by pointing many tags at
 * the same data.
 */
struct exifprop *
newprop(void)
{
	struct exifprop *prop;

	if (exifnprops++ >= EXIF_MAXPROPS)
		exifdie("too many Exif properties");

	prop = (struct exifprop *)malloc(sizeof(struct exifprop));
	if (!prop)
		exifdie((const char *)strerror(errno));
	memset(prop, 0, sizeof(struct exifprop));
	return (prop);
}


/*
 * Given a parent, create a new child Exif property.  These are
 * typically used by maker note modules when a single tag may contain
 * multiple items of interest.
 */
struct exifprop *
childprop(struct exifprop *parent)
{
	struct exifprop *prop;

	prop = newprop();

	/* By default, the child inherits most values from its parent. */

	prop->tag = parent->tag;
	prop->type = TIFF_UNKN;
	prop->name = parent->name;
	prop->descr = parent->descr;
	prop->lvl = parent->lvl;
	prop->ifdseq = parent->ifdseq;
	prop->par = parent;
	prop->next = parent->next;

	/* Now insert the new property into our list. */

	parent->next = prop;

	return (prop);
}


/*
 * Allocate a buffer for a property's display string, replacing any string
 * it already has.
 */
void
exifstralloc(char **str, int len)
{

	free(*str);
	if (!(*str = (char *)calloc(1, len)))
		exifdie((const char *)strerror(errno));
}


/*
 * Print hex values of a buffer.
 */
void
hexprint(unsigned char *b, int len)
{
	int i;

	for (i = 0; i < len; i++)
		printf(" %02X", b[i]);
}


/*
 * Print debug info for a property.
 */
void
dumpprop(struct exifprop *prop, struct field *afield)
{
	int i;

	if (!debug) return;

	for (i = 0; ftypes[i].type && ftypes[i].type != prop->type; i++);
	if (afield) {
		printf("   %s (0x%04X): %s, %u; %u\n", prop->name,
		    prop->tag, ftypes[i].name, prop->count,
		    prop->value);
		printf("      ");
		hexprint(afield->tag, 2);
		printf(" |");
		hexprint(afield->type, 2);
		printf(" |");
		hexprint(afield->count, 4);
		printf(" |");    
		hexprint(afield->value, 4);
		printf("\n");
	} else
		printf("   %s (0x%04X): %s, %d; %d, 0x%04X\n",
		    prop->name, prop->tag, ftypes[i].name,
		    prop->count, prop->value, prop->value);
}


/*
 * Allocate and read an individual IFD.  Takes the beginning and end of the
 * Exif buffer, returns the IFD and an offset to the next IFD.
 */
u_int32_t
readifd(u_int32_t offset, struct ifd **dir, struct exiftag *tagset,
    struct tiffmeta *md)
{
	u_int32_t ifdsize, tifflen;
	unsigned char *b;
	struct ifdoff *ifdoffs, *lastoff;

	tifflen = md->etiff - md->btiff;
	b = md->btiff;
	ifdoffs = (struct ifdoff *)(md->ifdoffs);
	lastoff = NULL;
	*dir = NULL;

	/*
	 * Check to see if we've already visited this offset.  Otherwise
	 * we could loop.  (Need to add in TIFF start for Nikon makernotes.)
	 */

	while (ifdoffs && ifdoffs->offset != b + offset) {
		lastoff = ifdoffs;
		ifdoffs = ifdoffs->next;
	}
	if (ifdoffs) {
		/* We'll only complain if debugging. */
		if (debug) exifwarn("loop in IFD reference");
		return (0);
	}

	ifdoffs = (struct ifdoff *)malloc(sizeof(struct ifdoff));
	if (!ifdoffs) {
		exifwarn2("can't allocate IFD offset record",
		    (const char *)strerror(errno));
		return (0);
	}
	ifdoffs->offset = offset + b;
	ifdoffs->next = NULL;

	/* The 0th (first) IFD establishes our list on the master tiffmeta. */
	if (lastoff)
		lastoff->next = ifdoffs;
	else
		md->ifdoffs = (void *)ifdoffs;

	/*
	 * Verify that we have a valid offset.  Some maker note IFDs prepend
	 * a string and will screw us up otherwise (e.g., Olympus).
	 * (Number of directory entries is in the first 2 bytes.)
	 */

	if ((u_int32_t)(-1) - offset < 2 || offset + 2 > tifflen)
		return (0);

	*dir = (struct ifd *)malloc(sizeof(struct ifd));
	if (!*dir) {
		exifwarn2("can't allocate IFD record",
		    (const char *)strerror(errno));
		return (0);
	}

	(*dir)->num = exif2byte(b + offset, md->order);
	(*dir)->par = NULL;
	(*dir)->tagset = tagset;
	(*dir)->md = *md;
	(*dir)->next = NULL;

	/* Make sure ifdsize doesn't overflow. */

	if ((*dir)->num &&
	    sizeof(struct field) > (u_int32_t)(-1) / (*dir)->num) {
		free(*dir);
		*dir = NULL;
		return (0);
	}

	ifdsize = (*dir)->num * sizeof(struct field);
	b += offset + 2;

	/* Sanity check our size (and check for overflows). */

	if ((u_int32_t)(-1) - (offset + 2) < ifdsize ||
	    offset + 2 + ifdsize > tifflen) {
		free(*dir);
		*dir = NULL;
		return (0);
	}

	/* Point to our array of fields. */

	(*dir)->fields = (struct field *)b;

	/*
	 * While we're here, find the offset to the next IFD.
	 *
	 * Note that this offset isn't always going to be valid.  It
	 * seems that some camera implementations of Exif ignore the spec
	 * and do not include the offset for all IFDs (e.g., maker note).
	 * Therefore, it may be necessary to call readifd() directly (in
	 * leiu of readifds()) to avoid problems when reading these non-
	 * standard IFDs.
	 */

	return ((b + ifdsize + 4 > md->etiff) ? 0 :
	    exif4byte(b + ifdsize, md->order));
}


/*
 * Read a chain of IFDs.  Takes the IFD offset and returns the first
 * node in a chain of IFDs.  Note that it can return NULL.
 */
struct ifd *
readifds(u_int32_t offset, struct exiftag *tagset, struct tiffmeta *md)
{
	struct ifd *firstifd, *curifd;

	/* Fetch our first one. */

	offset = readifd(offset, &firstifd, tagset, md);
	curifd = firstifd;

	/* Fetch any remaining ones. */

	while (offset) {
		offset = readifd(offset, &(curifd->next), tagset, md);
		curifd = curifd->next;
	}
	return (firstifd);
}


/*
 * Euclid's algorithm to find the GCD.
 */
u_int32_t
gcd(u_int32_t a, u_int32_t b)
{

	if (!b) return (a);
	return (gcd(b, a % b));
}
