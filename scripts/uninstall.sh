#!/usr/bin/env bash
# Undoes the actions of install.sh, which are recorded in a journal. Personal
# configuration files are never deleted.
set -Eeuo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
# shellcheck source=scripts/lib/common.sh
source "$SCRIPT_DIR/lib/common.sh"

usage() {
    cat <<'TEXT'
Usage: uninstall.sh [options]

Options:
  --user            Remove the installation made with install.sh --user
  --keep-packages   Keep the packages added by the installation
  --purge           Also delete the backups and the preferences of Zsh Manager
  --yes             Do not ask for a confirmation
  --dry-run         Show the commands without running them
  --help            Show this help
TEXT
}

SCOPE=""
KEEP_PACKAGES=0
PURGE=0

parse_arguments() {
    while (($#)); do
        case "$1" in
            --user) SCOPE=user ;;
            --keep-packages) KEEP_PACKAGES=1 ;;
            --purge) PURGE=1 ;;
            --yes | -y) ASSUME_YES=1 ;;
            --dry-run) DRY_RUN=1 ;;
            --help | -h)
                usage
                exit 0 ;;
            *) die "Unknown option: $1 (see --help)" ;;
        esac
        shift
    done
}

# Uses the system installation, or the one of the user when it is the only one.
select_scope() {
    if [[ -n "$SCOPE" ]]; then
        set_state_directory "$SCOPE"
        return
    fi
    set_state_directory system
    [[ -e "$JOURNAL" ]] || set_state_directory user
}

# is_safe_path PATH PREFIX: the journal must not lead outside of the prefix.
is_safe_path() {
    [[ "$1" != *"/../"* && "$1" != *"/.." ]] &&
        [[ "$1" == "$2"/* || "$1" == /etc/portage/package.use/zsh-manager-linux ]]
}

stop_program() {
    local prefix="$1" pid
    while IFS= read -r pid; do
        # Only this installation is concerned, not a development build.
        if [[ "$(readlink "/proc/$pid/exe" 2>/dev/null)" == "$prefix/bin/zsh-manager"* ]]; then
            info "Stopping Zsh Manager"
            run kill "$pid" || true
        fi
    done < <(pgrep -u "$(id -u)" -x zsh-manager 2>/dev/null || true)
}

remove_files() {
    local prefix="$1" file directory
    info "Removing the files"
    while IFS= read -r file; do
        if ! is_safe_path "$file" "$prefix"; then
            warn "Ignoring an unexpected path: $file"
            continue
        fi
        [[ -e "$file" || -L "$file" ]] && run "${STATE_SUDO[@]}" rm -f -- "$file"
        # Only the directories named after the application are ours.
        directory="$(dirname -- "$file")"
        while [[ "$directory" == *"/$APP_ID"* ]]; do
            run "${STATE_SUDO[@]}" rmdir -- "$directory" 2>/dev/null || break
            directory="$(dirname -- "$directory")"
        done
    done < <(recorded file)
    if ! compgen -G "$prefix/share/applications/*.desktop" >/dev/null; then
        # The cache was created by the installation and nothing uses it anymore.
        run "${STATE_SUDO[@]}" rm -f -- "$prefix/share/applications/mimeinfo.cache"
    elif command -v update-desktop-database >/dev/null; then
        run "${STATE_SUDO[@]}" update-desktop-database -q "$prefix/share/applications" 2>/dev/null || true
    fi
}

remove_integration() {
    local file
    # The preferences page can create the same entry after the installation.
    file="${XDG_CONFIG_HOME:-$HOME/.config}/autostart/zsh-manager.desktop"
    if [[ -e "$file" ]]; then
        info "Disabling the start at login"
        run rm -f -- "$file"
    fi
}

# Gives back the previous login shells, unless they were changed again since.
restore_login_shells() {
    local user previous current
    while read -r user; do
        previous="$(recorded shell | awk -v user="$user" '$1 == user { print $2 }' | tail -n 1)"
        current="$(login_shell_of "$user")"
        [[ "$current" == */zsh ]] || continue
        if ! valid_shell "$previous"; then
            warn "The previous shell of $user is not available: $previous"
            continue
        fi
        info "Restoring the default shell of $user: $previous"
        change_login_shell "$user" "$previous" || warn "The default shell of $user was not changed."
    done < <(recorded shell | awk '{ print $1 }' | sort -u)
}

