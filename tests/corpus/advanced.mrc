; Feature-stress script: nested identifiers, goto loops, token iteration.

; Sum a space-separated list of numbers with a goto loop.
alias sum {
  var %total = 0
  var %i = 1
  var %count = $numtok($1-,32)
  :next
  if (%i > %count) { goto done }
  var %total = $calc(%total + $gettok($1-,%i,32))
  inc %i
  goto next
  :done
  echo sum is %total
}

; Classify a number with nested $iif.
alias classify {
  echo $iif($1 < 0,negative,$iif($1 == 0,zero,positive))
}

; Join the first N tokens back together. Using $addtok to accumulate avoids the
; classic leading-space artifact of a naive "%out %token" concatenation.
alias firstwords {
  var %out
  var %i = 1
  while (%i <= $1) {
    var %out = $addtok(%out,$gettok($2-,%i,32),32)
    inc %i
  }
  echo %out $+ .
}

; Build a comma list from words.
alias commas {
  var %r = $replace($1-,$chr(32),$chr(44))
  echo %r
}
