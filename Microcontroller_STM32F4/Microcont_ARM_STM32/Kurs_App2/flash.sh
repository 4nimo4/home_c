#!/bin/bash
set -u
HEX="${1:?укажи HEX}"; PORT="${2:-/dev/ttyUSB0}"
[ -f "$HEX" ] || { echo "нет файла $HEX"; exit 1; }
fuser "$PORT" >/dev/null 2>&1 && { echo "порт занят — закрой cat"; exit 1; }

stty -F "$PORT" 115200 cs8 -cstopb -parenb raw -echo

LOG=/tmp/usart.log
: > "$LOG"
cat "$PORT" >> "$LOG" &
CATTID=$!
trap 'kill $CATTID 2>/dev/null' EXIT

last_size=0
data_lines=0

show_line() {
    case "$1" in
        "OK  "*"bytes @ 0x"*)
            data_lines=$((data_lines+1))
            if [ $((data_lines % 100)) -eq 0 ]; then
                echo "  <<< $data_lines : $1"
            fi
            return 0 ;;
    esac
    echo "  <<< $1"
    return 0
}

dump_new() {   # напечатать всё, что появилось в логе с прошлого вызова
    local line
    while IFS= read -r line; do
        show_line "$line"
    done < <(tail -c +$((last_size + 1)) "$LOG")
    last_size=$(stat -c%s "$LOG")
}

wait_until() {   # $1 — подстрока, $2 — таймаут с
    local pat="$1"
    local t="${2:-5}"
    local end=$(( SECONDS + t ))
    local line found=0
    while [ $SECONDS -lt $end ]; do
        while IFS= read -r line; do
            show_line "$line"
            case "$line" in *"$pat"*) found=1 ;; esac
        done < <(tail -c +$((last_size + 1)) "$LOG")
        last_size=$(stat -c%s "$LOG")
        [ $found -eq 1 ] && return 0
        sleep 0.05
    done
    echo "  !!! таймаут, ждали '$pat'"
    return 1
}

send_line() {
    printf '%s\r\n' "$1" > "$PORT"
    sync
}

EXPECT_CRC=$(python3 - "$HEX" <<'PY'
import sys, zlib
data = b""
for line in open(sys.argv[1]):
    line = line.strip()
    if not line.startswith(':'):
        continue
    raw = bytes.fromhex(line[1:])
    n, typ = raw[0], raw[3]
    if typ == 0:
        data += raw[4:4+n]
print(f"0x{zlib.crc32(data) & 0xFFFFFFFF:08X}")
PY
)

echo ">> B1+NRST, отпусти B1"
wait_until "Waiting for data" 15 || { echo "нет баннера"; exit 1; }
echo ">> баннер получен"

sleep 0.5          # дать cat дописать Reset log
dump_new           # вывести хвост баннера (Reset log и т.д.)

n=0; first_data=1
while IFS= read -r line; do
    [ -z "$line" ] && continue
    n=$((n+1))
    send_line "$line"

    case "$line" in
        :02000004*)
            wait_until "ext linear address" 10 || { echo "TO t04 стр $n"; exit 1; } ;;
        :00000001*)
            wait_until "EOF received" 10 || { echo "TO eof стр $n"; exit 1; }
            sleep 0.5
            dump_new ;;
        :04000005*)
            wait_until "start address" 10 || { echo "TO t05 стр $n"; exit 1; } ;;
        :*)
            if [ $first_data -eq 1 ]; then
                first_data=0
                wait_until "bytes @ 0x" 30 || { echo "TO стирания"; exit 1; }
            else
                wait_until "bytes @ 0x" 10 || { echo "TO стр $n"; exit 1; }
            fi ;;
    esac

done < "$HEX"

sleep 1
dump_new

# --- сверка CRC32 ---
GOT=$(grep -a "CRC32 of application" "$LOG" | tail -1 | grep -oE '0x[0-9A-Fa-f]{8}' | head -1)
if [ -z "$GOT" ]; then
    echo "WARN: загрузчик не прислал CRC32"
elif [ "$GOT" = "$EXPECT_CRC" ]; then
    echo "CRC32 OK  : $GOT"
else
    echo "CRC32 FAIL: загрузчик=$GOT  ожидалось=$EXPECT_CRC"
fi

echo "DONE: $n строк"
