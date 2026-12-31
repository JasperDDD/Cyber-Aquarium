"""Signed local and online Tank updates, shared assets and the USB-C migration tool."""
import argparse
import hashlib
import http.client
import ipaddress
import json
import os
from pathlib import Path
import re
import socket
import struct
import subprocess
import sys
import tempfile
import time
import zipfile

from cryptography.exceptions import InvalidSignature
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec

ROOT = Path(__file__).resolve().parent
KEYS = Path(os.environ.get("AQUARIUM_OTA_KEYS", str(ROOT / ".keys")))
DEST = Path(os.environ.get("AQUARIUM_OTA_DIST", str(ROOT.parent / "dist")))
# RFC 1918 private IPv4 networks for local connections.
IP_RANGES = [ipaddress.IPv4Network(s) for s in ((0x0A000000, 8), (0xAC100000, 12), (0xC0A80000, 16))]
USB_ID = (0x303A, 0x1001)
ACCESS_PLACEHOLDER = "请从USB串口读取LOCALINFO"

FILES = {
    0x0: "bootloader.bin",
    0x8000: "partitions.bin",
    0xD000: "ota.bin",
    0x10000: "app.bin",
}

ROLE_APP = 1
ROLE_REEF = 3
ROLE_BGM = 4
ROLE_NAMES = {ROLE_APP: "app", ROLE_REEF: "reef", ROLE_BGM: "bgm"}

APP_SLOT_LIMIT = 0x200000
LAYOUT = "pool-16mb-v2"
POOL_ADDR = 0x410000
POOL_SIZE = 0xBF0000
SECTOR = 4096
POOL_DATA = 3 * SECTOR
ASSET_CAPACITY = POOL_SIZE - POOL_DATA
SLOTS = [
    (1, 2, 0x9000, 0x4000, b"nvs"),
    (1, 0, 0xD000, 0x2000, b"otadata"),
    (1, 1, 0xF000, 0x1000, b"phy_init"),
    (0, 16, 0x10000, APP_SLOT_LIMIT, b"ota_0"),
    (0, 17, 0x210000, APP_SLOT_LIMIT, b"ota_1"),
    (1, 6, POOL_ADDR, POOL_SIZE, b"assets"),
]
USB_FILES = {
    "bootloader.bin": (0, 0x8000),
    "partitions.bin": (0x8000, 3072),
    "ota.bin": (0xD000, 8192),
    "app.bin": (0x10000, APP_SLOT_LIMIT),
    "assets.bin": (POOL_ADDR, POOL_SIZE),
}

DEFAULT_REEF_SRC = ROOT / "apps/tank/main/duo/reef.rle"
DEFAULT_BGM_SRC = ROOT / "apps/tank/main/duo/bgm.qoa"

TANK_STATUS_RE = re.compile(
    r"BAT2\+ tank HOLD=(?P<hold>[01]) product MAC=(?P<mac>[\da-f:]{17}) "
    r"(?:paired=[01] )?ready=(?P<ready>[01])\b"
)

STANDALONE_USB_FLASHER = '''#!/usr/bin/env python3
"""One-time USB-C flasher for 16 MiB shared-asset Tank layout (preserves NVS Wi-Fi/admin)."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys


def main():
    p = argparse.ArgumentParser(description="刷入 16 MiB 共享资源区固件（保留 NVS Wi-Fi/管理码）")
    p.add_argument("--port", required=True, help="串口号，例如 Linux: /dev/ttyACM0，Windows: COM5")
    p.add_argument("--baud", default="921600", help="波特率，默认 921600")
    p.add_argument("--skip-assets", action="store_true", help="仅同布局重刷时保留资源，旧分区迁移不要使用")
    args = p.parse_args()

    here = Path(__file__).resolve().parent
    manifest = json.loads((here / "manifest.json").read_text(encoding="utf-8"))
    cmd = [
        sys.executable, "-m", "esptool",
        "--chip", "esp32s3",
        "--port", args.port,
        "--baud", str(args.baud),
        "--before", "default_reset",
        "--after", "hard_reset",
        "write_flash", "-z",
        "--flash_mode", "dio",
        "--flash_freq", "40m",
        "--flash_size", "16MB",
    ]
    expected = __USB_FILES__
    if manifest.get("layout") != "__LAYOUT__" or set(manifest["segments"]) != set(expected):
        sys.exit("USB 布局不匹配")
    for name, (addr, limit) in expected.items():
        meta = manifest["segments"][name]
        fp = here / name
        data = fp.read_bytes()
        if (meta["offset"] != addr or not 0 < len(data) <= limit or len(data) != meta["size"]
                or (name not in ("bootloader.bin", "app.bin") and len(data) != limit)
                or hashlib.sha256(data).hexdigest() != meta["sha256"]):
            sys.exit(f"校验失败: {name} 地址、大小或 SHA-256 不匹配")
        if not (args.skip_assets and name == "assets.bin"):
            cmd.extend([hex(addr), str(fp)])
    print("将写入（绝不擦除 0x9000 NVS 配置区）:")
    for i in range(cmd.index("16MB") + 1, len(cmd), 2):
        print(f"  {cmd[i]:>10s} <- {Path(cmd[i+1]).name}")
    subprocess.run(cmd, check=True)
    print("USB 写入完成！开机后原 Wi-Fi 和管理码保持不变。")


if __name__ == "__main__":
    main()
'''.replace('__USB_FILES__', repr(USB_FILES)).replace('__LAYOUT__', LAYOUT)


def require(ok, message):
    if not ok:
        raise ValueError(message)


def numbers(v):
    require(re.fullmatch(r"(0|[1-9][0-9]{0,8})(\.(0|[1-9][0-9]{0,8})){2}", v), "非法版本")
    return tuple(int(k) for k in v.split("."))


def validate_version_tag(v):
    raw = v.encode("ascii")
    require(1 <= len(raw) <= 31 and all(0x20 <= b <= 0x7E for b in raw), "资源版本标签非法")
    return raw


