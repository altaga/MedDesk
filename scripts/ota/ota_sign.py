"""Signs device firmware for update from the gateway. Runs on the build PC; needs `cryptography`.

    python scripts/ota/ota_sign.py keygen          creates the signing key (once) and writes the public key headers
    python scripts/ota/ota_sign.py pack <product>  after `pio run`: writes the signed .mdota package

Products: m5core2-accel, ttgo-spo2, ttgo-ecg.

The private key is stored outside the repository (~/.meddesk/ota_private.pem). Whoever has it can
install firmware on the device; it never goes to the gateway.
"""
import base64
import hashlib
import os
import re
import sys
from pathlib import Path

from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec

ROOT = Path(__file__).resolve().parents[2]
# product -> (PlatformIO project, environment)
PRODUCTS = {
    "m5core2-accel": (ROOT / "devices" / "m5core2-accel", "m5stack-core2"),
    "ttgo-spo2": (ROOT / "devices" / "ttgo-spo2", "ttgo-lora32-v1"),
    "ttgo-ecg": (ROOT / "devices" / "ttgo-ecg", "ttgo-lora32-v1"),
}
PRIVATE_KEY = Path(os.environ.get("MEDDESK_OTA_KEY", Path.home() / ".meddesk" / "ota_private.pem"))


def private_key() -> ec.EllipticCurvePrivateKey:
    return serialization.load_pem_private_key(PRIVATE_KEY.read_bytes(), password=None)


def keygen() -> None:
    """Never replaces an existing key: devices in the field trust it."""
    if not PRIVATE_KEY.exists():
        PRIVATE_KEY.parent.mkdir(parents=True, exist_ok=True)
        pem = ec.generate_private_key(ec.SECP256R1()).private_bytes(
            serialization.Encoding.PEM, serialization.PrivateFormat.PKCS8, serialization.NoEncryption())
        with os.fdopen(os.open(PRIVATE_KEY, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600), "wb") as f:
            f.write(pem)
    key = private_key()
    public = key.public_key().public_bytes(serialization.Encoding.PEM,
                                           serialization.PublicFormat.SubjectPublicKeyInfo).decode()
    lines = "\n".join(f'    "{line}\\n"' for line in public.strip().splitlines())
    text = ("// Public key that firmware updates must be signed with (scripts/ota/ota_sign.py). Not a secret.\n"
            f"#pragma once\nstatic const char OTA_PUBLIC_KEY[] =\n{lines};\n")
    print(f"private key: {PRIVATE_KEY}")
    for project, _ in PRODUCTS.values():
        header = project / "include" / "ota_key.h"
        header.write_text(text, encoding="utf-8", newline="\n")
        print(f"public key header: {header}")


def source_version(version_header: Path) -> int:
    return int(re.search(r"#define\s+FW_VERSION\s+(\d+)", version_header.read_text(encoding="utf-8")).group(1))


def sign(product: str, image: bytes, version: int, key: ec.EllipticCurvePrivateKey) -> bytes:
    """Package = signed header line + image."""
    message = f"MDOTA1 {product} {version} {len(image)} {hashlib.sha256(image).hexdigest()}"
    signature = base64.b64encode(key.sign(message.encode(), ec.ECDSA(hashes.SHA256()))).decode()
    return f"{message} {signature}\n".encode() + image


def pack(product: str) -> None:
    project, environment = PRODUCTS[product]
    build = project / ".pio" / "build" / environment
    firmware = build / "firmware.bin"
    version_header = project / "include" / "version.h"
    if not firmware.exists():
        sys.exit(f"{firmware} not found: build first (pio run)")
    if firmware.stat().st_mtime < version_header.stat().st_mtime:
        sys.exit("version.h is newer than firmware.bin: build again, or the package would lie about its version")
    version = source_version(version_header)
    out = build / f"{product}-v{version}.mdota"
    out.write_bytes(sign(product, firmware.read_bytes(), version, private_key()))
    print(out)


if __name__ == "__main__":
    if sys.argv[1:] == ["keygen"]:
        keygen()
    elif len(sys.argv) == 3 and sys.argv[1] == "pack" and sys.argv[2] in PRODUCTS:
        pack(sys.argv[2])
    else:
        sys.exit(__doc__)
