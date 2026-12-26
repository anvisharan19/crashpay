#!/usr/bin/env bash
# Load test on a fresh copy of the system, without the lab between the banks. Needs k6.
set -euo pipefail
cd "$(dirname "$0")/.."
source scripts/stack.sh
export BANK_B_URL=http://bank-b:8080
trap 'stop_stack 9' EXIT
start_stack 9
sql() { in_stack 9 exec -T "$1-db" psql -qtA -U crashpay -d "${1//-/_}" -c "$2"; }
sql bank-a "INSERT INTO account SELECT 'load-c' || n, 'Customer', 1000000000, 1000000000 FROM generate_series(1, 200) n"
sql bank-b "INSERT INTO account SELECT 'load-s' || n, 'Shop', 0, 0 FROM generate_series(1, 50) n"
for run in 1 2 3; do k6 run --quiet -e BANK_A=http://localhost:8291 load/pay.js; done
echo "Audit after the load:"; curl -fs http://localhost:8290/api/audit; echo
