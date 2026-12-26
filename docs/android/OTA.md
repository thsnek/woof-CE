# Velqi Desktop Android updates

## Trust and channels

The standalone app and Debian ARM64 Termux desktop check the selected channel when opening Software Updates. Users can repeat the check manually. Neither needs a resident update daemon. Stable, Beta and Development are independently signed. All three initially carry 0.2.3, an early pre-alpha. The channel name describes the distribution track, not production readiness.

The clients try these HTTPS endpoints in order, replacing stable with beta or development as selected.

1. https://velqios.dev/v1/stable.json
2. https://raw.githubusercontent.com/thsnek/velqios/velqi-updates/v1/stable.json

updates.velqios.dev is not queried yet: it returned HTTP 403 on 2026-12-26 because the domain change below has not been done, and clients must not burn time on a dead endpoint. Add it as the first endpoint only after it serves the signed envelope over HTTPS. The hostname needs a domain change. On the Render static site serving velqios.dev, add updates.velqios.dev as a custom domain. In Porkbun replace the parked updates CNAME pointing to pixie.porkbun.com. Leave the apex and mail records alone.

| Type | Host | Target | TTL |
|---|---|---|---|
| CNAME | updates | velqios.dev. | 300 |

Verify domain ownership and certificate issuance in Render. Check the JSON path over HTTPS before adding it to the client endpoint list. The fallback endpoints use the same public key. If Render requires a direct service target, use the specific onrender.com hostname displayed in that service's custom domain settings.

## Wire format

Each v1 JSON envelope has two base64 strings. The payload is the exact UTF-8 JSON byte sequence signed with RSA PKCS#1 v1.5 and SHA-256. The signature is the detached signature over those bytes. Never reserialize before verification. Both clients pin the public key in ota.pem. A private signing key must stay offline.

The decoded payload carries schema 1, channel, expires (Unix seconds), and targets keyed by standalone-arm64 or termux-arm64. Each target has a matching target field, version, release_notes and built_at. Standalone includes package_name, arch, min_sdk, version_code, apk, runtime and patch objects. Termux uses artifacts.overlay. A file record contains filename, HTTPS GitHub Releases url, sha256 (lowercase hex), version and size_bytes. Full runtime also has extracted_bytes. APK version_code must increase. Keep the existing Android package and signer for future in-place upgrades.

The full archive is for first setup. An installed standalone desktop uses a patch containing Velqi files and the session entry point. Stop the desktop first. Allow enough space for a second copy of the active filesystem. The client stages a copy without following symbolic links, applies the patch, checks the staged files, then swaps directories while retaining the previous runtime. Rollback restores the prior package state. Home is separate. This patch format does not upgrade the Debian base or safely migrate between distributions. Termux snapshots cover Velqi files, not unrelated Debian packages. Native Bionic builds cannot consume the glibc overlay.

## Publishing

1. Build the Android workflow on the intended commit. Download both CI ZIPs. Compare SHA-256 against the Actions artifact digests before extraction. Check the two archive checksums. In the runtime artifact directory run bash /path/to/scripts/ota/prepare-android.sh 0.2.3. This also creates the standalone patch and runtime-assets.txt.
2. Sign the unsigned APK offline with Android build-tools apksigner, alias velqi. Supply the password through a protected local file. Run apksigner verify --verbose --print-certs and compare the SHA-256 certificate fingerprint with the one in the Android install guide. Verify package ID and version with aapt2. Never upload keystores, passwords, private keys or the unsigned build to Releases.
3. Create a draft android-v0.2.3 release on that commit. Upload the signed APK, runtime, patch, overlay and SHA-256 files. Add the signed APK filename, byte count and SHA-256 to runtime-assets.txt on one space-separated line. Verify each record against the draft asset metadata. Use new immutable filenames and tags for future releases.
4. Sign each desired channel separately. The following command illustrates a single synchronized release. For independent releases retain the unchanged records and versions, including their original URLs. Update the publishing script's synchronized version arguments accordingly before mixed-version publication.

```sh
python3 scripts/ota/sign-android.py runtime-assets.txt /secure/ota.pem feeds \
  --version 0.2.3 --code 204 --extracted "$(jq -r .runtime.extracted_bytes velqi-android-apk-manifest.json)" \
  --channel stable --notes "Android desktop and runtime fixes"
jq -r .payload feeds/stable.json | base64 -d > payload
jq -r .signature feeds/stable.json | base64 -d > signature
openssl dgst -sha256 -verify velqi/tools/ota.pem -signature signature payload
```

5. Publish the release, then check anonymous downloads and digests before publishing the three signed envelopes under v1 on the site and the velqi-updates branch. Renew metadata before the 180-day expiry. Never replace a failed artifact under an existing version. Publish a corrected higher version or use local recovery.
6. Only for legacy 0.2.1 setup, serve the plain velqi-android-apk-manifest.json at v0.2.1 and the current latest release. Its purpose is to repair old download links. Old clients cannot check the signed envelope or migrate the application ID. Keep the incompatible APK out of this legacy file.
