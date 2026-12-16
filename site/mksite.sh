#!/bin/sh
#
# Fill site/ with everything the web page serves: the release tarball,
# README, CHANGES, HTML man pages, and index.html (from index.html.in).
# Run by "make site", after "make dist" has built the tarball.

cd "$(dirname "$0")/.." || exit 1

dist=$(sed 1q README)
tarball=$dist.tar.gz

[ -f $tarball ] || { echo "mksite.sh: no $tarball; run make dist" >&2; exit 1; }

cp $tarball README CHANGES site/ || exit 1

for m in exiftags exifcom exiftime; do
	mandoc -T html -O style=man.css $m.1 >site/$m.1.html || exit 1
done

sum=$( (sha256sum $tarball || shasum -a 256 $tarball) 2>/dev/null |
    sed 's/ .*//')
[ -n "$sum" ] || { echo "mksite.sh: can't checksum $tarball" >&2; exit 1; }

sed -e "s/@VERSION@/${dist#exiftags-}/g" -e "s/@SHA256@/$sum/g" \
    -e "s/@DATE@/$(date +%Y-%m-%d)/g" site/index.html.in >site/index.html ||
    exit 1

echo "site/ is ready to upload"
