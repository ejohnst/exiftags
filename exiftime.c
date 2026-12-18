/*
 * Copyright (c) 2004-2007, Eric M. Johnston <emj@postal.net>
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
 * exiftime: display or adjust date & time Exif tags; list files
 * ordered by time.
 *
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <sys/types.h>
#include <sys/stat.h>

/* For getopt(). */

#ifndef WIN32
#include <unistd.h>
#else
extern char *optarg;
extern int optind, opterr, optopt;
int getopt(int, char * const [], const char *);
#endif

#include "exif.h"
#include "timevary.h"


struct linfo {
	const char *fn;
	time_t ts;
	long nsec;		/* Sub-seconds, for -T. */
};

static const char *version = "1.02";
static int iflag, lflag, qflag, Tflag, wflag, ttags, ctags;
static const char *delim = ": ";
static const char *fname;
static const char *zone;	/* UTC offset to set. */
static struct vary *v;
static struct linfo *lorder;

#define EXIFTIMEFMT	"%04d:%02d:%02d %02d:%02d:%02d"
#define EXIFTIMELEN	20

#define ET_CREATE	0x01
#define ET_GEN		0x02
#define ET_DIGI		0x04


/*
 * Some helpful info...
 */
static
void usage()
{
	fprintf(stderr, "Usage: %s [options] file ...\n", progname);
	fprintf(stderr, "Displays or adjusts Exif timestamps in the specified "
	    "files.\n");
	fprintf(stderr, "Version: %s\n\n", version);
	fprintf(stderr, "Available options:\n");
	fprintf(stderr, "  -f\tAnswer 'yes' to any confirmation prompts.\n");
	fprintf(stderr, "  -i\tConfirm overwrites (default).\n");
	fprintf(stderr, "  -l\tList files ordered by timestamp, using image "
	    "created by default;\n\toverrides -v, -w.  Use -t to change "
	    "timestamp preference.\n");
	fprintf(stderr, "  -q\tBe quiet when writing timestamps.\n");
	fprintf(stderr, "  -s\tSet delimiter to provided string "
	    "(default: \": \").\n");
	fprintf(stderr, "  -T\tDisplay timestamps in ISO 8601 style, with any "
	    "fraction of a\n\tsecond and UTC offset; with -l, order by "
	    "them too.\n");
	fprintf(stderr, "  -t[acdg]\n\tDisplay/adjust specified timestamp(s), "
	    "if they exist:\n");
	fprintf(stderr, "\t  a: All available timestamps (default);\n\t  "
	    "c: Image created;\n\t  g: Image generated; or\n\t  d: Image "
	    "digitized.\n");
	fprintf(stderr, "  -v[+|-]val[ymwdHMS]\n\tAdjust the timestamp(s) by "
	    "the given amount.\n");
	fprintf(stderr, "  -c[c|d|g]\n\tCopy the timestamp to those "
	    "specified by -t.\n");
	fprintf(stderr, "  -w\tWrite adjusted or copied timestamp(s), or UTC "
	    "offset(s).\n");
	fprintf(stderr, "  -z[+|-]HH:MM\n\tSet the UTC offset of the "
	    "timestamp(s); implies -T.\n");

	vary_destroy(v);
	exit(1);
}


/*
 * Compare two linfo members for our sort.
 */
int
lcomp(const void *a, const void *b)
{
	const struct linfo *la = (const struct linfo *)a;
	const struct linfo *lb = (const struct linfo *)b;

	if (la->ts != lb->ts)
		return (la->ts < lb->ts ? -1 : 1);
	if (la->nsec != lb->nsec)
		return (la->nsec < lb->nsec ? -1 : 1);
	return (0);
}


/*
 * Stuff a standard Exif timestamp into a struct *tm.
 * I've got to say that it's pretty annoying that Win32 doesn't have
 * strptime()...
 */
