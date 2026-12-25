# Sanity check

The check reads your configuration and starts one interactive shell, like a new terminal. It looks for:

- syntax errors, missing themes, plugins, files and programs;
- settings that have no effect because they come after Oh My Zsh;
- files and directories that other users can modify;
- secrets in clear text. Only their location is displayed, never their value;
- scripts downloaded and executed at each start;
- history without times, too small, or readable by others;
- messages and slowness at startup.

**Propose fix** adds the correction to the pending changes. **Fix now** corrects unsafe permissions immediately.

In a terminal or a script: `zsh-manager-cli check --json`.
