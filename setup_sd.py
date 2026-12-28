"""Provision a new Maple2WiFi microSD card. Never log or pass passwords as arguments."""
import argparse
import getpass
import hmac
from ipaddress import IPv4Address
import os
from pathlib import Path
import struct


def legacy_settings(path):
    from ota_service import parse
    _, data = parse(path.read_bytes())
    if data.startswith(b"M2W-SDCFG-01"+bytes(20)):
        raise ValueError("Choose the previous personalized installer")
    ssid, password, dns, mode, ip, mask, gw, afo, debug = struct.unpack("<33s65s16sB4s4s4s4s4s", data)
    def field(raw):
        return raw.split(b"\0",1)[0].decode("utf8")
    if mode > 2:
        raise ValueError("Unknown network mode")
    return dict(ssid=field(ssid),password=field(password),dns=field(dns),
                network=("dhcp","static","upnp")[mode],address=str(IPv4Address(ip)),
                netmask=str(IPv4Address(mask)),gateway=str(IPv4Address(gw)),
                afo=str(IPv4Address(afo)),debug_host=str(IPv4Address(debug)),
                patch_host=str(IPv4Address(debug)))


def vpn_files(folder, pairing):
    from cryptography.hazmat.primitives.ciphers.aead import AESGCM
    import re
    if not pairing:
        raise ValueError("VPN profile encryption requires a pairing key")
    cipher=AESGCM(hmac.digest(pairing,b"M2W VPN profiles v1","sha256"))
    profiles={}
    for p in sorted(folder.glob("*.conf")):
        data=p.read_text("ascii").encode("ascii")
        match=re.search(rb"^remote +([^ ]+) +[0-9]+",data,re.M)
        if (not match or match[1] in profiles or len(data)>12288 or
            any(b"<"+tag+b">" not in data for tag in (b"ca",b"cert",b"key",b"tls-auth"))):
            raise ValueError("Invalid VPN profile set")
        profiles[match[1]]=data
    order=(folder/"server.list").read_bytes().split()
    if not 1<=len(profiles)<=8 or not set(order)<=profiles.keys():
        raise ValueError("Expected one to eight VPN profiles and matching server.list")
    files={}
    for i,host in enumerate(dict.fromkeys(order+list(profiles))):
        name=f"VPN{i}.BIN"
        nonce=os.urandom(12)
        aad=("0:/M2W/"+name).encode()
        encrypted=cipher.encrypt(nonce,profiles[host],aad)
        if cipher.decrypt(nonce,encrypted,aad)!=profiles[host]:
            raise ValueError("Profile verification failed")
        files[name]=nonce+encrypted
    return files


def provision(root, values, pairing=b"", profiles=None):
    if not root.is_dir():
        raise ValueError("Select the mounted FAT32 card root")
    if pairing and (len(pairing)!=32 or not any(pairing)):
        raise ValueError("Invalid pairing key")
    if values["patches"] and not pairing:
        raise ValueError("A local patch server requires a pairing key")
    if values["ota"] and not values["patches"]:
        raise ValueError("OTA requires the local patch server")
    for key,lo,hi in (("ssid",1,32),("password",8,63)):
        text=values[key]
        if not lo<=len(text.encode())<=hi or any(c in text for c in "\0\r\n") or not text.strip("@"):
            raise ValueError("Invalid "+key)
    files=vpn_files(profiles,pairing) if profiles else {}
    ini=dict(ssid=values["ssid"],password=values["password"],pairing_key=pairing.hex(),
             network=values["network"],address=values["address"],netmask=values["netmask"],
             gateway=values["gateway"],dns=values["dns"],afo=values["afo"],
             debug=int(values["debug"]),debug_host=values["debug_host"],
             patches=int(values["patches"]),patch_host=values["patch_host"],
             ota=int(values["ota"]),vpn_profiles=len(files))
    for key in ("debug","patch"):
        if ini["debug" if key=="debug" else "patches"] and IPv4Address(ini[key+"_host"]).is_unspecified:
            raise ValueError("Missing "+key+" server address")
    files["CONFIG.INI"]=("# Replace a whole masked value to change it. Power cycle after editing.\r\n"+
                         "".join(f"{k}={v}\r\n" for k,v in ini.items())).encode("utf8")
    folder=root/"M2W"
    folder.mkdir(exist_ok=True)
    if folder.resolve().parent!=root.resolve():
        raise ValueError("M2W must be on this card")
    if any(p.name.upper() in set(files)|{"SAFE0.BIN","SAFE1.BIN","NET0.BIN","NET1.BIN"} for p in folder.iterdir()):
        raise ValueError("Existing card settings found. Edit CONFIG.INI instead.")
    for name,data in files.items():
        path=folder/name
        with path.open("xb") as f:
            f.write(data)
            f.flush()
            os.fsync(f.fileno())
        if path.read_bytes()!=data:
            raise OSError("Card verification failed")


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("card",nargs="?",type=Path)
    ap.add_argument("--legacy",type=Path,help="Previous private Direct or VPN UF2")
    ap.add_argument("--pair",type=Path,help="Path to the local server patch.key")
    ap.add_argument("--vpn",type=Path,help="Private folder containing server.list and .conf files")
    ap.add_argument("--debug-host",type=IPv4Address)
    ap.add_argument("--patch-host",type=IPv4Address)
    args=ap.parse_args()
    target=args.card or input("Pico microSD drive or mount path: ").strip().strip('"')
    if not target:
        raise ValueError("No card selected")
    root=Path(target)
    if os.name=="nt" and root.drive and not root.root:
        root=Path(root.drive+"\\")
    if not root.is_dir() or root.resolve()==Path.cwd().resolve():
        raise ValueError("Select the Pico microSD card")
    if args.legacy:
        values=legacy_settings(args.legacy)
    else:
        values=dict(ssid=input("Wi-Fi SSID: "),password=getpass.getpass("Wi-Fi password: "),
                    network="dhcp",address="0.0.0.0",netmask="0.0.0.0",gateway="0.0.0.0",
                    dns="46.101.91.123",afo="146.185.135.179",debug_host="0.0.0.0",patch_host="0.0.0.0")
    def yes(prompt):
        return input(prompt+" [y/N] ").lower().strip() in ("y","yes")
    values["debug"]=yes("Enable LAN debug logging?")
    values["patches"]=bool(args.pair) and yes("Enable paired local patch downloads?")
    values["ota"]=values["patches"] and yes("Enable wireless firmware updates from that patch server?")
    for kind,override,on in (("debug",args.debug_host,values["debug"]),("patch",args.patch_host,values["patches"])):
        key=kind+"_host"
        if override:
            values[key]=str(override)
        if on and values[key]=="0.0.0.0":
            values[key]=str(IPv4Address(input(kind+" server IPv4 address: ").strip()))
    pairing=args.pair.read_bytes() if args.pair else b""
    print("Use only the Pico card. CONFIG.INI contains plaintext until first successful boot.")
    if yes(f"Write new configuration under {root.resolve() / 'M2W'}?"):
        provision(root,values,pairing,args.vpn)
        print("Card verified. Eject safely, insert with power off and check the OLED on first boot.")


if __name__=="__main__":
    try:
        main()
    except (OSError,ValueError,ImportError) as exc:
        raise SystemExit("Setup failed. "+str(exc)) from None
