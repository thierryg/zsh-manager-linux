#!/usr/bin/env bash
# End-to-end tests of zsh-manager-cli in a temporary home directory.
set -uo pipefail

CLI="$1"
WORK="$(mktemp -d)"
trap 'rm -rf -- "$WORK"' EXIT
export HOME="$WORK/home"
unset ZDOTDIR ZSH ZSH_CUSTOM XDG_CONFIG_HOME XDG_DATA_HOME
FAILURES=0
command -v zsh >/dev/null || { echo "zsh is not installed: skipped"; exit 0; }

OMZ="$HOME/.oh-my-zsh"
mkdir -p "$OMZ/themes" "$OMZ/plugins/git" "$OMZ/plugins/docker"
echo 'for p in $plugins; do source $ZSH/plugins/$p/$p.plugin.zsh; done; source $ZSH/themes/$ZSH_THEME.zsh-theme' >"$OMZ/oh-my-zsh.sh"
echo "PROMPT='%F{green}%c%f > '" >"$OMZ/themes/robbyrussell.zsh-theme"
echo "PROMPT='%c # '" >"$OMZ/themes/other.zsh-theme"
echo "alias gst='git status'" >"$OMZ/plugins/git/git.plugin.zsh"
echo ":" >"$OMZ/plugins/docker/docker.plugin.zsh"
cat >"$HOME/.zshrc" <<'RC'
export ZSH="$HOME/.oh-my-zsh"
ZSH_THEME=robbyrussell
plugins=(git)
source $ZSH/oh-my-zsh.sh
export API_TOKEN=supersecretvalue
RC
printf 'ls\n: 100:0;pwd\n' >"$HOME/.zsh_history"
chmod 600 "$HOME/.zsh_history" "$HOME/.zshrc"

expect() { # expect CODE DESCRIPTION COMMAND...
    local code="$1" description="$2" actual
    shift 2
    "$@" >"$WORK/output" 2>&1
    actual=$?
    if [[ "$actual" == "$code" ]]; then
        printf 'ok   %s\n' "$description"
    else
        printf 'FAIL %s (exit %s instead of %s)\n' "$description" "$actual" "$code"
        sed 's/^/     /' "$WORK/output"
        FAILURES=$((FAILURES + 1))
    fi
}
in_file() { expect 0 "  file contains: $1" grep -qF -- "$1" "$HOME/.zshrc"; }
printed() { expect 0 "  output contains: $1" grep -qF -- "$1" "$WORK/saved"; }

expect 0 "version" "$CLI" --version
expect 2 "missing command" "$CLI"
expect 2 "unknown command" "$CLI" unknown
expect 2 "unknown action" "$CLI" theme unknown

"$CLI" check --json >"$WORK/saved" 2>&1
expect 1 "check reports the secret" "$CLI" check
printed '"id": "secrets"'
expect 1 "the value of a secret is never displayed" grep -q supersecretvalue "$WORK/saved"
expect 0 "JSON output is valid" bash -c '"$1" check --fast --json | python3 -m json.tool' _ "$CLI"

cp "$HOME/.zshrc" "$WORK/original"
expect 0 "dry run" "$CLI" theme set other --dry-run
expect 0 "  nothing is written" cmp "$HOME/.zshrc" "$WORK/original"
expect 0 "theme set" "$CLI" theme set other
in_file "ZSH_THEME=other"
expect 2 "unknown theme" "$CLI" theme set nope
"$CLI" theme show robbyrussell --scene home >"$WORK/saved" 2>&1
printed " > "
expect 0 "plugin enable" "$CLI" plugin enable docker
in_file "plugins=(git docker)"
expect 2 "unknown plugin" "$CLI" plugin enable nope
expect 0 "plugin disable" "$CLI" plugin disable git
in_file "plugins=(docker)"
expect 0 "module on demand" "$CLI" module demand zsh/stat
expect 0 "all modules on demand" "$CLI" module demand all
"$CLI" module list >"$WORK/saved" 2>&1
printed "demand  zsh/datetime"
expect 0 "  a new shell starts without a message" bash -c '[[ -z "$(setsid zsh -ic exit 2>&1 </dev/null)" ]]'
expect 0 "no module" "$CLI" module off all
expect 0 "alias set" "$CLI" alias set ll "ls -l 'a b'"
expect 0 "  the alias works in zsh" bash -c '[[ "$(setsid zsh -ic "print -r -- \$aliases[ll]" 2>/dev/null </dev/null)" == "ls -l '"'a b'"'" ]]'
expect 0 "global alias" "$CLI" alias set G "| grep" --kind global
expect 0 "alias remove" "$CLI" alias remove G --kind global
expect 2 "invalid alias" "$CLI" alias set "a b" c
expect 0 "option on" "$CLI" option on autocd GLOB_DOTS
in_file "glob_dots"
expect 2 "unknown option" "$CLI" option on nope
expect 0 "update mode" "$CLI" update mode auto
in_file "zstyle ':omz:update' mode auto"
expect 2 "invalid mode" "$CLI" update mode sometimes
expect 0 "setting default" "$CLI" setting set HISTSIZE default
expect 0 "history timestamps" "$CLI" history timestamps
expect 0 "  every command has a time" bash -c '! grep -qv "^: [0-9]*:0;" "$HOME/.zsh_history"'
expect 0 "shell list" "$CLI" shell list
expect 0 "shell dry run" "$CLI" shell enable --dry-run
expect 2 "unknown user" "$CLI" shell enable no-such-user
expect 0 "backup list" "$CLI" backup list
number="$("$CLI" backup list | awk '$3 == "zshrc" { n = $1 } END { print n }')"
expect 0 "backup restore" "$CLI" backup restore "$number"
expect 0 "  the first version is back" cmp "$HOME/.zshrc" "$WORK/original"
echo 'if' >>"$HOME/.zshrc"
expect 1 "check reports the syntax error" "$CLI" check --fast
expect 2 "a broken file is not modified" "$CLI" alias set x y

echo "Failures: $FAILURES"
[[ "$FAILURES" == 0 ]]
