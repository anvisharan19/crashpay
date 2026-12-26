#!/bin/sh
# Starts a program again whenever it dies, like a process manager would in production.
trap 'kill "$child" 2>/dev/null; exit 0' TERM INT
while true; do
    "$@" &
    child=$!
    wait "$child"
    echo "process ended with code $?, starting it again"
    if [ -f /tmp/restart_after_ms ]; then
        sleep "$(awk '{ print $1 / 1000 }' /tmp/restart_after_ms)"
        rm -f /tmp/restart_after_ms
    fi
    sleep 0.1
done
