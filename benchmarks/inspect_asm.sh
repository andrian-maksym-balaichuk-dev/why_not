#!/bin/sh
# Compares the optimized Filter<NoSink> (filter only) and Filter<DisabledSink> loops.
# Usage: benchmarks/inspect_asm.sh [compiler]   (default: c++)
set -e
cxx=${1:-c++}
dir=$(mktemp -d)
"$cxx" -std=c++23 -O3 -DNDEBUG -S -fno-asynchronous-unwind-tables -Iinclude benchmarks/WhynotBenchmark.cpp -o "$dir/b.s"
# Keep each Filter instantiation body (Mach-O/ELF symbol starts with _ZN..Filter), normalise names and labels.
for sink in NoSink DisabledSink; do
  awk -v s="$sink" '/^_+ZN[^:]*Filter/ && index($0, s) && /:/ {p=1; next} p && /^\t\.(p2align|globl|section)|^\.subsections/ {p=0} p {print}' "$dir/b.s" |
    sed -E 's/^(L|\.L)[A-Za-z_]*[0-9_]+/L/; s/(L|\.L)(BB|bb)[0-9_]+/L/g; s/;.*$//' |
    grep -v '^$' > "$dir/$sink.s"
  echo "$sink: $(grep -c '^[[:space:]]' "$dir/$sink.s") instruction/directive lines"
done
if diff -q "$dir/NoSink.s" "$dir/DisabledSink.s" >/dev/null; then echo "IDENTICAL after normalization"; else diff "$dir/NoSink.s" "$dir/DisabledSink.s" | head -40; fi
