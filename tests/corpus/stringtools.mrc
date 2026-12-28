; String utility aliases exercising token, case and loop features.
alias wordcount {
  echo $numtok($1-,32) words
}

alias shout {
  echo $upper($1-)
}

; Reverse a string one character at a time with a while loop.
alias reverse {
  var %i = $len($1-)
  var %out
  while (%i >= 1) {
    var %out = %out $+ $mid($1-,%i,1)
    dec %i
  }
  echo %out
}

; Count how many times a word occurs.
alias occurrences {
  echo $count($2-,$1) times
}