static int
etstrptm(const char *buf, struct tm *tp)
{
	int n;

	memset(tp, 0, sizeof(struct tm));
	n = sscanf(buf, "%d:%d:%d %d:%d:%d", &tp->tm_year, &tp->tm_mon,
	    &tp->tm_mday, &tp->tm_hour, &tp->tm_min, &tp->tm_sec);

	/* A camera with an unset clock may record all zeros. */

	if (n != 6 || tp->tm_mon < 1 || tp->tm_mon > 12)
		return (1);

	tp->tm_year -= 1900;
	tp->tm_mon -= 1;

	return (0);
}


/*
 * Seconds since the epoch for a date and time in UTC.
 */
static time_t
utctime(const struct tm *tp)
{
	static const int mdays[] = { 0, 31, 59, 90, 120, 151, 181, 212, 243,
	    273, 304, 334 };
	time_t y, days;

	/* Count the leap days through the end of the last February. */

	y = (time_t)tp->tm_year + 1900 - (tp->tm_mon < 2);
	days = ((time_t)tp->tm_year - 70) * 365 + y / 4 - y / 100 + y / 400 -
	    477 + mdays[tp->tm_mon] + tp->tm_mday - 1;

	return (((days * 24 + tp->tm_hour) * 60 + tp->tm_min) * 60 +
	    tp->tm_sec);
}


/*
 * List by the file's modification time when it has no timestamp.
 */
static void
listmtime(FILE *fp, struct linfo *li)
{
	struct stat finfo;

	li->ts = fstat(fileno(fp), &finfo) ? 0 : finfo.st_mtime;
}


/*
 * Grab the timestamp for listing in the specified order of preference.
 * Doesn't modify the file.
 */
static int
listts(FILE *fp, struct exiftags *t, struct linfo *li, u_int16_t *tpref)
{
	struct exifprop *p;
	struct tm tv;
	const char *c;
	long n;
	int i, h, m;

	/* If no timestamp is found, print error and use the mtime. */

	for (i = 0; i < 3; i++) {
		p = findprop(t->props, tags, tpref[i]);
		if (p && p->str && !etstrptm(p->str, &tv))
			break;
	}

	if (i == 3) {
		exifwarn("no timestamp available; using mtime");
		listmtime(fp, li);
		return (1);
	}

	if (!Tflag) {
		li->ts = mktime(&tv);
		return (0);
	}

	/*
	 * Order by the moment itself: the timestamp less its UTC offset,
	 * or as local time if it has none, and then its sub-seconds.
	 */

	p = exiftspart(t->props, tpref[i], EXIF_TS_OFFSET);
	if (p && p->str && (p->str[0] == '+' || p->str[0] == '-') &&
	    sscanf(p->str + 1, "%2d:%2d", &h, &m) == 2 &&
	    tv.tm_year > -1900 && tv.tm_year < 8100)
		li->ts = utctime(&tv) -
		    (p->str[0] == '-' ? -60 : 60) * (h * 60 + m);
	else {
		tv.tm_isdst = -1;
		li->ts = mktime(&tv);
	}

	li->nsec = 0;
	p = exiftspart(t->props, tpref[i], EXIF_TS_SUBSEC);
	for (c = p ? p->str : NULL, n = 100000000;
	    c && isdigit((unsigned char)*c) && n; c++, n /= 10)
		li->nsec += (*c - '0') * n;

	return (0);
}


/*
 * Grab the specified timestamp and vary it, if necessary.
 * The provided buffer must be at least EXIFTIMELEN bytes.
 */
static int
ettime(char *b, struct exifprop *p)
{
	struct tm tv;
	const struct vary *badv;

	/* Slurp the timestamp into tv. */

	if (!p || !p->str || etstrptm(p->str, &tv))
		return (1);

	/* Apply any adjustments.  (Bad adjustment = fatal.) */

	badv = vary_apply(v, &tv);
	if (badv) {
		exifwarn2("cannot apply adjustment", badv->arg);
		usage();
	}

	/* Not strftime(): whether %Y pads the year varies by platform. */

	if (snprintf(b, EXIFTIMELEN, EXIFTIMEFMT, tv.tm_year + 1900,
	    tv.tm_mon + 1, tv.tm_mday, tv.tm_hour, tv.tm_min, tv.tm_sec) !=
	    EXIFTIMELEN - 1)
		return (1);

	return (0);
}


