# tlkpkg

Package tooling for UniSDK: export (pack) MCU cores, modules and the SDK
itself as `.tlkpkg` archives, publish them to the registry server
(`tl_unisdk_registry_server`), and install them into an SDK or an
application project.

A `.tlkpkg` is a plain zip file with a `.tlkpkg` extension. Everything is
driven through one CLI, `registry_client.py`.

## Folder layout

Each kind folder holds only what is specific to that kind. `common/` holds
only the code those kind files use - shared helpers and the data formats they
read and write. Code used only by the CLI (the registry server client,
install planning, version bumps) stays at the top level next to it.

```
scripts/tlkpkg/
  registry_client.py     the CLI: search / install-* / export-* / publish-* / version / tokens
  server_api.py          registry server access: token, catalog, download, publish (CLI only)
  resolver.py            install planning: which versions to install, dependencies first (CLI only)
  release.py             version bumps, release commits and tags (CLI only)
  mcu/                   mcu packages
    mcu_manifest.py        manifest.yaml schema (McuManifest)
    mcu_discovery.py       cores / SoC series / boards found under packages/
    mcu_export.py          pack packages/<CORE> into <CORE>.tlkpkg
    mcu_install.py         install a <CORE>.tlkpkg into an exported SDK (from a file, the registry or git)
    mcu_verify.py          check installed files against the packed hashes
  modules/               module packages (ported third-party libraries)
    module_manifest.py     manifest.yaml schema (ModuleManifest)
    module_export.py       pack modules/<dir> into <name>.tlkpkg
    module_install.py      install a <name>.tlkpkg into an application project (from a file, the registry or git)
    module_verify.py       check installed files and git dependencies
  sdk/                   sdk packages
    sdk_export.py          export this checkout as a clean sdk package (SdkManifest)
    sdk_install.py         extract an sdk .tlkpkg into a new directory - standard library only
  common/                used by the kind files (mcu/, modules/, sdk/)
    export.py              selection checks, stage + zip an archive
    install.py             download, extract, copy, compatibility checks, git catalog entries
    integrity.py           sha256 hashing and diffs
    manifest.py            manifest.yaml plumbing
    component.py           tlkpkg.yaml - a component's source manifest
    versioning.py          semver / npm-style ranges
    installed.py           what's installed (records + source checkout), for compatibility checks
    registry.py            installed packages: manifest.yaml in each package's own dir
    project_deps.py        a project's tlkpkg-dependencies.yaml
    dependency.py          git dependency cloning
  sdk_version.py         the SDK's own version (also used by the firmware build)
  list_installed.py, new_project.py, add_makefile.py, list_samples.py,
  kconfig_web.py, pinmux_web.py, toolchain_manager.py   VS Code extension backends
  check_project.py       (SRC only) whether the SRC can build a project created with an SDK
```

## Package layouts

### mcu

A package is scoped to one **core**, not one SoC series: if a core backs
more than one series (B92 backs both TLSR922X and TLSR952X), they ship
together in a single `<CORE>.tlkpkg`, each with their own boards.

The archive has the layout of `packages/<CORE>/` in the source checkout and
installs there as is (all but `manifest.yaml`):

```
<CORE>.tlkpkg
  manifest.yaml
  Kconfig.core
  drivers/
  soc/<SERIES>/       one per series: properties/ and registers/ as tlk_*.h generated from the
                      yaml, and the parsed kconfig/
    cpu/<CPU>/        the same of a CPU core's own yaml, if it has any
  boards/<BOARD>/     one per board of those series
  libraries/          libtelink-unisdk-<SERIES>-<CPU>[-zephyr].a per CPU core and toolchain
```

Cores, series and boards are discovered from each package's Kconfig files
(`mcu/mcu_discovery.py`): `packages/<CORE>/Kconfig.core`,
`soc/<SERIES>/Kconfig.soc` (which declares the `TLK_SOC_<variant>`s) and
`boards/<BOARD>/Kconfig.board` (whose `depends on TLK_SOC_*` line says
which SoCs it supports). `packages/Kconfig.mcu` globs the same
`*/Kconfig.core` files, so the Kconfig menus and the tooling can't disagree.

What an mcu package leaves out:

- **yaml the build converts to headers** - `properties/` and `registers/` of
  every level (see "Property and register YAML") ship the generated `tlk_*.h`
  *instead of* the yaml. The yaml's other use, the `${uart.count}` /
  `for i in range ...` macro expansion in `Kconfig.build`'s per-chip menus,
  is done at export time into `soc/<SERIES>/[cpu/<CPU>/]kconfig/`; cmake's SDK
  mode reads that instead. `pinmux/*.yaml` (SoC and
  board) is kept - the pinmux tool reads it on every build.
- **private `_*.c` sources** (e.g. `drivers/_tlk_rf.c`) and
  **`soc/<SERIES>/crypto/src/`** - compiled only in dev mode, into
  `libtelink-unisdk-<SERIES>[-zephyr].a`, so they ship only inside that
  library.
- **`ci_configs/`, `tlkpkg.yaml`, `.git`** - not SDK content.

