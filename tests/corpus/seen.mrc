; !seen tracker — records where each nick was last active in an INI file.
on *:TEXT:*:#:{
  writeini seen.ini $nick chan $chan
  writeini seen.ini $nick said $1-
}

alias seen {
  var %where = $readini(seen.ini,$1,chan)
  if (%where != $null) {
    echo $1 was last seen in %where
  }
  else {
    echo I have not seen $1
  }
}
