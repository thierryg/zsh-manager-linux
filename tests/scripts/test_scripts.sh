#!/usr/bin/env bash
# Tests of the installation scripts. Nothing is installed: the system is
# simulated with files, functions and a temporary home directory.
set -uo pipefail

ROOT="$1"
WORK="$(mktemp -d)"
trap 'rm -rf -- "$WORK"' EXIT
export HOME="$WORK/home"
mkdir -p "$HOME"
unset XDG_CONFIG_HOME XDG_DATA_HOME XDG_STATE_HOME
FAILURES=0

check() { # check DESCRIPTION COMMAND...
    local description="$1"
    shift
    if "$@" >"$WORK/output" 2>&1; then
        printf 'ok   %s\n' "$description"
    else
        printf 'FAIL %s\n' "$description"
        sed 's/^/     /' "$WORK/output"
        FAILURES=$((FAILURES + 1))
    fi
}
refute() {
    local description="$1"
    shift
    check "$description" bash -c '! "$@"' _ "$@"
}
equals() { [[ "$1" == "$2" ]] || { printf 'expected "%s", got "%s"\n' "$2" "$1"; return 1; }; }

for script in install.sh uninstall.sh lib/common.sh; do
    check "syntax of $script" bash -n "$ROOT/scripts/$script"
done
if command -v shellcheck >/dev/null; then
    check "shellcheck" bash -c 'cd "$1" && shellcheck -x -S warning scripts/install.sh scripts/uninstall.sh' _ "$ROOT"
fi

# ---- Detection ----------------------------------------------------------------
family() { # family OS_RELEASE_CONTENT
    printf '%b' "$1" >"$WORK/os-release"
    OS_RELEASE_FILE="$WORK/os-release" bash -c \
        'source "$1/scripts/lib/common.sh"; detect_distribution; echo "$DISTRO_FAMILY"' _ "$ROOT"
}
while IFS='#' read -r expected content; do
    check "family of ${content%%\\n*}" equals "$(family "$content")" "$expected"
done <<'CASES'
debian#ID=debian\n
debian#ID=ubuntu\nID_LIKE=debian\n
debian#ID=linuxmint\nID_LIKE="ubuntu debian"\n
fedora#ID=fedora\n
fedora#ID="rhel"\nID_LIKE="fedora"\n
fedora#ID="rocky"\nID_LIKE="rhel centos fedora"\n
suse#ID="opensuse-tumbleweed"\nID_LIKE="opensuse suse"\n
suse#ID="opensuse-leap"\nID_LIKE="suse opensuse"\n
arch#ID=arch\n
arch#ID=manjaro\nID_LIKE=arch\n
gentoo#ID=gentoo\n
alpine#ID=alpine\n
unknown#ID=plan9\n
CASES
check "os-release is never executed" bash -c '
    printf "ID=debian\nX=\$(touch %s/executed)\n" "$2" >"$2/os-release"
    export OS_RELEASE_FILE="$2/os-release"
    source "$1/scripts/lib/common.sh"; detect_distribution; [[ ! -e "$2/executed" ]]' _ "$ROOT" "$WORK"

desktop() { env -u DESKTOP_SESSION XDG_CURRENT_DESKTOP="$1" bash -c \
    'source "$1/scripts/lib/common.sh"; detect_desktop; echo "$DESKTOP_NAME"' _ "$ROOT"; }
check "desktop: Ubuntu GNOME" equals "$(desktop ubuntu:GNOME)" GNOME
check "desktop: KDE Plasma" equals "$(desktop KDE)" KDE
check "desktop: Cinnamon" equals "$(desktop X-Cinnamon)" Cinnamon
check "desktop: XFCE" equals "$(desktop XFCE)" XFCE

library() { bash -c 'source "$1/scripts/lib/common.sh"; shift; "$@"' _ "$ROOT" "$@"; }
check "version 3.22.1 is enough" library version_at_least 3.22.1 3.22
check "version 3.9 is older than 3.22" bash -c '! "$@"' _ bash -c \
    'source "$1/scripts/lib/common.sh"; version_at_least 3.9 3.22' _ "$ROOT"
