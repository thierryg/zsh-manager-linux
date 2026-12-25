# Aliases

- A **regular** alias replaces the first word of a command: `ll` for `ls -lh`.
- A **global** alias works anywhere in the line: with `G` for `| grep`, type `ps aux G ssh`.
- A **suffix** alias opens a file by its extension: with `md` for `less`, type `README.md`.

Names in bold are not saved yet. An alias marked *condition* is defined in a condition or a function of your file. If you change it, the new definition goes at the end of the file and replaces it.

Aliases of plugins can be disabled one by one. The plugin itself stays active.
