# Getting started

Zsh Manager edits `~/.zshrc`, the file that zsh reads when a terminal opens.

1. Choose what you want in the pages on the left. Each choice becomes a **pending change**.
2. Select **Review and apply** (Ctrl+S). The exact lines that will change are displayed.
3. zsh verifies the new text, a backup is saved, and the file is replaced.
4. Open a new terminal, or run `exec zsh` in a terminal that is already open.

Lines that you wrote yourself stay where they are. A simple line is changed in place. When your file computes a value, the new line goes in a block marked `# >>> zsh-manager`.

Shortcuts: **F1** help, **Ctrl+S** review and apply, **Ctrl+Z** undo the last pending change, **Ctrl+Q** quit.
