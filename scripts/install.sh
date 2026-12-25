#!/usr/bin/env bash
# Installs Zsh Manager: detects the system, installs the dependencies, builds
# and installs the program, then configures the tray icon. Every action is
# recorded in a journal that uninstall.sh uses to undo it.
set -Eeuo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
SOURCE_DIR="$(dirname -- "$SCRIPT_DIR")"
# shellcheck source=scripts/lib/common.sh
source "$SCRIPT_DIR/lib/common.sh"

usage() {
    cat <<'TEXT'
Usage: scripts/install.sh [options]

Options:
  --user            Install in ~/.local instead of /usr/local
  --prefix DIR      Install in another directory
  --no-deps         Do not install any package
  --no-tools        Skip the companion tools (fzf, zoxide, bat, eza...)
  --no-fonts        Skip the font with the Powerline symbols
  --oh-my-zsh yes|no  Download Oh My Zsh when it is missing, without asking
  --default-shell yes|no
                    Make zsh your default shell, without asking
  --default-shell-users LIST
                    Make zsh the default shell of other users: names separated
                    by commas, or all
  --tray yes|no     Start the tray icon at the end, without asking
  --autostart yes|no  Start the tray icon at login, without asking
  --with-tests      Build and run the tests before installing
  --yes             Accept the default answer to every question
  --dry-run         Show the commands without running them
  --detect          Show the detected system, then exit
  --help            Show this help
TEXT
}

PREFIX=/usr/local
SCOPE=system
WITH_DEPS=1
GROUPS_WANTED=(build runtime tools fonts)
OH_MY_ZSH=ask
OMZ_REPOSITORY="${ZSHMGR_OMZ_REPOSITORY:-https://github.com/ohmyzsh/ohmyzsh.git}"
DEFAULT_SHELL=ask
DEFAULT_SHELL_USERS=""
LOGIN_ZSH=""
TRAY=ask
AUTOSTART=ask
WITH_TESTS=0
DETECT_ONLY=0
BUILD_DIR=""

remove_group() {
    local group
    local -a kept=()
    for group in "${GROUPS_WANTED[@]}"; do
        [[ "$group" == "$1" ]] || kept+=("$group")
    done
    GROUPS_WANTED=("${kept[@]}")
}

