#!/bin/sh
set -eu

input=$1
ext=${input##*.}
base=${input%.*}
symbol=${2:-$base}
output=${3:-obj/${symbol}_${ext}.inc}
mkdir -p "$(dirname "$output")"
{
    printf 'const char *%s_%s_src =\n' "$symbol" "$ext"
    sed 's/\\/\\\\/g; s/"/\\"/g; /./ s/.*/"&\\n"/' "$input"
    printf ';\n'
} > "$output"