`manifest.yaml`:

```yaml
kind: mcu
package:
  name: B92
  version: 0.1.0                 # from packages/B92/tlkpkg.yaml
  vendor: Telink
  description: B92 core (TLSR922X, TLSR952X)
  sdk: ^0.3.0                    # compatible SDK versions (npm-style range)
core: B92                        # installs to packages/B92/
integrity: {...}                 # sha256 per installed file, checked by mcu_verify.py
dependencies:                    # only when tlkpkg.yaml declares any
  some_module: "^1.0.0"
```

### module

The archive is `modules/<dir>/` itself (samples in it included) and installs
there as is (all but `manifest.yaml`):

```
<name>.tlkpkg
  manifest.yaml          name, version, SDK range, dependencies (from tlkpkg.yaml), integrity
  CMakeLists.txt, Kconfig, ...   the port; no tlkpkg.yaml, .git or git dependency checkouts (repo/)
  libraries/             lib<name>-<toolchain>.a per toolchain - only with a `library:` (below)
```

#### A module's prebuilt library

A module can ship some of its code as a prebuilt library instead of
sources - a `library:` in its `tlkpkg.yaml` (`modules/module_library.py`):

```yaml
library:
  config: prj/unisdk/lib.defconfig   # Kconfig fragment the library is built with (fixed)
  files:                             # .gitignore-style patterns, relative to the module
    - src/                           # a directory: everything under it
    - "!src/include/api.h"           # last match wins: kept in the package, not built
```

The files `files` matches are the library's: the sources among them
(`.c`, `.S`, `.cpp`, ...) are compiled into it, and the package leaves
all of them out. As in `.gitignore`, `src/` or `*.c` match at any depth,
while a pattern with a slash inside (`src/**/*.c`, `/src/`) is anchored
to the module. The module's CMake declares the library with
`telink_add_module_library(<name>)` (`cmake/modules/library.cmake`): from
source (a `tlkpkg.yaml`) it builds those sources, linked into the
application; installed (a `manifest.yaml`) it links the prebuilt
`libraries/lib<name>-<toolchain>.a`.

`export-module` builds the library once per toolchain - a
`toolchain_versions` key of `core/toolchains.yaml` that some SoC series'
`Kconfig.soc` names (`TLK_TOOLCHAIN` / `TLK_TOOLCHAIN_ZEPHYR`), e.g.
`andes-riscv32-v5f-gcc14.2`, configuring `samples/simple_demo` with
`config` for a SoC series built with it (`modules/module_build.py`, SRC
only). Libraries of different toolchains don't link together (ilp32 /
ilp32f), so each gets its own; the module code must not depend on the
core or SoC. `--toolchain andes|zephyr` narrows the build to the
toolchains of that type.

### sdk

Like mcu and module packages, the archive is the SDK as it installs, plus
`manifest.yaml` (install copies everything else into `--target-root`):

```
<name>.tlkpkg
  manifest.yaml          name, version, integrity
  version.yaml           type: SDK
  CMakeLists.txt, Kconfig.build, cmake/, core/, scripts/, ...
```

