"""LAN test peer for the SDK's UDP and HTTP examples. No files are served."""
import argparse
import ipaddress
import selectors
import socket

BODY = b"Maple2WiFi OK\n"
RESPONSE = (b"HTTP/1.0 200 OK\r\nContent-Type: text/plain\r\nContent-Length: "
            + str(len(BODY)).encode() + b"\r\nConnection: close\r\n\r\n" + BODY)


def serve(host, port=4242):
    ip = ipaddress.IPv4Address(host)
    if not ip.is_private or ip.is_unspecified or ip.is_multicast:
        raise ValueError("Choose a private LAN interface")
    with socket.socket() as tcp, socket.socket(type=socket.SOCK_DGRAM) as udp, selectors.DefaultSelector() as sel:
        for sock in (tcp, udp):
            sock.bind((host, port))
            sel.register(sock, selectors.EVENT_READ)
        tcp.listen(2)
        print(f"Listening on {host} port {port} for UDP and TCP. Ctrl+C to stop.", flush=True)
        while True:
            for key, _ in sel.select():
                if key.fileobj is udp:
                    data, peer = udp.recvfrom(1401)
                    if len(data) == 1400 and all(v == (data[0]+i) % 256 for i,v in enumerate(data)):
                        udp.sendto(data, peer)
                        print("UDP echo", peer, data[0], flush=True)
                else:
                    conn, peer = tcp.accept()
                    with conn:
                        conn.settimeout(2)
                        try:
                            data = b""
                            while len(data)<512 and b"\r\n\r\n" not in data:
                                part = conn.recv(512-len(data))
                                if not part:
                                    break
                                data += part
                            if data.startswith(b"GET /test HTTP/1.0\r\n") and b"\r\n\r\n" in data:
                                conn.sendall(RESPONSE)
                                print("HTTP test", peer, flush=True)
                        except OSError:
                            pass


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("address", help="This PC's private LAN IPv4 address")
    try:
        serve(parser.parse_args().address)
    except KeyboardInterrupt:
        pass
