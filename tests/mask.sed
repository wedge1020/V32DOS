# tests/mask.sed -- what changes with every build or run is masked before the screens are compared; nothing else is
s/[0-9][0-9,]* (words|word\(s\)|byte\(s\)|bytes)/N \1/g
s/Current time is .*/Current time is TT/
s/Current date is .*/Current date is DD/
s/^  (in use|free|allocatable at once) .*/  \1 N/
s/[0-9]+% full, now [0-9.]+:1/P% full, now R:1/
s/^V32DOS Version .*/V32DOS Version VER/
