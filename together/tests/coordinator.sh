#!/usr/bin/env bash
# A copy of OpenTTD's service for invite codes on this computer, from its open source: so that the way over the internet can
# be tried without registering anything at the real one.
#   coordinator.sh start | stop       then start a game with OTTD_COORDINATOR_CS=127.0.0.1:3976 OTTD_STUN_CS=127.0.0.1:3975
set -uo pipefail
D=/opt/px/coord; R=$D/game-coordinator; mkdir -p "$D"; cd "$D"
for p in "$D"/*.pid; do [ -f "$p" ] && kill "$(cat "$p")" 2>/dev/null; rm -f "$p"; done
pkill -f "python -m game_coordinator" || true
[ "${1:-}" = stop ] && { sudo systemctl stop redis-server; exit 0; }
command -v redis-server >/dev/null && [ -d /usr/lib/python3.13/ensurepip ] || sudo DEBIAN_FRONTEND=noninteractive apt-get -qq -y install --no-install-recommends redis-server python3-venv >/dev/null
[ -d "$R" ] || git clone -q --depth 1 https://github.com/OpenTTD/game-coordinator.git "$R"
cd "$R"; [ -x .env/bin/pip ] || { rm -rf .env; python3 -m venv .env; .env/bin/pip install -q -r requirements.txt; }
sudo systemctl start redis-server; sleep 1; redis-cli flushall >/dev/null
port=12345   # the newer redis library gives up after a few seconds of silence, so it is told to wait
for a in coordinator stun turn; do
  setsid nohup .env/bin/python -m game_coordinator --db redis --redis-url "redis://localhost?socket_timeout=86400" --shared-secret test --turn-address 127.0.0.1:3974 --bind 127.0.0.1 --web-port $port --app $a > "$D/$a.log" 2>&1 &
  echo $! > "$D/$a.pid"; port=$((port + 1))
done
sleep 3; ss -ltn | grep -c "127.0.0.1:397[456]"