check "a missing version is refused" bash -c \
    'source "$1/scripts/lib/common.sh"; ! version_at_least "" 3.22' _ "$ROOT"

for name in debian fedora suse arch gentoo alpine; do
    check "package groups of $name" bash -c '
        source "$1/scripts/lib/common.sh"
        DISTRO_FAMILY="$2" DISTRO_ID="$2" DISTRO_VERSION=1
        for group in build runtime tools fonts; do
            [[ -n "$(package_list "$group")" ]] || exit 1
        done' _ "$ROOT" "$name"
done
check "alternatives and installed packages are resolved" bash -c '
    source "$1/scripts/lib/common.sh"
    package_list() { printf "%s\n" "new|old" present "none|nothing"; }
    package_installed() { [[ "$1" == present ]]; }
    package_available() { [[ "$1" == old ]]; }
    resolve_packages any
    [[ "${PACKAGES_MISSING[*]}" == old && "${PACKAGES_UNAVAILABLE[*]}" == "none|nothing" ]]' _ "$ROOT"

check "a preferred package wins over an installed one" bash -c '
    source "$1/scripts/lib/common.sh"
    package_list() { echo "new>old"; }
    package_installed() { [[ "$1" == old ]]; }
    package_available() { true; }
    resolve_packages any; [[ "${PACKAGES_MISSING[*]}" == new ]]' _ "$ROOT"
check "no other compiler is installed when one is suitable" bash -c '
    source "$1/scripts/lib/common.sh"
    package_list() { echo "g++-14>g++-13"; }
    package_installed() { false; }
    package_available() { true; }
    CXX_COMPILER=/usr/bin/g++; resolve_packages any; ((${#PACKAGES_MISSING[@]} == 0)) || exit 1
    CXX_COMPILER=""; resolve_packages any; [[ "${PACKAGES_MISSING[*]}" == g++-14 ]]' _ "$ROOT"

# A new computer has neither CMake, nor Qt, nor a compiler.
mkdir "$WORK/bin"
for tool in bash env uname nproc awk sort head mktemp rm id dirname cat; do
    ln -s "$(command -v "$tool")" "$WORK/bin/$tool"
done
check "detection without any build tool" env PATH="$WORK/bin" "$ROOT/scripts/install.sh" --detect
cp "$WORK/output" "$WORK/detected"
check "the missing tools are reported" grep -q "CMake *: not installed" "$WORK/detected"

# ---- Options --------------------------------------------------------------------
check "install.sh --help" "$ROOT/scripts/install.sh" --help
check "uninstall.sh --help" "$ROOT/scripts/uninstall.sh" --help
check "install.sh --detect" "$ROOT/scripts/install.sh" --detect
refute "unknown option" "$ROOT/scripts/install.sh" --unknown
refute "relative prefix" "$ROOT/scripts/install.sh" --prefix relative
check "dry run changes nothing" bash -c '
    "$1/scripts/install.sh" --user --no-deps --dry-run --yes --tray no --autostart yes </dev/null &&
    [[ -z "$(find "$HOME" -type f)" ]]' _ "$ROOT"

# ---- Sources that root cannot read (sshfs, NFS) --------------------------------------
mkdir "$WORK/fake"
cat >"$WORK/fake/sudo" <<FAKE
#!/usr/bin/env bash
case "\$*" in *"$ROOT"* | *cmake*) echo "root cannot read: \$*" >&2; exit 1 ;; esac
exec "\$@"
FAKE
cat >"$WORK/fake/cmake" <<FAKE
#!/usr/bin/env bash
case "\$1" in
    --version) echo "cmake version 3.22.1" ;;
    --build) ;;
    --install) install -Dm755 /dev/null "\$DESTDIR$WORK/prefix/bin/zsh-manager" ;;
esac
FAKE
chmod +x "$WORK/fake/sudo" "$WORK/fake/cmake"
check "installation without reading the sources as root" env PATH="$WORK/fake:$PATH" \
    ZSHMGR_STATE_DIR="$WORK/state" "$ROOT/scripts/install.sh" --prefix "$WORK/prefix" \
    --no-deps --yes --tray no --autostart no --oh-my-zsh no --default-shell no
