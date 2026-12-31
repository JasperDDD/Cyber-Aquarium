"""Offline Tank OTA protocol tests. Keys, synthetic image, upload server and slots are 100% self-contained."""
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import zipfile
import tempfile
import unittest
from unittest.mock import patch
from cryptography.hazmat.primitives.asymmetric import ec
from cryptography.hazmat.primitives import serialization as ser
from cryptography.exceptions import InvalidSignature

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
import ota


def make_synthetic_tank_app(version: str, public_der: bytes, size: int = 131072) -> bytes:
    """Construct a deterministic ESP32-S3 aquarium_tank app image descriptor for offline OTA verification."""
    image = bytearray(os.urandom(size))
    image[0] = 0xE9
    image[2:4] = b"\x02\x40"
    image[12:14] = b"\x09\x00"
    image[23] = 1
    image[48:80] = version.encode("ascii").ljust(32, b"\0")
    image[80:112] = b"aquarium_tank".ljust(32, b"\0")
    image[176:184] = hashlib.sha256(version.encode("ascii")).digest()[:8]
    image[1024 : 1024 + len(public_der)] = public_der
    end_key = 1024 + len(public_der)
    image[end_key : end_key + 9] = b"/api/ota\0"
    image[-32:] = hashlib.sha256(image[:-32]).digest()
    return bytes(image)


