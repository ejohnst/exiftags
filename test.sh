#!/bin/sh
#
# Regression test for exiftags, exifcom, and exiftime.
#
# Runs the tools over every JPEG, HEIF, and TIFF-based file in samples/ and
# compares what they print, and how they exit, with the .out file recorded
# beside each sample.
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

TZ=UTC; export TZ	# exiftime -v adjusts by way of mktime().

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

# check sample: returns 0 if the sample's output is as expected.
check() {
	out=${1%.*}.out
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

	if [ -n "$died" ]; then
		echo "FAIL $1: died or ran too long:$died"
	elif [ -n "$update" ]; then
		cmp -s $tmp/actual "$out" && return 0
		cp $tmp/actual "$out"
		echo "recorded $out"
		return 0
	elif [ ! -f "$out" ]; then
		echo "FAIL $1: no expected output; record it with -u"
	elif cmp -s $tmp/actual "$out"; then
		return 0
	else
		echo "FAIL $1: output differs from $out"
		diff "$out" $tmp/actual | head -20
	fi
	return 1
}

n=0
failed=0
for f in samples/*/*.jpg samples/*/*.heic samples/*/*.tif samples/*/*.cr2 \
    samples/*/*.rw2; do
	[ -f "$f" ] || continue
	n=$((n + 1))
	check "$f" || failed=$((failed + 1))
done

echo "$n samples, $failed failed"
[ $failed -eq 0 ]