/* Values written, to repeat in a copy of the file's Exif data. */

static struct {
	u_int16_t tag;
	char val[EXIFTIMELEN];
} wrote[3];
static int nwrote;


/*
 * Format a timestamp for display: as it's stored or, with -T, in ISO 8601
 * style.  ts and off are the timestamp and its UTC offset, where they're
 * not what the file has (NULL if they are).
 */
static const char *
showts(struct exiftags *t, struct exifprop *p, const char *ts,
    const char *off, char *b)
{

	if (Tflag && !exifisotime(b, t->props, p->tag, ts, off))
		return (b);
	return (ts ? ts : p->str);
}


/*
 * Find the UTC offset field for a timestamp.
 */
static struct exifprop *
offprop(struct exiftags *t, u_int16_t tag)
{
	struct exifprop *p;

	p = exiftspart(t->props, tag, EXIF_TS_OFFSET);
	return (p && p->type == TIFF_ASCII && p->str ? p : NULL);
}


/*
 * Overwrite a timestamp or UTC offset field in the file, and its NUL if
 * there's room.
 */
static void
putts(FILE *fp, long pos, struct exifprop *p, const char *val)
{
	long psave;
	size_t l;

	psave = ftell(fp);
	if (fseek(fp, pos + p->value, SEEK_SET))
		exifdie((const char *)strerror(errno));

	l = strlen(val);
	if (fwrite(val, p->count > l ? l + 1 : l, 1, fp) != 1)
		exifdie((const char *)strerror(errno));

	if (fseek(fp, psave, SEEK_SET))
		exifdie((const char *)strerror(errno));
}


/*
 * Repeat the values written in a copy of the Exif data.
 */
static void
dupts(FILE *fp, long pos, struct exiftags *t)
{
	struct exifprop *p;
	int i;

	for (i = 0; i < nwrote; i++)
		if ((p = findprop(t->props, tags, wrote[i].tag)) && p->str &&
		    p->type == TIFF_ASCII && p->count >= strlen(wrote[i].val))
			putts(fp, pos, p, wrote[i].val);
}


/*
 * Overwrite a timestamp with the adjusted value or, with -z, its UTC
 * offset with the one given.
 */
static int
writets(FILE *fp, long pos, struct exiftags *t, struct exifprop *p,
    const char *ttype, const char *nts)
{
	int ch, checkch;
	char old[EXIF_ISOTIMELEN], new[EXIF_ISOTIMELEN];
	const char *nval, *what, *o, *n;
	struct exifprop *fld;

	fld = zone ? offprop(t, p->tag) : p;
	nval = zone ? zone : nts;
	what = zone ? "UTC offset" : "time";

	/*
	 * Some sanity checking.  The field must hold the whole value,
	 * though some software leaves no room for the NUL.
	 */

	if (fld->count < strlen(nval)) {
		fprintf(stderr, "%s: image %s %s field is too small\n",
		    fname, ttype, what);
		return (1);
	}

	if (strlen(nts) != EXIFTIMELEN - 1) {
		fprintf(stderr, "%s: invalid timestamp -- %s\n", fname, nts);
		return (1);
	}

	if (!strcmp(nval, fld->str)) {
		fprintf(stderr, "%s: new %s %s identical to old\n",
		    fname, ttype, what);
		return (1);
	}

	o = showts(t, p, NULL, NULL, old);
	n = showts(t, p, nts, zone, new);

	/* Prompt user, if desired. */

	if (iflag) {
		fprintf(stderr, "adjust time %s in %s from\n  %s to %s? "
		    "(y/n [n]) ", ttype, fname, o, n);
		checkch = ch = getchar();
		while (ch != '\n' && ch != EOF)
			ch = getchar();
		if (checkch != 'y' && checkch != 'Y') {
			fprintf(stderr, "not adjusted\n");
			return (1);
		}
	}

	putts(fp, pos, fld, nval);
	if (nwrote < 3) {
		wrote[nwrote].tag = fld->tag;
		strcpy(wrote[nwrote++].val, nval);
	}

	if (!qflag)
		printf("%s%s%s -> %s\n", p->descr, delim, o, n);
	return (0);
}


