# Helpers to run several isolated copies of the whole system side by side.
# Each copy has its own containers, databases and ports.
in_stack() {  # in_stack NUMBER docker-compose-arguments...
    local n=$1; shift
    COMPOSE_PROJECT_NAME="crashpay-$n" LAB_PORT=$((8200 + n * 10)) BANK_A_PORT=$((8201 + n * 10)) \
        BANK_B_PORT=$((8202 + n * 10)) docker compose "$@"
}
start_stack() { in_stack "$1" up -d --wait >/dev/null 2>&1; }
stop_stack() { in_stack "$1" down -v >/dev/null 2>&1; }
