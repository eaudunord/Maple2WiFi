#!/usr/bin/env bash
# Local-only integration. Neither real credentials nor the host network are used.
set -euo pipefail
repo=$(cd "$(dirname "$0")/.." && pwd)
root="$repo/firmware/vendor/dc-picolink"
sdk=$(realpath "${PICO_SDK_PATH:?Set Pico SDK checkout}")
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
cd "$work"
umask 077
ulimit -c 0
cp "$repo/firmware/vpn_tls.h" .
export CFLAGS="-I$work -DMBEDTLS_CONFIG_FILE=\\\"vpn_tls.h\\\""
cmake -S "$sdk/lib/mbedtls" -B tls -DENABLE_PROGRAMS=OFF -DENABLE_TESTING=OFF -DMBEDTLS_FATAL_WARNINGS=OFF >/dev/null
cmake --build tls -j6 >/dev/null
openssl req -x509 -newkey rsa:2048 -nodes -keyout ca.key -out ca.crt -subj "/CN=Local Test" -days 1 2>/dev/null
for name in client server;do
    openssl req -newkey rsa:2048 -nodes -keyout "$name.key" -out "$name.csr" -subj "/CN=$name" 2>/dev/null
    printf 'basicConstraints=CA:FALSE\nkeyUsage=digitalSignature,keyEncipherment\nextendedKeyUsage=%sAuth\n' "$name" >extension
    openssl x509 -req -in "$name.csr" -CA ca.crt -CAkey ca.key -CAcreateserial -out "$name.crt" -days 1 -extfile extension 2>/dev/null
done
openvpn --genkey tls-auth ta.key
mkdir profiles ccd
echo 127.0.0.1 >profiles/server.list
echo 'iroute 10.88.0.3 255.255.255.255' >ccd/client
cat >profiles/test.conf <<EOF
client
dev tun
proto udp
remote 127.0.0.1 19091
remote-cert-tls server
auth SHA256
cipher AES-128-GCM
key-direction 1
<ca>
$(cat ca.crt)
</ca>
<cert>
$(cat client.crt)
</cert>
<key>
$(cat client.key)
</key>
<tls-auth>
$(cat ta.key)
</tls-auth>
EOF
python3 "$repo/tests/vpn_profiles.py" profiles vpn_profiles.h
lw=$sdk/lib/lwip
src=$lw/src
gcc -g -O1 -fno-strict-aliasing -Wl,--wrap=auth_check_passwd,--wrap=sifvjcomp,--wrap=vj_compress_tcp,--wrap=vj_uncompress_uncomp,--wrap=vj_uncompress_tcp -DM2W_BBA -DM2W_TIMING '-DTIMING_US=(sys_now()*1000u)' -DMAPLE_DIRECT -DM2W_VPN -DM2W_SPLIT -DSYS_LIGHTWEIGHT_PROT=0 -I. -I"$repo/firmware" \
    -I"$src/include" -I"$lw/contrib/ports/unix/port/include" -I"$root" \
    -I"$sdk/lib/mbedtls/include" '-DMBEDTLS_CONFIG_FILE="vpn_tls.h"' "$repo/tests/test_vpn.c" \
    "$src"/core/*.c "$src"/core/ipv4/*.c "$src"/netif/ethernet.c "$src"/netif/ppp/*.c \
    "$root/ovpn.c" -Ltls/library -lmbedtls -lmbedx509 -lmbedcrypto -o test
./test --no-profiles
unshare -Urnpf --mount-proc bash -e <<'END'
ip link set lo up
openvpn --local 127.0.0.1 --port 19091 --dev tun --proto udp4 --disable-dco \
    --ca ca.crt --cert server.crt --key server.key --tls-auth ta.key 0 --auth SHA256 \
    --dh none --data-ciphers AES-128-GCM --topology subnet --server 10.88.0.0 255.255.255.0 \
    --client-config-dir ccd --push 'route 10.89.0.0 255.255.255.0' >server.log 2>&1 &
for i in {1..50}; do grep -q 'Initialization Sequence Completed' server.log && break; sleep .1; done
grep -q 'Initialization Sequence Completed' server.log || { tail server.log;exit 1; }
python3 -c 'import socket;s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);s.bind(("10.88.0.1",4567));b,a=s.recvfrom(2000);s.sendto(b,a)' &
./test || { tail server.log;exit 1; }
END
