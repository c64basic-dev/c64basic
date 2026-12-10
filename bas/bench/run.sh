#!/bin/sh
# Compile and time the benchmarks in this folder with the compiler in $C,
# out/clang/bin/c64basicc by default. Each prints its result, so the C
# compiler cannot leave its work out. A benchmark with the same program
# written by hand, NAME.c in C or NAME.cc in C++, is compiled with $CC or
# $CXX, cc and c++ by default, with -O2 as c64basicc does, and timed too.
# After each time is how many times as fast it is as a Commodore 64, in
# millions, from the times in c64.txt, as "4.4M"
C=${C:-out/clang/bin/c64basicc}
CC=${CC:-cc}
CXX=${CXX:-c++}
DIR=$(dirname "$0")
TMP=$(mktemp -d)

# Run $1 and set T to the seconds it took, and OUT to what it printed
timed() {
    s=$(date +%s.%N)
    OUT=$("$1" | tr -d '\n')
    e=$(date +%s.%N)
    T=$(echo "$e - $s" | bc)
}

# How many times as fast as a C64 the time $1 is, or nothing without one
c64x() {
    [ -n "$c64" ] && printf "%.1fM" "$(echo "$c64 / $1 / 1000000" | bc -l)"
}

printf "%-8s %9s  %-6s    %9s  %-6s  %s\n" "" "BASIC" "" "C/C++" "" "result"
for f in "$DIR"/*.bas; do
    n=$(basename "$f" .bas)
    "$C" -o "$TMP/$n" "$f" 2>/dev/null || { echo "$n: does not compile"; continue; }
    timed "$TMP/$n"
    basic=$T
    result=$OUT
    c64=$(awk -v n="$n" '$1 == n { print $2 }' "$DIR/c64.txt")
    hand=
    if [ -f "$DIR/$n.c" ]; then
        "$CC" -std=c99 -O2 -o "$TMP/$n-c" "$DIR/$n.c" && hand="$TMP/$n-c"
    elif [ -f "$DIR/$n.cc" ]; then
        "$CXX" -O2 -o "$TMP/$n-c" "$DIR/$n.cc" && hand="$TMP/$n-c"
    fi
    if [ -n "$hand" ]; then
        timed "$hand"
        same() { echo "$1" | tr -d ' ' | tr e E; }
        [ "$(same "$OUT")" = "$(same "$result")" ] || result="$result (by hand:$OUT)"
        printf "%-8s %7.3f s  %-6s    %7.3f s  %-6s  %s\n" "$n" "$basic" "$(c64x "$basic")" \
            "$T" "$(c64x "$T")" "$result"
    else
        printf "%-8s %7.3f s  %-6s    %9s  %-6s  %s\n" "$n" "$basic" "$(c64x "$basic")" "" "" "$result"
    fi
done
rm -rf "$TMP"