check "the program is installed" test -x "$WORK/prefix/bin/zsh-manager"
check "removal from the installed script" env PATH="$WORK/fake:$PATH" ZSHMGR_STATE_DIR="$WORK/state" \
    "$WORK/prefix/share/zsh-manager-linux/uninstall.sh" --yes
check "nothing remains" bash -c '[[ -z "$(find "$1/prefix" "$1/state" -type f 2>/dev/null)" ]]' _ "$WORK"

# ---- Removal with a simulated journal ----------------------------------------------
STATE="$HOME/.local/state/zsh-manager-linux"
PREFIX="$HOME/.local"
mkdir -p "$STATE" "$PREFIX/bin" "$PREFIX/share/zsh-manager-linux/lib" "$HOME/.config/autostart"
touch "$PREFIX/bin/zsh-manager" "$PREFIX/bin/other" "$PREFIX/share/zsh-manager-linux/lib/common.sh" \
    "$HOME/.config/autostart/zsh-manager.desktop" "$HOME/precious"
cat >"$STATE/journal" <<JOURNAL
prefix $PREFIX
file $PREFIX/bin/zsh-manager
file $PREFIX/share/zsh-manager-linux/lib/common.sh
file $PREFIX/bin/../../precious
file $HOME/precious
autostart $HOME/.config/autostart/zsh-manager.desktop
JOURNAL
check "uninstall.sh runs" "$ROOT/scripts/uninstall.sh" --user --yes
check "installed files are deleted" test ! -e "$PREFIX/bin/zsh-manager"
check "own directories are deleted" test ! -e "$PREFIX/share/zsh-manager-linux"
check "autostart is disabled" test ! -e "$HOME/.config/autostart/zsh-manager.desktop"
check "the journal is deleted" test ! -e "$STATE"
check "other programs are kept" test -e "$PREFIX/bin/other"
check "paths outside the prefix are kept" test -e "$HOME/precious"
refute "a second removal is refused" "$ROOT/scripts/uninstall.sh" --user --yes

# ---- Oh My Zsh and login shells -------------------------------------------------------
# A local repository replaces the download, and a file replaces /etc/passwd.
ORIGIN="$WORK/origin"
mkdir -p "$ORIGIN/templates" "$WORK/system"
echo ":" >"$ORIGIN/oh-my-zsh.sh"
printf 'export ZSH="$HOME/.oh-my-zsh"\nsource $ZSH/oh-my-zsh.sh\n' >"$ORIGIN/templates/zshrc.zsh-template"
printf 'custom/*\ncache/\n' >"$ORIGIN/.gitignore"
git -C "$ORIGIN" init -q -b master
git -C "$ORIGIN" add -A
git -C "$ORIGIN" -c user.name=t -c user.email=t@example.com commit -qm first
ME="$(id -un)"
for shell in bash zsh fish; do
    ln -s "$(type -P true)" "$WORK/system/$shell"
    echo "$WORK/system/$shell"
done >"$WORK/shells"
accounts() {
    cat >"$WORK/passwd" <<PASSWD
root:x:0:0::/root:$WORK/system/bash
daemon:x:1:1::/:/usr/sbin/nologin
$ME:x:$(id -u):1::/home/me:$WORK/system/bash
bob:x:1501:1::/home/bob:$WORK/system/fish
carol:x:1502:1::/home/carol:$WORK/system/zsh
service:x:1503:1::/:/bin/false
PASSWD
}
cat >"$WORK/fake/usermod" <<FAKE
#!/usr/bin/env bash
awk -F: -v OFS=: -v u="\$3" -v s="\$2" '\$1 == u { \$7 = s } { print }' "$WORK/passwd" >"$WORK/passwd.new" &&
    mv "$WORK/passwd.new" "$WORK/passwd"
