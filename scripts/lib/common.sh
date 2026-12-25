#!/usr/bin/env bash
# Functions shared by install.sh and uninstall.sh: messages, detection of the
# system, package management and installation journal. This file is sourced.

readonly APP_ID="zsh-manager-linux"
OS_RELEASE_FILE="${OS_RELEASE_FILE:-/etc/os-release}" # Replaced by the tests.
DRY_RUN="${DRY_RUN:-0}"
ASSUME_YES="${ASSUME_YES:-0}"
SUDO=()

# ---- Messages ---------------------------------------------------------------

info() { printf '==> %s\n' "$*"; }
detail() { printf '    %s\n' "$*"; }
warn() { printf 'Warning: %s\n' "$*" >&2; }
die() {
    printf 'Error: %s\n' "$*" >&2
    exit 1
}

# ask QUESTION DEFAULT(y|n): returns 0 for yes. Uses the default when the
# session is not interactive or when --yes was given.
ask() {
    local question="$1" default="$2" answer hint="[y/N]"
    [[ "$default" == y ]] && hint="[Y/n]"
    if [[ "$ASSUME_YES" == 1 || ! -t 0 ]]; then
        answer="$default"
    else
        read -r -p "$question $hint " answer || answer="$default"
        answer="${answer:-$default}"
    fi
    [[ "$answer" =~ ^[YyOo] ]]
}

# run COMMAND...: executes a command, or displays it in dry-run mode.
run() {
    if [[ "$DRY_RUN" == 1 ]]; then
        printf '    [dry-run]'
        printf ' %q' "$@"
        printf '\n'
    else
        "$@"
    fi
}

# as_root COMMAND...: same as run, with administrator rights.
as_root() { run "${SUDO[@]}" "$@"; }

setup_privileges() {
    if ((EUID == 0)); then
        if [[ -n "${SUDO_USER:-}" && "${SUDO_USER}" != root ]]; then
            die "Run this script as a regular user. It calls sudo only when needed."
        fi
        SUDO=()
    elif command -v sudo >/dev/null; then
        SUDO=(sudo)
    elif command -v doas >/dev/null; then
        SUDO=(doas)
    else
        SUDO=(false) # Every privileged step then fails with a clear message.
        warn "Neither sudo nor doas is installed: only --user --no-deps can work."
    fi
}

# ---- Detection --------------------------------------------------------------

# Sets DISTRO_ID, DISTRO_NAME, DISTRO_VERSION, DISTRO_CODENAME and
# DISTRO_FAMILY (debian, fedora, suse, arch, gentoo, alpine or unknown).
detect_distribution() {
    DISTRO_ID=unknown DISTRO_NAME=Linux DISTRO_VERSION="" DISTRO_CODENAME="" DISTRO_FAMILY=unknown
    local key value like="" id
    if [[ -r "$OS_RELEASE_FILE" ]]; then
        # The file is parsed, not sourced: it must not run code.
        while IFS='=' read -r key value; do
            value="${value%\"}" value="${value#\"}"
            value="${value%\'}" value="${value#\'}"
            case "$key" in
                ID) DISTRO_ID="$value" ;;
                ID_LIKE) like="$value" ;;
                PRETTY_NAME) DISTRO_NAME="$value" ;;
                VERSION_ID) DISTRO_VERSION="$value" ;;
                VERSION_CODENAME) DISTRO_CODENAME="$value" ;;
            esac
        done <"$OS_RELEASE_FILE"
    fi
    for id in $DISTRO_ID $like; do
        case "$id" in
            debian | ubuntu | linuxmint) DISTRO_FAMILY=debian ;;
            fedora | rhel | centos) DISTRO_FAMILY=fedora ;;
            suse | opensuse | opensuse-* | sles) DISTRO_FAMILY=suse ;;
            arch) DISTRO_FAMILY=arch ;;
            gentoo) DISTRO_FAMILY=gentoo ;;
            alpine) DISTRO_FAMILY=alpine ;;
            *) continue ;;
        esac
        break
    done
}

# True for Red Hat Enterprise Linux and its rebuilds, which need extra
# repositories and a newer compiler.
is_enterprise_linux() {
    [[ "$DISTRO_FAMILY" == fedora && "$DISTRO_ID" != fedora ]]
}

