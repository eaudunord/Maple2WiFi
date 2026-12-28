"""Generate authenticated synthetic profiles for the native flash model."""
from unittest.mock import patch
import setup_pico


def emit():
    blobs = {str(i): bytes([i+5])*(8000+i) for i in range(4)}
    with patch.object(setup_pico, "vpn_files", return_value=blobs):
        data = setup_pico.service_data(b"A"*32, "192.0.2.20", "192.0.2.21", True, True)
    for msg in setup_pico.messages(data, "23456789ABCDEF", "1234"):
        assert len(msg) <= 999
        print(msg.decode("ascii"))


if __name__ == "__main__":
    emit()
