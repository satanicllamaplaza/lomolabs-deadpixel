---
project: deadpixel
lesson: 10
title: Build, Packaging, and Release
topics: [cmake, packaging, github_actions, releases, cpack, licensing]
status: unread
updated: 2027-01-01
---

# Lesson 10: Build, Packaging, and Release

## Goal

Understand how DeadPixel is configured and built with CMake, how the logo gets
embedded, how `.deb` packages and release tarballs are produced locally and in
CI, and what the release workflow publishes on a version tag.

## Big picture

DeadPixel is a C++17 CMake project built around OpenCV and ncursesw. The
repository includes:

- `CMakeLists.txt` — target definition, dependency discovery, version macro,
  logo embedding, install rules, CPack `.deb` metadata.
- `.github/workflows/build.yml` — build and smoke-test on pushes/pull requests.
- `.github/workflows/release.yml` — triggered by `v*` tags; builds a Linux
  x86_64 tarball and Ubuntu 22.04/24.04 `.deb` packages, checksums them, and
  creates a GitHub Release.
- `LICENSE` — GPL-3.0-or-later.

The release is intentionally modest: binaries target Linux x86_64 and specific
Ubuntu releases because they depend on system OpenCV/ncurses libraries. Users on
other systems should build from source.

## Key terms

- **CMake target** — the `deadpixel` executable assembled from `src/*.cpp`.
- **Configure-time generation** — `CMakeLists.txt` runs at configure time to
  turn the PNG logo into a generated C++ header.
- **CPack** — CMake's packaging tool; here configured to generate a Debian
  `.deb` package with dependencies resolved by `SHLIBDEPS`.
- **CI workflow** — GitHub Actions job run on push/PR to verify configure,
  build, and CLI smoke tests.
- **Release workflow** — tag-triggered GitHub Actions workflow that builds,
  verifies version, packages, checksums, and publishes artifacts.
- **Version macro** — `DEADPIXEL_VERSION` compiled from the CMake project
  version.

## Diagram

```text
source tree
  ├── CMakeLists.txt
  ├── assets/deadpixel_logo.png ──configure-time read──► build/logo_image.hpp
  └── src/*.cpp ──► target deadpixel
                         │
        ┌────────────────┴─────────────────┐
        ▼                                  ▼
   local build/install            GitHub Actions
   • cmake -S . -B build          • build.yml: configure/build/smoke
   • cmake --build build          • release.yml on tag v*:
   • cpack ... DEB                   ├── tarball (ubuntu-22.04)
                                     ├── .deb matrix (22.04, 24.04)
                                     ├── version check vs tag
                                     └── publish job: SHA256SUMS + release
```

## How it works in this project

### CMake configuration

[`CMakeLists.txt`](../CMakeLists.txt) sets:

- `cmake_minimum_required(VERSION 3.16)`
- `project(deadpixel VERSION 1.0.1 LANGUAGES CXX)`
- C++17 standard, extensions off
- `find_package(OpenCV REQUIRED COMPONENTS core imgcodecs imgproc)`
- `set(CURSES_NEED_WIDE TRUE)` and `find_package(Curses REQUIRED)`

The target `deadpixel` compiles the modules in `src/` with include paths for
`src`, the build directory (for generated headers), OpenCV, and curses. It links
OpenCV and curses libraries, defines `DEADPIXEL_VERSION="${PROJECT_VERSION}"`,
and enables `-Wall -Wextra -Wpedantic`.

### Logo embedding at configure time

The splash logo is not loaded from disk at runtime. CMake:

1. Reads `assets/deadpixel_logo.png` as hex (`file(READ ... HEX)`).
2. Converts each pair of hex digits into `0xNN,` byte initializers.
3. Writes `build/logo_image.hpp` with `logo_image::png[]` and `png_size`.
4. Registers the PNG as a configure dependency (`CMAKE_CONFIGURE_DEPENDS`) so
   changing the logo re-runs configure.

`ui.cpp` constructs a byte vector from that generated array for the Kitty splash
and preview code. This keeps installed binaries self-contained.

### Install and CPack packaging

`install(TARGETS deadpixel RUNTIME DESTINATION bin)` installs `/usr/bin/deadpixel`
under a given prefix. Documentation files (`README.md`, `LICENSE`,
`AI_DISCLAIMER.md`) install to `share/doc/deadpixel`.

CPack is configured for `DEB`:

- package name `deadpixel`, vendor `LomoLabs`, contact and homepage metadata;
- section `graphics`, priority `optional`;
- `CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON` to compute library dependencies;
- recommends a Kitty-compatible terminal (`kitty | ghostty | wezterm`);
- license resource points at `LICENSE`;
- `DEB-DEFAULT` filename convention.

Locally, `cpack --config build/CPackConfig.cmake -G DEB -B build/pkg` produces a
`.deb` for the current system.

### CI build workflow

