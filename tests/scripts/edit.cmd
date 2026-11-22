# EDIT: type, newline, tab, F1 (save), the ESC menu, a discard prompt, and the file as saved
unbreak 0
kbd type "edit memo.txt\n"
until "F1=Save" timeout 600
run 30
console
kbd type "hello edit\nsecond line\tafter tab"
run 90
console
kbd key f1
run 30
console
kbd key up
kbd key left
kbd type "X"
run 20
kbd key backspace
run 10
expect console "Ln 1"
kbd type "\e"
run 20
console
kbd type "q"
run 20
console
kbd type "n"
run 20
console
kbd type "\e"
run 10
kbd type "s"
break dos_print_prompt
continue
run 6
kbd type "type memo.txt\n"
continue
run 6
console