# Removes ~/.zshrc when nobody changed the file created by the installation.
remove_zshrc() {
    local sum file
    while read -r sum file; do
        [[ "$file" == "${ZDOTDIR:-$HOME}/.zshrc" && -f "$file" ]] || continue
        if [[ "$(sha256sum "$file" | cut -d ' ' -f 1)" == "$sum" ]]; then
            info "Removing $file, which was never modified"
            run rm -f -- "$file"
        else
            detail "$file was modified since the installation, so it is kept."
        fi
    done < <(recorded zshrc)
}

# Removes Oh My Zsh when the installation downloaded it, nothing personal is in
# it and no configuration needs it.
remove_oh_my_zsh() {
    local directory zshrc="${ZDOTDIR:-$HOME}/.zshrc" personal
    while IFS= read -r directory; do
        [[ -d "$directory" && "$directory" == "$HOME"/?* && "$directory" != *"/../"* ]] || continue
        if [[ "$DRY_RUN" == 0 ]] && grep -q 'oh-my-zsh\.sh' "$zshrc" 2>/dev/null; then
            warn "Oh My Zsh is kept, because $zshrc uses it: $directory"
            continue
        fi
        # Modified files, new files and local commits. The cache is not personal.
        personal="$(git -C "$directory" status --porcelain --ignored 2>/dev/null |
            grep -Ev '^!! (cache|log)/|\.zwc$|\.zcompdump' || true)"
        if [[ -z "$personal" ]]; then
            personal="$(git -C "$directory" log --oneline HEAD --not --remotes 2>&1 | head -n 5)"
        fi
        if [[ -n "$personal" ]]; then
            warn "Oh My Zsh is kept, because it contains your own files: $directory"
            continue
        fi
        info "Removing Oh My Zsh"
        run rm -rf -- "$directory"
    done < <(recorded omz)
}

# keep_used_zsh: a user whose login shell is missing could not log in anymore.
# Reads package names and drops those of zsh while an account uses it.
keep_used_zsh() {
    if awk -F: '$7 ~ /\/zsh$/ { found = 1 } END { exit !found }' "$PASSWD_FILE"; then
        grep -Ev '^(=app-shells/)?zsh([-.:]|$)' || true
    else
        cat
    fi
}

remove_recorded_packages() {
    local -a packages=() installed=()
    local package
    mapfile -t packages < <(recorded package)
    ((${#packages[@]})) || return 0
    if [[ "$KEEP_PACKAGES" == 1 ]]; then
        info "Keeping the ${#packages[@]} packages added by the installation"
        return 0
    fi
    mapfile -t installed < <(LC_ALL=C comm -12 <(printf '%s\n' "${packages[@]}" | LC_ALL=C sort -u) \
        <(list_installed_packages) | keep_used_zsh)
    ((${#installed[@]})) || return 0
    info "Packages added by the installation:"
    for package in "${installed[@]}"; do
        detail "$package"
    done
    if ask "Remove these ${#installed[@]} packages?" y; then
        remove_packages "${installed[@]}" ||
            warn "The packages were kept, because other software uses them."
    fi
}

disable_repositories() {
    local repository
    while IFS= read -r repository; do
        info "Disabling the $repository repository"
        as_root dnf config-manager --set-disabled "$repository" || true
    done < <(recorded repository)
}

purge_user_data() {
    [[ "$PURGE" == 1 ]] || return 0
    info "Deleting the backups and the preferences"
    run rm -rf -- "${XDG_DATA_HOME:-$HOME/.local/share}/$APP_ID" \
        "${XDG_CONFIG_HOME:-$HOME/.config}/$APP_ID"
}

main() {
    parse_arguments "$@"
    detect_distribution
    setup_privileges
    select_scope
    [[ -r "$JOURNAL" ]] || die "No installation was found (missing journal: $JOURNAL)."
    local prefix
    prefix="$(recorded prefix | tail -n 1)"
    if [[ -n "$prefix" ]]; then
        info "Removing Zsh Manager from $prefix"
    else
        info "Undoing an incomplete installation"
        prefix=/nonexistent
    fi
    ask "Continue?" y || die "Cancelled."

    stop_program "$prefix"
    remove_integration
    restore_login_shells
    remove_zshrc
    remove_oh_my_zsh
    remove_recorded_packages
    disable_repositories
    remove_files "$prefix"
    purge_user_data
    run "${STATE_SUDO[@]}" rm -f -- "$JOURNAL"
    run "${STATE_SUDO[@]}" rmdir -- "$STATE_DIR" 2>/dev/null || true
    info "Zsh Manager was removed. Your own configuration files were kept."
}

main "$@"
exit 0
