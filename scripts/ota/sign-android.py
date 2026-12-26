"""Generate Android channel envelopes from verified release file hashes."""
import argparse
import base64
import datetime
import json
from pathlib import Path
import re
import subprocess
import time

parser = argparse.ArgumentParser()
parser.add_argument("assets", type=Path, help="filename size SHA256, one file per line")
parser.add_argument("key", type=Path)
parser.add_argument("out", type=Path)
parser.add_argument("--version", required=True)
parser.add_argument("--code", required=True, type=int)
parser.add_argument("--notes", required=True)
parser.add_argument("--channel", choices=["stable", "beta", "development"], required=True)
parser.add_argument("--extracted", required=True, type=int)
args = parser.parse_args()
version = args.version
if args.code <= 203:
    parser.error("version code must exceed published build 203 so installed users can update in place")
if not re.fullmatch(r"[0-9]+([.][0-9]+){2}", version):
    parser.error("Expected a numeric release version")
args.out.mkdir(parents=True, exist_ok=True)
files = {}
for line in args.assets.read_text().splitlines():
    name, size, digest = line.split()
    if name in files or int(size) <= 0 or not re.fullmatch("[0-9a-f]{64}", digest):
        parser.error("Invalid or duplicate file record")
    files[name] = dict(filename=name, version=version, size_bytes=int(size), sha256=digest,
                       url=f"https://github.com/thsnek/velqios/releases/download/android-v{version}/{name}")
runtime = files[f"velqi-android-runtime-{version}-arm64.tar.gz"]
runtime.update(id=runtime['filename'][:-7], extracted_bytes=args.extracted)
overlay = files[f"velqi-desktop-android-{version}-arm64.tar.gz"]
patch = files[f"velqi-android-patch-{version}-arm64.tar.gz"]
# Published APK assets carry the version code suffix (e.g. -203.apk);
# accept that canonical name and the plain builder output name.
apk_name = next((n for n in (f"velqi-desktop-{version}-arm64-{args.code}.apk",
                             f"velqi-desktop-{version}-arm64.apk") if n in files), None)
if apk_name is None:
    parser.error(f"Missing signed APK asset for version {version} code {args.code}")
apk = files[apk_name]
apk["version_code"] = args.code
common = dict(version=version, release_notes=args.notes,
              built_at=datetime.datetime.now(datetime.timezone.utc).isoformat())
mobile = dict(**common, target="standalone-arm64", arch="arm64-v8a", min_sdk=29,
              package_name="dev.velqios.desktop.mobile", version_code=args.code,
              runtime=runtime, desktop_overlay=overlay, patch=patch, apk=apk)
termux = dict(**common, target="termux-arm64", artifacts=dict(overlay=overlay))
data = dict(schema=1, channel=args.channel, expires=int(time.time()) + 180*86400,
            targets={t['target']:t for t in (termux, mobile)})
raw = json.dumps(data, sort_keys=True, separators=(',', ':')).encode()
sig = subprocess.check_output(['openssl','dgst','-sha256','-sign',str(args.key)], input=raw)
def encode(b):
    return base64.b64encode(b).decode('ascii')
def write(name, value):
    (args.out/name).write_text(json.dumps(value, indent=2)+'\n')
write(args.channel+'.json', dict(payload=encode(raw),signature=encode(sig)))
if args.channel=='stable':
    # 0.2.1 parses plain JSON. Never offer an APK with a different package identity.
    write('velqi-android-apk-manifest.json',dict(**common,arch='arm64-v8a',runtime=runtime,
                                                desktop_overlay=overlay,version_code=201))