def keygen(ap_name="Aquarium-DIY001", admin_code=None, force=False, key_dir=None):
    target = Path(key_dir) if key_dir else KEYS
    target.mkdir(mode=0o700, parents=True, exist_ok=True)
    os.chmod(target, 0o700)
    priv_path = target / "signing.pem"
    pub_path = target / "public.der"
    acc_path = target / "access.txt"
    if (priv_path.exists() or pub_path.exists()) and not force:
        require(priv_path.exists() and pub_path.exists(), "密钥目录不完整，请加 --force 重新生成")
        print(f"已存在本地 OTA 签名密钥: {target}（如需覆盖请加 --force）")
        return target
    key = ec.generate_private_key(ec.SECP256R1())
    pem = key.private_bytes(
        serialization.Encoding.PEM,
        serialization.PrivateFormat.PKCS8,
        serialization.NoEncryption(),
    )
    der = key.public_key().public_bytes(
        serialization.Encoding.DER,
        serialization.PublicFormat.SubjectPublicKeyInfo,
    )
    priv_path.write_bytes(pem)
    os.chmod(priv_path, 0o600)
    pub_path.write_bytes(der)
    if not acc_path.exists() or force:
        code = admin_code or ACCESS_PLACEHOLDER
        acc_path.write_text(f"鱼缸热点 {ap_name}\n管理码 {code}\n", encoding="utf-8")
        os.chmod(acc_path, 0o600)
    print(f"已生成本地 ECDSA P-256 签名密钥与访问配置: {target}")
    print(f"  公钥: {pub_path} ({len(der)} B)")
    print(f"  私钥: {priv_path} (0600, 请勿提交到公开仓库)")
    print(f"  配置: {acc_path} (用 USB 串口 LOCALINFO 读取设备热点名和管理码后填写)")
    return target


def check_tank_bootloader(out):
    elf = out / "bootloader/bootloader.elf"
    code = subprocess.check_output(["xtensa-esp32s3-elf-objdump", "-d", str(elf)], text=True)
    entry = code.partition("<call_start_cpu0>:\n")[2].split("\n\n")[0]
    calls = re.findall(r"\bcall\d+\s+[\da-f]+ <([^>]+)>", entry)
    require(
        calls[:2] == ["bootloader_before_init", "bootloader_init"],
        "鱼缸启动程序未在 bootloader_init 前调用 GPIO1 电源保持逻辑",
    )


def span(size):
    return (size + SECTOR - 1) // SECTOR * SECTOR


def validate_asset(role, payload):
    require(role in (ROLE_REEF, ROLE_BGM), "资源类型错误")
    require(16 <= len(payload) <= ASSET_CAPACITY, "资源长度超出共享区限制")
    if role == ROLE_REEF:
        require(payload[:4] in (b"AQD6", b"AQD5", b"AQD4"), "动画资源魔数错误")
    else:
        require(payload[:4] == b"AQB1", "音频资源魔数错误")


def asset_header(role, payload, version):
    validate_asset(role, payload)
    head = struct.pack("<4sBBHI32s32s", b"AQA2", role, 0, 0, len(payload),
                       validate_version_tag(version), hashlib.sha256(payload).digest())
    return head + hashlib.sha256(head).digest()


def build_asset_partition_image(reef, bgm, version):
    used = sum(span(len(blob)) for blob in (reef, bgm) if blob is not None)
    require(used <= ASSET_CAPACITY, f"动画和配乐按 4 KiB 对齐后共 {used} 字节，超过共享区 {ASSET_CAPACITY} 字节")
    image = bytearray(b"\xff") * POOL_SIZE
    for role, header, blob in ((ROLE_REEF, 0, reef), (ROLE_BGM, SECTOR, bgm)):
        if blob is None:
            continue
        image[header:header+108] = asset_header(role, blob, version)
        offset = POOL_DATA if role == ROLE_REEF else POOL_SIZE - span(len(blob))
        image[offset:offset+len(blob)] = blob
    return bytes(image)


def read_asset(image, role, legacy=False):
    index = 0 if legacy or role == ROLE_REEF else SECTOR
    hdr = image[index:index+108]
    if not legacy and hdr == b"\xff" * 108:
        return None
    magic, kind, flags, reserved, size, version, digest = struct.unpack("<4sBBHI32s32s", hdr[:76])
    require((magic, kind, flags, reserved) == (b"AQA1" if legacy else b"AQA2", role, 0, 0)
            and version[-1] == 0 and hashlib.sha256(hdr[:76]).digest() == hdr[76:], "资源索引校验失败")
    validate_version_tag(version.split(b"\0", 1)[0].decode("ascii"))
    offset = SECTOR if legacy else POOL_DATA if role == ROLE_REEF else POOL_SIZE - span(size)
    require(offset >= (SECTOR if legacy else POOL_DATA) and offset + size <= len(image), "资源越界")
    blob = image[offset:offset+size]
    require(hashlib.sha256(blob).digest() == digest, "资源摘要错误")
    validate_asset(role, blob)
    return blob


def read_segment(z, manifest, name, addr, limit):
    entry = manifest["segments"][name]
    require(z.namelist().count(name) == 1 and entry["offset"] == addr
            and 0 < z.getinfo(name).file_size == entry["size"] <= limit, f"{name} 地址或大小不符")
    data = z.read(name)
    require(hashlib.sha256(data).hexdigest() == entry["sha256"], f"{name} SHA-256 校验失败")
    return data


def read_manifest(z):
    require(z.namelist().count("manifest.json") == 1 and z.getinfo("manifest.json").file_size <= 16384,
            "刷机包清单错误")
    return json.loads(z.read("manifest.json"))


def legacy_assets(path):
    # Only read the two data images. Never run a bundled script or copy the old firmware.
    with zipfile.ZipFile(path) as z:
        manifest = read_manifest(z)
        require(manifest.get("layout") == "split-16mb-v1", "仅支持从旧版独立资源区 USB 包迁移")
        result = []
        for role, name, address, limit in ((ROLE_REEF, "reef.bin", POOL_ADDR, 0x600000),
                                            (ROLE_BGM, "bgm.bin", 0xA10000, 0x5F0000)):
            if name in manifest["segments"]:
                blob = read_segment(z, manifest, name, address, limit)
                result.append(read_asset(blob, role, legacy=True))
            else:
                result.append(None)
        require(any(result), "旧包中未找到动画或配乐")
        return result


def target_tag(device_id):
    require(isinstance(device_id, str) and re.fullmatch(r"[0-9a-fA-F]{32}", device_id),
            "请使用控制台显示的 32 位十六进制设备 ID")
    return hashlib.sha256(bytes.fromhex(device_id)).digest()[:16]


