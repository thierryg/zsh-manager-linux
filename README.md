# Zsh Manager

Zsh Manager is a desktop application for Linux that manages your **zsh configuration**, based on [Oh My Zsh](https://ohmyz.sh): themes, plugins, zsh modules, aliases, options, history, keys and updates. It is written in C++23 with Qt 6.

![Overview](docs/screenshots/overview.png)

Your `~/.zshrc` stays yours. Zsh Manager edits only the lines concerned, keeps your comments, shows the exact difference before it writes, and saves a backup.

## Install

```bash
git clone https://github.com/thierryg/zsh-manager-linux.git
cd zsh-manager-linux
scripts/install.sh
```

Run the script as a regular user: it calls `sudo` when needed. It performs these steps:

1. Detects the distribution, the desktop environment, the processor, the memory, the C++ compiler, CMake and Qt.
2. Shows the missing packages, zsh included, and installs them after your confirmation.
3. Builds the program in a temporary directory and installs it in `/usr/local`.
4. Offers to download Oh My Zsh if you do not have it. An existing `~/.zshrc` is not modified.
5. Offers to make zsh the default shell, for you and for the other users of the computer.
6. Asks whether to start the tray icon now, and whether to start it at each login.

| Option | Effect |
| --- | --- |
| `--detect` | Show the detected system, then exit |
| `--dry-run` | Show the commands without running them |
| `--user` | Install in `~/.local` |
| `--prefix DIR` | Install in another directory |
| `--no-deps` | Do not install any package |
| `--no-tools`, `--no-fonts` | Skip the companion tools (fzf, zoxide, bat, eza...) or the Powerline font |
| `--oh-my-zsh yes\|no` | Answer the Oh My Zsh question in advance |
| `--default-shell yes\|no` | Make zsh your default shell, or not |
| `--default-shell-users LIST` | Same for other users: names separated by commas, or `all` |
| `--tray yes\|no`, `--autostart yes\|no` | Answer the tray questions in advance |
| `--with-tests` | Build and run the tests before installing |
| `--yes` | Accept the default answers. No default shell changes unless you ask for it |

### Supported distributions

| Family | Package manager | Distributions |
| --- | --- | --- |
| Debian | apt | Debian 12+, Ubuntu 22.04+, Linux Mint 21+ |
| Fedora | dnf | Fedora, RHEL, Rocky Linux, AlmaLinux 9+ |
| SUSE | zypper | openSUSE Tumbleweed, Leap 15.6+ |
| Arch | pacman | Arch Linux, Manjaro |
| Gentoo | emerge | Gentoo |
| Alpine | apk | Alpine Linux |

See [docs/installation.md](docs/installation.md) for the details of each family and for what was tested.

On another distribution, install zsh, git, GCC 12 or later, CMake 3.22 and Qt 6.2 (Widgets and Svg), then run `scripts/install.sh --no-deps`.

### Uninstall

```bash
/usr/local/share/zsh-manager-linux/uninstall.sh
```

The installer records each action in a journal, and the uninstaller undoes them: files, login entry, added packages and default shells. It keeps what is yours: a `~/.zshrc` that you changed, an Oh My Zsh that it still needs, and zsh itself while an account uses it. Add `--purge` to also delete the backups and preferences of Zsh Manager.

## Features

### Themes with their real appearance

Each picture is the prompt that zsh really produces, in an isolated shell: at home, in a Git repository, and after a command that failed.

![Themes](docs/screenshots/themes.png)

### Plugins

All the plugins of Oh My Zsh, with their documentation and the program each one needs. Popular external plugins and themes, such as zsh-autosuggestions or Powerlevel10k, are installed in one click.

![Plugins](docs/screenshots/plugins.png)

### zsh modules, on demand

Each compiled module of zsh can be off, loaded at startup, or loaded **on demand** when one of its commands is used. One button selects them all. A module is tried in a separate shell first, so a broken one cannot damage your session.

![Modules](docs/screenshots/modules.png)

### Aliases

Regular, global and suffix aliases, 71 suggestions, and the aliases of your plugins, which can be disabled one by one.

![Aliases](docs/screenshots/aliases.png)

### Settings and options

The most useful settings are grouped by subject. The Options page lists the 181 shell options with their documentation, their default value and their value in a new shell. The help panel opens with F1.

![Settings, pending changes and help](docs/screenshots/pending-and-help.png)

### History with timestamps

Enables the recording of the time of each command, and adds a time to the old commands of `~/.zsh_history` that have none. Commands that seem to contain a password can be deleted.

zsh did not record the real time of the old commands. The time of the command before is used, which keeps the order.

![History](docs/screenshots/history.png)

### Sanity check

Verifies the syntax, the loading order, missing plugins, themes and programs, duplicate or dangerous aliases, secrets, file permissions, the search path, the history, the messages and the duration of the startup. Many findings include a proposed fix.

![Sanity check](docs/screenshots/health.png)

### Oh My Zsh updates

Choose between automatic updates, a reminder or none, read the changes that are waiting, and update now. A minimum age can be required before a new version is installed.

![Updates](docs/screenshots/updates.png)

### Default shell

Makes zsh the default shell of your account or of other users, and gives the previous shell back. The administrator password is requested once.

![Default shell](docs/screenshots/shell.png)

### Review before writing

Changes are kept aside until you click **Save…**, which shows the exact lines first. zsh verifies the syntax of the result, and a file with an error is never saved. Any backup can be compared and restored.

![Review of the changes](docs/screenshots/review.png)

### Also included

- Key bindings: press the keys, then choose the command.
- `PATH`, exported variables and named directories.
- An editor with syntax colors for `.zshrc`, `.zshenv`, `.zprofile`, `.zlogin`, `.zlogout` and your custom files.
- Detection of the changes made by another program.
- Tray icon, light and dark themes, and a layout that adapts to narrow windows.

<details>
<summary>More screenshots</summary>

| | |
| --- | --- |
| ![Settings](docs/screenshots/settings.png) | ![Options](docs/screenshots/options.png) |
| ![Keys](docs/screenshots/keys.png) | ![Environment](docs/screenshots/environment.png) |
| ![Files](docs/screenshots/files.png) | ![Backups](docs/screenshots/backups.png) |
| ![Preferences](docs/screenshots/preferences.png) | ![About](docs/screenshots/about.png) |
| ![Dark theme](docs/screenshots/themes-dark.png) | ![Narrow window](docs/screenshots/overview-narrow.png) |

</details>

## Command line

`zsh-manager-cli` offers the same functions without a desktop.

| Command | Purpose |
| --- | --- |
| `check [--json] [--fast]` | Sanity check. `--fast` does not start a shell |
| `theme list\|show\|set` | Themes, with the preview in the terminal |
| `plugin list\|enable\|disable` | Plugins |
| `module list\|off\|startup\|demand` | zsh modules. `demand all` selects them all |
| `alias list\|set\|remove` | Aliases |
| `option list\|on\|off\|default` | Shell options |
| `setting list\|set` | Settings of zsh and Oh My Zsh |
| `history stats\|timestamps\|clean` | History file |
| `update status\|check\|run\|mode` | Oh My Zsh updates |
| `shell list\|enable\|restore` | Default shell of the users |
| `backup list\|restore` | Backups |

Add `--dry-run` to see a change without writing it. The exit code is 0 on success, 1 when problems are found, and 2 on failure.

## Files

| Path | Content |
| --- | --- |
| `~/.zshrc` (or `$ZDOTDIR/.zshrc`) | Your configuration |
| `~/.zsh_history` | Modified only by the buttons of the History page |
| `~/.oh-my-zsh/custom/` | Additional plugins, themes and custom files |
| `~/.local/share/zsh-manager-linux/` | Backups and previous default shells |
| `~/.config/autostart/zsh-manager.desktop` | Start at login, when enabled |

Lines that have no natural place are added between `# >>> zsh-manager` and `# <<< zsh-manager` comments, before or after the line that loads Oh My Zsh.

## Development

```bash
make            # Build
make test       # Run every test
make sanitize   # Run the tests with AddressSanitizer and UBSan
make help       # List the other targets
```

- [docs/architecture.md](docs/architecture.md): structure of the code and design patterns.
- [docs/development.md](docs/development.md): build options, tests and conventions.
- [CHANGELOG.md](CHANGELOG.md): history of the versions.

## License

[MIT](LICENSE). Copyright (c) 2026 Thierry GAYET. See also [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
