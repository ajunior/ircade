; Auto-greeter — welcomes people as they join, ignores our own joins.
on *:JOIN:#:{
  if ($nick != $me) {
    msg $chan Welcome to $chan $+ , $nick $+ !
  }
}

; Remember a per-channel greeting line in an INI file.
alias setgreet {
  writeini greet.ini $chan text $1-
  echo Greeting for $chan saved
}

alias showgreet {
  echo Greeting: $readini(greet.ini,$1,text)
}