parse_arguments() {
    while (($#)); do
        case "$1" in
            --user) PREFIX="$HOME/.local" SCOPE=user ;;
            --prefix)
                [[ "${2:-}" == /* ]] || die "--prefix needs an absolute path."
                PREFIX="${2%/}"
                shift ;;
            --no-deps) WITH_DEPS=0 ;;
            --no-tools) remove_group tools ;;
            --no-fonts) remove_group fonts ;;
            --default-shell-users)
                [[ "${2:-}" =~ ^[A-Za-z0-9_.,-]+$ ]] || die "--default-shell-users needs names or all."
                DEFAULT_SHELL_USERS="${2//,/ }"
                shift ;;
            --tray | --autostart | --oh-my-zsh | --default-shell)
                [[ "${2:-}" == yes || "${2:-}" == no ]] || die "$1 needs yes or no."
                case "$1" in
                    --tray) TRAY="$2" ;;
                    --autostart) AUTOSTART="$2" ;;
                    --oh-my-zsh) OH_MY_ZSH="$2" ;;
                    --default-shell) DEFAULT_SHELL="$2" ;;
                esac
                shift ;;
            --with-tests) WITH_TESTS=1 ;;
            --yes | -y) ASSUME_YES=1 ;;
            --dry-run) DRY_RUN=1 ;;
            --detect) DETECT_ONLY=1 ;;
            --help | -h)
                usage
                exit 0 ;;
            *) die "Unknown option: $1 (see --help)" ;;
        esac
        shift
    done
}

cleanup() {
    [[ -z "$BUILD_DIR" ]] || rm -rf -- "$BUILD_DIR"
}

on_error() {
    printf 'Error: the installation stopped (%s, line %s).\n' "$1" "$2" >&2
    printf 'Run scripts/uninstall.sh to undo the steps already done.\n' >&2
}

# RHEL, Rocky Linux and AlmaLinux provide Qt 6 headers in optional repositories.
enable_enterprise_repositories() {
    is_enterprise_linux || return 0
    if ! dnf -q repolist --enabled | grep -E '^(crb|codeready-builder)' >/dev/null; then
        info "Enabling the CodeReady Builder repository"
        if [[ "$DISTRO_ID" == rhel ]]; then
            as_root subscription-manager repos --enable \
                "codeready-builder-for-rhel-${DISTRO_VERSION%%.*}-$(uname -m)-rpms"
        else
            package_installed dnf-plugins-core || install_packages dnf-plugins-core
            as_root dnf config-manager --set-enabled crb
            record repository crb
        fi
    fi
    if ! package_installed epel-release; then
        info "Enabling the EPEL repository"
        if [[ "$DISTRO_ID" == rhel ]]; then
            install_packages "https://dl.fedoraproject.org/pub/epel/epel-release-latest-${DISTRO_VERSION%%.*}.noarch.rpm"
        else
            install_packages epel-release
        fi
    fi
}

# Portage needs these USE flags for the Qt modules.
configure_portage() {
    [[ "$DISTRO_FAMILY" == gentoo ]] || return 0
    local file=/etc/portage/package.use/zsh-manager-linux
    [[ -e "$file" ]] && return 0
    info "Setting USE flags in $file"
    if [[ "$DRY_RUN" == 1 ]]; then
        detail "[dry-run] dev-qt/qtbase concurrent gui network widgets"
        return 0
    fi
    record file "$file"
    "${SUDO[@]}" mkdir -p "$(dirname "$file")"
    printf '%s\n' "dev-qt/qtbase concurrent gui network widgets" | "${SUDO[@]}" tee "$file" >/dev/null
}

install_dependencies() {
    if [[ "$WITH_DEPS" == 0 ]]; then
        info "Skipping the packages (--no-deps)"
        return 0
    fi
    if [[ "$DISTRO_FAMILY" == unknown ]]; then
        warn "This distribution is not supported by the automatic installation of packages."
        detail "Install a C++23 compiler, CMake 3.22, Qt 6.2 (Widgets, Svg), zsh and git,"
        detail "then run this script again with --no-deps."
        exit 1
    fi

    local before after
    before="$(list_installed_packages)"
    info "Searching for packages"
    enable_enterprise_repositories
    configure_portage
    refresh_packages
    resolve_packages "${GROUPS_WANTED[@]}"
    local entry
    for entry in "${PACKAGES_UNAVAILABLE[@]}"; do
        warn "Not available in the repositories: $entry"
    done
    if ((${#PACKAGES_MISSING[@]} == 0)); then
        detail "Every available dependency is already installed."
    else
        detail "To install: ${PACKAGES_MISSING[*]}"
        ask "Install these ${#PACKAGES_MISSING[@]} packages?" y || die "Cancelled."
        install_packages "${PACKAGES_MISSING[@]}"
    fi
    if [[ "$DRY_RUN" == 0 ]]; then
        after="$(list_installed_packages)"
        local -a added
        mapfile -t added < <(LC_ALL=C comm -13 <(printf '%s\n' "$before") <(printf '%s\n' "$after"))
        record package "${added[@]}"
    fi
}

check_build_requirements() {
    detect_build_environment
    [[ "$DRY_RUN" == 1 ]] && return 0
    [[ -n "$CXX_COMPILER" ]] || die "No compiler supports C++23. GCC 12 or later is required."
    version_at_least "$CMAKE_VERSION" 3.22 ||
        die "CMake 3.22 or later is required (found: ${CMAKE_VERSION:-none})."
    version_at_least "$QT_VERSION" 6.2 ||
        die "Qt 6.2 or later is required (found: ${QT_VERSION:-none})."
    local free
    free="$(df -Pm "${TMPDIR:-/tmp}" | awk 'NR == 2 { print $4 }')"
    ((free > 300)) || die "The build needs 300 MB in ${TMPDIR:-/tmp} (available: $free MB)."
}

build_and_install() {
    info "Building with ${CXX_COMPILER:-the default compiler}, $BUILD_JOBS jobs"
    BUILD_DIR="$(mktemp -d)"
    local tests=OFF
    [[ "$WITH_TESTS" == 1 ]] && tests=ON
    run cmake -S "$SOURCE_DIR" -B "$BUILD_DIR" -G "$BUILD_GENERATOR" \
        -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$PREFIX" \
        ${CXX_COMPILER:+-DCMAKE_CXX_COMPILER="$CXX_COMPILER"} -DZSHMGR_BUILD_TESTS="$tests"
    run cmake --build "$BUILD_DIR" --parallel "$BUILD_JOBS"
    if [[ "$WITH_TESTS" == 1 ]]; then
        run ctest --test-dir "$BUILD_DIR" --parallel "$BUILD_JOBS" --output-on-failure
    fi

    info "Installing in $PREFIX"
    local -a elevate=()
    if [[ "$SCOPE" == system ]]; then
        elevate=("${SUDO[@]}")
    fi
    local share="$PREFIX/share/$APP_ID"
    # The sources can be on a file system that root cannot read, such as sshfs or
    # NFS. The user therefore prepares every file in the build directory, and
    # administrator rights are only used to copy from there.
    local stage="$BUILD_DIR/stage" file
    run env DESTDIR="$stage" cmake --install "$BUILD_DIR"
    run install -Dm755 "$SCRIPT_DIR/uninstall.sh" "$stage$share/uninstall.sh"
    run install -Dm644 "$SCRIPT_DIR/lib/common.sh" "$stage$share/lib/common.sh"
    if [[ "$DRY_RUN" == 1 ]]; then
        detail "[dry-run] copy the prepared files to $PREFIX"
    else
        local -a files
        mapfile -t files < <(cd "$stage" && find . -type f | sed 's/^\.//')
        # Record before copying: an interrupted copy can then be undone too.
        record prefix "$PREFIX"
        record file "${files[@]}"
        for file in "${files[@]}"; do
            "${elevate[@]}" install -D -m "$(stat -c %a "$stage$file")" "$stage$file" "$file"
        done
    fi

    if command -v update-desktop-database >/dev/null; then
        run "${elevate[@]}" update-desktop-database -q "$PREFIX/share/applications" || true
    fi
    if command -v gtk-update-icon-cache >/dev/null && [[ -e "$PREFIX/share/icons/hicolor/index.theme" ]]; then
        run "${elevate[@]}" gtk-update-icon-cache -qtf "$PREFIX/share/icons/hicolor" || true
    fi
}

# Downloads Oh My Zsh and creates ~/.zshrc when they do not exist yet. An
# existing configuration is never modified.
setup_oh_my_zsh() {
    local directory="${ZSH:-$HOME/.oh-my-zsh}" zshrc="${ZDOTDIR:-$HOME}/.zshrc"
    if [[ -e "$directory/oh-my-zsh.sh" ]]; then
        detail "Oh My Zsh is already installed in $directory."
    elif [[ -e "$directory" ]]; then
        warn "$directory exists but does not contain Oh My Zsh. It was not modified."
        return 0
    else
        if [[ "$OH_MY_ZSH" == ask ]]; then
            if ask "Install Oh My Zsh in $directory?" y; then OH_MY_ZSH=yes; else OH_MY_ZSH=no; fi
        fi
        [[ "$OH_MY_ZSH" == yes ]] || return 0
        info "Downloading Oh My Zsh"
        record omz "$directory"
        if ! run git clone --quiet --config core.autocrlf=false --config oh-my-zsh.remote=origin \
            --config oh-my-zsh.branch=master --branch master "$OMZ_REPOSITORY" "$directory"; then
            warn "Oh My Zsh could not be downloaded. Zsh Manager can still be used without it."
            return 0
        fi
        # zsh refuses completion files that other users can modify.
        run chmod -R go-w "$directory"
    fi
    if [[ -e "$zshrc" || -L "$zshrc" ]]; then
        grep -q 'oh-my-zsh\.sh' "$zshrc" 2>/dev/null ||
            detail "$zshrc does not load Oh My Zsh. The sanity check can propose the change."
    elif [[ "$DRY_RUN" == 1 ]]; then
        detail "[dry-run] create $zshrc from the template of Oh My Zsh"
    elif [[ -r "$directory/templates/zshrc.zsh-template" ]]; then
        info "Creating $zshrc"
        (umask 077 && sed "s|^export ZSH=.*|export ZSH=\"${directory/#$HOME/\$HOME}\"|" \
            "$directory/templates/zshrc.zsh-template" >"$zshrc")
        record zshrc "$(sha256sum "$zshrc" | cut -d ' ' -f 1) $zshrc"
    fi
}

# use_zsh_for USER: makes zsh the login shell, and records the previous one.
use_zsh_for() {
    local user="$1" previous
    previous="$(login_shell_of "$user")"
    if [[ -z "$previous" ]]; then
        warn "$user is not a local account of this computer."
    elif [[ "$previous" == */zsh ]]; then
        detail "zsh is already the default shell of $user."
    elif change_login_shell "$user" "$LOGIN_ZSH"; then
        record shell "$user $previous"
        detail "$user: $previous -> $LOGIN_ZSH"
    else
        warn "The default shell of $user was not changed."
    fi
}