class LocalOTA(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.key = ec.generate_private_key(ec.SECP256R1())
        self.der = self.key.public_key().public_bytes(ser.Encoding.DER, ser.PublicFormat.SubjectPublicKeyInfo)
        priv = self.root / "test.pem"
        priv.write_bytes(self.key.private_bytes(ser.Encoding.PEM, ser.PrivateFormat.PKCS8, ser.NoEncryption()))
        priv.chmod(0o600)
        os.link(priv, self.root / "signing.pem")
        self.file = self.root / "test.aq"
        app = make_synthetic_tank_app("2.0.0", self.der)
        ota.sign_app(app, "2.0.0", priv, self.file)
        self.data = self.file.read_bytes()
        (self.root / "public.der").write_bytes(self.der)
        access = self.root / "access.txt"
        access.write_text("鱼缸热点 Aquarium-TEST\n管理码 test-only\n", encoding="utf-8")
        access.chmod(0o600)

    def test_keygen_creates_secure_p256_files(self):
        kdir = self.root / "generated-keys"
        ota.keygen(ap_name="Aquarium-DIY888", admin_code="secret123", key_dir=kdir)
        self.assertTrue((kdir / "signing.pem").is_file())
        self.assertTrue((kdir / "public.der").is_file())
        self.assertTrue((kdir / "access.txt").is_file())
        self.assertEqual((kdir / "signing.pem").stat().st_mode & 0o077, 0)
        self.assertEqual((kdir / "access.txt").stat().st_mode & 0o077, 0)
        self.assertIn("Aquarium-DIY888", (kdir / "access.txt").read_text(encoding="utf-8"))
        ota.keygen(key_dir=kdir, force=True)
        with patch.object(ota, "KEYS", kdir), patch.object(ota, "call") as call:
            with self.assertRaisesRegex(ValueError, "LOCALINFO"):
                ota.contact("192.168.4.1")
            call.assert_not_called()

    def test_valid_and_rejections(self):
        for legacy in ("", "paired=0 "):
            line = f"BAT2+ tank HOLD=1 product MAC=00:00:00:00:00:00 {legacy}ready=1 lens=50"
            self.assertEqual(ota.TANK_STATUS_RE.search(line)["ready"], "1")
        self.assertEqual(ota.check(self.data, self.der), "2.0.0")
        for index in (0, 4, 5, 7, 8, 12, 44, 79, 80, 81, -1):
            changed = bytearray(self.data)
            changed[index] ^= 1
            with self.assertRaises((ValueError, InvalidSignature)):
                ota.check(bytes(changed), self.der)
        with self.assertRaises(ValueError):
            ota.check(self.data[:-64], self.der)
        wrong = ec.generate_private_key(ec.SECP256R1()).public_key()
        with self.assertRaises(InvalidSignature):
            ota.check(self.data, wrong.public_bytes(ser.Encoding.DER, ser.PublicFormat.SubjectPublicKeyInfo))

    def test_versions(self):
        self.assertGreater(ota.numbers("1.10.0"), ota.numbers("1.9.20"))
        for bad in ("01.1.0", "1.0", "-1.3.2", "1.5.2+beta", "4294967296.1.1"):
            with self.assertRaises(ValueError):
                ota.numbers(bad)

    def test_avoid_public_or_proxy(self):
        with patch.object(ota, "TankConnection") as socket:
            for addr in ("example.org", "127.0.0.1", "8.8.8.8", "192.168.4.1:80"):
                with self.assertRaises(ValueError):
                    ota.call(addr, "status")
            socket.assert_not_called()

    def test_paced_transfer(self):
        data = self.data[:8301]
        with patch.object(ota, "TankConnection") as constructor, patch("ota.time.sleep") as pause:
            connection = constructor.return_value
            response = connection.getresponse.return_value
            response.status = 200
            response.read.return_value = b'{"staged":true}'
            self.assertTrue(ota.call("192.168.4.1", "ota", "session", data)["staged"])
            connection.request.assert_called_once()
            method, url, body, headers = connection.request.call_args.args
            self.assertEqual((method, url, body), ("POST", "/api/ota", None))
            self.assertEqual(int(headers["Content-Length"]), len(data))
            self.assertEqual(headers["X-Power"], "stable")
            chunks = [c.args[0] for c in connection.send.call_args_list]
            self.assertTrue(all(len(c) <= 2048 for c in chunks))
            self.assertEqual(b"".join(chunks), data)
            self.assertEqual(pause.call_count, len(chunks))
            connection.close.assert_called_once()

    def test_upload_receipts(self):
        state = dict(layout=ota.LAYOUT, ap="Aquarium-TEST", ready=True, version="1.1.0", slot="ota_0")
        for diff in ({"ap": "another"}, {"ready": False}, {"version": "2.0.0"}, {"pending": "1.2.0"}):
            with patch.object(ota, "KEYS", self.root), patch.object(
                ota, "call", side_effect=[dict(token="local"), {**state, **diff}, {}]
            ) as call:
                with self.assertRaises(ValueError):
                    ota.contact("192.168.4.1", self.file)
                self.assertNotIn("ota", [c.args[1] for c in call.call_args_list])
        for pending in ("2.0.0", "1.2.0"):
            with patch.object(ota, "KEYS", self.root), patch.object(
                ota,
                "call",
                side_effect=[dict(token="local"), state, dict(staged=True), dict(state, pending=pending), {}],
            ) as call:
                if pending == "2.0.0":
                    ota.contact("192.168.4.1", self.file)
                else:
                    with self.assertRaises(ValueError):
                        ota.contact("192.168.4.1", self.file)
                self.assertEqual([c.args[1] for c in call.call_args_list], ["login", "status", "ota", "status", "logout"])
                self.assertEqual(call.call_args_list[2].args[-1], self.data)

    def test_low_battery_prevents_transfer(self):
        info = dict(
            ap="Aquarium-TEST",
            layout=ota.LAYOUT,
            ready=True,
            version="1.1.14",
            battery=dict(state="low", mv=3540, ota_blocked=True),
        )
        with patch.object(ota, "KEYS", self.root), patch(
            "ota.call", side_effect=[dict(token="a"), info, {}]
        ) as call:
            with self.assertRaisesRegex(ValueError, "电量偏低"):
                ota.contact("192.168.4.1", self.file)
            self.assertEqual([c.args[1] for c in call.call_args_list], ["login", "status", "logout"])

    def test_resume_after_disconnect(self):
        old = dict(layout=ota.LAYOUT, ap="Aquarium-TEST", ready=True, version="1.1.3", slot="ota_1", resume_block=32768)
        head = 81 + self.data[80]
        checkpoint = dict(
            kind="app",
            sha256=self.data[44:76].hex(),
            size=len(self.data) - head,
            version="2.0.0",
            offset=65536,
        )
        with patch.object(ota, "KEYS", self.root), patch("ota.time.sleep"), patch.object(
            ota,
            "call",
            side_effect=[
                dict(token="a"),
                old,
                ConnectionResetError(),
                {},
                dict(token="b"),
                dict(old, resume=checkpoint),
                dict(staged=True),
                dict(old, pending="2.0.0"),
                {},
            ],
        ) as call:
            ota.contact("192.168.4.1", self.file)
            first, second = [c for c in call.call_args_list if c.args[1] == "ota"]
            self.assertEqual(first.kwargs["resume_at"], 0)
            self.assertEqual(second.kwargs["resume_at"], 65536)
            self.assertEqual(second.args[2], "b")
            self.assertEqual(second.args[3], self.data[:head] + self.data[head + 65536 :])
        checkpoint["offset"] = 65535
        with self.assertRaises(ValueError):
            ota.remaining(dict(old, resume=checkpoint), self.data, "2.0.0")
        checkpoint["sha256"] = "00" * 32
        self.assertEqual(ota.remaining(dict(old, resume=checkpoint), self.data, "2.0.0"), (0, self.data))

    def test_ack_lost_after_commit(self):
        old = dict(layout=ota.LAYOUT, ap="Aquarium-TEST", ready=True, version="1.1.4", slot="ota_0")
        with patch.object(ota, "KEYS", self.root), patch("ota.time.sleep"), patch.object(
            ota,
            "call",
            side_effect=[
                dict(token="a"),
                old,
                TimeoutError(),
                {},
                dict(token="b"),
                dict(old, pending="2.0.0"),
                {},
            ],
        ) as call:
            ota.contact("192.168.4.1", self.file)
            self.assertEqual(sum(c.args[1] == "ota" for c in call.call_args_list), 1)

    def test_reboot_before_ack(self):
        old = dict(layout=ota.LAYOUT, ap="Aquarium-TEST", ready=True, version="1.1.6", slot="ota_0")
        app = self.data[81 + self.data[80] :]
        running = dict(old, version="2.0.0", slot="ota_1", confirmed=True, build=app[176:184].hex())
        for diff in (
            {},
            {"confirmed": False},
            {"build": "different"},
            {"ready": False},
            {"pending": "2.0.1"},
            {"build": None},
        ):
            with self.subTest(diff=diff), patch.object(ota, "KEYS", self.root), patch(
                "ota.time.sleep"
            ), patch.object(
                ota,
                "call",
                side_effect=[
                    dict(token="a"),
                    old,
                    TimeoutError(),
                    {},
                    dict(token="b"),
                    dict(running, **diff),
                    {},
                ],
            ) as call:
                if diff:
                    with self.assertRaises(ValueError):
                        ota.contact("192.168.4.1", self.file)
                else:
                    ota.contact("192.168.4.1", self.file)
                self.assertEqual(sum(c.args[1] == "ota" for c in call.call_args_list), 1)

    def test_asset_packages_and_partition_images(self):
        priv = self.root / "test.pem"
        for role, magic, name in ((ota.ROLE_REEF, b"AQD6", "reef"), (ota.ROLE_BGM, b"AQB1", "bgm")):
            payload = magic + bytes(range(64)) * 20
            img = ota.build_asset_partition_image(payload if name == "reef" else None,
                                                  payload if name == "bgm" else None, "1.5.0")
            self.assertEqual(len(img), ota.POOL_SIZE)
            offset = 0 if name == "reef" else 4096
            self.assertEqual(img[offset:offset+5], b"AQA2" + bytes([role]))
            self.assertEqual(ota.read_asset(img, role), payload)
            self.assertEqual(img[8192:12288], b"\xff" * 4096)
            start = 12288 if name == "reef" else ota.POOL_SIZE - 4096
            self.assertEqual(img[start:start+len(payload)], payload)
            pkg = self.root / f"{name}.aq"
            ota.sign_asset(role, payload, "1.5.0", priv, pkg)
            raw = pkg.read_bytes()
            self.assertEqual(ota.check_package(raw, self.der), (role, "1.5.0"))
            bad = bytearray(raw)
            bad[-1] ^= 1
            with self.assertRaises(ValueError):
                ota.check_package(bytes(bad), self.der)

            sha16 = raw[44:52].hex()
            base_state = dict(
                ap="Aquarium-TEST",
                layout=ota.LAYOUT,
                ready=True,
                version="1.5.0",
                slot="ota_0",
                resume_block=32768,
                assets={
                    "reef": dict(present=True, valid=False, bytes=0, capacity=ota.ASSET_CAPACITY),
                    "bgm": dict(present=True, valid=False, bytes=0, capacity=ota.ASSET_CAPACITY),
                },
            )
            after_state = json.loads(json.dumps(base_state))
            after_state["assets"][name].update(valid=True, version="1.5.0", sha=sha16, bytes=len(payload))
            with patch.object(ota, "KEYS", self.root), patch.object(
                ota,
                "call",
                side_effect=[
                    dict(token="t"),
                    base_state,
                    dict(staged=True, applied=True, kind=name),
                    after_state,
                    {},
                ],
            ) as call:
                ota.contact("192.168.4.1", pkg)
                self.assertEqual(
                    [c.args[1] for c in call.call_args_list], ["login", "status", "ota", "status", "logout"]
                )
            with patch.object(ota, "KEYS", self.root), patch.object(
                ota, "call", side_effect=[dict(token="t"), after_state, {}]
            ) as call:
                ota.contact("192.168.4.1", pkg)
                self.assertEqual([c.args[1] for c in call.call_args_list], ["login", "status", "logout"])
            legacy = dict(ap="Aquarium-TEST", ready=True, version="1.3.3", slot="ota_0")
            with patch.object(ota, "KEYS", self.root), patch.object(
                ota, "call", side_effect=[dict(token="t"), legacy, {}]
            ) as call:
                with self.assertRaisesRegex(ValueError, "USB 分区迁移"):
                    ota.contact("192.168.4.1", pkg)
                self.assertNotIn("ota", [c.args[1] for c in call.call_args_list])

    def test_shared_capacity_and_protocol(self):
        self.assertEqual(self.data[5], 2)
        legacy = bytearray(self.data)
        legacy[5] = 1
        with self.assertRaisesRegex(ValueError, "升级包"):
            ota.check_package(legacy, self.der)
        reef = b"AQD6" + bytes(8 * 1024**2 - 4)
        bgm = b"AQB1" + bytes(ota.ASSET_CAPACITY - len(reef) - 4)
        img = ota.build_asset_partition_image(reef, bgm, "test")
        self.assertEqual(img[12288:], reef + bgm)
        with self.assertRaisesRegex(ValueError, "超过共享区"):
            ota.build_asset_partition_image(reef + b"x", bgm[:-1], "test")
        with self.assertRaises(ValueError):
            ota.read_asset(img[:-1] + b"!", ota.ROLE_BGM)
        package = self.root / "large.aq"
        ota.sign_asset(ota.ROLE_REEF, reef, "test", self.root / "test.pem", package)
        data = package.read_bytes()
        self.assertEqual(ota.check_package(data, self.der), (3, "test"))
        self.assertEqual(data[5], 1)
        head = 81 + data[80]
        saved = dict(offset=32768, kind="reef", version="test", size=len(reef), sha256=data[44:76].hex())
        info = dict(resume=saved, resume_block=32768, layout=ota.LAYOUT, ap="Aquarium-TEST",
                    ready=True, assets=dict(reef=dict(present=True, capacity=len(reef)-4096)))
        self.assertEqual(ota.remaining(info, data, "test"), (32768, data[:head] + reef[32768:]))
        self.assertEqual(ota.remaining(info, data, "new")[0], 0)
        saved["kind"] = "bgm"
        self.assertEqual(ota.remaining(info, data, "test")[0], 0)
        for file, status, why in ((package, info, "可用容量"), (self.file, dict(info, layout="old"), "USB")):
            with patch.object(ota, "KEYS", self.root), patch("ota.call", side_effect=[
                    dict(token="a"), status, {}]) as call:
                with self.assertRaisesRegex(ValueError, why):
                    ota.contact("192.168.4.1", file)
                self.assertNotIn("ota", [c.args[1] for c in call.call_args_list])

    def test_legacy_usb_import(self):
        path = self.root / "old.zip"
        reef, bgm = b"AQD6" + bytes(4000), b"AQB1" + bytes(5000)
        for error in ("", "digest", "address", "header"):
            manifest = dict(layout="split-16mb-v1", segments={})
            with zipfile.ZipFile(path, "w") as z:
                for name, addr, role, data in (("reef.bin", 0x410000, 3, reef), ("bgm.bin", 0xa10000, 4, bgm)):
                    hdr = struct.pack("<4sBBHI32s32s", b"AQA1", role, 0, 0, len(data), b"1.4.8",
                                      hashlib.sha256(data).digest())
                    sha = bytes(32) if error == "header" else hashlib.sha256(hdr).digest()
                    blob = (hdr + sha).ljust(4096, b"\xff") + data
                    z.writestr(name, blob)
                    manifest["segments"][name] = dict(offset=0x9000 if error == "address" else addr,
                        size=len(blob), sha256="wrong" if error == "digest" else hashlib.sha256(blob).hexdigest())
                z.writestr("manifest.json", json.dumps(manifest))
            if error:
                with self.assertRaises(ValueError):
                    ota.legacy_assets(path)
            else:
                self.assertEqual(ota.legacy_assets(path), [reef, bgm])
                with self.assertRaisesRegex(ValueError, "USB 布局"):
                    ota.verify_usb(path)

    def test_usb_bundle(self):
        app = self.data[81 + self.data[80]:]
        table = b"".join(struct.pack("<HBBII16sI", 0x50AA, *fields, 0) for fields in ota.SLOTS)
        table += b"\xeb\xeb" + b"\xff" * 14 + hashlib.md5(table).digest()
        images = {"bootloader.bin": make_synthetic_tank_app("2.0.0", self.der, 8192),
                  "partitions.bin": table.ljust(3072, b"\xff"), "ota.bin": b"\xff" * 8192, "app.bin": app}
        assets = ota.build_asset_partition_image(None, None, "2.0.0")
        with patch.object(ota, "DEST", self.root):
            path = ota.write_usb_bundle("2.0.0", images, assets)
        self.assertEqual(ota.verify_usb(path), {**images, "assets.bin": assets})
        with zipfile.ZipFile(path) as z:
            manifest = json.loads(z.read("manifest.json"))
            self.assertEqual(manifest["segments"]["assets.bin"]["offset"], 0x410000)
            compile(z.read("flash_usb.py"), "flash_usb.py", "exec")
            manifest["segments"]["assets.bin"]["offset"] = 0x9000
            wrong = self.root / "wrong.zip"
            with zipfile.ZipFile(wrong, "w", zipfile.ZIP_DEFLATED) as out:
                for name in manifest["segments"]:
                    out.writestr(name, z.read(name))
                out.writestr("manifest.json", json.dumps(manifest))
        with self.assertRaisesRegex(ValueError, "地址"):
            ota.verify_usb(wrong)

    def online_feed(self, mixed=False):
        default = None
        if mixed:
            default = self.root / "default.aq"
            ota.sign_app(make_synthetic_tank_app("2.1.0", self.der), "2.1.0", self.root / "test.pem", default)
        with patch.object(ota, "KEYS", self.root):
            return ota.make_feed(default, ["00"*16+"="+str(self.file)], "测试升级", self.root / "feed")

    def run_policy(self, path, expected):
        if os.environ.get("AQ_ONLINE_TEST"):
            subprocess.run([os.environ["AQ_ONLINE_TEST"], self.root / "public.der", path, expected], check=True)

    def test_online_target_only(self):
        path = self.online_feed()
        file = ota.verify_feed(path, self.der, "00"*16)
        self.assertIsNone(ota.verify_feed(path, self.der, "aa"*16))
        self.run_policy(path, file.stem[5:] + "-only")
        data = file.read_bytes()
        self.assertEqual(data[5], 3)
        self.assertEqual(ota.check_package(data, self.der, "00"*16), (1, "2.0.0"))
        with self.assertRaisesRegex(ValueError, "不适用于"):
            ota.check_package(data, self.der, "aa"*16)
        fake = data[:81] + ota.target_tag("aa"*16) + data[97:]
        with self.assertRaises(InvalidSignature):
            ota.check_package(fake, self.der, "aa"*16)
        # A locally uploaded copy must not go to a different device.
        old = dict(ap="Aquarium-TEST", layout=ota.LAYOUT, ready=True, version="1.6.0",
                   slot="ota_0", remote=dict(device_id="aa"*16))
        with patch.object(ota, "KEYS", self.root), patch.object(
                ota, "call", side_effect=[dict(token="t"), old, {}]) as call:
            with self.assertRaisesRegex(ValueError, "指定设备"):
                ota.contact("192.168.4.1", file)
            self.assertNotIn("ota", [c.args[1] for c in call.call_args_list])

    def test_online_priority_and_tamper(self):
        path = self.online_feed(True)
        target = ota.verify_feed(path, self.der, "00"*16)
        default = ota.verify_feed(path, self.der, "aa"*16)
        self.assertEqual((target.parent.name, default.parent.name), ("v2.0.0", "v2.1.0"))
        self.run_policy(path, target.stem[5:])
        snapshot = path.read_bytes()
        manifest = json.loads(snapshot)["manifest"]
        manifest["packages"].reverse()
        path.write_bytes(ota.feed_bytes(manifest, self.key))
        self.run_policy(path, target.stem[5:])
        path.write_bytes(snapshot.replace(b"aquarium_tank", b"unknown_model"))
        with self.assertRaises(InvalidSignature):
            ota.verify_feed(path, self.der)
        self.run_policy(path, "reject")
        manifest["layout"] = "old"
        path.write_bytes(ota.feed_bytes(manifest, self.key))
        self.run_policy(path, "reject")
        manifest["layout"] = ota.LAYOUT
        manifest["packages"] *= 2
        path.write_bytes(ota.feed_bytes(manifest, self.key))
        self.run_policy(path, "reject")
        path.write_bytes(snapshot)
        target.write_bytes(default.read_bytes())
        with self.assertRaisesRegex(ValueError, "文件与清单不符"):
            ota.verify_feed(path, self.der)

    def test_online_publication_limits(self):
        target = "ab"*16+"="+str(self.file)
        music = self.root / "bgm.aq"
        ota.sign_asset(ota.ROLE_BGM, b"AQB1"+bytes(100), "test", self.root / "test.pem", music)
        with patch.object(ota, "KEYS", self.root):
            for default, targets, notes in (
                    (music, [], ""), (None, [], ""), (None, [target, target], ""),
                    (None, ["invalid="+str(self.file)], ""), (self.file, [target], ""),
                    (self.file, [], "长"*65)):
                with self.assertRaises(ValueError):
                    ota.make_feed(default, targets, notes, self.root / "rejected")
                self.assertFalse((self.root / "rejected").exists())


if __name__ == "__main__":
    unittest.main(verbosity=2)
