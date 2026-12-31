#!/usr/bin/env bash
# Runs a command on a computer that has no internet but the one of internet.py:  with-internet.sh <folder of that internet> <command>...
# It gets a network, names and certificates of its own, so nothing outside is reached and nothing outside notices. Needs no rights of the administrator. Screens (DISPLAY) work as usual.
set -u; H=$(cd "$(dirname "$0")" && pwd); F=$(cd "$1" && pwd); shift
names="github.com release-assets.githubusercontent.com www.openttd.org binaries.openttd.org bananas-cdn.openttd.org content.openttd.org"
if [ ! -f "$F/tls/server.crt" ]; then mkdir -p "$F/tls"; (cd "$F/tls"
	openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes -days 3650 -subj "/CN=internet of the tests" -keyout ca.key -out ca.crt
	openssl req -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes -subj "/CN=github.com" -keyout server.key -out server.csr
	openssl x509 -req -in server.csr -CA ca.crt -CAkey ca.key -days 3650 -extfile <(echo "subjectAltName=$(printf 'DNS:%s,' $names | sed 's/,$//')") -out server.crt) 2> /dev/null; fi
echo "127.0.0.1 localhost $names" > "$F/hosts"
exec unshare -Urnm --kill-child --fork --pid --mount-proc bash -c 'F=$1; H=$2; shift 2; ip link set lo up; mount --bind "$F/hosts" /etc/hosts; mount --bind "$F/tls/ca.crt" /etc/ssl/certs/ca-certificates.crt
	python3 "$H/internet.py" "$F" 2>> "$F/log" & for _ in $(seq 50); do (exec 3<> /dev/tcp/127.0.0.1/443) 2> /dev/null && break; sleep .1; done
	"$@"' - "$F" "$H" "$@"
