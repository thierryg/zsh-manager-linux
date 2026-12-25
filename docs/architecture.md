# Architecture

## Layers

| Target | Directory | Depends on |
| --- | --- | --- |
| `zshmgr_core` | `src/core` | Qt Core, the `zsh` and `git` programs |
| `zshmgr_gui` | `src/gui` | `zshmgr_core`, Qt Widgets, Concurrent, Svg, Network |
| `zsh-manager` | `src/app` | `zshmgr_gui` |
| `zsh-manager-cli` | `src/cli` | `zshmgr_core` |

The core has no graphical dependency, so the command line program and the unit tests use it directly. `AppContext` is the composition root of the interface: it creates the services once and passes them by reference.

## Design patterns

| Pattern | Class | Reason |
| --- | --- | --- |
| Command | `StagedChange` | A change can be stored, previewed, undone and applied later |
| Memento | `BackupManager` | Return to an earlier state |
| Strategy | `Setting::Kind` in `SettingsCatalog` | Variables, options, styles and key maps are read and written differently |
| Chain of checks | `HealthChecker` | Checks are independent, and tests can replace them |
| Repository | `ThemeRepository`, `PluginRepository` | Single access point to the installed files |
| Observer | Qt signals of `ConfigSession`, `FileWatcher`, `AppContext` | Pages follow the state without knowing each other |
| Dependency injection | `IProcessRunner` | Tests replace the external programs |

## Errors

Functions that can fail return `Result<T>`, an alias of `std::expected<T, Error>`. Exceptions are not used for expected failures.

## Two views of the configuration

- `ZshrcDocument` reads the text of `~/.zshrc` with `ZshLexer`, a tolerant parser. It knows where each command is, so an edit touches only the necessary characters. It never runs anything.
- `ShellProbe` starts a real interactive shell and asks it for its aliases, options, plugins, modules, path and startup time. This is the only way to know the result of a dynamic configuration, for example a list of plugins that is computed.

The interface displays both: what your file says, and what a new shell does.

## Path of a change

1. A page adds a `StagedChange` to `ConfigSession`. Nothing is written.
2. The review dialog shows the difference between the file and the result.
3. `zsh -fn` verifies the syntax of the result.
4. `BackupManager` saves the current file.
5. `FileStore` writes a temporary file and renames it over the original. The write is atomic, keeps the permissions, and follows symbolic links.

A command inside a condition or a function is not modified, because its effect depends on the context. The new value is added to a managed block instead.

## Theme preview

`ThemeRenderer` runs `src/core/scripts/preview.zsh` in a temporary home directory that contains a small Git repository. The script loads the libraries of Oh My Zsh and one theme, runs the hooks, then prints the expanded prompt. `AnsiText` converts the escape sequences to styled cells, and `TerminalView` paints them. The Powerline separators are drawn as shapes, so no special font is necessary.

## Module loading

`ModuleCatalog` describes the modules and the commands, parameters and conditions that each one provides. "On demand" writes `zmodload -a` lines. Before a module is added, `verify` loads it several times in a disposable shell, because some distributions provide modules that crash.

## Default shell

`LoginShellManager` reads `/etc/passwd` and `/etc/shells`. A fixed script changes the selected accounts with `usermod`, or `chsh` when it is missing. It runs through `pkexec` in the interface and `sudo` in a terminal. User names and paths are arguments, never part of the script. The previous shells are stored to allow a restoration.

## Security

- Programs are started with an argument list, never through a shell built from user input.
- Values that seem to be secrets are hidden in the interface, in the findings and in the JSON output.
- The backups are only readable by their owner. The sanity check reports a history that others can read.
- External plugins come from a fixed list of HTTPS repositories.
