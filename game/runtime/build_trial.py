"""Build a reviewed network trial from a stock disc. No disc images are written."""
from pathlib import Path
import argparse
import subprocess
import sys
import tempfile

import reload
from reload import Disc, HERE, sha, need

# Full SHA-256 of the 32 KiB boot area and first executable. The selected
# builder also checks its required modules. Never identify a disc by title.
PROFILES = {
    "15e2b234a7d7a0c8d22fb8f3cb8c545b855b706395681b3192ce2a37689fad1f":
        ("BombermanOnline", "katana", "Bomberman Online US - BBA TX4 DHCP DNS"),
    "48ec39bd2583218e5548d69f844dc8795d7800b48ce9b5dc4e8ef1dae5f50be6":
        ("CuldceptII", "legacy", "Culdcept II JP - BBA"),
    "033893d8072eb4e1c702f5f55328338cc93e4411911ac0d90ee8f34d81ede179":
        ("F355Challenge", "legacy", "F355 Challenge US"),
    "764f9f4d4edb0dde9ed781cd29e7ffa8b08706a29c825f90371b72f313fde10c":
        ("GolfShiyouyo2", "legacy", "Golf Shiyouyo 2 JP"),
    "be7d0e208e47cedf9ef2acd3154bf2fc6dfa7486ac8be5064d1d6116e31491c8":
        ("GundamDisc1", "katana", "Gundam Federation vs Zeon JP Disc 1"),
    "8e53e17dd5648c881005593cfb6dd173ae04a203f9ecbbe480b59390334510ce":
        ("GundamDisc2", "katana", "Gundam Federation vs Zeon JP Disc 2"),
    "ef583c8a2dfcb0361f0249476c2ef604bc70f61c0134997004b2c0024ca0fdbd":
        ("JetGrindRadio", "katana", "Jet Grind Radio US - browser"),
    "a7bf16ab5fafd3b426e5d772775e0e974a85fce39a5b5d5935c99ce4ca5bec0b":
        ("NBA2K2", "vc", "NBA 2K2 US"),
    "272c55db539884489d0ec5301eb58b74dfbda7607d5b522e55519bf764521a13":
        ("NFL2K2", "vc", "NFL 2K2 US"),
    "921577371bd6be6111563cc3cb836caa76c1a92c8726218da2c4820202254e9a":
        ("OogaBooga", "vc", "Ooga Booga US"),
    "304d6a188506e6ecd340dc2561828a81df3384f488de50f4ee5ef7b3023a769e":
        ("Outtrigger", "legacy", "Outtrigger US - BBA"),
    "da2086bd486e3d23481424e421270f04f0736958469012fc34e7b7e6375bcead":
        ("PSOv2JP", "pso", "PSO Ver.2 JP - Maple BBA RX2"),
    "5a7ce62ffb40180b968b0baede4242ebb95df5838e183fbaab5391fcd80d43b2":
        ("PSOv2PAL", "pso", "PSO Ver.2 PAL - Maple BBA RX2"),
    "e41800b25f72e969cfa3b9f0c22f4061a72488b169f6010b17f951621a4facb1":
        ("PSOv2US", "pso", "PSO Ver.2 US - Maple BBA RX2"),
    "ae4bf7a7fa65892e0e200edd7fd0a6d2591d74e9e1b71a077babac8fd25737b7":
        ("PowerStone2", "katana", "Power Stone 2 JP"),
    "27db3c778f0de8b88915b635ab58055606ba04430ee85b3fef64531730fb7b17":
        ("ProYakyuuNet", "katana", "Pro Yakyuu Team de Asobou Net JP"),
    "e2972c0101f080bc2017c7a4fce1bc055a648b80fcf610e9c53bafb15882fed7":
        ("QuakeIII", "katana", "Quake III Arena US - BBA TX4"),
    "6dc47937ee1399c5d40b344a3040a3cc381db65941da3b7abef1b7e7afa545fc":
        ("RuneJade", "ce", "Rune Jade - modem 03 + server"),
    "169f6920796904707144bc6d534f67ca7b7287b74fa8dd865f42ad9b3fa06467":
        ("SegaMarineFishing", "katana", "Sega Marine Fishing US - browser"),
    "4998d5e3db6e047f3c7ee271a5b5f5e382175e62c7c7b61135475b2572f7651b":
        ("SegaTetris", "katana", "Sega Tetris JP"),
    "659a75eba737c40b5296e77cc552ed5471ff0337ae4574551db821388b80af1a":
        ("SpeedDevilsOnline", "katana", "Speed Devils Online US"),
    "2bd3b7a193f4cc153e43972611c7d35a1592bbcbdd70a8d8252ab53a72d3006a":
        ("StarWarsRacer", "katana", "Star Wars Racer US - browser"),
    "10ba071256df1581410cc2e5af0fe7493a7307fd3bd9ff5d1502aa56b58e62fb":
        ("UnrealTournament", "ut", "Unreal Tournament US - BBA + RGB TX4"),
    "4c690ff4fddb4591155565b0d55da7663a9fcb314f8c59ead3ec099378939da7":
        ("VirtualOn", "katana", "Virtual On Oratorio Tangram JP"),
    "e90c370b0c4a17e50118276e54d5e624460c1c7c3bb8972f033a3228910f4e92":
        ("WSB2K2", "katana", "World Series Baseball 2K2 US"),
}


def build(path):
    path = Path(path).resolve()
    disc = Disc(path)
    identity = sha(disc.read(45000, 32768) + disc.get(disc.boot))
    need(identity in PROFILES, "No reviewed trial for this disc revision")
    name, family, label = PROFILES[identity]
    if family == "ut":
        _, data = reload.ut_package(path)
    elif family == "legacy":
        import legacy
        data, _ = legacy.build(disc)
    elif family == "vc":
        import vc
        data, _ = vc.build(disc)
    elif family == "ce":
        import wince
        data, _ = wince.build(disc)
    elif family == "pso":
        with tempfile.TemporaryDirectory() as tmp:
            subprocess.run([sys.executable, HERE/"pso"/"build_pal.py", path,
                            "--region", name[5:]], cwd=tmp, check=True)
            data = (Path(tmp)/(name+".m2w")).read_bytes()
    else:
        need(family == "katana", "Unknown driver")
        m = reload.plan(disc, {}, modem=True, events=True,
                        dreamkey_return=name=="SegaTetris")
        data = reload.compile_plan(m, label)
        reload.verify_plan(disc, m)
    need(data[16:48].hex() == identity and data[80:128].rstrip(b"\0").decode("ascii") == label,
         "Unexpected package identity")
    return name + ".m2w", data


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("gdi", type=Path)
    parser.add_argument("folder", type=Path, help="Directory for the generated .m2w")
    args = parser.parse_args()
    filename, blob = build(args.gdi)
    from maple_audit.catalog import inspect
    import json
    audit = inspect(Disc(args.gdi), blob)
    args.folder.mkdir(parents=True, exist_ok=True)
    out = args.folder / filename
    report = out.with_suffix(".dma.json")
    report.write_text(json.dumps(audit, indent=2), encoding="utf-8")
    out.write_bytes(blob)
    print(out, len(blob), sha(blob))
    print("Maple timing screen", report, "Flycast and hardware checks pending")
    for module, row in audit["modules"].items():
        if row["flags"]:
            print(module, ", ".join(row["flags"]))
