# Installation details

## What is detected

`scripts/install.sh --detect` shows the result without changing anything.

| Characteristic | Source | Use |
| --- | --- | --- |
| Distribution, version, family | `/etc/os-release` (`ID`, `ID_LIKE`) | Package manager and package names |
| Desktop and session | `XDG_*` variables, running processes | Tray icon questions and GNOME extension notice |
| Processor, memory | `uname`, `nproc`, `/proc/meminfo` | Number of parallel jobs (1.5 GB per job) |
| C++ compiler | Compilation of a program that uses `<expected>` | Choice of the compiler, installation of a newer one |
| CMake, Qt, Ninja | Version commands | Verification before the build |
| Disk space | `df` | The build needs 300 MB in the temporary directory |

## Packages

| Group | Content | Skip with |
| --- | --- | --- |
| Build | C++ compiler, CMake, Ninja, Qt 6 development files | `--no-deps` |
| Runtime | zsh, git, man pages, less, xdg-utils, polkit | `--no-deps` |
| Tools | fzf, zoxide, bat, eza, fd, ripgrep, tree, jq | `--no-tools` |
| Fonts | Font with the Powerline symbols | `--no-fonts` |

Packages that a distribution does not provide are reported and skipped.

## Oh My Zsh

Oh My Zsh is downloaded from its official repository into `~/.oh-my-zsh` after your confirmation, only when it is missing. If `~/.zshrc` does not exist, it is created from the template of Oh My Zsh.

## Default shell

The installer asks two questions: one for your account, one for the other users. Accounts of services are not offered. The change applies at the next login, and the configuration files of the other users are not modified.

```bash
scripts/install.sh --default-shell yes                    # Your account
scripts/install.sh --default-shell-users alice,bob        # Other accounts
scripts/install.sh --default-shell-users all              # Every other user, root included
```

zsh must be listed in `/etc/shells`, which its package does. Accounts of a directory service (LDAP, Active Directory) are not in `/etc/passwd` and cannot be changed this way.

## Specific to some distributions

- **RHEL, Rocky Linux, AlmaLinux**: enables the CodeReady Builder and EPEL repositories. Version 9 uses `gcc-toolset`.
- **Ubuntu 22.04 and Debian 12**: installs `g++-12` or later next to the default compiler.
- **Gentoo**: writes the necessary USE flags in `/etc/portage/package.use/zsh-manager-linux`.
- **Arch Linux**: does not refresh the package index of an existing system, to avoid a partial upgrade. Run `pacman -Syu` first if a package is not found.
- **Sources on sshfs or NFS**: root often cannot read them, so your user prepares the files and root only copies them.
- **GNOME**: displays tray icons only with the [AppIndicator extension](https://extensions.gnome.org/extension/615/appindicator-support/).

## What the removal does

| Action of the installation | Removal |
| --- | --- |
| Files of the program, login entry | Deleted |
| Packages that were added | Removed when no other software needs them. zsh is kept while an account uses it |
| Default shells | Restored, unless they were changed again since |
| `~/.zshrc` created from the template | Deleted when it was never modified |
| Oh My Zsh | Deleted when no configuration loads it and it contains no file of yours |

The journal is `/var/lib/zsh-manager-linux/journal`, or `~/.local/state/zsh-manager-linux/journal` with `--user`. Each action is recorded as soon as possible, so an interrupted installation can also be undone. Paths outside the installation prefix are ignored during the removal.

## Tested distributions

A complete cycle was run as root in containers: dependencies, build, installation, download of Oh My Zsh, change of the default shell of two accounts, sanity check, start of the interface, then removal. Afterwards the list of installed packages and the existing accounts were identical to the initial state.

| Distribution | Full cycle | Package names |
| --- | --- | --- |
| Debian 12 | Yes | Verified, all groups |
| Ubuntu 22.04 | Yes | Verified, without the companion tools |
| Fedora 43 | Yes | Verified, all groups |
| Rocky Linux 9 | Yes | Verified, without the companion tools |
| Debian 13, Ubuntu 24.04, Linux Mint 22 | No | Verified, all groups |
| openSUSE, Arch Linux, Alpine Linux, Gentoo | No | Not verified for the zsh packages |
| RHEL, AlmaLinux | No | Same packages as Rocky Linux |

The cycles skipped the companion tools. The tray icon, the login entry and the password window of `pkexec` need a real session, so containers do not cover them. System accounts created by packages, such as `polkitd`, remain after the removal: this is the usual behavior of the distributions.
