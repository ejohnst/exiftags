/*
 * Copyright (c) 2001, 2002, Eric M. Johnston <emj@postal.net>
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
 * This module contains a minimal set of functions for parsing a JPEG
 * file, specific for use in extracting EXIF information.  Primarily, it
 * reads the input file and looks for the markers which indicate the start
 * of APP1 sections.
 *
 * Portions of this code were developed while referencing the public domain
 * 'Jhead' program (version 1.2) by Matthias Wandel <mwandel@rim.net>.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>

#include "jpeg.h"
#include "exif.h"


static FILE *infile;

/* Bytes exifread() read while identifying the file, to be read first. */

static unsigned char pend[8];
static size_t npend, ipend;

/* Some data we collect from a start of frame. */

static int jpg_prcsn;			/* Precision. */
static int jpg_cmpnts;			/* Number of components. */
static unsigned int jpg_height;		/* Image height. */
static unsigned int jpg_width;		/* Image width. */
static const char *jpg_prcss;		/* Process. */

static int seensof;


/* Process string lookup table. */

static struct jpgprocess {
	int sof;
	const char *str;
} process[] = {
	{ JPEG_M_SOF0,	"Baseline" },
	{ JPEG_M_SOF1,	"Extended sequential" },
	{ JPEG_M_SOF2,	"Progressive" },
	{ JPEG_M_SOF3,	"Lossless" },
	{ JPEG_M_SOF5,	"Differential sequential" },
	{ JPEG_M_SOF6,	"Differential progressive" },
	{ JPEG_M_SOF7,	"Differential lossless" },
	{ JPEG_M_SOF9,	"Extended sequential, arithmetic coding" },
	{ JPEG_M_SOF10,	"Progressive, arithmetic coding" },
	{ JPEG_M_SOF11,	"Lossless, arithmetic coding" },
	{ JPEG_M_SOF13,	"Differential sequential, arithmetic coding" },
	{ JPEG_M_SOF14,	"Differential progressive, arithmetic coding" },
	{ JPEG_M_SOF15,	"Differential lossless, arithmetic coding" },
	{ JPEG_M_ERR,	"Unknown" },
};


/*
 * Read from the JPEG file, starting with any pending bytes.
 */
static size_t
jpgread(unsigned char *b, size_t n)
{
	size_t l;

	for (l = 0; l < n && ipend < npend; l++)
		b[l] = pend[ipend++];
	return (l + fread(b + l, 1, n - l, infile));
}


/*
 * Fetch one byte of the JPEG file.
 */
static int
jpg1byte(void)
{
	unsigned char b;

	if (jpgread(&b, 1) != 1) {
		exifwarn("invalid JPEG format");
		return (-1);
	}
	return (b);
}


/*
 * Fetch the length of a marker.
 */
static int
mkrlen(void)
{
	unsigned char b[2];
	int l;

	if (jpgread(b, 2) != 2) {
		exifwarn("invalid JPEG format");
		return (-1);
	}

	/* Length includes itself. */

	if ((l = (b[0] << 8) | b[1]) < 2) {
		exifwarn("invalid JPEG marker (length mismatch)");
		return (-1);
	}
	return (l - 2);
}


/*
 * Skip n bytes of the JPEG file.
 */
static int
jpgskip(unsigned int n)
{

	while (n && ipend < npend) {
		ipend++;
		n--;
	}
	if (exifskip(infile, n)) {
		exifwarn("invalid JPEG format");
		return (-1);
	}
	return (0);
}


/*
 * Check the first bytes of the file for a marker.
 */
static int
topmkr(void)
{
	int b;

	if ((b = jpg1byte()) != JPEG_M_BEG)
		return (b < 0 ? b : JPEG_M_ERR);
	return (jpg1byte());
}


/*
 * Find the next JPEG marker in the file.
 */
static int
nxtmkr(void)
{
	int b;
	int bad = 0;

	/* Read until we see JPEG_MARKER. */

	while ((b = jpg1byte()) != JPEG_M_BEG) {
		if (b < 0)
			return (b);
		bad++;
	}

	/* Read all JPEG_M_BEGs (which may be used for padding). */

	while ((b = jpg1byte()) == JPEG_M_BEG);

	if (bad && b >= 0)
		exifwarn("skipped spurious bytes in JPEG");

	return (b);
}


/*
 * Collect image data from the start of frame.
 * XXX Note that we clobber any previously collected info...
 */
static int
sofmrk(int mark)
{
	unsigned char b[6];
	int i, l;

	if ((l = mkrlen()) < 0)
		return (-1);
	if (jpgread(b, sizeof(b)) != sizeof(b)) {
		exifwarn("invalid JPEG format");
		return (-1);
	}
	jpg_prcsn = b[0];
	jpg_height = (b[1] << 8) | b[2];
	jpg_width = (b[3] << 8) | b[4];
	jpg_cmpnts = b[5];

	for (i = 0; process[i].sof < JPEG_M_ERR; i++)
		if (process[i].sof == mark)
			break;
	jpg_prcss = process[i].str;

	/* Verify length. */

	if (l != 6 + jpg_cmpnts * 3) {
		exifwarn("invalid JPEG SOF marker (length mismatch)");
		return (-1);
	}

	/* Skip over component info we don't care about. */

	if (jpgskip(jpg_cmpnts * 3))
		return (-1);

	seensof = TRUE;
	return (0);
}


