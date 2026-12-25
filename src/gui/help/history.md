# History

**Add missing times** writes a time in front of the commands that have none in `~/.zsh_history`. zsh did not record the real time, so the time of the previous command is used.

For the future, turn on **Save the time** (`EXTENDED_HISTORY`) in the rules. The setting `HIST_STAMPS` selects how the `history` command displays the time.

Close the other terminals before you change the file. Zsh Manager uses the lock of zsh, but a shell that is open can write its own copy again when it ends.

**Delete commands with secrets** removes the commands that seem to contain a password or a token. The backup still contains them: delete it in the Backups page, then change the secret.
