#!/bin/sh
# Compile and time the benchmarks in this folder with the compiler in $C,
# out/clang/bin/c64basicc by default. Each prints its result, so the C
# compiler cannot leave its work out. A benchmark with the same program
# written by hand, NAME.c in C or NAME.cc in C++, is compiled with $CC or
# $CXX, cc and c++ by default, with -O2 as c64basicc does, and timed too;
# the last column is how many times as long the BASIC takes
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

printf "%-8s %9s %9s %7s  %s\n" "" "BASIC" "by hand" "times" "result"
for f in "$DIR"/*.bas; do
    n=$(basename "$f" .bas)
    "$C" -o "$TMP/$n" "$f" 2>/dev/null || { echo "$n: does not compile"; continue; }
    timed "$TMP/$n"
    basic=$T
    result=$OUT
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
        printf "%-8s %7.3f s %7.3f s %7.1f  %s\n" "$n" "$basic" "$T" \
            "$(echo "$basic / $T" | bc -l)" "$result"
    else
        printf "%-8s %7.3f s %9s %7s  %s\n" "$n" "$basic" "" "" "$result"
    fi
done
rm -rf "$TMP"