/*
 * Process a timestamp.
 * Returns 0 on success, 1 if it had trouble writing, 2 if the tag wasn't
 * found (and it was explictly requested), or -1 if the tag wasn't found.
 */
static int
procts(FILE *fp, long pos, struct exiftags *t, u_int16_t tag,
    const char *ttype)
{
	int rc;
	char nts[EXIFTIMELEN], b[EXIF_ISOTIMELEN];
	const char *missing;
	struct exifprop *p;

	/* Setting a UTC offset needs the timestamp to have one. */

	p = findprop(t->props, tags, tag);
	if (ettime(nts, p))
		missing = "time";
	else if (zone && !offprop(t, tag))
		missing = "UTC offset";
	else
		missing = NULL;

	if (missing) {

		/*
		 * If ttags != 0, then the user explicitly requested the
		 * timestamp, so print an error if it doesn't exist.
		 */
		if (ttags) {
			fprintf(stderr, "%s: image %s %s not available\n",
			    fname, ttype, missing);
			return (2);
		}

		return (-1);
	}

	if (wflag)
		rc = writets(fp, pos, t, p, ttype, nts);
	else {
		printf("%s%s%s\n", p->descr, delim,
		    showts(t, p, nts, zone, b));
		rc = 0;
	}

	return (rc);
}


/*
 * Copy a timestamp to the specified timestamp.
 * Returns 0 on success, 1 if it had trouble writing or tags weren't found.
 */
static int
copyts(FILE *fp, long pos, struct exiftags *t, u_int16_t tag,
    const char *ttype, const char *nts)
{
	char b[EXIF_ISOTIMELEN];
	struct exifprop *p;

	p = findprop(t->props, tags, tag);
	if (!p || p->type != TIFF_ASCII || !p->str) {
		fprintf(stderr, "%s: image %s time not available\n",
		    fname, ttype);
		return (1);
	}

	if (wflag)
		return (writets(fp, pos, t, p, ttype, nts));

	printf("%s%s%s\n", p->descr, delim, showts(t, p, nts, NULL, b));
	return (0);
}


/*
 * Copy timestamp into specified timestamps.
 * Returns 0 on success, 1 if it had trouble writing or tags weren't found.
 */
static int
copyallts(FILE *fp, long pos, struct exiftags *t, u_int16_t tag,
    const char *ttype)
{
	int r, rc = 0;
	char nts[EXIFTIMELEN];
	struct exifprop *p;

	p = findprop(t->props, tags, tag);
	if (ettime(nts, p)) {
		fprintf(stderr, "%s: image %s time not available\n",
		    fname, ttype);
		return (1);
	}

	if (ttags & ET_CREATE) {
		r = copyts(fp, pos, t, EXIF_T_DATETIME, "created", nts);
		if (r > 0) rc = 1;
	}

	if (ttags & ET_GEN) {
		r = copyts(fp, pos, t, EXIF_T_DATETIMEORIG, "generated", nts);
		if (r > 0) rc = 1;
	}

	if (ttags & ET_DIGI) {
		r = copyts(fp, pos, t, EXIF_T_DATETIMEDIGI, "digitized", nts);
		if (r > 0) rc = 1;
	}

	return (rc);
}


/*
 * Process the file's timestamps according to the options chosen.
 */
