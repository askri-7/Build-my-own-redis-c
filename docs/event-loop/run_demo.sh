#!/bin/bash
# Usage: ./run_demo.sh [1_blocking|2_nonblocking|3_select|4_epoll]   (no argument = all)
cd "$(dirname "$0")"

demos=("$@")
[ ${#demos[@]} -eq 0 ] && demos=(1_blocking 2_nonblocking 3_select 4_epoll)
port=7100

for d in "${demos[@]}"; do
    port=$((port + 1))
    gcc -Wall -O1 "$d.c" -o "$d" || exit 1

    echo "=================== $d  (port $port) ==================="
    ./"$d" $port > "$d.log" 2>&1 &
    pid=$!
    sleep 0.3

    echo "--- client side ---"
    python3 test_clients.py $port

    echo "--- server CPU while running: $(ps -p $pid -o %cpu= | tr -d ' ')% (average since start) ---"
    kill $pid 2>/dev/null
    wait $pid 2>/dev/null

    echo "--- server log ---"
    cat "$d.log"
    echo
done
