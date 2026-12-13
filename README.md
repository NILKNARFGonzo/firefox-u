# Firefox U

Firefox U is an experimental Mozilla Gecko port targeting the Wii U. The
repository currently tracks a specific Mozilla Firefox upstream revision and
contains a buildable WUT shell plus an HTTPS text diagnostic. It does **not**
yet contain or build Gecko; the diagnostic is retained as a bring-up tool, not
as a substitute for Firefox.

The current upstream reference and platform feasibility assessment are in
[`firefox-upstream.json`](firefox-upstream.json) and
[`docs/gecko-porting.md`](docs/gecko-porting.md).

## Current diagnostic build

- Builds a Wii U RPX with devkitPro's PowerPC toolchain and WUT.
- Requests an HTTPS page through the Wii U system's `nlibcurl` module, with
  certificate and hostname verification enabled and redirects restricted to
  HTTPS.
- Extracts a bounded title/text view into WUT's on-screen log console.
- Builds a host-side HTTPS diagnostic and runs URL/HTML parsing and HTTPS-only
  policy tests.

The Wii U diagnostic accepts a URL through the system software keyboard and
supports back, reload, and GitHub home controls. It is not a usable modern
browser: there is no Gecko layout engine, CSS, JavaScript, images, cookies, or
browser storage. GitHub's full interface therefore will not work. The RPX has
only been cross-built; TLS negotiation, software-keyboard behavior, and
controller input still need verification on a Wii U. Keep this diagnostic
until a Gecko-based app shell and renderer can replace it.

## Build and test on a development host

The host build requires CMake, a C++17 compiler, and libcurl development files.

```sh
cmake -S . -B build-host
cmake --build build-host
ctest --test-dir build-host --output-on-failure
./build-host/firefox-u-host https://github.com
```

## Build for Wii U

Install devkitPro's `wiiu-dev` package, then set the SDK paths and build:

```sh
export DEVKITPRO=/opt/devkitpro
export DEVKITPPC="$DEVKITPRO/devkitPPC"
make
```

The RPX uses WUT for the application loop and console. HTTPS is provided by
the system `nlibcurl.rpl`, loaded at runtime; it is not bundled. The target
does not fall back to plaintext if that module or a verified TLS connection is
unavailable.

## Gecko engine cross-build probe

The pinned Firefox source is not checked out by default. To test the
experimental SpiderMonkey interpreter-only cross-build, provide a Mozilla
source checkout exactly at the revision in `firefox-upstream.json`:

```sh
make gecko-js-wiiu GECKO_SRC=/path/to/pinned/firefox-source
```

The probe disables JIT because this Firefox revision contains no PowerPC JIT
backend. It does not imply that SpiderMonkey supports Cafe OS, or that a
successful JS-engine build would provide Gecko, HTML/CSS rendering or a
complete browser. See [Gecko port feasibility](docs/gecko-porting.md).
The current upstream configure step rejects the bare-metal PowerPC target
before compilation; the build target is an explicit porting probe, not a
working Gecko build.

## Gecko port milestones

1. **Platform bring-up (current):** retain the WUT RPX and verified HTTPS
   diagnostic while tracking the pinned Mozilla source revision.
2. **Build a Gecko component for Cafe OS:** add and validate the cross-build
   target and required PowerPC32 big-endian toolchain support. Start with a
   separately testable JavaScript-engine/interpreter target before attempting
   the full browser.
3. **Port Gecko's platform services:** implement the event loop, widget/input
   and GX2 display integration, threading, memory, filesystem and process
   services needed by Gecko. The diagnostic shell is not the final app shell.
4. **Use Gecko's web stack:** integrate DOM, HTML parsing, CSS/layout,
   JavaScript, navigation and Mozilla NSS/Necko. Do not treat `nlibcurl` as the
   browser's final network/TLS stack.
5. **Compatibility:** validate modern TLS, current trust roots, rendering,
   forms, JavaScript and GitHub navigation/sign-in on hardware. Replace the
   text diagnostic only after this path builds and its core tests pass.

See the [port feasibility and integration notes](docs/gecko-porting.md) before
adding Gecko build flags: an unverified `mozconfig` would imply a target that
does not exist yet.

## References

- [WUT Wii U toolchain](https://github.com/devkitPro/wut)
- [Wii U examples using devkitPPC and WUT](https://github.com/devkitPro/wiiu-examples)
- [WUT NSSL documentation](https://wut.devkitpro.org/nssl_8h.html) (the SDK
  documentation recommends `nlibcurl` for HTTPS)
