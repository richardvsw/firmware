"""Packs a Cardputer Zero release: install.sh, the app archive, and a signed manifest. It uploads nothing.

  python make_release.py --binary <meshtasticd> --parts <folder> --out <folder> --notes "what changed"

--parts holds lib/ (the bundled .so files) and paho-lib/ (the paho package), both taken from a working device.
The signing key is made on the first run, in <your home>/.riv-release/signing.pem. Keep it, and keep it private:
an installed app only accepts updates signed with it. Never put it in the repository or in a release.
"""
import argparse
import datetime
import gzip
import hashlib
import io
import re
import shutil
import subprocess
import sys
import tarfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
VARIANT = HERE.parent
URL = "https://github.com/richardvsw/firmware/releases/download/cardputer-zero"
ARCHIVE = "riv-meshtastic-cz.tar.gz"
PACKAGES = ("alsa-utils curl i2c-tools libcodec2-1.2 libcurl3t64-gnutls libcurl4t64 libgpiod3 libi2c0 libsdl2-2.0-0 "
            "libusb-1.0-0 libuv1t64 openssl pipewire-bin python3 python3-cryptography")


def find_openssl():
    for c in (shutil.which("openssl"), r"C:\Program Files\Git\usr\bin\openssl.exe",
              r"C:\Program Files\Git\mingw64\bin\openssl.exe"):
        if c and Path(c).exists():
            return c
    sys.exit("openssl was not found (it comes with Git for Windows)")


def private_values(repo, ref):
    """Values that must never be inside a release, read from userPrefs.jsonc. They are never printed."""
    texts = []
    local = repo / "userPrefs.jsonc"
    if local.exists():
        texts.append(local.read_text(encoding="utf-8", errors="replace"))
    if ref:
        r = subprocess.run(["git", "-C", str(repo), "show", ref + ":userPrefs.jsonc"], capture_output=True)
        if r.returncode == 0:
            texts.append(r.stdout.decode("utf-8", "replace"))
    found = {}
    for t in texts:
        for name, value in re.findall(r'^\s*"(USERPREFS_\w+)"\s*:\s*"([^"]*)"', t, re.M):
            if re.search("PASSWORD|USERNAME|ADDRESS|PSK|KEY|URL|SSID|PIN", name) and len(value) >= 5:
                found[(name, value)] = value.encode()
    return found


def scan(label, data, secrets, allow_build_paths):
    bad = ["the value of " + name for (name, _), v in secrets.items() if v in data]
    if re.search(rb"meshtastic\.org/e/#[A-Za-z0-9_-]{30,}", data):
        bad.append("a channel link")
    if re.search(rb"-----BEGIN [A-Z ]*PRIVATE KEY-----\s+[A-Za-z0-9+/=]{40,}", data):
        bad.append("a private key")
    if re.search(rb"[Cc]:[\\/]+Users[\\/]+\w", data):
        bad.append("a Windows user folder path")
    if re.search(rb"/home/(?!riv-meshtastic)[a-z][a-z0-9_-]*/", data):
        if allow_build_paths:
            print("  note: %s holds /home/<user>/ paths (allowed for this test only)" % label)
        else:
            bad.append("a /home/<user>/ path")
    return ["%s: %s" % (label, b) for b in bad]