static int
procall(FILE *fp, long pos, struct exiftags *t)
{
	int r, rc, found;

	found = rc = 0;

	if (ctags) {
		switch (ctags) {
		case ET_CREATE:
			rc = copyallts(fp, pos, t, EXIF_T_DATETIME, "created");
			break;
		case ET_GEN:
			rc = copyallts(fp, pos, t, EXIF_T_DATETIMEORIG,
			    "generated");
			break;
		case ET_DIGI:
			rc = copyallts(fp, pos, t, EXIF_T_DATETIMEDIGI,
			    "digitized");
			break;
		default:
			fprintf(stderr, "%s: source timestamp not available\n",
			    fname);
			rc = 1;
		}
		return (rc);
	}

	/*
	 * If ttags = 0, process them all or an error if there are none.
	 */

	if (ttags & ET_CREATE || !ttags) {
		r = procts(fp, pos, t, EXIF_T_DATETIME, "created");
		if (r == 0 || r == 1) found++;
		if (r > 0) rc = 1;
	}

	if (ttags & ET_GEN || !ttags) {
		r = procts(fp, pos, t, EXIF_T_DATETIMEORIG, "generated");
		if (r == 0 || r == 1) found++;
		if (r > 0) rc = 1;
	}

	if (ttags & ET_DIGI || !ttags) {
		r = procts(fp, pos, t, EXIF_T_DATETIMEDIGI, "digitized");
		if (r == 0 || r == 1) found++;
		if (r > 0) rc = 1;
	}

	/* No timestamp tags. */

	if (!ttags && !found) {
		fprintf(stderr, "%s: no %s available\n", fname,
		    zone ? "UTC offsets" : "timestamps");
		return (1);
	}

	return (rc);
}


/*
 * Scan the file for Exif data and parse it.
 */
static int
doit(FILE *fp, int n, u_int16_t *tpref)
{
	int r, gotapp1, first, rc;
	unsigned int len;
	unsigned char *exifbuf;
	struct exiftags *t;
	long pos;

	gotapp1 = FALSE;
	first = 0;
	rc = nwrote = 0;

	while ((r = exifread(fp, !(first++), &exifbuf, &len, &pos)) > 0) {
		if (r != EXIF_STAT_TIFF && r != EXIF_STAT_DUP)
			continue;

		t = exifscan(exifbuf, len, FALSE);

		if (r == EXIF_STAT_DUP) {
			if (t)
				dupts(fp, pos, t);
		} else if (t && t->props) {
			gotapp1 = TRUE;
			if (lflag)
				rc = listts(fp, t, &lorder[n], tpref);
			else
				rc = procall(fp, pos, t);
		}
		exiffree(t);
		free(exifbuf);
	}

	if (!gotapp1) {
		fprintf(stderr, "%s: couldn't find Exif data\n", fname);
		if (lflag)
			listmtime(fp, &lorder[n]);
		return (1);
	}

	if (r == EXIF_STAT_ERR)
		return (1);

	return (rc);
}


/*
 * Fill in array of timestamps in order of preference.
 */
void
settpref(u_int16_t *tpref, u_int16_t tag)
{
	int i;

	/* Recursively fill in the remaining timestamps. */

	if (tag == EXIF_T_UNKNOWN) {
		settpref(tpref, EXIF_T_DATETIME);
		settpref(tpref, EXIF_T_DATETIMEORIG);
		settpref(tpref, EXIF_T_DATETIMEDIGI);
		return;
	}

	for (i = 0; i < 3; i++) {
		if (tpref[i] == tag)
			break;
		if (tpref[i] == EXIF_T_UNKNOWN) {
			tpref[i] = tag;
			break;
		}
	}
}


