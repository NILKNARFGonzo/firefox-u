#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
gecko_src="${GECKO_SRC:?Set GECKO_SRC to the pinned Mozilla Firefox source checkout.}"
devkitpro="${DEVKITPRO:-/opt/devkitpro}"
devkitppc="${DEVKITPPC:-${devkitpro}/devkitPPC}"
expected_revision="$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["commit"])' \
    "${repo_root}/firefox-upstream.json")"

if [[ ! -x "${gecko_src}/mach" ]]; then
    echo "GECKO_SRC must point to a Firefox source checkout containing ./mach." >&2
    exit 2
fi

actual_revision="$(git -C "${gecko_src}" rev-parse HEAD)"
if [[ "${actual_revision}" != "${expected_revision}" ]]; then
    echo "Gecko source revision mismatch: expected ${expected_revision}, got ${actual_revision}." >&2
    exit 2
fi

if [[ ! -x "${devkitppc}/bin/powerpc-eabi-g++" ]]; then
    echo "Wii U devkitPPC compiler not found under ${devkitppc}." >&2
    exit 2
fi
if [[ ! -f "${devkitpro}/wut/include/wut.h" ]]; then
    echo "WUT headers not found under ${devkitpro}/wut/include." >&2
    exit 2
fi

export DEVKITPRO="${devkitpro}"
export DEVKITPPC="${devkitppc}"
export PATH="${devkitppc}/bin:${PATH}"
export CC="${devkitppc}/bin/powerpc-eabi-gcc"
export CXX="${devkitppc}/bin/powerpc-eabi-g++"
export AR="${devkitppc}/bin/powerpc-eabi-ar"
export RANLIB="${devkitppc}/bin/powerpc-eabi-ranlib"
export STRIP="${devkitppc}/bin/powerpc-eabi-strip"
export CFLAGS="${CFLAGS:-} -DESPRESSO -mcpu=750 -meabi -mhard-float -I${devkitpro}/wut/include"
export CXXFLAGS="${CXXFLAGS:-} -DESPRESSO -mcpu=750 -meabi -mhard-float -I${devkitpro}/wut/include"
export MOZCONFIG="${repo_root}/platform/wiiu/mozconfig"

cd "${gecko_src}"
python3 ./mach configure
python3 ./mach build
