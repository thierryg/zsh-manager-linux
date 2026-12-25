# Environment

**PATH** is the list of directories where the shell searches for programs. The directories that you add are searched first. A directory that every user can modify is dangerous, and the sanity check reports it.

**Exported variables** are passed to the programs that you start. Do not store passwords or tokens here: every program can read them. Use a password manager.

**Named directories** are short names: with `logs` for `/var/log`, type `cd ~logs`.