Archives packed before versioning have no `package.sdk` ("compatibility
unknown") and no `dependencies:`; a legacy module archive's
`module.upstream: {url, revision}` is still read as its single git
dependency.

## Versioning

Versions are strict semver, ranges npm-style (`versioning.py`, on top of
`semantic_version`'s `NpmSpec` - listed in the SDK's `requirements.txt`):

- `MAJOR.MINOR.PATCH[-prerelease][+build]`; ordering is semver
  precedence, and **build metadata is ignored** for ordering and range
  matching (an SDK dev checkout at `0.3.0+5.gabc1234` counts as `0.3.0`).
- Ranges: `^`, `~`, `>=`/`<`..., x-ranges, hyphen ranges, `||`. **`^0.x`
  is strict, like npm**: `^0.3.0` means `>=0.3.0 <0.4.0`.
- A prerelease only satisfies a range naming a prerelease of the same
  `MAJOR.MINOR.PATCH` (`0.4.0-rc.1` does not satisfy `>=0.3.0`).
- A package with no SDK range, or an SDK whose version is unknown, is
  **"compatibility unknown"**: installable with a warning, never treated
  as compatible.

### `tlkpkg.yaml` - a component's source manifest

Every packaged component commits one next to its sources - the
`package.json` equivalent: `packages/<CORE>/tlkpkg.yaml` for an mcu
package, `modules/<module>/tlkpkg.yaml` for a module (see
`component.py`). The exporters copy its fields into the archive's
`manifest.yaml`; exporting a component without one is an error.

```yaml
name: tinyusb                    # registry package name
version: 0.1.0                   # strict semver - required
description: Telink port of tinyUSB
sdk: "^0.3.0"                    # required - npm-style range of compatible SDK versions
dependencies:
  B92: "^0.1.0"                  # a string: another registry package, as a range
  upstream:                      # a mapping with `git`: a pinned git checkout
    git: https://github.com/hathach/tinyusb.git
    rev: 3af1bec1a9161ee8dec29487831f7ac7ade9e189
    path: repo                   # optional, relative to the installed component (default: repo)
package_repo: https://github.com/telink-semi/unisdk_module_package_tinyusb   # optional - export-<kind> --git
```

The SDK's own package repo goes in a `tlkpkg.yaml` at the SRC root, which
holds only that (its version stays in `version.yaml`), and isn't exported:

```yaml
name: unisdk
package_repo: https://github.com/telink-semi/unisdk   # export-sdk --git
```

Git dependencies are only supported for modules (`export-mcu` refuses
them); several git dependencies each need a distinct `path`. The only
tools that rewrite this file are `registry_client.py version` and
`publish-* --bump` (see "Publishing"), which change just the `version:`
line.

### The SDK's own version

`sdk_version.py` is the one place deciding "which UniSDK version is this
checkout". The SDK version lives in the **committed** `<sdk_root>/version.yaml`:

```yaml
version: 0.4.0   # strict semver
type: SRC        # SRC - the source repo (publishes packages); SDK - an export (installs them)
```

`version:` is only rewritten by `registry_client.py version --sdk` /
`publish-sdk --bump`; anything but strict semver is an error. `type:` tells
tools (the VS Code extension) whether the checkout publishes or installs
packages.

1. In a source checkout that is its own git root, git adds build metadata
   relative to the release tag `v<version>`: exactly on the tag and clean
   -> `0.4.0`; 5 commits past it -> `0.4.0+5.gabc1234[.dirty]`; tag not
   created (yet) -> `0.4.0+gabc1234[.dirty]`. Build metadata never affects
   compatibility.
2. Anywhere else (an export, or an SDK vendored inside an application's
   repo) the file is taken as-is.
3. No `version.yaml` (or no `version:` in it): unknown - shown as
   `0.0.0+unknown`.

`export-sdk` writes rule 1's result (and `type: SDK`) for HEAD into the
export's `version.yaml`, so an export still identifies the exact commit it
came from. `python scripts/tlkpkg/sdk_version.py [--sdk-root DIR] [--json]`
prints `{semver, display, source}`.

## Commands

### Export

```bash
python scripts/tlkpkg/registry_client.py export-mcu                                      # every core -> export/mcu/
python scripts/tlkpkg/registry_client.py export-mcu --core B92 --skip TLSR922X --toolchain andes
python scripts/tlkpkg/registry_client.py export-module --module tinyUSB                   # -> export/module/
python scripts/tlkpkg/registry_client.py export-sdk                                      # -> export/sdk/unisdk.tlkpkg
python scripts/tlkpkg/registry_client.py export-sdk --path ../dist --name unisdk --force
python scripts/tlkpkg/registry_client.py export-all                                      # all three -> export/<kind>/
python scripts/tlkpkg/registry_client.py export-all --path ../dist --force
```

`export-all` (`--path`, default `export/`, and `--force`) runs `export-sdk`,
`export-module` and `export-mcu` with their own defaults (every module,
every core, both toolchains, package name `unisdk`), each into
`<--path>/<kind>/`. Each exporter's docstring (`mcu/mcu_export.py`,
`modules/module_export.py`, `sdk/sdk_export.py`) lists its steps.

Each `export-<kind>` writes into `export/<kind>/` of this checkout unless
`--path` says otherwise (`export/` is git-ignored). When an archive is
already there, it asks whether to skip it or overwrite it (`[S]kip` /
`[o]verwrite`, per archive); `--force` overwrites without asking, and
without a terminal to ask in it's an error.

`export-mcu` flags:

| Flag | Meaning |
|---|---|
| `--core CORE...` | Cores to pack (default: every core under `packages/`) |
| `--soc-series SERIES...` | Only these SoC series (default: every series of the selected cores) |
| `--skip SERIES...` | SoC series to leave out - wins over `--soc-series` |
| `--toolchain andes\|zephyr...` | Prebuilt library variants (default: both) |
| `--path DIR` | Where the `<CORE>.tlkpkg` files go (default: `export/mcu/`) |
| `--force` | Overwrite an archive already exported there, without asking |

`export-mcu` packs **directly from this source checkout** (`packages/<CORE>`
populated as git submodules). For each SoC series and toolchain (Andes and
Zephyr by default; `--toolchain andes` builds only the named ones) it runs

```bash
scripts/tlkpkg/mcu/mcu_build.sh -s <SERIES> -t andes|zephyr
```

which uses the SDK's own CMake build: `make cmake SOC_SERIES=<SERIES>` (no
board), then parses Kconfig (`parse_kconfig`), writes `build.config` from
`mcu/mcu_build.defconfig`, generates the headers (`generate_headers`) and
builds the library (`build_soc_libraries`). That leaves in `build/`:

- `libraries/libtelink-unisdk-<SERIES>-<CPU>[-zephyr].a`;
- `generated/packages/<CORE>/soc/<SERIES>/[cpu/<CPU>/]` - the `tlk_*.h` of
  the merged properties/registers yaml and the parsed `kconfig/`, laid out
  like `packages/<CORE>/`.