def sign_app(app_bytes, version, keyfile, dest, device_id=None):
    tag = target_tag(device_id) if device_id is not None else b""
    numbers(version)
    require(1024 <= len(app_bytes) <= APP_SLOT_LIMIT, "固件长度超限")
    key = serialization.load_pem_private_key(Path(keyfile).read_bytes(), None)
    require(
        isinstance(key, ec.EllipticCurvePrivateKey) and key.curve.name == "secp256r1",
        "需要 P-256 签名私钥",
    )
    header = struct.pack(
        "<4sBBHI32s32s4x",
        b"AQU1",
        ROLE_APP,
        3 if tag else 2,
        0,
        len(app_bytes),
        version.encode("ascii").ljust(32, b"\0"),
        hashlib.sha256(app_bytes).digest(),
    )
    # Protocol 3 authenticates the device selector as part of the signed message.
    proof = tag + key.sign(header + tag, ec.ECDSA(hashes.SHA256()))
    with Path(dest).open("xb") as f:
        f.write(header + bytes([len(proof)]) + proof + app_bytes)


def sign_asset(role, payload, version, keyfile, dest):
    validate_asset(role, payload)
    key = serialization.load_pem_private_key(Path(keyfile).read_bytes(), None)
    require(
        isinstance(key, ec.EllipticCurvePrivateKey) and key.curve.name == "secp256r1",
        "需要 P-256 签名私钥",
    )
    ver_bytes = validate_version_tag(version)
    header = struct.pack(
        "<4sBBHI32s32s4x",
        b"AQU1",
        role,
        1,
        0,
        len(payload),
        ver_bytes.ljust(32, b"\0"),
        hashlib.sha256(payload).digest(),
    )
    sig = key.sign(header, ec.ECDSA(hashes.SHA256()))
    with Path(dest).open("xb") as f:
        f.write(header + bytes([len(sig)]) + sig + payload)
    print(f"已生成签名资源包 ({ROLE_NAMES[role]})", dest)


def check_package(data, public, device_id=None):
    require(128 <= len(data) <= ASSET_CAPACITY + 153, "包长度不符")
    magic, role, protocol, reserved, size, ver, digest, padding = struct.unpack_from(
        "<4sBBHI32s32s4s", data
    )
    n = data[80]
    require(
        (magic, reserved, padding) == (b"AQU1", 0, bytes(4))
        and (protocol in (2, 3) if role == ROLE_APP else protocol == 1),
        "不是鱼缸升级包",
    )
    require(role in (ROLE_APP, ROLE_REEF, ROLE_BGM), "不支持的鱼缸升级包角色")
    tag_len = 16 if protocol == 3 else 0
    require(8 <= n - tag_len <= 72 and size + n + 81 == len(data), "包结构错误")
    tag = data[81:81+tag_len]
    key = serialization.load_der_public_key(public)
    require(
        isinstance(key, ec.EllipticCurvePublicKey) and isinstance(key.curve, ec.SECP256R1),
        "需要 P-256 公钥",
    )
    key.verify(data[81+tag_len:81+n], data[:80] + tag, ec.ECDSA(hashes.SHA256()))
    if tag and device_id is not None:
        require(tag == target_tag(device_id), "该签名固件不适用于这台设备")
    payload = data[81 + n :]
    require(hashlib.sha256(payload).digest() == digest, "应用或资源摘要错误")
    require(ver[-1] == 0, "版本字符串未终止")
    version = ver.split(b"\0", 1)[0].decode("ascii")
    if role == ROLE_APP:
        require(1024 <= size <= APP_SLOT_LIMIT, "固件长度超限")
        require(hashlib.sha256(payload[:-32]).digest() == payload[-32:], "应用摘要错误")
        require(
            payload[0] == 0xE9
            and payload[12:14] == b"\x09\0"
            and payload[23] == 1
            and payload[80:112].split(b"\0")[0] == b"aquarium_tank"
            and payload[48:80] == ver,
            "目标应用或版本不符",
        )
        require(public in payload and b"/api/ota\0" in payload, "缺少原公钥或本地 OTA 入口")
        numbers(version)
    else:
        validate_asset(role, payload)
        validate_version_tag(version)
    return role, version


FEED_LIMIT = 16384
FEED_PACKAGES = 40


def release_path(header):
    """The byte-exact signed header identifies an immutable release asset."""
    require(89 <= len(header) <= 169 and header[:5] == b"AQU1\x01"
            and header[5] in (2, 3) and len(header) == 81 + header[80], "在线清单仅支持应用包")
    version = header[12:44].split(b"\0", 1)[0].decode("ascii")
    numbers(version)
    name = hashlib.sha256(header).hexdigest()[:16]
    return Path("v" + version) / ("tank-" + name + ".aq")


def feed_bytes(manifest, key):
    body = json.dumps(manifest, ensure_ascii=False, separators=(",", ":")).encode()
    signature = key.sign(body, ec.ECDSA(hashes.SHA256()))
    return b'{"signature":"' + signature.hex().encode() + b'","manifest":' + body + b'}\n'


def verify_feed(path, public, device_id=None):
    """Verify both the signed offer and every sibling release file before publication."""
    require(Path(path).stat().st_size <= FEED_LIMIT, "清单超出设备容量")
    raw = Path(path).read_bytes()
    match = re.fullmatch(rb'\{"signature":"([0-9a-f]{16,144})","manifest":(\{.+\})\}\n?', raw)
    require(match, "清单格式错误，请勿重新排版")
    key = serialization.load_der_public_key(public)
    require(isinstance(key, ec.EllipticCurvePublicKey) and key.curve.name == "secp256r1", "需要 P-256 公钥")
    key.verify(bytes.fromhex(match[1].decode()), match[2], ec.ECDSA(hashes.SHA256()))
    manifest = json.loads(match[2])
    require(isinstance(manifest, dict) and manifest.get("schema") == "AQF1" and manifest.get("layout") == LAYOUT
            and manifest.get("project") == "aquarium_tank", "清单机型或布局不匹配")
    packages = manifest.get("packages")
    require(isinstance(packages, list) and 0 < len(packages) <= FEED_PACKAGES, "清单条目数量错误")
    require(isinstance(manifest.get("notes"), str) and "\0" not in manifest["notes"]
            and len(manifest["notes"].encode()) <= 192,
            "更新说明最多 192 个 UTF-8 字节")
    releases = {}
    digests = {}
    for entry in packages:
        require(isinstance(entry, str), "包头格式错误")
        header = bytes.fromhex(entry)
        require(entry == header.hex(), "包头编码不规范")
        file = Path(path).parent / release_path(header)
        data = file.read_bytes()
        require(data.startswith(header), f"文件与清单不符 {file.name}")
        check_package(data, public)
        tag = header[81:97] if header[5] == 3 else b""
        require(tag not in releases, "重复的设备或通用包")
        releases[tag] = file
        digests[tag] = header[44:76]
    require(not any(tag and digest == digests.get(b"") for tag, digest in digests.items()),
            "同一固件不能同时作为通用包和专用包")
    if device_id is not None:
        return releases.get(target_tag(device_id), releases.get(b""))
    return list(releases.values())