# Offers zsh as the default shell of the current user, then of the other users.
configure_default_shell() {
    local me user shell answer
    local -a others=() chosen=()
    me="$(id -un)"
    if ! LOGIN_ZSH="$(login_zsh)"; then
        warn "zsh is not listed in $SHELLS_FILE, so it cannot be a default shell."
        return 0
    fi
    while read -r user shell; do
        [[ "$user" == "$me" || "$shell" == */zsh ]] || others+=("$user")
    done < <(human_accounts)

    if [[ "$(login_shell_of "$me")" != */zsh ]]; then
        if [[ "$DEFAULT_SHELL" == ask ]]; then
            if ask "Make zsh your default shell?" n; then DEFAULT_SHELL=yes; else DEFAULT_SHELL=no; fi
        fi
        [[ "$DEFAULT_SHELL" == yes ]] && chosen+=("$me")
    fi
    if [[ -z "$DEFAULT_SHELL_USERS" ]] && ((${#others[@]})) && [[ -t 0 && "$ASSUME_YES" == 0 ]]; then
        if ask "Make zsh the default shell of other users?" n; then
            detail "Users: ${others[*]}"
            read -r -p "Names separated by spaces, or all: " answer || answer=""
            DEFAULT_SHELL_USERS="${answer//,/ }"
        fi
    fi
    if [[ "$DEFAULT_SHELL_USERS" == all ]]; then
        chosen+=("${others[@]}")
    else
        read -r -a others <<<"$DEFAULT_SHELL_USERS"
        chosen+=("${others[@]}")
    fi
    ((${#chosen[@]})) || return 0
    info "Changing the default shell (used at the next login)"
    for user in "${chosen[@]}"; do
        use_zsh_for "$user"
    done
}

configure_tray() {
    local program="$PREFIX/bin/zsh-manager"
    if [[ "$DRY_RUN" == 0 ]] && pgrep -u "$(id -u)" -x zsh-manager >/dev/null 2>&1; then
        warn "An earlier version is still running. Quit it (Ctrl+Q) to use the new one."
    fi
    if [[ "$DESKTOP_NAME" == none && "$TRAY" == ask && "$AUTOSTART" == ask ]]; then
        detail "No desktop session: the tray icon can be enabled later in the preferences."
        return 0
    fi
    if [[ "$DESKTOP_NAME" == GNOME ]] && command -v gnome-extensions >/dev/null &&
        ! gnome-extensions list --enabled 2>/dev/null | grep appindicator >/dev/null; then
        warn "GNOME displays tray icons only with the AppIndicator extension:"
        detail "https://extensions.gnome.org/extension/615/appindicator-support/"
    fi

    # Decide first and act afterwards, so that both questions come together.
    if [[ "$TRAY" == ask ]]; then
        if ask "Add Zsh Manager to the system tray now?" y; then TRAY=yes; else TRAY=no; fi
    fi
    if [[ "$AUTOSTART" == ask ]]; then
        if ask "Start the tray icon each time you log in?" n; then AUTOSTART=yes; else AUTOSTART=no; fi
    fi
    if [[ "$AUTOSTART" == yes ]]; then
        local file="${XDG_CONFIG_HOME:-$HOME/.config}/autostart/zsh-manager.desktop"
        info "Enabling the tray icon at login"
        if [[ "$DRY_RUN" == 0 ]]; then
            mkdir -p "$(dirname "$file")"
            cat >"$file" <<ENTRY
[Desktop Entry]
Type=Application
Name=Zsh Manager
Comment=Zsh configuration manager (tray icon)
Exec="$program" --tray
Icon=zsh-manager
Terminal=false
X-GNOME-Autostart-enabled=true
ENTRY
        fi
        record autostart "$file"
    fi
    if [[ "$TRAY" == yes ]]; then
        if [[ "$SESSION_TYPE" == none ]]; then
            warn "No graphical session is available, so the tray icon was not started."
        else
            info "Starting the tray icon"
            if [[ "$DRY_RUN" == 0 ]]; then
                setsid "$program" --tray >/dev/null 2>&1 </dev/null &
            fi
        fi
    fi
}

main() {
    parse_arguments "$@"
    trap cleanup EXIT
    detect_distribution
    detect_desktop
    detect_build_environment
    print_detection
    [[ "$DETECT_ONLY" == 1 ]] && return 0

    trap 'on_error "${BASH_SOURCE[0]##*/}" "$LINENO"' ERR
    setup_privileges
    set_state_directory "$SCOPE"
    install_dependencies
    check_build_requirements
    build_and_install
    setup_oh_my_zsh
    configure_default_shell
    configure_tray

    info "Zsh Manager is installed"
    detail "Start it from the application menu, or run: $PREFIX/bin/zsh-manager"
    detail "To remove it, run: $PREFIX/share/$APP_ID/uninstall.sh"
    if [[ "$SCOPE" == user && ":$PATH:" != *":$PREFIX/bin:"* ]]; then
        detail "Add $PREFIX/bin to PATH to use zsh-manager-cli."
    fi
}

main "$@"
