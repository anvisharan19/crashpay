#!/usr/bin/env bash
# Is the Crash Lab able to find bugs? This removes one protection from CrashPay at a time
# (see breakages/) and expects the lab to notice every time.
# Builds run one after another and at most two copies run together, to keep memory use low.
set -uo pipefail
cd "$(dirname "$0")/.."
source scripts/stack.sh
work=$(mktemp -d)
names=()
for patch in breakages/*.patch; do names+=("$(basename "$patch" .patch)"); done
trap 'for i in "${!names[@]}"; do in_dir "$i" stop_stack $((i + 11)); done; rm -rf "$work"' EXIT

in_dir() {  # run a command inside the copy of the code for breakage number $1
    local name=${names[$1]}; shift
    [ -d "$work/$name" ] && (cd "$work/$name" && CRASHPAY_IMAGE="crashpay-broken-$name" LAB_STUCK_AFTER_MS=6000 "$@")
}

prepare() {
    local name=${names[$1]} dir="$work/${names[$1]}"
    mkdir -p "$dir" && git ls-files -z | xargs -0 cp --parents -t "$dir"
    # Its own build folder, so broken code can never end up in the real program.
    (cd "$dir" && git init -q . && git apply "breakages/$name.patch" && sed -i "s/id=crashpay-build/id=broken-$name/" Dockerfile) \
        && in_dir "$1" docker compose build -q crash-lab >/dev/null 2>&1 || { echo "FAILED  $name: could not build it"; return 1; }
}

check() {
    local n=$(($1 + 11)) name=${names[$1]} out="$work/${names[$1]}.txt"
    in_dir "$1" start_stack "$n" || { echo "FAILED  $name: did not start"; return 1; }
    in_dir "$1" in_stack "$n" exec -T crash-lab crash-lab run --version crashpay --count 100 >"$out" 2>/dev/null
    in_dir "$1" stop_stack "$n"
    grep -q '^TOTAL' "$out" || { echo "FAILED  $name: the lab did not finish"; return 1; }
    if grep -q '^TOTAL *0 of' "$out"; then echo "MISSED  $name"; return 1; fi
    local line; line=$(grep '^crashpay:' "$out")
    echo "CAUGHT  $name: failed $(awk '/^TOTAL/ { print $2, $3, $4 }' "$out") scenarios (${line#*runs, })"
}

status=0
for ((i = 0; i < ${#names[@]}; i++)); do prepare "$i" || status=1; done
[ $status = 0 ] || exit 1
for ((i = 0; i < ${#names[@]}; i += 2)); do
    check "$i" & first=$!
    if [ $((i + 1)) -lt ${#names[@]} ]; then check $((i + 1)) || status=1; fi
    wait "$first" || status=1
done
exit $status
