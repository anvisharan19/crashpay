#!/usr/bin/env bash
# Plays many crash scenarios on several copies of the system at once and saves every run.
#   scripts/crash_campaign.sh [SCENARIOS] [COPIES]
# The program is built once. Each running copy needs only about 100 MB of memory.
set -euo pipefail
cd "$(dirname "$0")/.."
source scripts/stack.sh
scenarios=${1:-1000}; copies=${2:-4}
each=$((scenarios / copies))
mkdir -p results/tmp

docker compose build -q crash-lab
trap 'for n in $(seq "$copies"); do stop_stack "$n" & done; wait' EXIT
for n in $(seq "$copies"); do
    (
        start_stack "$n"
        in_stack "$n" exec -T crash-lab crash-lab run --from $(((n - 1) * each + 1)) --count "$each" --json \
            > "results/tmp/part-$n.json"
    ) &
done
wait
python scripts/summarise.py results/tmp/part-*.json