def make_feed(default, targets, notes, out):
    """Prepare only application packages locally. Never publish credentials or media."""
    require(default or targets, "需要 --default 或 --target")
    require(len(targets) + int(bool(default)) <= FEED_PACKAGES, "每份清单最多 40 项")
    require(len(notes.encode()) <= 192 and "\0" not in notes, "更新说明最多 192 个 UTF-8 字节")
    private = KEYS / "signing.pem"
    require(private.stat().st_mode & 0o077 == 0, "私钥权限过宽")
    key = serialization.load_pem_private_key(private.read_bytes(), None)
    require(isinstance(key, ec.EllipticCurvePrivateKey) and key.curve.name == "secp256r1", "需要 P-256 签名私钥")
    public = (KEYS / "public.der").read_bytes()
    out = Path(out)
    require(not out.exists(), f"请指定新输出目录，避免混入旧包 {out}")
    entries = []
    sources = [(None, default)] if default else []
    seen = set()
    for spec in targets:
        device_id, sep, file = spec.partition("=")
        require(sep and file, "--target 使用 设备ID=应用包路径")
        tag = target_tag(device_id)
        require(tag not in seen, "设备 ID 重复")
        seen.add(tag)
        sources.append((device_id, Path(file)))
    out.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        folder = Path(tmp) / "feed"
        folder.mkdir()
        for device_id, source in sources:
            data = Path(source).read_bytes()
            role, version = check_package(data, public, device_id)
            require(role == ROLE_APP, "远程发布仅支持固件，不可发布媒体")
            require(device_id or data[5] == 2, "专用包不能作为通用包")
            if device_id and data[5] == 2:
                signed = Path(tmp) / f"target-{len(entries)}.aq"
                sign_app(data[81+data[80]:], version, private, signed, device_id)
                data = signed.read_bytes()
            header = data[:81+data[80]]
            filename = folder / release_path(header)
            filename.parent.mkdir(exist_ok=True)
            with filename.open("xb") as fp:
                fp.write(data)
            entries.append(header.hex())
        manifest = dict(schema="AQF1", project="aquarium_tank", layout=LAYOUT, notes=notes, packages=entries)
        (folder / "latest.json").write_bytes(feed_bytes(manifest, key))
        verify_feed(folder / "latest.json", public)
        folder.rename(out)
    print("已在本地生成并校验，尚未发布。先按版本上传到 GitHub Releases")
    for entry in entries:
        print(out / release_path(bytes.fromhex(entry)))
    print("再将", out / "latest.json", "原样放入 hardware/visuals/ota/latest.json")
    return out / "latest.json"


def check(data, public):
    _, version = check_package(data, public)
    return version


def validate_layout(images):
    for file, limit in (("bootloader.bin", 0x8000), ("app.bin", APP_SLOT_LIMIT)):
        data = images[file]
        require(
            128 < len(data) <= limit
            and data[0] == 0xE9
            and data[2:4] == b"\x02\x40"
            and data[12:14] == b"\x09\0"
            and data[23] == 1
            and hashlib.sha256(data[:-32]).digest() == data[-32:],
            f"tank {file} 芯片、容量或摘要错误",
        )
    app = images["app.bin"]
    require(app[80:112].split(b"\0")[0] == b"aquarium_tank", "板型不符")
    version = app[48:80].split(b"\0")[0].decode()
    numbers(version)
    table = images["partitions.bin"]
    entry_bytes = len(SLOTS) * 32
    require(
        len(table) == 3072
        and table[entry_bytes : entry_bytes + 2] == b"\xeb\xeb"
        and hashlib.md5(table[:entry_bytes]).digest()
        == table[entry_bytes + 16 : entry_bytes + 32]
        and table[entry_bytes + 32:] == b"\xff" * (len(table) - entry_bytes - 32)
        and images["ota.bin"] == b"\xff" * 8192,
        "共享资源分区表校验失败",
    )
    for i, fields in enumerate(SLOTS):
        require(
            table[i*32:(i+1)*32] == struct.pack("<HBBII16sI", 0x50AA, *fields, 0),
            f"共享资源分区项 {i} 地址或大小不符",
        )
    return version


def publish_signed(scratch, prefix, version, payload, public):
    data = scratch.read_bytes()
    role, got_ver = check_package(data, public)
    require(got_ver == version, "打包验证失败")
    suffix = hashlib.sha256(payload).hexdigest()[:12]
    dest = DEST / f"{prefix}-{version}-{suffix}.aq"
    if dest.exists():
        existing = dest.read_bytes()
        ex_role, ex_ver = check_package(existing, public)
        require(
            ex_role == role
            and ex_ver == version
            and existing[81 + existing[80] :] == payload,
            f"已有同名包内容不同: {dest.name}",
        )
    else:
        os.link(scratch, dest)
    return dest


def pack_asset(role, source, version):
    require((KEYS / "signing.pem").is_file() and (KEYS / "public.der").is_file(),
            f"未找到本地签名密钥 ({KEYS})，请先执行: ./firmware/ota.sh keygen")
    private, public = KEYS / "signing.pem", (KEYS / "public.der").read_bytes()
    require(private.stat().st_mode & 0o077 == 0, "私钥权限过宽")
    payload = source if isinstance(source, bytes) else Path(source).read_bytes()
    DEST.mkdir(exist_ok=True, parents=True)
    with tempfile.TemporaryDirectory(dir=DEST) as tmp:
        scratch = Path(tmp) / f"{ROLE_NAMES[role]}.aq"
        sign_asset(role, payload, version, private, scratch)
        return publish_signed(scratch, ROLE_NAMES[role], version, payload, public)


