# tests/mask.sed -- what changes with every build or run is masked before the screens are compared; nothing else is
# a size is masked with the blanks in front of it: DIR right-aligns sizes, so the width of the gap follows the number of digits
# (TYPE.COM is 1,028 bytes in the plain build and 972 in the optimized one: two columns apart)
s/ +[0-9][0-9,]* (words|word\(s\)|byte\(s\)|bytes)/ N \1/g
s/[0-9][0-9,]* (words|word\(s\)|byte\(s\)|bytes)/N \1/g
s/Current time is .*/Current time is TT/
s/Current date is .*/Current date is DD/
s/^  (in use|free|allocatable at once) .*/  \1 N/
s/[0-9]+% full, now [0-9.]+:1/P% full, now R:1/
s/^V32DOS Version .*/V32DOS Version VER/
# Ctrl-C stops BASIC between two lines: which of the loop's lines is running when the key is polled depends on the speed of the build
s/Break in line [0-9]+/Break in line N/
