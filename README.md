# AnimeList.Backend

C++23 backend for anime entries, franchise groups, authentication, filtering, and a binary WebSocket API.
Alpha is the active milestone: demonstrate an authenticated client managing groups and child entries with
consistent IDs, permissions, membership, compilation, and successful save/restart. It is not declared complete.

## AI assistance

AI assistance is used primarily for debugging, creating and running tests, technical research, and
understanding or contextualizing documentation and reference material. The maintainer directs the
architecture and core implementation and retains responsibility for reviewing and verifying committed
work. Explicitly requested, scoped bug fixes and maintenance edits may also be AI-assisted.
See [AI-use scope and agent workflow](docs/subagents.md) for the intended boundaries.

## Build on Windows

Use an MSVC x64 developer shell, CMake 3.20+, Ninja, and the repository's vcpkg checkout.
The manifest supplies Argon2 and CURL. Configure a fresh build directory if its existing generator differs.

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_TOOLCHAIN_FILE=vcpkg/scripts/buildsystems/vcpkg.cmake -DVCPKG_TARGET_TRIPLET=x64-windows
cmake --build build
ctest --test-dir build --output-on-failure
```

These are the intended full build/check commands, not a claim that the evolving backend currently builds
or passes every check. Prefer Debug: standalone tests use assertions. Visual Studio's `x64-Debug` settings
are in [CMakeSettings.json](CMakeSettings.json); this is not a CMake preset.

For isolated column storage work:

```powershell
cmake --build build --target columnar_test
ctest --test-dir build -L columnar --output-on-failure
```

See [testing](docs/testing.md) for labels, individual cases, multi-configuration builds, and service checks.

## Run

From the repository root, after a successful backend build:

```powershell
.\build\anime_database_project.exe --server
```

The executable resolves `src/io` relative to the working directory and loads the Crunchyroll entry/group
files, lookup tables, and users before starting HTTP on `8081` and WebSocket on `8080`.
There is no interactive console/server selection. The current parser accepts only `--server`; it also
starts networking when that flag is omitted. Ports are constants in `net_service.hpp`, not CLI options.
For Visual Studio multi-configuration builds, use the executable under `build\Debug`.

Startup uses repository data files. Use isolated test executables for checks that must preserve personal
or checked-in data. Entry/group mutation success currently means an in-memory change; routed library
operations do not save a durable paired snapshot. Account creation separately saves users.

## Find your way

- [Documentation index](docs/README.md): current behavior, tests, protocol, and proposals.
- [Current state and Alpha gaps](docs/current-state.md).
- [Request/response map](docs/request-response-map.md) and [library wire format](docs/library-wire-format.md).
- [Linux deployment](deploy/README.md): scripts and systemd templates to review for the target host.
- [Repository guidelines](AGENTS.md): style, validation, and milestone acceptance criteria.

Code is organized under `src/domain` (models/schema/compilation), `src/databases` (repositories/auth/service),
`src/app` (context/handlers), `src/protocol` (messages/codecs), `src/net` (transport/routing), `src/io`
(text persistence and fixtures), and `src/tests` (standalone checks). `scripts` contains offline import
and deployment helpers. `temp-portal` is an experimental authentication client, not a complete Alpha UI.
