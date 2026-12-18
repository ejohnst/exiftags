#!/bin/sh
#
# Regression test for exiftags, exifcom, and exiftime.
#
# Runs the tools over every JPEG, HEIF, and TIFF-based file in samples/ and
# compares what they print, and how they exit, with the .out file recorded
# beside each sample.  Then tries their other options, and runs over several
# files, on scratch copies of a few samples; that's samples/tools.out.
# A tool that dies on a signal or uses more than 10 seconds of CPU fails the
# sample outright.
#
# usage: sh test.sh [-u]
#	-u	record the current output as the expected output
#
# To add a sample, put the image (.jpg, .heic, .tif, .cr2, or .rw2) in a
# samples/ subdirectory and run with -u.

cd "$(dirname "$0")" || exit 1

update=
[ "$1" = "-u" ] && update=1

[ -d samples ] || {
	echo "test.sh: no samples directory.  The samples aren't part of the" >&2
	echo "release tarball; get them with the source from" >&2
	echo "https://github.com/ejohnst/exiftags" >&2
	exit 1
}

for t in exiftags exifcom exiftime; do
	[ -x ./$t ] || { echo "test.sh: ./$t not built; run make" >&2; exit 1; }
done

# The write tests print the path of their scratch copy, so keep it fixed.
# (The tools go by content, so other formats can have this name too.)
tmp=test.tmp
rm -rf $tmp
mkdir $tmp || exit 1
trap 'rm -rf $tmp' 0
trap 'exit 1' 1 2 15

TZ=UTC; export TZ	# exiftime -v and -l go by way of mktime().

# run label command ...: print a command's output and exit status.
run() {
	printf '%s\n' "\$ $1"; shift
	(ulimit -t 10; exec "$@") >$tmp/stdout 2>$tmp/stderr </dev/null
	rc=$?
	cat $tmp/stdout
	[ -s $tmp/stderr ] && { echo "stderr:"; cat $tmp/stderr; }
	echo "exit: $rc"
	[ $rc -gt 128 ] && died="$died ${1#./}"
}

# verify name out: returns 0 if $tmp/actual is the expected output.
verify() {
	if [ -n "$died" ]; then
		echo "FAIL $1: died or ran too long:$died"
	elif [ -n "$update" ]; then
		cmp -s $tmp/actual "$2" && return 0
		cp $tmp/actual "$2"
		echo "recorded $2"
		return 0
	elif [ ! -f "$2" ]; then
		echo "FAIL $1: no expected output; record it with -u"
	elif cmp -s $tmp/actual "$2"; then
		return 0
	else
		echo "FAIL $1: output differs from $2"
		diff "$2" $tmp/actual | head -20
	fi
	return 1
}

# check sample: returns 0 if the sample's output is as expected.
check() {
	died=

	{
		run "exiftags -a -u" ./exiftags -a -u "$1"
		run "exifcom -v" ./exifcom -v "$1"
		run "exiftime" ./exiftime "$1"

		cp "$1" $tmp/copy.jpg
		run "exifcom -f -w 'A test comment' (on a copy)" \
		    ./exifcom -f -w "A test comment" $tmp/copy.jpg
		echo "copy: $(cksum <$tmp/copy.jpg)"

		cp "$1" $tmp/copy.jpg
		run "exiftime -f -v+1y -w (on a copy)" \
		    ./exiftime -f -v+1y -w $tmp/copy.jpg
		echo "copy: $(cksum <$tmp/copy.jpg)"
	} >$tmp/actual

	verify "$1" "${1%.*}.out"
}

# tools: returns 0 if the tools' options and runs over several files behave
# as expected.  east and west are the same picture, set to 12:00 at +09:00
# and 09:00 at -05:00; plain has no UTC offsets, zero has them in the short
# form Apple uses for UTC, and junk isn't an image.
tools() {
	died=
	c=samples/cameras
	east=$tmp/east.heic west=$tmp/west.heic plain=$tmp/plain.jpg
	zero=$tmp/zero.heic junk=$tmp/junk.jpg com=$tmp/comment.jpg

	cp $c/apple-iphone-15.heic $east
	cp $c/apple-iphone-15.heic $west
	cp $c/nikon-e990.jpg $plain
	cp $c/apple-iphone-15-pro-short-offset.heic $zero
	cp samples/comments/normal.jpg $com
	echo "not an image" >$junk

	# t tool args ...: run a tool, labeled with its command line.
	t() { run "$*" ./"$@"; }

	{
		t exiftime -T $c/apple-iphone-15.heic $zero $plain
		t exiftags -T -i $c/apple-iphone-15.heic

		# Setting times and UTC offsets.
		t exiftime -f -w -v12H -v0M -v0S $east
		t exiftime -f -w -z +09:00 $east
		t exiftime -q -f -w -v9H -v0M -v0S $west
		t exiftime -q -f -w -z -05:00 -tcg $west
		t exiftime -z +01:00 -tcg $west
		t exiftime -T $west
		t exiftime -f -w -z -08:00 $zero $plain $junk $west
		t exiftime -z +01:00 -tg $plain

		# Listing: by the time written, then by the moment taken.
		t exiftime -l $east $west $tmp/missing.jpg $plain $junk
		t exiftime -l -T $east $west $plain

		# Selecting and copying timestamps.
		t exiftime -f -w -v+1d -tg $plain
		t exiftime -tcd $plain
		t exiftime -cg -tcd $plain
		t exiftime -T -f -w -cg -tc $plain
		t exiftime $plain

		# Comments.  The Photoshop sample has other APP1 sections.
		t exifcom $com $junk $c/canon-eos-d60-photoshop.jpg
		run "exifcom -n -f -w 'Not written' $com" \
		    ./exifcom -n -f -w "Not written" $com
		t exifcom $com
		run "exifcom -f -w '' $com" ./exifcom -f -w "" $com
		t exifcom -v $com
		t exifcom -f -b $com
		t exifcom -v $com

		t exiftags -c $junk $plain
	} >$tmp/actual

	verify "tools" samples/tools.out
}

n=0
failed=0
for f in samples/*/*.jpg samples/*/*.heic samples/*/*.tif samples/*/*.cr2 \
    samples/*/*.rw2; do
	[ -f "$f" ] || continue
	n=$((n + 1))
	check "$f" || failed=$((failed + 1))
done

tools || failed=$((failed + 1))

echo "$n samples and the tool tests, $failed failed"
[ $failed -eq 0 ]
