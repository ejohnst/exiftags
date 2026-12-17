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
 * This module finds the Exif data in camera raw files that need more than
 * reading as a TIFF.  (Many raw formats are plain TIFFs, which exifread()
 * handles itself.)  A format needs a line in rawfmt(), a function to read
 * it, and a line in rawexif().
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>

#include "raw.h"
#include "jpeg.h"
#include "exif.h"
#include "exifint.h"


enum rawfmt { RAW_NONE, RAW_RW2 };

#define RW2_T_JPGFROMRAW	0x002e	/* Panasonic's tag for the preview. */


/*
 * Identify a raw format from the first n bytes of the file.
 */
static enum rawfmt
rawfmt(const unsigned char *hdr, size_t n)
{

	if (n >= 4 && !memcmp(hdr, "IIU\0", 4))
		return (RAW_RW2);
	return (RAW_NONE);
}


/*
 * Read a Panasonic RW2 file.  It's a TIFF whose first IFD holds Panasonic's
 * own tags.  One of them points to a JPEG preview with the camera's full
 * Exif data; the file's own Exif IFD repeats some of it.
 *
 * The first call (with hdr, the n bytes already read) returns the preview's
 * block.  The next returns the file itself as EXIF_STAT_DUP, its header
 * changed to make the Exif IFD the first one, so the tags held twice can
 * be kept in step.  A file with no preview has just the latter to show.
 */
static int
rw2exif(FILE *fp, const unsigned char *hdr, size_t n, unsigned char **buf,
    unsigned int *len, long *pos)
{
	static unsigned char *raw;
	static unsigned int rawlen;
	static long rawpos;
	static u_int32_t exififd;
	u_int32_t ifd, num, jpg, jlen;
	unsigned int off, l;
	unsigned char *e;
	int r;

	r = EXIF_STAT_DUP;
	if (hdr) {
		free(raw);
		raw = NULL;
		if (exifslurp(fp, hdr, n, &raw, &rawlen))
			return (EXIF_STAT_ERR);
		rawpos = ftell(fp) == -1 ? -1 : 0;
		r = EXIF_STAT_TIFF;

		/* Find the two tags of interest in the first IFD. */

		exififd = jpg = jlen = num = 0;
		e = raw;
		if (rawlen >= 8 &&
		    (ifd = exif4byte(raw + 4, LITTLE)) <= rawlen - 2) {
			num = exif2byte(raw + ifd, LITTLE);
			if (num > (rawlen - ifd - 2) / 12)
				num = (rawlen - ifd - 2) / 12;
			e = raw + ifd + 2;
		}
		for (; num; num--, e += 12)
			if (exif2byte(e, LITTLE) == RW2_T_JPGFROMRAW) {
				jlen = exif4byte(e + 4, LITTLE);
				jpg = exif4byte(e + 8, LITTLE);
			} else if (exif2byte(e, LITTLE) == EXIF_T_EXIFIFD)
				exififd = exif4byte(e + 8, LITTLE);

		if (jpg <= rawlen && jlen <= rawlen - jpg &&
		    jpegblock(raw + jpg, jlen, &off, &l)) {
			if (!(*buf = (unsigned char *)malloc(l ? l : 1)))
				exifdie((const char *)strerror(errno));
			memcpy(*buf, raw + jpg + off, l);
			*len = l;
			*pos = rawpos == -1 ? -1 : (long)(jpg + off);
			return (EXIF_STAT_TIFF);
		}
	}

	if (!raw || !exififd) {
		free(raw);
		raw = NULL;
		return (EXIF_STAT_DONE);
	}

	raw[2] = 42;
	byte4exif(exififd, raw + 4, LITTLE);
	*buf = raw;
	*len = rawlen;
	*pos = rawpos;
	raw = NULL;
	return (r);
}


/*
 * Is this the start of a raw file we read?
 */
int
rawknown(const unsigned char *hdr, size_t n)
{

	return (rawfmt(hdr, n) != RAW_NONE);
}


/*
 * Find the next block of Exif data in a raw file, for exifread().  The
 * first call for a file passes hdr, the n bytes already read; later calls
 * pass NULL.
 */
int
rawexif(FILE *fp, const unsigned char *hdr, size_t n, unsigned char **buf,
    unsigned int *len, long *pos)
{
	static enum rawfmt fmt;

	if (hdr)
		fmt = rawfmt(hdr, n);

	if (fmt == RAW_RW2)
		return (rw2exif(fp, hdr, n, buf, len, pos));
	return (EXIF_STAT_DONE);
}
