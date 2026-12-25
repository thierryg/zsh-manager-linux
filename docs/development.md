# Development

## Requirements

GCC 12 or later (for `<expected>`), CMake 3.22, Qt 6.2 and zsh. GoogleTest is taken from the system when it is installed, and downloaded otherwise.

`cmake/SelectCompiler.cmake` selects a more recent compiler when the default one is too old, for example `g++-12` on Ubuntu 22.04. It also ignores the binutils of Homebrew, which are not compatible with the system libraries.

## CMake options

| Option | Default | Purpose |
| --- | --- | --- |
| `ZSHMGR_BUILD_TESTS` | `ON` | Build the tests |
| `ZSHMGR_WARNINGS_AS_ERRORS` | `OFF` | Treat the compiler warnings as errors |
| `ZSHMGR_SANITIZERS` | `OFF` | AddressSanitizer and UndefinedBehaviorSanitizer |
| `ZSHMGR_COVERAGE` | `OFF` | Instrument the code for `make coverage` |

## Tests

| Location | Scope |
| --- | --- |
| `tests/unit` | Core services, with GoogleTest and GoogleMock |
| `tests/gui` | Window, pages and dialogs, on the offscreen platform |
| `tests/scripts/test_cli.sh` | Command line program, end to end |
| `tests/scripts/test_scripts.sh` | Installation scripts, with simulated accounts and commands |

Each test uses a temporary home directory with a small copy of the structure of Oh My Zsh: your own configuration is never read or written. The tests that need zsh are skipped when it is not installed.

`make screenshots` regenerates the images of the README with sample data. It reads the themes and plugins of `~/.oh-my-zsh`, and nothing else from your home directory.

## Common additions

- **A setting**: add an entry to `src/core/SettingsCatalog.cpp`. The interface, the search and the command line use it without other changes.
- **A suggested alias**: add it to `data/catalog/aliases.json`.
- **A check**: add a function to `src/core/HealthCheck.cpp` and register it in the default list.
- **The options of a new version of zsh**: run `tools/generate-options.py` with the path of the `zshoptions` manual page.

## Supporting a distribution

1. Add its identifier to `detect_distribution` in `scripts/lib/common.sh`.
2. Add its packages to `package_list`, and its commands to the package functions.
3. Add the package manager to `src/core/SystemInfo.cpp`, which proposes installation commands.
