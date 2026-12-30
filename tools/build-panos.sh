#!/bin/sh
# Build panlink for Panos, build/panos/panlink.rif: PCC compiles it, and panlink itself links it.
#
# The cross-compiler is the release of PCC for Panos below, which goes to build/panos-pcc, or the one that
# PANOS_PCC_DIRPATH names. The library matters for the speed: 0.9.2 is the first with a quick calloc and memcpy.
set -eu
version=0.9.2
cd "$(dirname "$0")/.."
root_dirpath=$PWD
make build/panlink
if [ -z "${PANOS_PCC_DIRPATH:-}" ]; then
    PANOS_PCC_DIRPATH=$root_dirpath/build/panos-pcc
    if [ "$("$PANOS_PCC_DIRPATH/bin/panos-pcc" --version 2>/dev/null)" != "panos-pcc $version" ]; then
        case $(uname -s) in Darwin) platform=macos-universal ;; *) platform=linux-$(uname -m) ;; esac
        archive_filename=panos-pcc-$version-cross-$platform.tar.gz
        url=https://github.com/rob-smallshire/panos-pcc-ns32k/releases/download/v$version
        rm -rf build/panos-pcc build/download
        mkdir -p build/panos-pcc build/download
        curl -sSfL --retry 3 -o build/download/$archive_filename $url/$archive_filename
        curl -sSfL --retry 3 -o build/download/SHA256SUMS $url/SHA256SUMS
        (cd build/download && grep " $archive_filename\$" SHA256SUMS | shasum -a 256 -c -)
        tar xzf build/download/$archive_filename -C build/panos-pcc --strip-components 1
    fi
fi
uv run --quiet --locked python tools/acorn-libraries.py build/acorn

rm -rf build/panos
mkdir -p build/panos
cd build/panos
# Every file with a compiler of its own, at the same time
pids=
for c_filepath in ../../core/plaof.c ../../core/pllink.c ../../core/plrif.c ../../core/plmap.c ../../core/plrun.c ../../panos/*.c; do
    "$PANOS_PCC_DIRPATH/bin/panos-pcc" --keep-registers "$c_filepath" & pids="$pids $!"
done
for pid in $pids; do wait "$pid"; done
cp "$PANOS_PCC_DIRPATH/lib/pcc.lib" .
# The order that `panlink pl* pcc,c,pas` has on Panos, so that it makes the same program there
../panlink -o panlink.rif -m panlink.map C_INIT.aof pl*.aof -l pcc.lib -l ../acorn/C.lib -l ../acorn/Pas.lib -l ../acorn/Panos.lib
ls -l panlink.rif
