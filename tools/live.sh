#!/bin/sh
# Manda passos ao jogo aberto com "vivo:ARQUIVO" (tools/play.py) e espera terminar. sh tools/live.sh ARQUIVO SAIDA passo passo ...
f=$1; o=$2; shift 2
echo "$@" >> "$f"; [ "$1" = fim ] && exit; n=$(wc -c < "$f" | tr -d ' ')
i=0; until grep -q "== pronto $n\|o jogo fechou" "$o" || [ $i -gt 550 ]; do sleep 1; i=$((i+1)); done
tail -n 12 "$o"
