; Minimal trivia bot — an op sets the answer, players guess with "!answer ...".
alias setq {
  hadd trivia answer $1-
  echo Answer set
}

on *:TEXT:!answer *:#:{
  if ($2- == $hget(trivia,answer)) {
    msg $chan Correct $+ , $nick $+ !
    halt
  }
  else {
    msg $chan Sorry $nick $+ , try again
  }
}
