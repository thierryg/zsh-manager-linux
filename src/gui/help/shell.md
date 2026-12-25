# Default shell

The default shell starts in a new terminal and at login. It belongs to the user account, not to `~/.zshrc`.

- **Make zsh my default shell** changes your account.
- In the list, select other users of the computer to change several accounts at once.
- **Restore previous shell** gives back the shell that Zsh Manager replaced.

The system asks for the administrator password. The change applies at the next login. zsh is tested first, and only a zsh registered in `/etc/shells` is accepted.

The other users keep their own configuration files. A user without `~/.zshrc` sees the first-start assistant of zsh.

Leave root unchanged unless you have a reason: rescue tools and scripts can expect the original shell.
