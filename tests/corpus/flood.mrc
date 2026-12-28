; Simple flood protection — counts lines per nick using a hash table and warns
; once a threshold is crossed, then resets that nick's counter.
on *:TEXT:*:#:{
  var %n = $calc($hget(flood,$nick) + 1)
  hadd flood $nick %n
  if (%n >= 3) {
    msg $chan Please slow down $+ , $nick
    hadd flood $nick 0
  }
}
