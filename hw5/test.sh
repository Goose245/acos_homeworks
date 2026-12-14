set -euo pipefail

cmake -S . -B build
cmake --build build

port=${1:-5050}
logs=$(mktemp -d "${TMPDIR:-/tmp}/idz5.XXXXXX")
printf 'Каталог журналов: %s\n' "$logs"

cleanup() {
    for pid in $(jobs -pr); do
        kill "$pid" 2>/dev/null || true
    done
}

trap cleanup EXIT

check_log() {
    local dir=$1 summary=$2 expected_ids=$3
    local journal="$dir/observer.log"
    local actual_ids

    grep -F "$summary" "$journal"

    grep -E 'Пришёл посетитель|занял стул|ушёл без стрижки|Приём новых посетителей закончен|Итог\.' "$journal" |
        cut -d ' ' -f 2- > "$dir/expected-server.log"

    grep '^\[' "$dir/server.log" > "$dir/actual-server.log"
    cmp "$dir/expected-server.log" "$dir/actual-server.log"

    if [[ "$expected_ids" != "-" ]]; then
        actual_ids=$(awk '/закончил стрижку посетителя/ {print $NF}' "$journal" | paste -sd ' ' -)

        if [[ "$actual_ids" != "$expected_ids" ]]; then
            printf 'Ожидался порядок [%s], получен [%s]\n' "$expected_ids" "$actual_ids" >&2
            return 1
        fi
    fi
}

run_case() {
    local name=$1 summary=$2 expected_ids=$3
    shift 3

    local count=$1 dir="$logs/$name"
    local server reader second id pid i
    local workers=()

    mkdir -p "$dir"
    printf '\nТест %s\n' "$name"

    timeout 30 ./build/server 127.0.0.1 "$port" "$@" > "$dir/server.log" &
    server=$!

    timeout 30 ./build/observer 127.0.0.1 "$port" > "$dir/observer.log" &
    reader=$!

    if [[ "$name" == reconnect ]]; then
        ./build/observer 127.0.0.1 "$port" > "$dir/before.log" &
        second=$!
    fi

    for ((id = 1; id <= count; ++id)); do
        timeout 30 ./build/barber 127.0.0.1 "$port" "$id" > "$dir/barber-$id.log" &
        workers+=("$!")
    done

    if [[ "$name" == reconnect ]]; then
        for ((i = 0; i < 100; ++i)); do
            if grep -q 'начал стрижку' "$dir/before.log"; then
                break
            fi
            sleep 0.05
        done

        grep -q 'начал стрижку' "$dir/before.log"
        kill "$second"
        wait "$second" 2>/dev/null || true

        timeout 30 ./build/observer 127.0.0.1 "$port" > "$dir/after.log" &
        second=$!
    fi

    for pid in "${workers[@]}"; do
        wait "$pid"
    done

    wait "$reader"

    if [[ "$name" == reconnect ]]; then
        wait "$second"
        cmp "$dir/observer.log" "$dir/after.log"
    fi

    wait "$server"
    check_log "$dir" "$summary" "$expected_ids"

    case "$name" in
        no_chairs)
            awk '/занял стул/ {exit 1}' "$dir/observer.log"
            ;;
        empty)
            awk '/Пришёл посетитель|начал стрижку/ {exit 1}' "$dir/observer.log"
            ;;
        closing)
            awk '
                /Приём новых посетителей закончен/ {closed = 1}
                /Пришёл посетитель/ && closed {bad = 1}
                /занял стул/ && !closed {queued++}
                /закончил стрижку посетителя/ && closed {finished++}
                END {exit !(closed && !bad && queued == 2 && finished == 3)}
            ' "$dir/observer.log"
            ;;
    esac

    printf '%s: OK\n' "$name"
}

run_case fifo 'Итог. Пришли 4, обслужены 4, ушли без места 0' \
    '1 2 3 4' 1 3 4 0 0 100 100 5000 fifo

run_case lifo 'Итог. Пришли 4, обслужены 4, ушли без места 0' \
    '1 4 3 2' 1 3 4 0 0 100 100 5000 lifo

run_case no_chairs 'Итог. Пришли 4, обслужены 1, ушли без места 3' \
    '1' 1 0 4 0 0 100 100 5000 fifo

run_case empty 'Итог. Пришли 0, обслужены 0, ушли без места 0' \
    '' 1 2 0 0 0 100 100 5000 fifo

run_case closing 'Итог. Пришли 5, обслужены 3, ушли без места 2' \
    '1 2 3' 1 2 100 100 100 800 800 500 fifo

run_case reconnect 'Итог. Пришли 8, обслужены 4, ушли без места 4' \
    '-' 2 2 8 0 0 1000 1000 5000 fifo

printf '\nВсе 6 тестов пройдены.\n'