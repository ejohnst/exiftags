/*
 * Copyright (c) 2014-2026, Eric M. Johnston <emj@postal.net>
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
 * Exif tag definitions for Apple (iOS) maker notes.
 * Developed from ExifTool's tag reference, by Phil Harvey:
 * https://exiftool.org/TagNames/Apple.html.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "makers.h"


static struct descrip apple_yesno[] = {
	{ 0,	"No" },
	{ 1,	"Yes" },
	{ -1,	"Unknown" },
};


/* HDR image type. */

static struct descrip apple_hdrtype[] = {
	{ 3,	"HDR Image" },
	{ 4,	"Original Image" },
	{ -1,	"Unknown" },
};


/* Capture type. */

static struct descrip apple_capture[] = {
	{ 1,	"ProRAW" },
	{ 2,	"Portrait" },
	{ 10,	"Photo" },
	{ 11,	"Manual Focus" },
	{ 12,	"Scene" },
	{ -1,	"Unknown" },
};


/* Camera type. */

static struct descrip apple_camera[] = {
	{ 0,	"Back Wide Angle" },
	{ 1,	"Back Normal" },
	{ 6,	"Front" },
	{ -1,	"Unknown" },
};


/* Lens used; a zoom setting doesn't determine it. */

static struct descrip apple_lens[] = {
	{ 2,	"Main" },
	{ 3,	"Telephoto" },
	{ 4,	"Ultra Wide" },
	{ 5,	"Front" },
	{ -1,	"Unknown" },
};


/* Maker note IFD tags. */

static struct exiftag apple_tags[] = {
	{ 0x0001, TIFF_SLONG, 1, ED_VRB, "AppleVersion",
	  "Maker Note Version", NULL },
	{ 0x0004, TIFF_SLONG, 1, ED_VRB, "AppleAEStable",
	  "Auto Exposure Stable", apple_yesno },
	{ 0x0005, TIFF_SLONG, 1, ED_VRB, "AppleAETarget",
	  "Auto Exposure Target", NULL },
	{ 0x0006, TIFF_SLONG, 1, ED_VRB, "AppleAEAverage",
	  "Auto Exposure Average", NULL },
	{ 0x0007, TIFF_SLONG, 1, ED_VRB, "AppleAFStable",
	  "Autofocus Stable", apple_yesno },
	{ 0x0008, TIFF_SRTNL, 3, ED_VRB, "AppleAccel",
	  "Acceleration Vector", NULL },
	{ 0x000a, TIFF_SLONG, 1, ED_IMG, "AppleHDRType",
	  "HDR Image Type", apple_hdrtype },
	{ 0x000b, TIFF_ASCII, 0, ED_VRB, "AppleBurstID",
	  "Burst ID", NULL },
	{ 0x000c, TIFF_SRTNL, 2, ED_VRB, "AppleFocusRange",
	  "Focus Distance Range", NULL },
	{ 0x000f, TIFF_SLONG, 1, ED_VRB, "AppleOISMode",
	  "Image Stabilization Mode", NULL },
	{ 0x0011, TIFF_ASCII, 0, ED_VRB, "AppleContentID",
	  "Content ID", NULL },
	{ 0x0014, TIFF_SLONG, 1, ED_IMG, "AppleCapture",
	  "Capture Type", apple_capture },
	{ 0x0015, TIFF_ASCII, 0, ED_VRB, "AppleImageID",
	  "Image Unique ID", NULL },
	{ 0x001d, TIFF_SRTNL, 1, ED_VRB, "AppleLumaNoise",
	  "Luminance Noise Amplitude", NULL },
	{ 0x001f, TIFF_SLONG, 1, ED_VRB, "ApplePhotosFlags",
	  "Photos App Feature Flags", NULL },
	{ 0x0021, TIFF_SRTNL, 1, ED_VRB, "AppleHDRHeadroom",
	  "HDR Headroom", NULL },
	{ 0x0027, TIFF_SRTNL, 1, ED_VRB, "AppleSNR",
	  "Signal to Noise Ratio", NULL },
	{ 0x002b, TIFF_ASCII, 0, ED_VRB, "ApplePhotoID",
	  "Photo ID", NULL },
	{ 0x002d, TIFF_SLONG, 1, ED_IMG, "AppleColorTemp",
	  "Color Temperature", NULL },
	{ 0x002e, TIFF_SLONG, 1, ED_IMG, "AppleCamera",
	  "Camera Type", apple_camera },
	{ 0x002f, TIFF_SLONG, 1, ED_VRB, "AppleFocusPos",
	  "Focus Position", NULL },
	{ 0x0030, TIFF_SRTNL, 1, ED_VRB, "AppleHDRGain",
	  "HDR Gain", NULL },
	{ 0x0038, TIFF_SLONG, 1, ED_VRB, "AppleAFDepth",
	  "Autofocus Measured Depth", NULL },
	{ 0x003d, TIFF_SLONG, 1, ED_VRB, "AppleAFConf",
	  "Autofocus Confidence", NULL },
	{ 0x004a, TIFF_SLONG, 1, ED_IMG, "AppleLens",
	  "Lens", apple_lens },
	{ 0x0061, TIFF_SLONG, 1, ED_VRB, "AppleLensFocal35",
	  "Lens Focal Length (35mm Equiv)", NULL },
	{ 0xffff, TIFF_UNKN, 0, ED_UNK, "AppleUnknown",
	  "Apple Unknown", NULL },
};