[`.github/workflows/build.yml`](../.github/workflows/build.yml) runs on pushes
and pull requests on `ubuntu-latest`:

1. Checkout.
2. Install `cmake`, `g++`, `libopencv-dev`, `libncurses-dev`.
3. Configure Release and build with `--parallel`.
4. Smoke-test the binary with `--version`, `--help`, `--list-filters`, and
   `--list-themes` (redirecting help/list output to `/dev/null`).

This checks that the project configures, compiles cleanly, and responds to basic
CLI flags even without a Kitty terminal.

### Release workflow on tags

[`.github/workflows/release.yml`](../.github/workflows/release.yml) triggers on
tags matching `v*` and requests `contents: write` permission.

**Tarball job (ubuntu-22.04):**

1. Install dependencies, configure Release, build.
2. Verify `--version` output matches the tag (`v1.0.1` → `1.0.1`) and `--help`
   succeeds.
3. Create `deadpixel-linux-x86_64-v<version>/` containing the binary,
   `README.md`, `LICENSE`, and `AI_DISCLAIMER.md`.
4. Tar/gzip it and upload as an artifact.

**Deb matrix job (ubuntu-22.04 and ubuntu-24.04):**

1. Same setup/build/version check (without the help test).
2. Build `.deb` via CPack.
3. Find the produced `.deb`, copy it to `dist/` with a tag-specific filename
   (`deadpixel_<version>_amd64_<ubuntu-tag>.deb`), and upload per-runner
   artifacts.

**Publish job:**

1. Download and merge all artifacts into `dist/`.
2. Generate `SHA256SUMS` for all tarballs and `.deb` files.
3. Use `gh release create "$GITHUB_REF_NAME" ... --generate-notes` to create the
   GitHub Release with the artifacts and checksums attached.

### Versioning and license

The version appears in three linked places: CMake `project(... VERSION 1.0.1)`,
the compiled `DEADPIXEL_VERSION` string, and the git tag used for release
(`v1.0.1`). The release workflow tests that binary version equals the tag value,
catching mismatches before publishing.

The project is licensed GPL-3.0-or-later (see [`../LICENSE`](../LICENSE)); it
links against OpenCV (Apache-2.0) and ncurses (MIT-style). Users get a copy of
the license in source and in the tarball/install docs.

## Why we chose it / tradeoffs

- **CMake + system OpenCV/ncurses:** straightforward Linux development and
  packaging, but binaries depend on shared libraries from the build system.
- **Tag-driven releases:** pushing a version tag is the single trigger; the
  version check prevents accidental mismatch between tag and compiled binary.
- **Separate CI build and release workflows:** normal pushes get quick build
  verification; release work only runs for tags.
- **Artifacts attached to GitHub Releases:** keeps large binaries out of git
  history while making them easy to download.
- **Checksums:** lets users verify downloaded binaries even on a small release.
- **Modest platform support:** building `.deb` packages natively on Ubuntu
  22.04 and 24.04 avoids cross-distro library mismatches. The tarball still
  relies on system OpenCV/ncurses; source builds remain the portable path.
- **GPL-3.0-or-later:** ensures published improvements stay open; compatible
  with the linked libraries in this project.

## Common gotchas

- Prebuilt binaries are not universal: OpenCV/ncurses ABI and Ubuntu release
  matter. If a tarball fails to load, install matching system libraries or build
  from source.
- The release tag must match the CMake project version; the workflow checks
  `deadpixel --version` against the tag without the leading `v`.
- `AI_DISCLAIMER.md` is included in the tarball and docs install and is
  owner-maintained — do not edit it in build scripts.
- The logo is embedded at configure time; changing `assets/deadpixel_logo.png`
  requires re-running CMake configure before rebuilding to regenerate
  `logo_image.hpp`.
- `.deb` dependencies are computed on each Ubuntu runner; a `.deb` built on one
  release is named for and intended to run on that release.
- Release `.deb` filenames in `dist/` are renamed for release clarity; local
  CPack output uses its default name.
- The workflow uses `--generate-notes`, so release notes are generated from git
  history rather than a hand-written changelog file.

## Check yourself

- What does CMake do with `assets/deadpixel_logo.png` at configure time, and why
  does `CMAKE_CONFIGURE_DEPENDS` matter?
- Why are binaries attached to GitHub Releases instead of committed to git?
- How does the release workflow verify that the tag and binary version agree?
- Why are `.deb` packages built on Ubuntu 22.04 and 24.04 separately?
- What does `build.yml` test, and what does it not test?
- Which files are included in the release tarball?

## Optional hands-on

Run the local build and install steps from `README.md`, then build a `.deb` with
`cpack --config build/CPackConfig.cmake -G DEB -B build/pkg` and inspect its
contents with `dpkg-deb -c`. Run `./build/deadpixel --version` and compare it to
the CMake project version. If you have GitHub access, inspect the Actions run
for a release tag and compare the generated files with the workflow steps.
