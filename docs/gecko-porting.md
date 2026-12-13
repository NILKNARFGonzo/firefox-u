# Gecko port feasibility

## Upstream source

The reference source is [mozilla-firefox/firefox](https://github.com/mozilla-firefox/firefox),
on `main` at `4a6d5e67e2d8dc7efb009e2213ef8391d84ff784` when checked on
2026-12-13. `firefox-upstream.json` is the reproducible source pin. The local
Git remote `mozilla-upstream` and a depth-1, blob-filtered tracking ref point
to that source revision; the source tree is not checked out into the worktree.

This repository is not a GitHub fork, and the Mozilla source tree has not been
copied into it. GitHub's canonical fork name is `firefox`, while this existing
repository is `NILKNARFGonzo/firefox-u`. Creating a separate `firefox` fork
would not convert this project; renaming the existing repository or silently
redirecting its `origin` would risk breaking its identity and users. Preserve
the current repository and history, track Mozilla as upstream, and do not claim
a GitHub fork relationship.

Importing the upstream tree is technically possible, but it is not a safe
first port step: GitHub reports the upstream repository at roughly 5.86 GB,
and Mozilla's current Linux build guide specifies a supported 64-bit build
host, 4 GB minimum RAM, and at least 30 GB free disk. More importantly, adding
the source does not add a Cafe OS target or make the engine buildable on Wii U.
Do not bulk-copy the upstream tree into this repository until the target
integration can build a real Gecko component.

## Target compatibility

Mozilla's [supported hosts and targets](https://source.firefox.dev/docs/build/buildsystem/supported-configurations.html)
lists PowerPC only among community-maintained Tier-3 **Linux** targets.
The maintained target list does not include 32-bit big-endian PowerPC on
Nintendo Cafe OS. The available devkitPro toolchain builds PowerPC/Espresso
Cafe OS RPX files; that is a different OS and ABI from Linux PPC.

Consequently, a current Firefox build cannot be enabled by setting a
`--target` flag alone. A full port needs, at minimum:

- Gecko build-system and compiler support for the WUT PowerPC32 big-endian
  target, including the libraries and Rust crates used by the selected Gecko
  revision.
- The Gecko/NSPR operating-system services for threads, synchronization,
  timers, memory mapping, file I/O, dynamic loading and process behavior.
- A Gecko application shell and widget/input implementation using WUT; the
  current `WHBLogConsole` shell is only a smoke-test UI.
- A graphics/compositing path compatible with Wii U GX2 and its memory model.
- Mozilla NSS/Necko integration, current root certificates and hardware
  validation. The prototype's system `nlibcurl` request is not the final
  browser network or TLS architecture.
- An executable JavaScript engine configuration for this target. Treat JIT
  support as unavailable: the pinned SpiderMonkey tree has no PPC JIT backend.
  Its `--disable-jit` and portable-baseline-interpreter build options are the
  intended initial engine probe, but not proof that the engine's OS runtime
  supports Cafe OS.

The repository should keep its current HTTPS/text diagnostic as a platform
smoke test. The next meaningful Gecko milestone is a reproducible build and
test of one upstream engine component for Cafe OS, not a mock Gecko class or
an unverified `mozconfig`. Then add the platform services and replace the
diagnostic app shell only when the Gecko path can render and pass its own
tests.

The experimental first cross-build probe lives in
[`platform/wiiu/mozconfig`](../platform/wiiu/mozconfig) and
[`tools/build-gecko-js-wiiu.sh`](../tools/build-gecko-js-wiiu.sh). It checks
the exact pinned source revision, configures a standalone SpiderMonkey build
with JIT disabled and the portable baseline interpreter enabled, and then
attempts the target build using the bare-metal candidate triple
`powerpc-unknown-elf` (the devkitPPC compiler identifies as `powerpc-eabi`).
It is expected to expose unsupported Cafe OS assumptions; it is not an
end-to-end Firefox configuration.

The probe was run against the pinned source. Mozilla's current Autoconf target
canonicalizer rejects both `powerpc-eabi` and `powerpc-unknown-elf` as unknown
operating systems (`eabi`/`elf`), before SpiderMonkey compilation begins. A
successful Gecko port therefore needs a first-class Cafe OS target definition,
not just compiler selection or an alternate target string; the next blockers
will include Mozilla's POSIX/NSPR assumptions and the absence of a PPC JIT.

## Reproducible upstream tracking

In this checkout, `mozilla-upstream` is a local Git remote for fetching the
source in `firefox-upstream.json`. To update the pin, fetch that remote, record
the exact reviewed commit in the JSON file, and update any port patches against
that commit. The remote configuration itself is local Git metadata; the JSON
file is the tracked provenance record.