The exporter copies the sources without the converted yaml and lays that
output over them as is. A Zephyr build uses `TELINK_TOOLCHAIN_PATH_ZEPHYR`
when it is set.

`export-sdk` (`sdk/sdk_export.py`, its docstring lists the steps) packs
HEAD as a clean SDK, `<--path>/<--name>.tlkpkg` (`export/sdk/unisdk.tlkpkg`
by default), at the version in this checkout's `version.yaml`: tracked files
only, no mcu or module package (they install separately), no Kconfig files
the build parses (an SDK uses the parsed copies its MCU package ships), none
of what only an SRC uses (`SRC_ONLY_PATHS`: `.gitlab-ci.yml`, `.gitmodules`,
`.pre-commit-config.yaml`, `docs/`, `tests/`, `scripts/ci/`, `scripts/release/`, `release.py`,
`git_export.py`, `mcu_build.sh`, `mcu_discovery.py`, `mcu_export.py`,
`sdk_export.py` - so in an SDK `export-*`, `publish-*` and `version` say
they need an SRC), a `west.yml` without the projects only reachable inside
the company (`INTERNAL_WEST_PROJECTS`, e.g. `ble_host`; a project still
pointing into the private network stops the export) and
`version.yaml` with `type: SDK`. That type is what marks an SDK, both for
cmake (link the prebuilt libraries instead of building them) and for the
installers. Flags: `--path`, `--name` (default `unisdk`), `--force`.

Selection, versions and publishing are described in "Publishing" below.

### Preparing a release

```bash
python scripts/release/prepare_sdk.py --dry-run        # the SDK itself
python scripts/release/prepare_packages.py --dry-run   # MCU cores and modules from .gitmodules
```

Without `--dry-run`, each exports what changed since the last `v<version>`
its package repo has and stages it in a clone of its package repo (`--out`, default
`../release/`), on branch `release-v<version>`. Nothing is committed, tagged
or pushed, in the package repos or the sources: version bumps stay as
uncommitted edits. Run the SDK first, as the cores lock to its version.
Components never released before need `--new NAME`. The scripts' docstrings
list the steps.

### Install

```bash
python scripts/tlkpkg/registry_client.py install-mcu B92 --target-root ../export/unisdk
python scripts/tlkpkg/registry_client.py install-mcu --file export/mcu/B92.tlkpkg --target-root ../export/unisdk --dry-run
python scripts/tlkpkg/registry_client.py install-module --file export/module/tinyusb.tlkpkg --target-root ../my_app
python scripts/tlkpkg/registry_client.py install-sdk --file export/sdk/unisdk.tlkpkg --target-root ../unisdk
```