def verify_usb(path):
    with zipfile.ZipFile(path) as z:
        manifest = read_manifest(z)
        require(manifest.get("layout") == LAYOUT and manifest.get("preserves_nvs") is True
                and set(manifest["segments"]) == set(USB_FILES), "USB 布局不匹配，请重新构建")
        images = {name: read_segment(z, manifest, name, addr, limit)
                  for name, (addr, limit) in USB_FILES.items()}
    version = validate_layout(images)
    require(version == manifest["version"], "固件版本与清单不符")
    image = images["assets.bin"]
    require(len(image) == POOL_SIZE, "共享资源区长度错误")
    reef, bgm = (read_asset(image, role) for role in (ROLE_REEF, ROLE_BGM))
    require(image == build_asset_partition_image(reef, bgm, version), "资源区布局或恢复记录错误")
    return images


def write_usb_bundle(version, images, asset_image):
    segments = [(name, addr, images[name]) for addr, name in FILES.items()]
    segments.append(("assets.bin", POOL_ADDR, asset_image))
    manifest = {
        "version": version,
        "layout": LAYOUT,
        "preserves_nvs": True,
        "segments": {
            name: {
                "offset": addr,
                "size": len(blob),
                "sha256": hashlib.sha256(blob).hexdigest(),
            }
            for name, addr, blob in segments
        },
    }
    DEST.mkdir(exist_ok=True, parents=True)
    bundle_path = DEST / f"tank-{version}-usb-migration.zip"
    with tempfile.TemporaryDirectory(dir=DEST) as tmp:
        tmp_zip = Path(tmp) / bundle_path.name
        with zipfile.ZipFile(tmp_zip, "w", zipfile.ZIP_DEFLATED) as z:
            for name, _, blob in segments:
                z.writestr(name, blob)
            z.writestr("manifest.json", json.dumps(manifest, indent=2).encode("utf-8"))
            z.writestr("flash_usb.py", STANDALONE_USB_FLASHER.encode("utf-8"))
        with zipfile.ZipFile(tmp_zip) as z:
            require(z.testzip() is None, "USB 刷机包损坏")
        verify_usb(tmp_zip)
        os.replace(tmp_zip, bundle_path)
    return bundle_path


def package(out, r_blob, b_blob):
    private, public = KEYS / "signing.pem", (KEYS / "public.der").read_bytes()
    require(private.stat().st_mode & 0o077 == 0, "私钥权限过宽")
    check_tank_bootloader(out)
    args = json.loads((out / "flasher_args.json").read_text())
    images = {
        FILES[int(addr, 16)]: (out / file).read_bytes()
        for addr, file in args["flash_files"].items()
    }
    version = validate_layout(images)
    asset_image = build_asset_partition_image(r_blob, b_blob, version)
    cfg = (out / "sdkconfig").read_text().splitlines()
    for flag in [
        "BOOTLOADER_APP_ROLLBACK_ENABLE",
        "SPIRAM_SPEED_80M",
        "LCD_RGB_RESTART_IN_VSYNC",
    ]:
        require(f"CONFIG_{flag}=y" in cfg, f"缺少 {flag}")
    require(public in images["app.bin"], "签名公钥与应用绑定不匹配")
    DEST.mkdir(exist_ok=True, parents=True)
    with tempfile.TemporaryDirectory(dir=DEST) as tmp:
        scratch = Path(tmp) / "tank.aq"
        sign_app(images["app.bin"], version, private, scratch)
        app_dest = publish_signed(scratch, "tank", version, images["app.bin"], public)

    print(f"固件包 ({len(images['app.bin'])} B / {APP_SLOT_LIMIT} B): {app_dest}")
    used = 0
    for role, blob in ((ROLE_REEF, r_blob), (ROLE_BGM, b_blob)):
        if blob is not None:
            used += span(len(blob))
            dest = pack_asset(role, blob, version)
            print(f"{ROLE_NAMES[role]} ({len(blob)} B，占用 {span(len(blob))} B): {dest}")
    print(f"共享资源区已用 {used} B / {ASSET_CAPACITY} B，剩余 {ASSET_CAPACITY - used} B")
    usb_bundle = write_usb_bundle(version, images, asset_image)
    print(f"USB-C 16 MiB 分区刷机包（保留 NVS）: {usb_bundle}")
    if r_blob is None or b_blob is None:
        print(
            "提示: 未提供的资源将在完整 USB 刷机后留空。"
            "可运行 `python3 tools/make_demo_assets.py` 生成无版权示例资源，"
            "或用 `python3 tools/encode_bgm_qoa.py` 转码自定义配乐后通过 `./firmware/ota.sh pack-bgm` 无线热更新。"
        )
    return app_dest


def build(reef_src=None, bgm_src=None, assets_from=None):
    require(
        (KEYS / "signing.pem").is_file() and (KEYS / "public.der").is_file(),
        f"未找到本地 OTA 签名密钥 ({KEYS})，请先执行: ./firmware/ota.sh keygen",
    )
    for src in (reef_src, bgm_src):
        if src is not None:
            require(Path(src).is_file(), f"指定的资源文件不存在: {src}")
    if assets_from:
        require(not reef_src and not bgm_src, "--assets-from 不能与 --reef 或 --bgm 混用")
        reef, bgm = legacy_assets(assets_from)
    else:
        r_path = Path(reef_src or DEFAULT_REEF_SRC)
        b_path = Path(bgm_src or DEFAULT_BGM_SRC)
        reef = r_path.read_bytes() if r_path.is_file() else None
        bgm = b_path.read_bytes() if b_path.is_file() else None
    with tempfile.TemporaryDirectory(prefix="tank-ota-") as tmp:
        out = Path(tmp)
        defaults = f"{ROOT}/apps/product.defaults;{ROOT}/apps/tank/d395.defaults"
        subprocess.run(
            [
                "cmake",
                "-G",
                "Ninja",
                "-S",
                str(ROOT / "apps/tank"),
                "-B",
                tmp,
                "-DESP_PLATFORM=1",
                "-DPYTHON=" + sys.executable,
                "-DIDF_TARGET=esp32s3",
                "-DSDKCONFIG=" + str(out / "sdkconfig"),
                "-DSDKCONFIG_DEFAULTS=" + defaults,
                "-DAQUARIUM_LOCAL_OTA=ON",
                f"-DAQUARIUM_OTA_PUBLIC_KEY={KEYS}/public.der",
            ],
            check=True,
        )
        subprocess.run(
            ["ninja", "-C", tmp, "-j", str(min(12, os.cpu_count() or 1))],
            check=True,
        )
        return package(out, reef, bgm)


