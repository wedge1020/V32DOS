# tests/sessname.sh -- source it: sessname N prints the file stem of a test session.
#   sessname 4 / session4 / 04 / tests/session04.txt  ->  session04       (sessions 10 and up have two digits already)
# Anything that is not a session number or name is printed as it is. issess NAME: is NAME one?
issess() { _s=${1##*/}; _s=${_s%.txt}; _s=${_s#session}; case $_s in ''|*[!0-9]*) return 1 ;; esac; }
sessname() {
    if issess "$1"; then
        _n=${_s}; [ ${#_n} -ge 2 ] || _n=0$_n
        echo "session$_n"
    else
        echo "$1"
    fi
}