/*
 * Read a tag's n signed rationals into v.  Returns 0 if the tag isn't
 * n signed rationals within the maker note's TIFF.
 */
static int
apple_rtnls(struct exifprop *prop, struct tiffmeta *md, double *v,
    u_int32_t n)
{
	u_int32_t i;
	int32_t num, den;
	unsigned char *b;

	if (prop->type != TIFF_SRTNL || prop->count != n ||
	    rangesanity(prop->value, n, 8, md))
		return (0);

	b = md->btiff + prop->value;
	for (i = 0; i < n; i++, b += 8) {
		num = exif4sbyte(b, md->order);
		den = exif4sbyte(b + 4, md->order);
		v[i] = den ? (double)num / (double)den : 0;
	}
	return (1);
}


/*
 * Process Apple maker note tags.
 */
void
apple_prop(struct exifprop *prop, struct exiftags *t)
{
	double v[3], tmp;
	struct exifprop *tmpprop;

	switch (prop->tag) {

	/* In g: x, y, z. */

	case 0x0008:
		if (!apple_rtnls(prop, &t->mkrmd, v, 3))
			break;
		exifstralloc(&prop->str, 64);
		snprintf(prop->str, 64, "%.3f, %.3f, %.3f g", v[0], v[1],
		    v[2]);
		break;

	/* A value we can't describe isn't worth showing by default. */

	case 0x000a:
	case 0x0014:
	case 0x002e:
		if (prop->str && !strcmp(prop->str, "Unknown"))
			prop->lvl = ED_VRB;
		break;

	/* A known lens says more than the camera type does. */

	case 0x004a:
		if (prop->str && !strcmp(prop->str, "Unknown"))
			prop->lvl = ED_VRB;
		else if ((tmpprop = findprop(t->props, apple_tags, 0x002e)))
			tmpprop->lvl = ED_OVR;
		break;

	/* Nearest first. */

	case 0x000c:
		if (!apple_rtnls(prop, &t->mkrmd, v, 2))
			break;
		if (v[0] > v[1]) {
			tmp = v[1];
			v[1] = v[0];
			v[0] = tmp;
		}
		exifstralloc(&prop->str, 48);
		snprintf(prop->str, 48, "%.2f - %.2f m", v[0], v[1]);
		break;

	/* Small fractions that read better as decimals. */

	case 0x001d:
	case 0x0021:
	case 0x0027:
	case 0x0030:
		if (!apple_rtnls(prop, &t->mkrmd, v, 1))
			break;
		exifstralloc(&prop->str, 32);
		snprintf(prop->str, 32, "%.3f", v[0]);
		break;

	case 0x002d:
		if (prop->type != TIFF_SLONG || prop->count != 1)
			break;
		exifstralloc(&prop->str, 16);
		snprintf(prop->str, 16, "%d K", (int32_t)prop->value);
		break;

	/* The lens itself, before any crop or digital zoom. */

	case 0x0061:
		if (prop->type != TIFF_SLONG || prop->count != 1)
			break;
		exifstralloc(&prop->str, 16);
		snprintf(prop->str, 16, "%d mm", (int32_t)prop->value);
		break;
	}
}


/*
 * Try to read an Apple maker note IFD.
 */
struct ifd *
apple_ifd(u_int32_t offset, struct tiffmeta *md)
{
	struct ifd *myifd;
	unsigned char *b;

	b = md->btiff + offset;

	/*
	 * The note starts with an ID string, a version, and a byte order
	 * mark.  The IFD follows directly; its offsets are relative to the
	 * start of the note.
	 */

	if (memcmp(b, "Apple iOS\0\0\1", 12)) {
		exifwarn("Apple maker note version not supported");
		return (NULL);
	}

	if (!memcmp(b + 12, "MM", 2))
		md->order = BIG;
	else if (!memcmp(b + 12, "II", 2))
		md->order = LITTLE;
	else {
		exifwarn("invalid Apple maker note header");
		return (NULL);
	}
	md->btiff = b;

	readifd(14, &myifd, apple_tags, md);
	return (myifd);
}
