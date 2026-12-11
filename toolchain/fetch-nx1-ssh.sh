#!/bin/sh
# Fetch the published source whose detached signature was checked for this version.
set -eu
version=2026.95
sha=931b8ed5e8f5493951af656bf0e52164e7cc49a073f8942fabb580472680ad36
out=$1
mkdir -p "$out"
archive=$(mktemp "$out/.dropbear.XXXXXX")
trap 'rm -f "$archive"' 0
curl -fsSL "https://matt.ucc.asn.au/dropbear/releases/dropbear-$version.tar.bz2" -o "$archive"
printf '%s  %s\n' "$sha" "$archive" | sha256sum -c
tar -xjf "$archive" -C "$out"