/*
 * Read an APP1 section of l bytes, returning its TIFF block if it's Exif.
 */
static int
app1(unsigned int l, unsigned char **buf, unsigned int *len, long *pos)
{
	unsigned char hdr[6];
	long p;

	if (l < sizeof(hdr))
		return (jpgskip(l) ? EXIF_STAT_ERR : EXIF_STAT_OTHER);
	if (jpgread(hdr, sizeof(hdr)) != sizeof(hdr)) {
		exifwarn("error reading JPEG (length mismatch)");
		return (EXIF_STAT_ERR);
	}
	l -= sizeof(hdr);

	/* Somebody else's APP1 (e.g., Photoshop). */

	if (memcmp(hdr, "Exif\0\0", sizeof(hdr)))
		return (jpgskip(l) ? EXIF_STAT_ERR : EXIF_STAT_OTHER);

	p = ftell(infile);
	*pos = p == -1 ? -1 : p - (long)(npend - ipend);

	if (!(*buf = (unsigned char *)malloc(l ? l : 1)))
		exifdie((const char *)strerror(errno));
	if (jpgread(*buf, l) != l) {
		exifwarn("error reading JPEG (length mismatch)");
		free(*buf);
		return (EXIF_STAT_ERR);
	}
	*len = l;
	return (EXIF_STAT_TIFF);
}


/*
 * Scan through a JPEG file for the next APP1, which exifread() returns.
 * The first call for a file passes the n bytes exifread() already read
 * in hdr; later calls pass NULL.
 */
int
jpegexif(FILE *fp, const unsigned char *hdr, size_t n, unsigned char **buf,
    unsigned int *len, long *pos)
{
	int mark, l;

	/* First time through. */

	if (hdr) {
		infile = fp;
		npend = n < sizeof(pend) ? n : sizeof(pend);
		memcpy(pend, hdr, npend);
		ipend = 0;

		if ((mark = topmkr()) < 0)
			return (EXIF_STAT_ERR);
		if (mark != JPEG_M_SOI) {
			exifwarn("doesn't appear to be a JPEG file; "
			    "searching for start of image");
			if ((mark = nxtmkr()) < 0)
				return (EXIF_STAT_ERR);
			if (mark != JPEG_M_SOI) {
				exifwarn("start of image not found");
				return (EXIF_STAT_ERR);
			}
		}
	}

	/* Look for interesting markers. */

	for (;;) {
		if ((mark = nxtmkr()) < 0)
			return (EXIF_STAT_ERR);

		switch (mark) {
		case JPEG_M_EOI:
		case JPEG_M_SOS:
			return (EXIF_STAT_DONE);

		case JPEG_M_APP1:
			if ((l = mkrlen()) < 0)
				return (EXIF_STAT_ERR);
			return (app1(l, buf, len, pos));

		/* We might as well collect some useful info from SOFs. */

		case JPEG_M_SOF0:
		case JPEG_M_SOF1:
		case JPEG_M_SOF3:
		case JPEG_M_SOF5:
		case JPEG_M_SOF6:
		case JPEG_M_SOF7:
		case JPEG_M_SOF9:
		case JPEG_M_SOF10:
		case JPEG_M_SOF11:
		case JPEG_M_SOF13:
		case JPEG_M_SOF14:
		case JPEG_M_SOF15:
			if (sofmrk(mark))
				return (EXIF_STAT_ERR);
			break;

		/* Just skip past markers we don't care about. */

		default:
			if ((l = mkrlen()) < 0 || jpgskip(l))
				return (EXIF_STAT_ERR);
		}
	}
}


/*
 * Returns some basic image info about the JPEG, gleaned from start of
 * frame sections.
 */
int
jpeginfo(int *prcsn, int *cmpnts, unsigned int *height, unsigned int *width,
    const char **prcss)
{

	*prcsn = jpg_prcsn;
	*cmpnts = jpg_cmpnts;
	*height = jpg_height;
	*width = jpg_width;
	*prcss = jpg_prcss;

	return (seensof);
}


/*
 * Find the Exif block in a JPEG image held in memory at b.  Sets its
 * offset and length.
 */
int
jpegblock(const unsigned char *b, unsigned int len, unsigned int *off,
    unsigned int *l)
{
	unsigned int p, seg;

	if (len < 2 || b[0] != JPEG_M_BEG || b[1] != JPEG_M_SOI)
		return (0);

	for (p = 2; len - p >= 4 && b[p] == JPEG_M_BEG; p += 2 + seg) {
		seg = (b[p + 2] << 8) | b[p + 3];
		if (seg < 2 || seg > len - p - 2)
			return (0);
		if (b[p + 1] == JPEG_M_APP1 && seg >= 8 &&
		    !memcmp(b + p + 4, "Exif\0\0", 6)) {
			*off = p + 10;
			*l = seg - 8;
			return (1);
		}
	}
	return (0);
}