FAKE
chmod +x "$WORK/fake/usermod"
shell_of() { awk -F: -v u="$1" '$1 == u { print $7 }' "$WORK/passwd"; }
# The real accounts must never be reachable from here.
for tool in sudo usermod; do
    if [[ "$(PATH="$WORK/fake:$PATH" type -P "$tool")" != "$WORK/fake/$tool" ]]; then
        echo "The simulation of $tool is not active: stopping."
        exit 1
    fi
done
simulate() { # simulate SCRIPT OPTION...
    local script="$1"
    shift
    env -u ZSH -u ZDOTDIR PATH="$WORK/fake:$PATH" PASSWD_FILE="$WORK/passwd" SHELLS_FILE="$WORK/shells" \
        ZSHMGR_OMZ_REPOSITORY="$ORIGIN" ZSHMGR_STATE_DIR="$WORK/state2" "$ROOT/scripts/$script" --yes "$@"
}
fake_install() { simulate install.sh --prefix "$WORK/prefix" --no-deps --tray no --autostart no "$@"; }

accounts
check "human accounts" bash -c '
    export PASSWD_FILE="$2/passwd"; source "$1/scripts/lib/common.sh"
    [[ "$(human_accounts | cut -d " " -f 1 | sort | xargs)" == "$(printf "%s\n" bob carol root "$3" | sort | xargs)" ]]' \
    _ "$ROOT" "$WORK" "$ME"
check "installation with the default answers" fake_install
check "no login shell changes by default" equals "$(shell_of "$ME")" "$WORK/system/bash"
check "Oh My Zsh is downloaded" test -e "$HOME/.oh-my-zsh/oh-my-zsh.sh"
check "a configuration is created" grep -q 'ZSH="$HOME/.oh-my-zsh"' "$HOME/.zshrc"
check "removal" simulate uninstall.sh
check "the unmodified configuration is removed" test ! -e "$HOME/.zshrc"
check "Oh My Zsh is removed" test ! -e "$HOME/.oh-my-zsh"

echo "# mine" >"$HOME/.zshrc"
check "zsh for the current user and for bob" fake_install --default-shell yes --default-shell-users bob
check "the existing configuration is not modified" equals "$(cat "$HOME/.zshrc")" "# mine"
check "zsh is the shell of the current user" equals "$(shell_of "$ME")" "$WORK/system/zsh"
check "zsh is the shell of bob" equals "$(shell_of bob)" "$WORK/system/zsh"
check "root is not modified" equals "$(shell_of root)" "$WORK/system/bash"
check "a second installation keeps the previous shells" fake_install --default-shell yes --default-shell-users all
check "all includes root" equals "$(shell_of root)" "$WORK/system/zsh"
mkdir -p "$HOME/.oh-my-zsh/custom"
touch "$HOME/.oh-my-zsh/custom/mine.zsh"
check "zsh packages are kept while an account uses zsh" bash -c '
    export PASSWD_FILE="$2/passwd"; source <(sed "/^main /,\$d; s|^SCRIPT_DIR=.*|SCRIPT_DIR=$1/scripts|" "$1/scripts/uninstall.sh")
    [[ "$(printf "%s\n" zsh zsh-common zsh.x86_64 =app-shells/zsh-5.9 fzf | keep_used_zsh)" == fzf ]]' _ "$ROOT" "$WORK"
check "removal restores the shells" simulate uninstall.sh
check "the shell of the current user is back" equals "$(shell_of "$ME")" "$WORK/system/bash"
check "the shell of bob is back" equals "$(shell_of bob)" "$WORK/system/fish"
check "the shell of root is back" equals "$(shell_of root)" "$WORK/system/bash"
check "carol already used zsh" equals "$(shell_of carol)" "$WORK/system/zsh"
check "personal files of Oh My Zsh are kept" test -e "$HOME/.oh-my-zsh/custom/mine.zsh"
check "the personal configuration is kept" equals "$(cat "$HOME/.zshrc")" "# mine"
refute "invalid user list" "$ROOT/scripts/install.sh" --default-shell-users 'a;b'

printf '%s failures\n'  "$FAILURES"
((FAILURES == 0))