# Sets DESKTOP_NAME and SESSION_TYPE. When the variables of the session are
# missing (SSH, console), running processes and installed sessions are used.
detect_desktop() {
    local name="${XDG_CURRENT_DESKTOP:-${DESKTOP_SESSION:-}}" pair
    if [[ -z "$name" ]] && command -v pgrep >/dev/null; then
        for pair in gnome-shell:GNOME plasmashell:KDE cinnamon:X-Cinnamon xfce4-session:XFCE \
            mate-session:MATE lxqt-session:LXQt budgie-panel:Budgie sway:sway Hyprland:Hyprland; do
            if pgrep -u "$(id -u)" -x "${pair%%:*}" >/dev/null 2>&1; then
                name="${pair##*:}"
                break
            fi
        done
    fi
    case "${name,,}" in
        *gnome* | *unity*) DESKTOP_NAME=GNOME ;;
        *kde* | *plasma*) DESKTOP_NAME=KDE ;;
        *cinnamon*) DESKTOP_NAME=Cinnamon ;;
        *xfce*) DESKTOP_NAME=XFCE ;;
        *mate*) DESKTOP_NAME=MATE ;;
        *lxqt*) DESKTOP_NAME=LXQt ;;
        *budgie*) DESKTOP_NAME=Budgie ;;
        "") DESKTOP_NAME=none ;;
        *) DESKTOP_NAME="$name" ;;
    esac
    SESSION_TYPE="${XDG_SESSION_TYPE:-}"
    if [[ -z "$SESSION_TYPE" ]]; then
        if [[ -n "${WAYLAND_DISPLAY:-}" ]]; then
            SESSION_TYPE=wayland
        elif [[ -n "${DISPLAY:-}" ]]; then
            SESSION_TYPE=x11
        else
            SESSION_TYPE=none
        fi
    fi
}

# compiler_works COMMAND: checks that it compiles C++23 with std::expected.
compiler_works() {
    local compiler="$1" directory status=1
    command -v "$compiler" >/dev/null || return 1
    directory="$(mktemp -d)"
    printf '#include <expected>\nint main() { std::expected<int, int> v = 0; return *v; }\n' \
        >"$directory/test.cpp"
    "$compiler" -std=c++23 -fsyntax-only "$directory/test.cpp" 2>/dev/null && status=0
    rm -rf -- "$directory"
    return "$status"
}

# Sets CXX_COMPILER to the first usable compiler, or to an empty string.
detect_compiler() {
    local candidate
    CXX_COMPILER=""
    for candidate in ${CXX:+"$CXX"} g++ g++-15 g++-14 g++-13 g++-12 \
        /opt/rh/gcc-toolset-{15,14,13,12}/root/usr/bin/g++; do
        if compiler_works "$candidate"; then
            CXX_COMPILER="$(command -v "$candidate")"
            return 0
        fi
    done
    return 1
}

# Sets MACHINE, CPU_COUNT, MEMORY_MB, BUILD_JOBS, CMAKE_VERSION, QT_VERSION and
# BUILD_GENERATOR.
detect_build_environment() {
    MACHINE="$(uname -m)"
    CPU_COUNT="$(nproc 2>/dev/null || echo 1)"
    MEMORY_MB="$(awk '/MemAvailable/ { print int($2 / 1024) }' /proc/meminfo 2>/dev/null || echo 2048)"
    MEMORY_MB="${MEMORY_MB:-2048}"
    # One compiler process needs up to 1.5 GB: too many would exhaust the memory.
    BUILD_JOBS=$((MEMORY_MB / 1536))
    ((BUILD_JOBS > CPU_COUNT)) && BUILD_JOBS="$CPU_COUNT"
    ((BUILD_JOBS < 1)) && BUILD_JOBS=1
    CMAKE_VERSION=""
    if command -v cmake >/dev/null; then
        CMAKE_VERSION="$(cmake --version | awk 'NR == 1 { print $3 }')"
    fi
    local qmake
    QT_VERSION=""
    for qmake in qmake6 qmake-qt6 /usr/lib/qt6/bin/qmake /usr/lib64/qt6/bin/qmake; do
        if command -v "$qmake" >/dev/null; then
            QT_VERSION="$("$qmake" -query QT_VERSION 2>/dev/null || true)"
            break
        fi
    done
    BUILD_GENERATOR="Unix Makefiles"
    if command -v ninja >/dev/null || command -v ninja-build >/dev/null; then
        BUILD_GENERATOR=Ninja
    fi
    detect_compiler || true
}

# version_at_least ACTUAL REQUIRED
version_at_least() {
    [[ -n "$1" && "$(printf '%s\n%s\n' "$2" "$1" | sort -V | head -n 1)" == "$2" ]]
}

