#!/usr/bin/env bash
# Link a smoke test against exactly the object produced for this rung.
# Keep aggregate returns inside LLVM; only word-sized values cross into C.
set -euo pipefail
cd "$(dirname "$0")/../.."
level=${1:?expected rung 1, 2 or 3}
case "$level" in
    1|2|3) ;;
    *) exit 2 ;;
esac

probe_module() {
    local lexed=%sal_rec_frontend_3a_3alexer_3a_3adriver_3a_3aLexResult
    local parsed=%sal_rec_frontend_3a_3aparser_3a_3adecl_3a_3aParseResult
    local checked=%sal_rec_frontend_3a_3acheck_3a_3adriver_3a_3aCheckResult
    local lexer=@sal_fn_frontend_3a_3alexer_3a_3adriver_3a_3alexSource
    local parser=@sal_fn_frontend_3a_3aparser_3a_3adecl_3a_3aparseModule
    local checker=@sal_fn_frontend_3a_3acheck_3a_3adriver_3a_3acheckSource

    grep -E '^(target triple|%sal_.* = type )' build/rung$level.ll
    echo 'declare i64 @sal_rt_list_len(i64)'
    if [[ $level = 2 ]]; then
        cat <<EOF
declare $lexed $lexer(i64, i32)
declare $parsed $parser(i64, i32)
define i64 @probe(i64 %source) {
  %lex = call $lexed $lexer(i64 %source, i32 0)
  %tokens = extractvalue $lexed %lex, 0
  %lexErrors = extractvalue $lexed %lex, 1
  %lexCount = call i64 @sal_rt_list_len(i64 %lexErrors)
  %parse = call $parsed $parser(i64 %tokens, i32 0)
  %parseErrors = extractvalue $parsed %parse, 1
  %parseCount = call i64 @sal_rt_list_len(i64 %parseErrors)
  %total = add i64 %lexCount, %parseCount
  ret i64 %total
}
EOF
    else
        cat <<EOF
declare $checked $checker(i64, i1)
define i64 @probe(i64 %source) {
  %result = call $checked $checker(i64 %source, i1 false)
  %errors = extractvalue $checked %result, 0
  %count = call i64 @sal_rt_list_len(i64 %errors)
  %symbols = extractvalue $checked %result, 1
  %empty = icmp eq i64 %symbols, 0
  %total = select i1 %empty, i64 -1, i64 %count
  ret i64 %total
}
EOF
    fi
}

flags=(-Wall -Wextra -Werror -O2)
objects=("build/rung$level.o")
if [[ $level != 1 ]]; then
    probe_module | clang "${flags[@]}" -x ir -c - -o "build/probe$level.o"
    objects+=("build/probe$level.o")
fi
clang "${flags[@]}" -std=c11 -DSAL_RUNG="$level" tests/bootstrap/rung_main.c \
    "${objects[@]}" runtime/c_shim/sal_rt_{core,collections,values,os}.c -lm -o "build/rung$level"
"build/rung$level" tests/oracle/01_arith_and_overflow.sal
