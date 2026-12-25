# Modules and functions

Modules are compiled extensions of zsh: dates, mathematics, network, regular expressions and more.

- **On demand** loads the module when you use one of its commands. It costs nothing at startup.
- **At startup** loads it in each new shell.
- **All on demand** selects this mode for every module in the list that supports it.

Each module is first tried in a disposable shell. A module that is missing or damaged on your computer is left unchanged, because it would affect every new terminal.

**Functions** are scripts distributed with zsh, for example `zmv` to rename many files. Those of the line editor must also be bound to a key in the Keys page.