print_detection() {
    info "Detected system"
    detail "Distribution : $DISTRO_NAME (family: $DISTRO_FAMILY)"
    detail "Desktop      : $DESKTOP_NAME ($SESSION_TYPE session)"
    detail "Machine      : $MACHINE, $CPU_COUNT processors, $MEMORY_MB MB of memory available"
    detail "C++ compiler : ${CXX_COMPILER:-none with C++23 support}"
    detail "CMake        : ${CMAKE_VERSION:-not installed}"
    detail "Qt 6         : ${QT_VERSION:-not installed}"
    detail "Build        : $BUILD_GENERATOR, $BUILD_JOBS parallel jobs"
}

# ---- Packages ---------------------------------------------------------------

# package_list GROUP: prints the packages of a group (build, runtime, tools or
# fonts), one per line. "a|b" accepts any of the names that is already
# installed, "a>b" always prefers the first name that the distribution has.
package_list() {
    local group="$1"
    case "$DISTRO_FAMILY:$group" in
        debian:build) echo build-essential "g++-14>g++-13>g++-12" cmake ninja-build pkg-config \
            qt6-base-dev "qt6-svg-dev|libqt6svg6-dev" libgl-dev ;;
        debian:runtime) echo zsh git ca-certificates man-db less xdg-utils "pkexec|policykit-1" ;;
        debian:tools) echo fzf zoxide bat "eza|exa" fd-find ripgrep tree jq ;;
        debian:fonts) echo fonts-powerline ;;

        fedora:build)
            is_enterprise_linux && [[ "${DISTRO_VERSION%%.*}" == 9 ]] &&
                echo "gcc-toolset-14-gcc-c++>gcc-toolset-13-gcc-c++>gcc-toolset-12-gcc-c++"
            echo gcc-c++ cmake "ninja-build|make" pkgconf-pkg-config qt6-qtbase-devel qt6-qtsvg-devel ;;
        fedora:runtime) echo zsh git ca-certificates man-db less xdg-utils polkit shadow-utils ;;
        fedora:tools) echo fzf zoxide bat eza fd-find ripgrep tree jq ;;
        fedora:fonts) echo powerline-fonts ;;

        suse:build) echo "gcc14-c++>gcc13-c++>gcc12-c++>gcc-c++" cmake "ninja|make" "pkgconf-pkg-config|pkg-config" \
            qt6-base-devel qt6-svg-devel ;;
        suse:runtime) echo zsh git-core ca-certificates man less xdg-utils "pkexec|polkit" shadow ;;
        suse:tools) echo fzf zoxide bat eza fd ripgrep tree jq ;;
        suse:fonts) echo powerline-fonts ;;

        arch:build) echo gcc cmake ninja pkgconf qt6-base qt6-svg ;;
        arch:runtime) echo zsh git ca-certificates man-db less xdg-utils polkit shadow ;;
        arch:tools) echo fzf zoxide bat eza fd ripgrep tree jq ;;
        arch:fonts) echo powerline-fonts ;;

        gentoo:build) echo "dev-build/cmake|dev-util/cmake" "dev-build/ninja|dev-util/ninja" \
            virtual/pkgconfig dev-qt/qtbase dev-qt/qtsvg:6 ;;
        gentoo:runtime) echo app-shells/zsh dev-vcs/git app-misc/ca-certificates sys-apps/man-db \
            sys-apps/less x11-misc/xdg-utils sys-auth/polkit sys-apps/shadow ;;
        gentoo:tools) echo app-shells/fzf app-shells/zoxide sys-apps/bat sys-apps/eza sys-apps/fd \
            sys-apps/ripgrep app-text/tree app-misc/jq ;;
        gentoo:fonts) echo media-fonts/powerline-symbols ;;

        alpine:build) echo g++ cmake samurai pkgconf qt6-qtbase-dev qt6-qtsvg-dev linux-headers ;;
        alpine:runtime) echo zsh git ca-certificates mandoc zsh-doc less xdg-utils polkit shadow ;;
        alpine:tools) echo fzf zoxide bat eza fd ripgrep tree jq ;;
        alpine:fonts) echo font-jetbrains-mono-nerd ;;
    esac | tr ' ' '\n' | sed '/^$/d'
}