def usb_devices():
    from serial.tools import list_ports
    return [p for p in list_ports.comports() if (p.vid, p.pid) == USB_ID]


def choose_usb_device(ports, port):
    if port:
        ports = [p for p in ports if p.device == port]
    require(len(ports) == 1, "请只接一块鱼缸 ESP32-S3 原生 USB 主板，或用 --port 指定串口。")
    return ports[0]


def open_usb_console(device):
    import serial
    console = serial.Serial(baudrate=115200, timeout=0.15, write_timeout=1, exclusive=True)
    if not sys.platform.startswith("linux"):
        console.dtr = console.rts = False
    console.port = device.device
    console.open()
    return console


def connect_esp32s3(port, mode="no_reset", attempts=4):
    import esptool
    return esptool.detect_chip(port=port, connect_mode=mode, connect_attempts=attempts)


def preflight_esp32s3(chip):
    import esptool
    require(chip.CHIP_NAME == "ESP32-S3" and not chip.secure_download_mode, "主控型号或下载模式不符")
    require(
        not chip.get_secure_boot_enabled() and not chip.get_flash_encryption_enabled(),
        "发现安全启动或加密，停止操作",
    )
    if not chip.IS_STUB:
        chip.flash_spi_attach(0)
    jedec = chip.flash_id()
    size = esptool.DETECTED_FLASH_SIZES.get((jedec >> 16) & 255)
    print(f"ESP32-S3  MAC {bytes(chip.read_mac()).hex(':')}  JEDEC {jedec:#08x}  Flash {size}")
    require(size == "16MB", "未检测到 16 MB Flash，停止操作")


def wait_for_tank_ready(device, mac):
    deadline = time.monotonic() + 18
    last = "未收到鱼缸状态日志"
    while time.monotonic() < deadline:
        time.sleep(0.4)
        found = [
            p
            for p in usb_devices()
            if (p.serial_number == device.serial_number if device.serial_number else p.device == device.device)
        ]
        if len(found) != 1:
            continue
        try:
            with open_usb_console(found[0]) as usb:
                while time.monotonic() < deadline:
                    line = usb.readline().decode(errors="replace").strip()
                    if not line:
                        continue
                    print(line, flush=True)
                    require("brownout" not in line.lower(), "写入后欠压，请断电检查供电")
                    state = TANK_STATUS_RE.search(line)
                    if not state:
                        continue
                    require(state["mac"] == mac, "返回 MAC 不符")
                    require(state["hold"] == "1", "GPIO1 保持失败，请松开 SW1 并断电检查")
                    if state["ready"] == "1":
                        print("收到鱼缸固件就绪和 GPIO1 保持日志，可以松开 SW1。", flush=True)
                        return
                    last = "收到 ready=0，尚未等到 ready=1"
        except OSError:
            continue
    raise RuntimeError(f"写入已结束，{last}。请用 status 核实，无需重复烧录。")


def flash_usb(bundle_path, port=None, skip_assets=False):
    import esptool

    images = verify_usb(bundle_path)
    blobs = {name: (addr, images[name]) for name, (addr, _) in USB_FILES.items()
             if not (skip_assets and name == "assets.bin")}
    device = choose_usb_device(usb_devices(), port)
    if skip_assets:
        print("仅同布局重刷时可保留资源，旧分区不会自动迁移。")
    else:
        print("将完整替换共享资源区，未包含的资源会留空。")
    print("即将通过 USB-C 写入 16 MiB 分区固件（保留 0x9000 NVS Wi-Fi/管理码）。请持续按住 SW1。", flush=True)
    with tempfile.TemporaryDirectory(prefix="tank-usb-") as tmp:
        args = [
            "--chip",
            "esp32s3",
            "--port",
            device.device,
            "--baud",
            "921600",
            "--before",
            "no_reset",
            "--after",
            "hard_reset",
            "write_flash",
            "-z",
            "--flash_mode",
            "dio",
            "--flash_freq",
            "40m",
            "--flash_size",
            "16MB",
        ]
        for name, (offset, data) in blobs.items():
            fp = Path(tmp) / name
            fp.write_bytes(data)
            args.extend([hex(offset), str(fp)])
        try:
            chip_cm = connect_esp32s3(device.device, mode="no_reset", attempts=1)
        except Exception:
            print("设备正在运行固件，尝试通过原生 USB 自动切入下载模式（请持续按住 SW1！）…", flush=True)
            chip_cm = connect_esp32s3(device.device, mode="usb_reset", attempts=3)
        with chip_cm as chip:
            preflight_esp32s3(chip)
            mac = bytes(chip.read_mac()).hex(":")
            if device.serial_number:
                require(mac == device.serial_number.lower(), "USB 序列号与芯片 MAC 不符，未写入")
            esptool.main(args, esp=chip)
    print("写入完成！请继续按住 SW1 等待鱼缸就绪日志（约 3–8 秒）。", flush=True)
    wait_for_tank_ready(device, mac)


class TankConnection(http.client.HTTPConnection):
    """Direct IPv4 transport for the small TCP window of the tank."""

    def connect(self):
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_MAXSEG, 1024)
        self.sock.settimeout(self.timeout)
        self.sock.connect((self.host, self.port))
        self.sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)


