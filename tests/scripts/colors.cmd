# SETUP draws yellow on blue (fg 4, bg B in the attribute grids of `console --attrs=all`), and the normal colours come back when it ends
unbreak 0
kbd type "setup\n"
until "Repair, Volume or Erase" timeout 600
run 30
console --attrs=all
kbd type "\e"
until "Press any key" timeout 600
run 20
console --attrs=all
kbd type "k"
break dos_print_prompt
continue
run 10
console --attrs=all