int
main(int argc, char **argv)
{
	register int ch;
	int eval, fnum, i, wantall;
	char *rmode, *wmode;
	FILE *fp;
	u_int16_t tpref[3];

	progname = argv[0];
	debug = FALSE;
	ttags = ctags = wantall = eval = 0;
	lflag = qflag = Tflag = wflag = FALSE;
	iflag = TRUE;
	v = NULL;
	zone = NULL;
	tpref[0] = tpref[1] = tpref[2] = EXIF_T_UNKNOWN;
#ifdef WIN32
	rmode = "rb";
	wmode = "r+b";
#else
	rmode = "r";
	wmode = "r+";
#endif

	while ((ch = getopt(argc, argv, "filqs:Tt:c:v:wz:")) != -1)
		switch (ch) {
		case 'f':
			iflag = FALSE;
			break;
		case 'i':
			iflag = TRUE;
			break;
		case 'l':
			lflag = TRUE;
			break;
		case 'q':
			qflag = TRUE;
			break;
		case 's':
			delim = optarg;
			break;
		case 'c':
			if (strlen(optarg) != 1) {
				exifwarn("can only copy from one timestamp");
				usage();
			}
			switch (*optarg) {
			case 'c':
				ctags = ET_CREATE;
				break;
			case 'd':
				ctags = ET_DIGI;
				break;
			case 'g':
				ctags = ET_GEN;
				break;
			default:
				exifwarn("invalid timestamp for copy");
				usage();
			}
			break;
		case 't':
			while (*optarg) {
				switch (*optarg) {
				case 'c':
					settpref(tpref, EXIF_T_DATETIME);
					ttags |= ET_CREATE;
					break;
				case 'd':
					settpref(tpref, EXIF_T_DATETIMEDIGI);
					ttags |= ET_DIGI;
					break;
				case 'g':
					settpref(tpref, EXIF_T_DATETIMEORIG);
					ttags |= ET_GEN;
					break;
				case 'a':
					wantall = 1;
					break;
				default:
					exifwarn("invalid timestamp");
					usage();
				}
				optarg++;
			}
			if (wantall) ttags = 0;
			break;
		case 'v':
			v = vary_append(v, optarg);
			break;
		case 'w':
			wflag = TRUE;
			break;
		case 'T':
			Tflag = TRUE;
			break;
		case 'z':
			zone = optarg;
			if (strlen(zone) != 6 ||
			    (zone[0] != '+' && zone[0] != '-') ||
			    !isdigit((unsigned char)zone[1]) ||
			    !isdigit((unsigned char)zone[2]) ||
			    zone[3] != ':' || zone[4] < '0' ||
			    zone[4] > '5' ||
			    !isdigit((unsigned char)zone[5]) ||
			    atoi(zone + 1) > 23) {
				exifwarn("invalid UTC offset");
				usage();
			}
			Tflag = TRUE;
			break;
		case '?':
		default:
			usage();
		}
	argc -= optind;
	argv += optind;

	if (!*argv)
		usage();

	if (v && ctags) {
		exifwarn("timestamp vary and copy are mutally exclusive");
		usage();
	}

	if (zone && (v || ctags)) {
		exifwarn("UTC offset and timestamp vary or copy are mutually "
		    "exclusive");
		usage();
	}

	if (ctags & ttags) {
		exifwarn("can't copy timestamp to itself");
		usage();
	}

	if (ctags && !ttags) {
		exifwarn("need destination timestamp(s) to copy");
		usage();
	}

	/* Finish up timestamp preferences. */

	settpref(tpref, EXIF_T_UNKNOWN);

	/* Don't be quiet if we're not writing. */

	if (qflag && !wflag)
		qflag = FALSE;

	/* Prepare an array for sorting. */

	if (lflag) {
		wflag = 0;
		lorder = (struct linfo *)calloc(argc, sizeof(struct linfo));
		if (!lorder)
			exifdie((const char *)strerror(errno));
	}

	/* Run through the files... */

	for (fnum = 0; *argv; ++argv) {

		fname = *argv;

		/* Only open for read+write if we need to. */

		if ((fp = fopen(*argv, wflag ? wmode : rmode)) == NULL) {
			exifwarn2(strerror(errno), *argv);
			eval = 1;
			continue;
		}

		/* Print filenames if more than one. */

		if (argc > 1 && !lflag && !qflag)
			printf("%s%s:\n", fnum == 0 ? "" : "\n", *argv);

		if (lflag)
			lorder[fnum].fn = fname;

		if (doit(fp, fnum, tpref))
			eval = 1;
		fclose(fp);
		fnum++;
	}

	/*
	 * We'd like to use mergesort() here (instead of qsort()) because
	 * qsort() isn't stable w/members that compare equal and we exepect
	 * the list of files to frequently already be in order.  However,
	 * FreeBSD seems to be the only platform with mergesort(), and I'm
	 * not inclined to include the function...
	 */
	if (lflag) {
		qsort(lorder, fnum, sizeof(struct linfo), lcomp);
		for (i = 0; i < fnum; i++)
			printf("%s\n", lorder[i].fn);
		free(lorder);	/* XXX Over in usage()? */
	}

	vary_destroy(v);
	return (eval);
}