def call(ip, path, session=None, data=None, *, resume_at=0):
    address = ipaddress.IPv4Address(ip)
    require(any(address in block for block in IP_RANGES), "只接受私有局域网 IPv4 地址")
    conn = TankConnection(str(address), 8080, timeout=15)
    headers = {"Content-Type": "application/octet-stream"}
    if session:
        headers["X-Aquarium-Session"] = session
    if path == "ota":
        headers["X-Power"] = "stable"
        if resume_at:
            headers["X-OTA-Offset"] = str(resume_at)
    try:
        if path == "ota":
            conn.connect()
            conn.sock.setsockopt(socket.SOL_SOCKET, socket.SO_SNDBUF, 16384)
            conn.sock.settimeout(60)
            headers["Content-Length"] = str(len(data))
            conn.request("POST", "/api/ota", None, headers)
            start = time.monotonic()
            next_report = 0
            for offset in range(0, len(data), 2048):
                block = data[offset : offset + 2048]
                conn.send(block)
                time.sleep(0.04)
                sent = offset + len(block)
                total = resume_at + len(data)
                pct = (sent + resume_at) * 100 // total
                if pct >= next_report or sent == len(data):
                    print(
                        f"上传进度 {sent + resume_at}/{total} 字节 ({pct}%)，本次用时 {time.monotonic()-start:.1f} 秒",
                        flush=True,
                    )
                    next_report = (pct // 5 + 1) * 5
            conn.sock.settimeout(180)
        else:
            conn.request("POST" if data is not None else "GET", "/api/" + path, data, headers)
        response = conn.getresponse()
        result = json.loads(response.read(8192))
        require(isinstance(result, dict), "设备回复格式错误")
        if path == "ota" and result.get("error") == "interrupted":
            raise ConnectionError("设备报告传输中断")
        require(response.status == 200, f"{path} HTTP {response.status} {result.get('error', '')}")
        return result
    finally:
        conn.close()


def remaining(info, data, version):
    saved = info.get("resume")
    if (not saved or saved.get("sha256") != data[44:76].hex()
            or saved.get("kind") != ROLE_NAMES[data[4]] or saved.get("version") != version):
        return 0, data
    head = 81 + data[80]
    size = len(data) - head
    pos, block = saved["offset"], info.get("resume_block", 0)
    require(
        saved["size"] == size
        and isinstance(pos, int)
        and 0 < pos < size
        and block == 32768
        and pos % block == 0,
        "设备返回的续传位置不正确",
    )
    return pos, data[:head] + data[head + pos :]


def contact(ip, file=None):
    local = KEYS / "access.txt"
    require(local.is_file(), f"未找到访问配置文件 {local}，请先执行 ./firmware/ota.sh keygen 并填写热点与管理码")
    require(local.stat().st_mode & 0o077 == 0, "管理码文件权限过宽")
    values = dict(row.split(" ", 1) for row in local.read_text(encoding="utf-8").splitlines() if " " in row)
    require(values.get("鱼缸热点") and values.get("管理码") and values["管理码"] != ACCESS_PLACEHOLDER,
            "请通过 USB 串口发送 LOCALINFO，将设备热点名和管理码填入 access.txt")
    role, version, data = None, None, None
    if file:
        data = file.read_bytes()
        role, version = check_package(data, (KEYS / "public.der").read_bytes())
    delays = (3, 8, 16, 30)
    retrying = False
    for attempt in range(len(delays) + 1):
        try:
            return session(ip, values, data, role, version, retrying)
        except (OSError, http.client.HTTPException, json.JSONDecodeError) as exc:
            if not file or attempt == len(delays):
                raise
            retrying = True
            print(f"网络中断（{exc}），{delays[attempt]} 秒后重新登录，先查询设备断点。", flush=True)
            time.sleep(delays[attempt])


def session(ip, values, data, role, version, retrying):
    token = call(ip, "login", data=values["管理码"].encode("utf-8"))["token"]
    try:
        info = call(ip, "status", token)
        require(info["ap"] == values["鱼缸热点"], "目标鱼缸热点名称与 access.txt 不匹配")
        print(json.dumps({k: v for k, v in info.items() if k != "ssid"}, ensure_ascii=False))
        if data is None:
            return
        require(info.get("layout") == LAYOUT, "设备分区不匹配，请先做一次 USB 分区迁移")
        if role in (ROLE_REEF, ROLE_BGM):
            kind = ROLE_NAMES[role]
            asset = info.get("assets", {}).get(kind)
            require(asset and asset.get("present"), f"设备未找到 {kind} 索引，请检查 USB 分区迁移")
            require(info["ready"], "设备未就绪")
            require(not info.get("battery", {}).get("ota_blocked"), "电压采样中或电量偏低，暂不上传")
            size = len(data) - 81 - data[80]
            require(span(size) <= asset.get("capacity", 0), f"{kind} 超过可用容量，请先缩小另一份资源")
            sha16 = data[44:52].hex()
            if (asset.get("valid") and asset.get("sha") == sha16
                    and asset.get("version") == version and asset.get("bytes") == size):
                print(f"设备已加载相同 {kind} 资源 v{version}（{sha16}），无需重传。")
                return
            if asset.get("allocated") and size > asset.get("staged_max", 0):
                print("将原位替换，旧资源会先失效。中断后请用同一文件续传。", flush=True)
            offset, body = remaining(info, data, version)
            print(
                f"正在通过局域网上传 {kind} 资源 v{version}，偏移 {offset}，本次请求 {len(body)} 字节",
                flush=True,
            )
            reply = call(ip, "ota", token, body, resume_at=offset)
            require(reply.get("staged") and reply.get("applied") and reply.get("kind") == kind,
                    "未收到资源写入并加载回执")
            new = call(ip, "status", token)
            new_asset = new.get("assets", {}).get(kind, {})
            require(
                new_asset.get("valid") and new_asset.get("sha") == sha16
                and new_asset.get("version") == version and new_asset.get("bytes") == size,
                f"未确认 {kind} 资源生效",
            )
            print(f"资源 {kind} v{version}（{sha16}）校验通过并已即时生效，无需重启！")
            return

        if data[5] == 3:
            device_id = info.get("remote", {}).get("device_id")
            require(device_id and target_tag(device_id) == data[81:97], "固件的指定设备不匹配")
        build_id = data[81 + data[80] + 176 : 81 + data[80] + 184].hex()
        if info["version"] == version:
            require(info.get("build") == build_id, "同版本的运行构建与所选包不同，未写入")
            require(
                info["ready"] and info.get("confirmed") and not info.get("pending"),
                "目标构建已运行，请核对就绪状态、启动确认和待启动版本，未重复写入",
            )
            print(f"设备已启动并确认 {version}（{build_id}），无需重传。")
            return
        if retrying and info.get("pending") == version:
            require(info.get("pending_build", build_id) == build_id, "已暂存同版本的其他构建")
            print("设备已有该待启动版本，停止重发，请重启后核对构建标识。")
            return
        require(info["ready"] and not info.get("pending"), "未就绪或已存在待激活版本")
        require(not info.get("battery", {}).get("ota_blocked"), "电压采样中或电量偏低，暂不上传")
        require(numbers(version) > numbers(info["version"]), "版本必须递增")
        offset, body = remaining(info, data, version)
        print(f"正在通过局域网上传固件 {version}，应用偏移 {offset}，本次请求 {len(body)} 字节", flush=True)
        require(call(ip, "ota", token, body, resume_at=offset).get("staged"), "未收到写入回执")
        new = call(ip, "status", token)
        require(
            new.get("pending") == version
            and new["slot"] == info["slot"]
            and new.get("pending_build", build_id) == build_id,
            "未确认待启动版本",
        )
        print("签名和写入已确认，待启动", version, "请手动关机再开机，然后检查 status。")
    finally:
        try:
            call(ip, "logout", token, b"")
        except (OSError, ValueError, http.client.HTTPException):
            pass


def main():
    parser = argparse.ArgumentParser(description="赛博鱼缸局域网签名 OTA（支持自签密钥生成 + 固件 + 独立 reef/bgm 配乐资源 + USB-C 刷机）")
    commands = parser.add_subparsers(dest="cmd", required=True)
    kg = commands.add_parser("keygen", help="生成本地 ECDSA P-256 自签名密钥对与 access.txt 模板")
    kg.add_argument("--ap", default="Aquarium-DIY001", help="鱼缸 AP 热点名（如 Aquarium-A1B2C3）")
    kg.add_argument("--code", default=None, help="鱼缸后台管理码（可稍后在 firmware/.keys/access.txt 修改）")
    kg.add_argument("--force", action="store_true", help="覆盖已存在的本地签名密钥")

    bd = commands.add_parser("build", help="编译并签名鱼缸固件（若存在 reef/bgm 资源则一并打包）")
    bd.add_argument("--reef", type=Path, default=None, help="可选自定义 reef.rle 路径")
    bd.add_argument("--bgm", type=Path, default=None, help="可选自定义 bgm.qoa 配乐路径")

    bd.add_argument("--assets-from", type=Path, help="仅从可信的旧版 split-16mb-v1 USB ZIP 读取资源")
    commands.add_parser("verify-usb", help="离线校验 USB ZIP 的分区、地址、资源和摘要").add_argument("file", type=Path)

    pr = commands.add_parser("pack-reef", help="打包并签名独立动画资源 reef.rle -> reef-*.aq")
    pr.add_argument("--version", default="1.6.1")
    pr.add_argument("--src", type=Path, default=DEFAULT_REEF_SRC)

    pb = commands.add_parser("pack-bgm", help="打包并签名独立配乐资源 bgm.qoa -> bgm-*.aq")
    pb.add_argument("--version", default="1.6.1")
    pb.add_argument("--src", type=Path, default=DEFAULT_BGM_SRC)

    verify = commands.add_parser("verify", help="离线校验 .aq 升级包签名与完整性")
    verify.add_argument("file", type=Path)
    verify.add_argument("--device", help="额外核对定向应用包的设备 ID")
    feed = commands.add_parser("make-feed", help="本地生成 GitHub Pages 签名清单和 Releases 固件")
    feed.add_argument("--default", type=Path, help="可选，其他设备的通用应用包")
    feed.add_argument("--target", action="append", default=[], metavar="ID=FILE", help="设备专用固件，可重复")
    feed.add_argument("--notes", default="", help="更新说明，最多 192 个 UTF-8 字节")
    feed.add_argument("--out-dir", type=Path, default=DEST / "online")
    check_feed = commands.add_parser("verify-feed", help="核对本地清单、固件和指定设备的选择")
    check_feed.add_argument("file", type=Path)
    check_feed.add_argument("--device", help="控制台显示的设备 ID")
    commands.add_parser("status", help="查询局域网鱼缸状态").add_argument("ip")

    send = commands.add_parser("upload", help="通过局域网无线上传固件或 reef/bgm 配乐包")
    send.add_argument("ip")
    send.add_argument("file", type=Path)
    send.add_argument("--stable-usb", action="store_true", required=True, help="确认外部 USB 供电稳定")

    usb = commands.add_parser("flash-usb", help="首次 USB-C 刷入 16 MiB 分区固件包（保留 NVS）")
    usb.add_argument("bundle", type=Path)
    usb.add_argument("--port")
    usb.add_argument("--skip-assets", action="store_true", help="仅同布局 USB 重刷时保留已安装的资源")

    args = parser.parse_args()
    if args.cmd == "keygen":
        keygen(ap_name=args.ap, admin_code=args.code, force=args.force)
    elif args.cmd == "build":
        print(build(reef_src=args.reef, bgm_src=args.bgm, assets_from=args.assets_from))
    elif args.cmd == "pack-reef":
        print(pack_asset(ROLE_REEF, args.src, args.version))
    elif args.cmd == "pack-bgm":
        print(pack_asset(ROLE_BGM, args.src, args.version))
    elif args.cmd == "make-feed":
        make_feed(args.default, args.target, args.notes, args.out_dir)
    elif args.cmd == "verify-feed":
        result = verify_feed(args.file, (KEYS / "public.der").read_bytes(), args.device)
        print("签名与文件校验通过")
        if args.device:
            print(result or "该设备没有匹配固件")
        else:
            for file in result:
                print(file)
    elif args.cmd == "verify":
        role, ver = check_package(args.file.read_bytes(), (KEYS / "public.der").read_bytes(), args.device)
        print(f"签名与校验通过 ({ROLE_NAMES[role]}) {ver}")
    elif args.cmd == "verify-usb":
        verify_usb(args.file)
        print("USB 包布局与摘要校验通过", LAYOUT)
    elif args.cmd == "flash-usb":
        flash_usb(args.bundle, port=args.port, skip_assets=args.skip_assets)
    else:
        contact(args.ip, getattr(args, "file", None))


if __name__ == "__main__":
    try:
        main()
    except InvalidSignature:
        sys.exit("签名不匹配")
    except (OSError, ValueError, KeyError, zipfile.BadZipFile, struct.error, subprocess.CalledProcessError, http.client.HTTPException) as e:
        sys.exit(f"操作未确认，请核对状态后再操作。{e}")
