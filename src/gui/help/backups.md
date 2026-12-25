# Backups

A copy is saved before each change. The last 30 copies of each file are kept in `~/.local/share/zsh-manager-linux/backups`, and only you can read them.

Select a copy to compare it with the current file, then **Restore this version**. The current file is saved first, so a restoration can be undone.

If your terminal no longer starts correctly, run: `zsh-manager-cli backup list`, then `zsh-manager-cli backup restore 1`.
