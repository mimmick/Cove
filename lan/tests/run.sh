#!/bin/bash
# Two simulated homes, each behind a router, brought together by the code service and libjuice's own relay. Needs root, ip, iptables,
# clang, and the service running on every address: cd codes; npx wrangler dev --ip 0.0.0.0 --port 8787 --var "TURN_FIXED:198.18.1.1 3479 u p"
# Two open routers have to end up direct, and every other pair relayed.
set -euo pipefail
cd "$(dirname "$0")"
O=/tmp/lan-test; mkdir -p $O; J=../third_party/libjuice
for f in $J/src/*.c; do echo "$f"; done | xargs -P "$(nproc)" -I{} sh -c "clang -O1 -w -DJUICE_STATIC -DUSE_NETTLE=0 -I$J/include/juice -I$J/include -c {} -o $O/\$(basename {}).o"
clang++ -w -DJUICE_STATIC turn.cpp $O/*.c.o -lpthread -o $O/turn
clang++ -std=c++20 -O1 -g -w -DJUICE_STATIC far.cpp ../{lan,far,web}.cpp $O/*.c.o -lpthread -o $O/far
bash homes.sh open open; $O/turn & trap "kill $!" EXIT
P="env -u HTTP_PROXY -u HTTPS_PROXY -u http_proxy -u https_proxy -u ALL_PROXY"
for m in "open open" "open strict" "strict open" "strict strict"; do
    bash homes.sh $m; rm -f /tmp/code; echo "== $m"
    # shellcheck disable=SC2086
    (ip netns exec home1 $P timeout 45 $O/far host & ip netns exec home2 $P timeout 45 $O/far guest; wait)
done