`install-<kind> <name>` installs from the registry (see "Installing from a
registry"); `--file` installs a local archive instead, without dependency
resolution.

**mcu** (`mcu/mcu_install.py`) - the archive is copied into
`packages/<CORE>/` as is (minus `manifest.yaml`). cmake's SDK mode uses its
`soc/<SERIES>/[cpu/<CPU>/]kconfig/` and links its `libraries/*.a`.
Nothing needs regenerating: `packages/Kconfig.mcu` picks up the package's
`Kconfig.core`, so the new SoC series/boards show up in the menus at once.

An mcu package only installs into an **exported** SDK (`packages/Kconfig.mcu`
and `version.yaml` `type: SDK`). In a source checkout
`packages/<CORE>` is a git submodule, and copying a package on top would
shadow its tracked files, so that is refused.

**module** (`modules/module_install.py`) - only into an application project, never
into the SDK itself - see "Modules are different" below.

**sdk** (`sdk/sdk_install.py`) - extracts the archive's `sdk/` into a new or
empty `--target-root` (`--repair` wipes a non-empty one first), becoming a
new SDK installation (what the VS Code extension's **Add SDK
Installation**/**Select Active SDK** track). Standard library only, so it
also runs from a bare system Python:
`python scripts/tlkpkg/sdk/sdk_install.py <pkg>.tlkpkg --target-root <dir>`.

For mcu and module installs:

- **Idempotent.** File copies overwrite (reinstalling the same package is a
  no-op diff-wise); `--repair` wipes each installed directory first, to
  clear files a verify flagged as modified.
- `--dry-run` reports every change without touching disk.
- **Compatibility and dependencies are checked first**
  (`common.install.check_versioning()`): refused when the package's
  `package.sdk` range doesn't match the SDK's version, when one of its
  registry `dependencies` isn't installed at a satisfying version, or when
  its version would break an installed package's range on it.
  "Compatibility unknown" only warns; `--force` installs anyway.

The archive is extracted to a throwaway temp directory and discarded once
installed.

### A source checkout's own modules

```bash
python scripts/tlkpkg/registry_client.py fetch-module-deps
python scripts/tlkpkg/registry_client.py fetch-module-deps --module FlashDB mbedtls --dry-run
```

In an SDK source checkout (SRC) each `modules/<module>/` is a git submodule
holding the port only, so the git dependencies of its `tlkpkg.yaml` (the
upstream library in `repo/`, ...) are missing until fetched.
`fetch-module-deps` (`modules/module_install.py`, `fetch_src_dependencies()`)
clones each one at its pinned `rev` into `modules/<module>/<path>/`, the
same way `install-module` does for an installed module, for every module with
a `tlkpkg.yaml` (narrow with `--module`, leave out with `--skip`).

- A dependency directory that already has content is kept; a checkout not at
  the pinned `rev` gets a warning (delete it and run again to re-clone).
- An empty `modules/<module>/` is a submodule not checked out yet - the
  command says so (`git submodule update --init modules/<module>`).
- A registry dependency on a module that isn't in `modules/` (e.g. `ble_host`
  on `ble_controller`) is reported, not fetched.

It runs only in a source checkout (`version.yaml` `type: SRC`). An exported
SDK has no modules of its own: they are installed into the application
project with `install-module`.

### Installed packages

An installed package is a directory with its `manifest.yaml` (`registry.py`):
`packages/<CORE>/manifest.yaml` for an mcu package (in an SDK),
`modules/<module_dir>/manifest.yaml` for a module (in an application). A
directory without one isn't listed as a package. Install writes the archive's
manifest there, plus:

```yaml
installed:
  source: https://host:8765/api/packages/B92/0.1.0/download   # what was installed from
  at: '2026-08-17T00:02:00Z'
```

An installed SDK keeps its own `manifest.yaml` at its root as well:
`sdk/sdk_verify.py` reports the SDK dirty when a file it shipped was changed
or removed, or that manifest is gone (the sidebar's SDK box shows it).

`scripts/tlkpkg/registry_client.py install-module <name>` (and the VS Code
extension, through it) plans the install and runs `modules/module_install.py`
for `kind: module` packages -
see [../../tl_unisdk_registry_server/README.md](../../tl_unisdk_registry_server/README.md).
The archive's `manifest.yaml` carries the module's details under a
top-level `module:` section (and `kind: module`); it stays in the installed
module's directory, `modules/<module_dir>/manifest.yaml`.

### Writing a module

Nothing in the SDK lists its modules. Every directory directly under
`modules/` - the SDK's own, and the application's own `modules/` if it has
one - is picked up from disk: `modules/Kconfig` sources each `*/Kconfig`,
and `telink_add_modules()` (`cmake/modules/extensions.cmake`)
`add_subdirectory`s each `*/CMakeLists.txt`. So a module directory (or
its own repo, checked out there) needs:

- `Kconfig` - defines the module's own enable symbol (and its options)
- `CMakeLists.txt` - starts by returning early unless that symbol is set,
  so a module that's present but disabled builds nothing:

  ```cmake
  if(NOT CONFIG_TLK_FLASHDB)
      return()
  endif()
  ```
- `tlkpkg.yaml` - makes it a package (`export-module`/`publish-module`
  only pick up directories that have one), with the upstream project as a
  git dependency checked out at `repo/` (the default `path`, gitignored)

A module that depends on another one should `depends on` its symbol
rather than `select` it - a `select` of a module that isn't present
silently does nothing.

## New project

```bash
python scripts/tlkpkg/new_project.py --name my_app --location G:\Telink --sdk-root .
python scripts/tlkpkg/new_project.py --name my_app --location G:\Telink --sdk-root . --soc TL7218X --board TL7218X_EVK
python scripts/tlkpkg/new_project.py --name my_uart_app --location G:\Telink --sdk-root . --from-sample uart_demo/echo_demo
python scripts/tlkpkg/list_samples.py --sdk-root .
```

Scaffolds `<location>/<name>/` as a standalone application project:

- a minimal `CMakeLists.txt` + `main.c` using the same
  `find_package(Telink)` pattern as
  `samples/simple_demo`, so it builds against the SDK checkout without
  living inside it - or, with `--from-sample <id>` (an id from
  `list_samples.py`, e.g. `gpio_demo` or `i2c_demo/ds1307` for a grouped
  sample), copies that sample's own `CMakeLists.txt`/sources/`Kconfig`/
  `README.md` into the project instead (`build/` and other VCS/cache
  clutter excluded - see `copy_sample()`), renaming the copy's
  `project(...)` call to match the new project name. `list_samples.py`
  discovers every sample by walking `samples/` for any directory with its
  own `CMakeLists.txt` - grouped samples (`i2c_demo/ds1307`,
  `system_demo/log_demo`, `tinyusb_demos/usb_device/cdc_demo`) come back
  the same way top-level ones do, no separate handling needed - and prints
  `[{id, name, description}]` as JSON, `description` being the sample's
  README's first non-heading line if it has one. Copying (rather than
  pointing the new project at `samples/<id>` in place) is what lets the
  sample be freely edited afterward without touching the original under
  the SDK checkout. A copied sample's own `Kconfig` needs no extra wiring
  to become configurable either - see "Kconfig editor backend" below;
  `Kconfig.build`'s `osource "$(KCONFIG_APPLICATION_DIR)/Kconfig"` already
  reads whatever `Kconfig` sits at the project's own root, which is
  exactly what the copy puts there.
- a self-contained `Makefile` - `make config`/`make build` run from
  *inside this project*, with no `APP=<path>`/`BUILD_DIR=<path>` juggling
  needed (unlike driving the SDK's own top-level `Makefile` against
  something outside its tree - see "Install" above). It has the project's
  settings - the chip, and what runs on it: `APP ?= .`, or `APP_<CPU> ?=` per
  CPU core ("Multi-core projects" below) - and hands every target to
  the SDK's own `Makefile`, with the project's `build/`. `SDK_DIR ?= <sdk_root>`
  is the only SDK reference; the VS Code extension
  rewrites it when another SDK is selected. The SDK's `Makefile` passes
  `-DPython3_EXECUTABLE=<SDK_DIR>/.venv/...`
  explicitly when that venv exists, rather than relying on
  `cmake/modules/python.cmake`'s `VIRTUAL_ENV`-env-var-based discovery -
  which silently falls back to whatever `python`/`python3` is on `PATH`
  (e.g. a system Python without `kconfiglib`, producing a bare "SOC/BOARD
  validation failed:" cmake error with no further detail) in any shell that
  never activated the venv. `make cmake`/`make build` work the same way
  regardless of terminal activation state now. Likewise `SOC_SERIES ?=`/`SOC ?=`/`BOARD ?=` bake in `--soc`/`--board` if
  given (empty otherwise) - these only take effect once `make cmake`/`make
  config` runs, which passes them to cmake as `-DSOC=`/`-DBOARD=` and from
  there to `scripts/generators/chip_config_gen.py`. That script (not this one)
  resolves them into `CONFIG_TLK_SOC_SERIES`, `CONFIG_TLK_CORE`,
  `CONFIG_TLK_SOC` and `CONFIG_TLK_BOARD` in `chip.config` - the exact
  same resolution the SDK's own Kconfig menu does (`packages/Kconfig.mcu`'s
  "SoC Series" choice -> `soc/<series>/Kconfig.soc`'s "SoC" choice ->
  the "Board" choice), just pre-selected instead of
  interactive. The VS Code extension's **+ New Project** wizard passes
  neither - its SoC/Board get picked afterwards in the Kconfig editor.
- `.vscode/settings.json` with `python.defaultInterpreterPath` pointing at
  the SDK's `.venv`. The SDK checkout gets its venv auto-activated in new
  integrated terminals for free - VS Code's Python extension auto-discovers
  a `.venv` sitting at a workspace's own root and activates it there by
  default. An external project has no venv of its own for that to find, so
  this tells the extension explicitly which interpreter to use; once set,
  its own auto-activation runs the real `Activate.ps1`-equivalent
  (`VIRTUAL_ENV`, prompt prefix, the works) here too. Merges into any
  existing `settings.json` rather than overwriting it
- `tlkpkg-dependencies.yaml` with one `kind: sdk` entry recording the
  UniSDK version (`sdk_version.py`'s display string, e.g.
  `0.3.0+5.gabc1234`) and path the project was created against

`install-module` extends the same `tlkpkg-dependencies.yaml` with a
`kind: module` entry per module installed afterward (see `project_deps.py`
for the shared upsert-by-name logic) - so the file ends up listing both
"which SDK" and "which modules" a project depends on, e.g.:

```yaml
dependencies:
- name: tinyusb
  kind: module
  version: 0.1.0
  module_dir: tinyUSB
  sdk: ^0.3.0
  dependencies:
    upstream:
      git: https://github.com/hathach/tinyusb.git
      rev: 3af1bec1a9161ee8dec29487831f7ac7ade9e189
      path: repo
  installed_at: '2026-08-17T20:49:29Z'
- name: unisdk
  kind: sdk
  version: 0.3.0
  path: G:\Telink\unisdk
  installed_at: '2026-08-17T20:47:58Z'
```

The VS Code extension's **+ New Project** wizard drives both this script
and `list_samples.py` (for its "Sample" vs "Custom" step) - see
[../../vscode-extension/README.md](../../vscode-extension/README.md).

### Multi-core projects

```bash
python scripts/tlkpkg/new_project.py --name my_app --location G:\Telink --sdk-root . --cores D25=gpio_demo,N22
python scripts/tlkpkg/multicore.py cpus --sdk-root .          # CPU cores the SDK knows, their SoC series, which are masters
python scripts/tlkpkg/multicore.py merge --build-dir build    # = `make merged` without building first
```

A multi-core SoC (e.g. TL322X: a D25 and an N22) runs a separate image on
each core. A project for it is one project with an application per core; the
orchestrator (`cmake/modules/orchestrator.cmake`) makes all the images in one
`build/`:

```
my_app/
  Makefile                SOC_SERIES/SOC/BOARD and APP_<CPU> - what each core runs
  d25/  n22/              the cores' applications: CMakeLists.txt, sources, prj.conf, modules/
  build/                  chip.config, build.config - shared by the cores
  build/D25/  build/N22/  each core's build and image
  build/merged.bin        `make merged`: the images at their place in the flash, gaps filled with 0xFF
```

- **What a core runs**: `APP_<CPU> ?=` a folder with a `CMakeLists.txt`, or
  `none`. The same for the SDK's samples: `make cmake APP_D25=samples/pm_demo
  APP_N22=none`. Both are applied by `make cmake`. `--cores` lists the cores
  with an application, each copied from a sample (`D25=gpio_demo`) or blank;
  the others get `none`.
- **`none`**: the core is on and runs the SDK's service
  (`system/multicore/service`), which only sleeps, so it doesn't keep the
  other core from working. With PM it sleeps through `tlk_pm_sleep()`: the
  N22 service (always has PM) tells the D25 that it's idle, so the D25's
  application may put the chip to sleep; the D25 service has PM when the N22's
  application has it, and sleeps the chip whenever that is idle. It uses deep
  retention or suspend if they are enabled, and keeps the N22 powered in a
  suspend (`TLK_PM_N22_SUSPEND_KEEP`) so its application goes on. Without PM,
  or when a sleep is refused, it waits in WFI.
- **Off**: a slave core without `TLK_CPU_<CPU>` in `build.config` is neither
  built nor started. `APP_<CPU>`, `none` included, turns it on.
- **Merged image**: `multicore.py merge` puts each core's image at its load
  address from the `.elf` and refuses overlapping ones.
- An older multi-core project (a project per core and `tlkpkg-project.yaml`):
  `add_makefile.py --force` writes the Makefile that builds its core folders
  this way. Set SOC/BOARD in it again.
- **Per-core code (experimental)**: in a file built for both cores,
  `TL322X_D25`/`TL322X_N22` before a definition keeps it in that core's image
  only (`packages/TL322X/soc/TL322X/CMakeLists.txt`).

**CPU cores of a SoC series**: a single-core package sets its core in its
`Kconfig.core`, a multi-core one sets `TLK_MULTICORE` there instead (declared in
`packages/Kconfig.mcu`):

```
config TLK_CPU
    string
    default "D25" if TLK_CORE_TL321X
```

A multi-core series' `soc/<SERIES>/Kconfig.build` has a menu per core, a slave
switched on by `TLK_CPU_<CPU>`; the orchestrator (`cmake/modules/orchestrator.cmake`)
builds each core in `build/<CPU>`. A new kind of core needs its flags in
`common/cpu_settings.json`. Each core has its own library
(`telink-unisdk-<SERIES>-<CPU>`), and the MCU export builds every core of
the series.

**Property and register YAML** (`cmake/modules/yaml_helper.cmake`): a file of
the same name is merged through these levels, each one adding to and
overriding the one before (dicts key by key, other values replaced):

1. `packages/<CORE>/properties|registers/` - the whole package
2. `packages/<CORE>/cpu/<CPU>/...` - one CPU core of the package
3. `packages/<CORE>/soc/<SERIES>/...` - one SoC series
4. `packages/<CORE>/soc/<SERIES>/cpu/<CPU>/...` - one CPU core of the SoC series

A value a core has of its own (level 2) is changed for a series at level 4:
level 3 would change it for all the series' cores. The headers are generated
per series, in two places - an exported package has them at the same ones:

- `soc/<SERIES>/cpu/<CPU>/properties|registers/` - a file a CPU core level
  (2 or 4) has, merged with the package and series ones;
- `soc/<SERIES>/properties|registers/` - a file no CPU core level has: the
  same for every core of the series.

The include paths take `soc/<SERIES>/cpu/<CPU>/` first. The Kconfig
properties cache merges the files the same way, and the parsed Kconfig goes
to `soc/<SERIES>/cpu/<CPU>/kconfig/` for a core with property files of its
own, to `soc/<SERIES>/kconfig/` otherwise. Boards have no properties. A
single-core package just has no `cpu/`.

**What a core has** is said by its properties: a peripheral only some cores
(or packages) have says `supported: true` in its property file, and its
Kconfig template keeps its entries in an `if {key}` ... `endif` block -
dropped when the key is false or missing (`scripts/parsers/parse_kconfig.py`):

```
if {plic.supported}

menuconfig TLK_PLIC
    bool "PLIC"
...
endif # plic.supported
```

So the N22 has no PLIC symbols and the D25 no CLIC ones: they can't be
selected, and including `tlk_plic.h` on the N22 fails - its
`properties/tlk_plic.h` isn't generated. The same for `mailbox`
(the Multi-core menu) and `cpu.yaml`'s remote drivers (`cpu.remote_gpio: true`
makes the core's tlk_gpio go to the other core).

### Add Makefile

```bash
python scripts/tlkpkg/add_makefile.py --target-root G:\Unisdk_external_tests\app3 --sdk-root .
python scripts/tlkpkg/add_makefile.py --target-root . --sdk-root ../unisdk --force
```

Retrofits `new_project.py`'s self-contained `Makefile` *and*
`.vscode/settings.json` (see above) into a project that predates them -
one created before those existed, or by hand. Refuses to overwrite an
existing `Makefile` unless `--force` is given; `settings.json` is always
merged (safe to re-run regardless of `--force`). Verified for real against
`app3`/`app4`/`app8` under `G:\Unisdk_external_tests\`: `make
cmake`/`make build` run from inside any of them, with no environment set
beforehand and no `cd` to the SDK, produce a working `Telink.elf`.

The VS Code extension's **Telink UniSDK: Add Makefile to Project** command
drives this script.

### List installed

```bash
python scripts/tlkpkg/list_installed.py --sdk-root . --project-root ../sample_project
```

Reads the SDK's state (`sdk`: dirty or not, `sdk/sdk_verify.py`), its
installed MCU packages (`packages/<CORE>/manifest.yaml`, with their SoC
series from `packages/<CORE>/soc/`) and each given project's installed
modules (`modules/<dir>/manifest.yaml`) and target SDK
(`tlkpkg-dependencies.yaml`), and prints it all as one JSON object -
`--sdk-root` and each `--project-root` are both optional and repeatable. MCU and module entries
carry their `sdk` range; in a source checkout, each `packages/<CORE>`
submodule is listed with its `tlkpkg.yaml` version (its `git describe`
only when it has none). This is what backs the
sidebar's "Installed MCUs"/"Installed Modules" lists; nothing else reads
this output, so its JSON shape isn't a stable API, just whatever those two
callers currently need.

### Kconfig editor backend

```bash
python scripts/tlkpkg/kconfig_web.py export --build-dir build --scope chip
python scripts/tlkpkg/kconfig_web.py export --build-dir build --scope build
python scripts/tlkpkg/kconfig_web.py set --build-dir build --scope chip --values "{\"TLK_SOC_SERIES_TL721X\": \"y\"}"
```

Backs the VS Code extension's Kconfig editor webview (SRC and SDK):
`export` prints the same menu tree `scripts/menuconfig.py` shows as JSON,
`set` applies `{SYMBOL_NAME: value}` assignments and writes the config file.

It only reads a build directory CMake has already configured - it never
configures or parses Kconfig itself:

| Scope | Kconfig | Config file | From `CMakeCache.txt` |
|---|---|---|---|
| `chip` | `Kconfig.chip` | `<build>/chip.config` | `TELINK_BASE` |
| `build` | `Kconfig.build` | `<build>/build.config` | `TELINK_BASE`, `GENERATED_KCONFIG_BASE_DIR` (as `KCONFIG_BINARY_DIR`), `KCONFIG_APPLICATION_DIR` |

The same variables `cmake/modules/kconfig.cmake` passes to menuconfig in its
`config_build` target. Around it the extension runs:

- a configured build directory: a sample is configured by picking it in
  the sidebar (`make cmake APP=samples/<name>`), an app gets `make cmake`;
- `cmake --build <build> --target config_build_default` before the Build
  Config tab - it reconfigures if the chip changed, parses Kconfig (SRC; an
  SDK ships it parsed in `packages/<CORE>/kconfig/`) and creates a missing
  `build.config`, otherwise does nothing;
- saving only writes the config file; `autoconf.h` follows on the next build.

The SDK path for a reconfigure comes from the cache (`CMAKE_PREFIX_PATH`,
`TELINK_BASE`).

One `kconfiglib` subtlety worth knowing if you extend this: a symbol
belonging to an *optional* `choice` (like `packages/Kconfig.mcu`'s "Board") has
`assignable == ()` - not individually settable - until the choice itself
is turned on. `kconfig_web.py`'s `set` command calls
`sym.choice.set_value(2)` first whenever it detects this (any optional
choice, not hardcoded to Board), then proceeds with the normal
`sym.set_value()`.

## Known limitations

- **Board SoC dependencies are read as a plain list.** Each board's
  `boards/<BOARD>/Kconfig.board` may use any `depends on` expression as far
  as Kconfig is concerned, but the tooling (`mcu_discovery.discover_boards()`
  -> pack manifests, the new-project picker) only sees which `TLK_SOC_*`
  names it mentions - keep it a `TLK_SOC_A || TLK_SOC_B` list.
- **Zephyr integration is out of scope for now.** `zephyr/Kconfig` has its
  own separate SoC/board enumeration and is not touched by mcu installs.
- **mcu installs can't see application projects.** Installing or
  upgrading an mcu package in an SDK only protects the ranges of
  dependents recorded in that SDK itself (`packages/*/` there, or its
  source tree) - a module installed into a separate application project
  depending on it isn't visible, so an SDK-level upgrade can break it
  without warning.
- **Module dependency fetch needs network + `git`.** `modules/module_install.py`
  shells out to `git clone`/`checkout`/`submodule update` - it will fail
  without network access to the upstream host, and it doesn't go through
  `west` (no west workspace is assumed to exist), so it won't reuse an
  existing west-managed clone elsewhere on disk.
- **Windows long paths.** mbedtls's nested `tf-psa-crypto` submodule has
  file paths that exceed Windows' default 260-character limit, so
  `git submodule update --init --recursive` can fail with `Filename too
  long` there even though the top-level clone succeeded. Run
  `git config --global core.longpaths true` (and enable long paths in
  Windows itself, if not already) before installing `mbedtls` on Windows.
