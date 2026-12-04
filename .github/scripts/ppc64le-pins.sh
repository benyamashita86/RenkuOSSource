#!/bin/bash
# SPDX-License-Identifier: MIT
# Usage: ppc64le-pins.sh <download-dir> > build/jam/repositories/HaikuPorts/ppc64le
# Prints the ppc64le HaikuPorts repository definition for the packages in
# <download-dir>, which holds the packages/ of the RenkuOSPorts ppc64le-packages
# release. The release keeps only the newest revision of each package, so the
# nightly writes this file from it before building, with --no-downloads. The
# copy in the tree is a snapshot of the release.
#
# The URL is where the repository is served. jam does not download from it with
# --no-downloads.
set -e
dir=$1
[ -d "$dir" ] || { echo "usage: $0 <download-dir>" >&2; exit 1; }
url=${PPC64LE_REPO_URL:-https://renkuos.freemyip.com/repo/renkuosports/ppc64le}

# Package files are <name>-<version>-<revision>-<arch>.hpkg.
list() {
	(cd "$dir" && ls -- *-"$1".hpkg 2> /dev/null) | sed "s/-$1\.hpkg\$//" | LC_ALL=C sort
}
any=$(list any) ppc64le=$(list ppc64le)
[ -n "$ppc64le" ] || { echo "no ppc64le packages in $dir" >&2; exit 1; }

echo "RemotePackageRepository HaikuPorts"
echo "	: ppc64le"
echo "	: $url"
echo "	:"
echo "	# architecture \"any\" packages"
[ -z "$any" ] || echo "$any" | sed 's/^/	/'
echo "	:"
echo "	# repository architecture packages"
echo "	# primary architecture (ppc64le)"
echo "$ppc64le" | sed 's/^/	/'
echo "	:"
# A source package is listed by the name of its port, and jam takes its version
# from that port's entry above.
echo "	# source packages"
list source | sed 's/_source-.*$//' | sed 's/^/	/'
echo "	:"
echo "	# debuginfo packages"
echo "	;"