# Refreshes the package index when the package manager does not do it itself.
refresh_packages() {
    case "$DISTRO_FAMILY" in
        debian) as_root apt-get update || warn "Some repositories could not be refreshed." ;;
        arch)
            # Refreshing without upgrading would leave Arch partially upgraded.
            compgen -G '/var/lib/pacman/sync/*.db' >/dev/null || as_root pacman -Sy ;;
        suse) as_root zypper --non-interactive refresh ;;
        alpine) as_root apk update ;;
    esac
}

package_installed() {
    case "$DISTRO_FAMILY" in
        debian) [[ "$(dpkg-query -W -f '${db:Status-Status}' "$1" 2>/dev/null)" == installed ]] ;;
        fedora | suse) rpm -q --whatprovides "$1" >/dev/null 2>&1 ;;
        arch) pacman -Q "$1" >/dev/null 2>&1 ;;
        gentoo)
            local atom="${1%%:*}"
            compgen -G "/var/db/pkg/${atom}-[0-9]*" >/dev/null ;;
        alpine) apk info -e "$1" >/dev/null 2>&1 ;;
        *) return 1 ;;
    esac
}

package_available() {
    case "$DISTRO_FAMILY" in
        debian)
            # apt reads "g++-14" as a regular expression, so the name is compared.
            LC_ALL=C apt-cache policy "$1" 2>/dev/null | awk -v name="$1:" '
                /^[^ ]/ { current = $0 }
                current == name && $1 == "Candidate:" { found = ($2 != "(none)") }
                END { exit !found }' ;;
        fedora)
            # The first query downloads the index: a network error is retried.
            local found
            found="$(dnf -q repoquery --whatprovides "$1" 2>/dev/null)" ||
                found="$(dnf -q repoquery --whatprovides "$1")" || return 1
            [[ -n "$found" ]] ;;
        suse) zypper --non-interactive --no-refresh search --match-exact --provides "$1" >/dev/null 2>&1 ;;
        arch) pacman -Si "$1" >/dev/null 2>&1 ;;
        gentoo) [[ -d "$(portageq get_repo_path / gentoo 2>/dev/null)/${1%%:*}" ]] ;;
        alpine) [[ -n "$(apk search -e "$1" 2>/dev/null)" ]] ;;
        *) return 1 ;;
    esac
}

# resolve_packages GROUP...: sets PACKAGES_MISSING and PACKAGES_UNAVAILABLE.
resolve_packages() {
    PACKAGES_MISSING=() PACKAGES_UNAVAILABLE=()
    local group entry name found
    local -a names
    for group in "$@"; do
        while IFS= read -r entry; do
            # A versioned compiler is useless when an installed one is suitable.
            [[ "$entry" == *g++*">"* || "$entry" == *c++*">"* ]] && [[ -n "${CXX_COMPILER:-}" ]] && continue
            IFS='|>' read -r -a names <<<"$entry"
            found=0
            if [[ "$entry" == *">"* ]]; then
                for name in "${names[@]}"; do
                    if package_installed "$name"; then
                        found=1
                    elif package_available "$name"; then
                        PACKAGES_MISSING+=("$name")
                        found=1
                    fi
                    ((found)) && break
                done
                ((found)) || PACKAGES_UNAVAILABLE+=("$entry")
                continue
            fi
            for name in "${names[@]}"; do
                if package_installed "$name"; then
                    found=1
                    break
                fi
            done
            ((found)) && continue
            for name in "${names[@]}"; do
                if package_available "$name"; then
                    PACKAGES_MISSING+=("$name")
                    found=1
                    break
                fi
            done
            ((found)) || PACKAGES_UNAVAILABLE+=("$entry")
        done < <(package_list "$group")
    done
}

install_packages() {
    case "$DISTRO_FAMILY" in
        debian) as_root env DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends "$@" ;;
        fedora) as_root dnf install -y "$@" ;;
        suse) as_root zypper --non-interactive install --no-recommends "$@" ;;
        arch) as_root pacman -S --needed --noconfirm "$@" ;;
        gentoo) as_root emerge --noreplace --quiet-build "$@" ;;
        alpine) as_root apk add "$@" ;;
        *) return 1 ;;
    esac
}

