"""Embed private profiles only in an out-of-tree firmware build."""
import json
import os
from pathlib import Path
import re
import sys

root, output = map(Path, sys.argv[1:])
if Path(__file__).resolve().parents[1] in output.resolve().parents:
    raise SystemExit("Use a private build directory outside the checkout")
profiles = {}
for path in sorted(root.glob("*.conf")):
    data = path.read_text(encoding="ascii")
    host = re.search(r"^remote +([^ ]+) +[0-9]+", data, re.M)[1]
    if host in profiles or any(f"<{block}>" not in data for block in ("ca","cert","key","tls-auth")):
        raise SystemExit("Invalid or duplicate VPN profile")
    profiles[host] = data
order = (root / "server.list").read_text().split()
if not profiles or not set(order) <= profiles.keys():
    raise SystemExit("Missing VPN profiles")
os.umask(0o077)
with output.open("w", encoding="ascii") as out:
    print("static const char *const vpn_profiles[] = {", file=out)
    for host in dict.fromkeys(order + list(profiles)):
        print(json.dumps(profiles[host]) + ",", file=out)
    print("};", file=out)
