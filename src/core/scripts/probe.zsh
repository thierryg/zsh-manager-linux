__zm_options=("${(@kv)options}")
function __zm_put { builtin print -rN -- "$1" $(( $# - 1 )) "${@:2}" }
function __zm_report {
  emulate -L zsh
  zmodload -i zsh/parameter
  builtin print -rN -- $'\x1ezsh-manager'
  __zm_put version "$ZSH_VERSION"
  __zm_put theme "$ZSH_THEME"
  __zm_put zsh "$ZSH"
  __zm_put custom "$ZSH_CUSTOM"
  __zm_put histfile "$HISTFILE"
  __zm_put histsize "$HISTSIZE"
  __zm_put savehist "$SAVEHIST"
  __zm_put plugins "${(@)plugins}"
  __zm_put path "${(@)path}"
  __zm_put options "${(@)__zm_options}"
  __zm_put aliases "${(@kv)aliases}"
  __zm_put galiases "${(@kv)galiases}"
  __zm_put saliases "${(@kv)saliases}"
  __zm_put modules "${(@k)modules}"
  __zm_put functions $#functions
}
__zm_report
