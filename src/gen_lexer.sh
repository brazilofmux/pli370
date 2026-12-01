#!/usr/bin/env bash
set -euo pipefail
# Generate the Ragel -G2 PL/I token scanner.  ragel runs from this
# directory with relative names, so the #line directives in the output
# name the .rl relatively, not by a path on one machine.
cd "$(dirname "$0")"
ragel -G2 -o pli_lexer_gen.c pli_lexer.rl
echo "Generated: $(wc -l < pli_lexer_gen.c) lines"