def lf(path):
    return path.read_bytes().replace(b"\r\n", b"\n")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--binary", required=True, type=Path)
    ap.add_argument("--parts", required=True, type=Path)
    ap.add_argument("--out", required=True, type=Path)
    ap.add_argument("--notes", default="")
    ap.add_argument("--url", default=URL)
    ap.add_argument("--key", type=Path, default=Path.home() / ".riv-release" / "signing.pem")
    ap.add_argument("--secrets-ref", default="riv-cardputer-zero", help="git ref whose userPrefs.jsonc is also checked")
    ap.add_argument("--build", help="12 digits YYYYMMDDHHMM; default: now (UTC)")
    ap.add_argument("--test", action="store_true", help="a test pack: build paths in the app are only reported")
    a = ap.parse_args()
    openssl = find_openssl()
    repo = VARIANT.parents[2]

    if not a.key.exists():
        if a.test:
            sys.exit("--test needs an existing throwaway key (--key); it does not create your release key")
        a.key.parent.mkdir(parents=True, exist_ok=True)
        print("No signing key yet. Making one in %s" % a.key)
        print("openssl now asks you for a passphrase that protects it. You will need it for every release.")
        subprocess.run([openssl, "genpkey", "-algorithm", "ed25519", "-aes256", "-out", str(a.key)], check=True)
    if repo in a.key.resolve().parents:
        sys.exit("the signing key must not be inside the repository")

    build = a.build or datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%d%H%M")
    if not re.fullmatch(r"\d{12}", build):
        sys.exit("--build must be 12 digits")
    date = "%s-%s-%s %s:%s UTC" % (build[:4], build[4:6], build[6:8], build[8:10], build[10:])
    notes = " ".join(a.notes.split())

    binary = a.binary.read_bytes()
    if binary[:4] != b"\x7fELF" or int.from_bytes(binary[18:20], "little") != 183:
        sys.exit("the app file is not a 64-bit ARM program")

    # name in the archive -> (content, executable)
    files = {
        "meshtasticd": (binary, True),
        "start.sh": (lf(HERE / "start.sh"), True),
        "NOTICE.md": (lf(HERE / "NOTICE.md"), False),
        "config.yaml": (lf(VARIANT / "config.yaml"), False),
        "riv-meshtastic.desktop": (lf(VARIANT / "launcher" / "riv-meshtastic.desktop"), False),
        "icon.png": ((VARIANT / "launcher" / "icon.png").read_bytes(), False),
        "voice/voice_rx.py": (lf(VARIANT / "launcher" / "voice" / "voice_rx.py"), False),
        "VERSION": (("build=%s\ndate=%s\n" % (build, date)).encode(), False),
    }
    libs = sorted(p for p in (a.parts / "lib").iterdir() if p.is_file())
    if not libs:
        sys.exit("no libraries in %s" % (a.parts / "lib"))
    for p in libs:
        files["lib/" + p.name] = (p.read_bytes(), False)
    paho = sorted(p for p in (a.parts / "paho-lib").rglob("*") if p.is_file() and "__pycache__" not in p.parts)
    if not paho:
        sys.exit("no paho package in %s" % (a.parts / "paho-lib"))
    for p in paho:
        files["voice/lib/" + p.relative_to(a.parts / "paho-lib").as_posix()] = (p.read_bytes(), False)

    pub = subprocess.run([openssl, "pkey", "-in", str(a.key), "-pubout"], check=True, stdout=subprocess.PIPE).stdout
    pub64 = "".join(line.strip() for line in pub.decode().splitlines() if line.strip() and not line.startswith("-----"))
    script = lf(HERE / "riv-update.sh").decode()
    for token, v in (("@RELEASE_URL@", a.url), ("@PUBLIC_KEY@", pub64)):
        if "'%s'" % token not in script or "'" in v:
            sys.exit("cannot fill %s in riv-update.sh" % token)
        script = script.replace("'%s'" % token, "'%s'" % v)
    script = script.encode()
    files["update.sh"] = (script, True)

    secrets = private_values(repo, a.secrets_ref)
    print("checking %d files against %d private settings values" % (len(files), len(secrets)))
    problems = []
    for name, (data, _) in files.items():
        # Debian's and paho's own files are published as they are; their build paths are not ours
        third = name.startswith(("lib/", "voice/lib/"))
        problems += scan(name, data, secrets, a.test or third)
    if problems:
        sys.exit("NOT packed, these must not be published:\n  " + "\n  ".join(problems))

    a.out.mkdir(parents=True, exist_ok=True)
    raw = io.BytesIO()
    with tarfile.open(fileobj=raw, mode="w", format=tarfile.GNU_FORMAT) as tar:
        for name in sorted(files):
            data, executable = files[name]
            info = tarfile.TarInfo(name)
            info.size = len(data)
            info.mode = 0o755 if executable else 0o644
            info.uname = info.gname = "root"
            tar.addfile(info, io.BytesIO(data))
    packed = gzip.compress(raw.getvalue(), 9, mtime=0)
    (a.out / ARCHIVE).write_bytes(packed)
    (a.out / "install.sh").write_bytes(script)
    manifest = a.out / "manifest"
    manifest.write_bytes(("format=1\nname=riv-meshtastic-cz\nbuild=%s\ndate=%s\nfile=%s\nsize=%d\nsha256=%s\n"
                          "packages=%s\nnotes=%s\n" % (build, date, ARCHIVE, len(packed),
                                                       hashlib.sha256(packed).hexdigest(), PACKAGES, notes)).encode())
    subprocess.run([openssl, "pkeyutl", "-sign", "-inkey", str(a.key), "-rawin", "-in", str(manifest),
                    "-out", str(a.out / "manifest.sig")], check=True)
    pubfile = a.out / ".release.pub"
    # checked the way an installed app does it: with the key as it is written inside the script
    inside = re.search(rb"^PUBKEY='([^']*)'", script, re.M).group(1)
    pubfile.write_bytes(b"\n".join([b"-----BEGIN PUBLIC KEY-----", inside, b"-----END PUBLIC KEY-----", b""]))
    subprocess.run([openssl, "pkeyutl", "-verify", "-pubin", "-inkey", str(pubfile), "-rawin", "-in", str(manifest),
                    "-sigfile", str(a.out / "manifest.sig")], check=True, capture_output=True)
    pubfile.unlink()
    print("packed build %s (%.0f MB) in %s" % (build, len(packed) / 1e6, a.out))
    print("release files: install.sh, %s, manifest, manifest.sig" % ARCHIVE)
    if a.test:
        print("TEST pack: do not publish it")


if __name__ == "__main__":
    main()
