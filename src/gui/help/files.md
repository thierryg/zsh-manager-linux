# Startup files

| File | Read by |
|---|---|
| `.zshenv` | every zsh, scripts included |
| `.zprofile` | login shells, first |
| `.zshrc` | interactive shells |
| `.zlogin` | login shells, last |
| `.zlogout` | login shells, at the end |
| `custom/*.zsh` | Oh My Zsh, after the plugins |

zsh verifies the syntax before each save. A file with an error is not written. The previous version becomes a backup.
