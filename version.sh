#!/bin/sh

VERSION=1.6.0
if test -e .git; then
    if hash git 2>/dev/null; then
        VERSION=$(git describe --tag --exact-match 2>/dev/null | sed -e 's/^v//')
        if [ "x$VERSION" = "x" ]; then
            # nightly format: <base>.<date>.<hash> — date before hash so
            # dpkg/rpm sort nightlies chronologically instead of by hash
            BASE=$(git describe --always --tags --dirty | \
                sed -e 's/^v//' -e 's/-[0-9]*-g/-g/' | tr -d '\n' | tr '-' '.')
            if [ "$BASE" = "${BASE%.*}" ]; then
                VERSION="$BASE.$(date +%Y%m%d)" # no tags at all, just a hash
            else
                VERSION="${BASE%.*}.$(date +%Y%m%d).${BASE##*.}"
            fi
        fi
    fi
fi

echo -n "${VERSION}"
exit 0
