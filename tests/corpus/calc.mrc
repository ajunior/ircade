; Public calculator — responds to "!calc <expression>" in a channel.
on *:TEXT:!calc *:#:{
  msg $chan $nick $+ : $calc($2-)
}

; Private alias form for quick math from the input line.
alias c {
  echo = $calc($1-)
}
