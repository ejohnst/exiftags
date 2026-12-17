# $Id: Makefile,v 1.22 2005/01/05 00:30:32 ejohnst Exp $

#
# Add any new maker note modules here.
#
MKRS=makers.o canon.o olympus.o fuji.o nikon.o casio.o minolta.o \
	sanyo.o asahi.o leica.o panasonic.o sigma.o

#
# Or, if you don't want maker note modules...
#
NOMKRS=makers_stub.o

#
# A few parameters...  CFLAGS, CPPFLAGS, and LDFLAGS aren't set here, so
# they can come from the environment (as packaging tools expect).
#
CC=cc
DEBUG=
DESTDIR=

prefix=/usr/local
datadir=$(DESTDIR)$(prefix)
bindir=$(DESTDIR)$(prefix)/bin
mandir=$(datadir)/man

OBJS=exif.o tagdefs.o exifutil.o exifgps.o jpeg.o heif.o
HDRS=exif.h exifint.h jpeg.h heif.h makers.h


.SUFFIXES: .o .c
.c.o:
	$(CC) $(DEBUG) $(CFLAGS) $(CPPFLAGS) -o $@ -c $<


all: exiftags exifcom exiftime

exiftags: exiftags.o $(OBJS) $(MKRS) $(HDRS)
	$(CC) $(DEBUG) $(CFLAGS) $(LDFLAGS) -o $@ exiftags.o $(OBJS) \
	$(MKRS) -lm

exifcom: exifcom.o $(OBJS) $(NOMKRS) $(HDRS)
	$(CC) $(DEBUG) $(CFLAGS) $(LDFLAGS) -o $@ exifcom.o $(OBJS) \
	$(NOMKRS) -lm

exiftime: exiftime.o timevary.o $(OBJS) $(NOMKRS) $(HDRS)
	$(CC) $(DEBUG) $(CFLAGS) $(LDFLAGS) -o $@ exiftime.o timevary.o \
	$(OBJS) $(NOMKRS) -lm

clean:
	@rm -f $(OBJS) $(MKRS) $(NOMKRS) exiftags.o exifcom.o exiftime.o \
	timevary.o exiftags exifcom exiftime
	@rm -f exiftags-*.tar.gz site/*.tar.gz site/*.html site/README \
	site/CHANGES

test: all
	sh test.sh

#
# Release tarball of the last commit, named by the first line of README.
#
dist:
	@d=`sed 1q README`; v=$${d#exiftags-}; \
	grep -q "^Version: $$v$$" exiftags.spec && \
	grep -q "version = \"$$v\";" exiftags.c && \
	grep -q "version = \"$$v\";" exifcom.c && \
	grep -q "version = \"$$v\";" exiftime.c || \
	    { echo "version $$v isn't set everywhere" >&2; exit 1; }; \
	git diff --quiet HEAD || \
	    echo "warning: uncommitted changes aren't in the tarball" >&2; \
	git archive --format=tar.gz --prefix=$$d/ -o $$d.tar.gz HEAD && \
	echo $$d.tar.gz

#
# Everything the web page serves, in site/ (see site/mksite.sh).
#
site: dist
	sh site/mksite.sh

.PHONY: test dist site

install: all
	mkdir -p $(bindir) $(mandir)/man1
	cp exiftags exifcom exiftime $(bindir)
	chmod 0755 $(bindir)/exiftags $(bindir)/exifcom $(bindir)/exiftime
	cp exiftags.1 exifcom.1 exiftime.1 $(mandir)/man1
	chmod 0644 $(mandir)/man1/exiftags.1 $(mandir)/man1/exifcom.1 \
	$(mandir)/man1/exiftime.1
