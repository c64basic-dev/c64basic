#!/bin/sh
# Compile and time the benchmarks in this folder with the compiler in $C,
# out/clang/bin/c64basicc by default. Each prints its result, so the C
# compiler cannot leave its work out
C=${C:-out/clang/bin/c64basicc}
DIR=$(dirname "$0")
TMP=$(mktemp -d)
for f in "$DIR"/*.bas; do
    n=$(basename "$f" .bas)
    "$C" -o "$TMP/$n" "$f" 2>/dev/null || { echo "$n: does not compile"; continue; }
    s=$(date +%s.%N)
    out=$("$TMP/$n" | tr -d '\n')
    e=$(date +%s.%N)
    printf "%-8s %6.3f s  %s\n" "$n" "$(echo "$e - $s" | bc)" "$out"
done
rm -rf "$TMP"
