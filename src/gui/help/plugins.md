# Plugins

A checked plugin is loaded by each new shell. Select a row to read its documentation and its aliases.

- **Needs** shows a program that the plugin requires and that is not installed. The plugin does nothing without it.
- **Ready to use** in the filter lists the plugins that are not active and whose programs are all installed.
- **Enable all shown** applies to the rows that the search and the filter leave visible.

If your `~/.zshrc` computes its list of plugins, Zsh Manager starts a shell to know the result. It then adds or removes plugins with a line just before Oh My Zsh is loaded.

`zsh-syntax-highlighting` must be the last plugin. The sanity check verifies it.
