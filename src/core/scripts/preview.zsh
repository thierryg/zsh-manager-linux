# Prints the prompts of a theme for the preview.
# Arguments: theme file, working directory, exit status, width.
# The output is: RS left prompt RS right prompt RS, where RS is the byte 0x1e.
emulate -R zsh
setopt prompt_subst prompt_percent
typeset -g COLUMNS=$4 LINES=24
typeset -g DISABLE_AUTO_TITLE=true POWERLEVEL9K_DISABLE_CONFIGURATION_WIZARD=true
zstyle ':omz:alpha:lib:git' async-prompt no
autoload -Uz colors add-zsh-hook is-at-least && colors
function compdef { }
for __file in $ZSH/lib/*.zsh(N); do source $__file; done
source $1
cd -q $2
function __status { return $1 }
for __hook in $chpwd_functions $precmd_functions; do
  (( $+functions[$__hook] )) && { __status $3; $__hook }
done
(( $+functions[precmd] )) && { __status $3; precmd }
print -rn -- $'\x1e'
__status $3
print -rnP -- "$PROMPT"
print -rn -- $'\x1e'
__status $3
print -rnP -- "$RPROMPT"
print -rn -- $'\x1e'
exit 0