# Prints the installed packages. The difference before and after an
# installation also contains the dependencies that were pulled in.
list_installed_packages() {
    case "$DISTRO_FAMILY" in
        debian) dpkg-query -W -f '${db:Status-Status} ${binary:Package}\n' | sed -n 's/^installed //p' ;;
        fedora | suse) rpm -qa --qf '%{NAME}.%{ARCH}\n' ;;
        arch) pacman -Qq ;;
        gentoo) (cd /var/db/pkg && printf '=%s\n' */*) ;;
        alpine) cat /etc/apk/world ;; # apk removes unused dependencies itself.
    esac | LC_ALL=C sort -u
}

# remove_packages PACKAGE...: refuses to remove anything that something else needs.
remove_packages() {
    local extra
    case "$DISTRO_FAMILY" in
        debian)
            extra="$(LC_ALL=C apt-get -s remove "$@" 2>/dev/null | awk '/^Remv/ { print $2 }' |
                LC_ALL=C sort -u | LC_ALL=C comm -23 - <(printf '%s\n' "${@%%:*}" | LC_ALL=C sort -u))"
            if [[ -n "$extra" ]]; then
                warn "These packages now depend on them: ${extra//$'\n'/ }"
                return 1
            fi
            as_root apt-get remove -y "$@" ;;
        fedora | suse) as_root rpm -e "$@" ;;
        arch) as_root pacman -R --noconfirm "$@" ;;
        gentoo) as_root emerge --depclean "$@" ;;
        alpine) as_root apk del "$@" ;;
        *) return 1 ;;
    esac
}

# ---- Installation journal ---------------------------------------------------

# set_state_directory SCOPE(system|user)
set_state_directory() {
    if [[ "$1" == user ]]; then
        STATE_DIR="${XDG_STATE_HOME:-$HOME/.local/state}/$APP_ID"
        STATE_SUDO=()
    else
        STATE_DIR="${ZSHMGR_STATE_DIR:-/var/lib/$APP_ID}"
        STATE_SUDO=("${SUDO[@]}")
    fi
    JOURNAL="$STATE_DIR/journal"
}

# record KIND VALUE...: adds lines to the journal at once, so an interrupted
# installation can still be undone.
record() {
    local kind="$1" value
    shift
    (($#)) || return 0
    if [[ "$DRY_RUN" == 1 ]]; then
        return 0
    fi
    "${STATE_SUDO[@]}" mkdir -p "$STATE_DIR"
    for value in "$@"; do
        if ! grep -qxF -- "$kind $value" "$JOURNAL" 2>/dev/null; then
            printf '%s %s\n' "$kind" "$value"
        fi
    done | "${STATE_SUDO[@]}" tee -a "$JOURNAL" >/dev/null
}

# recorded KIND: prints the recorded values.
recorded() {
    [[ -r "$JOURNAL" ]] || return 0
    sed -n "s/^$1 //p" "$JOURNAL"
}

# ---- Login shells -------------------------------------------------------------

PASSWD_FILE="${PASSWD_FILE:-/etc/passwd}" # Both are replaced by the tests.
SHELLS_FILE="${SHELLS_FILE:-/etc/shells}"

# valid_shell PATH: only the shells listed by the administrator are accepted.
valid_shell() {
    [[ "$1" == /* && -x "$1" ]] && grep -qxF -- "$1" "$SHELLS_FILE" 2>/dev/null
}

# Prints the path of zsh that can be used as a login shell.
login_zsh() {
    local path
    for path in /usr/bin/zsh /bin/zsh $(grep -E '^/.*/zsh$' "$SHELLS_FILE" 2>/dev/null); do
        if valid_shell "$path"; then
            printf '%s\n' "$path"
            return 0
        fi
    done
    return 1
}

# login_shell_of USER
login_shell_of() {
    awk -F: -v user="$1" '$1 == user { print ($7 == "" ? "/bin/sh" : $7); exit }' "$PASSWD_FILE"
}

# Prints the accounts of people: "name shell". Service accounts are left out.
human_accounts() {
    awk -F: -v self="$(id -u)" '
        ($3 == self || $3 == 0 || ($3 >= 1000 && $3 < 60000)) && $7 !~ /(nologin|false|sync)$/ {
            print $1, ($7 == "" ? "/bin/sh" : $7)
        }' "$PASSWD_FILE"
}

# change_login_shell USER SHELL
change_login_shell() {
    local user="$1" shell="$2"
    if [[ "${SUDO[*]:-}" == false && "$user" == "$(id -un)" ]]; then
        run chsh -s "$shell" # Without sudo, a user can still change their own shell.
    elif command -v usermod >/dev/null || [[ -x /usr/sbin/usermod ]]; then
        as_root usermod --shell "$shell" "$user"
    else
        as_root chsh -s "$shell" "$user"
    fi
}
