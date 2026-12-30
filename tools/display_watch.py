"""鱼缸显示和配乐状态核对。只读轮询或离线回看 JSONL，不采集屏幕像素。"""
import argparse
import datetime
import http.client
import ipaddress
import json
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path
import re
import sys
import time

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
sys.path.insert(0, str(ROOT / "firmware"))
import ota

TEMPLATE = HERE / 'display_watch.html'
OUT = ROOT / 'dist/display-watch.html'
KEYS = ('frames', 'vsyncs', 'animation_tick', 'animation_frames', 'animation_skips',
        'target_fps', 'scanning', 'backlight', 'lens_mm', 'bold', 'fixed', 'still',
        'duty_1024', 'slow_blocks', 'scan_gaps', 'panel_error', 'reading_pixels',
        'reef_ready', 'bgm_tracks', 'bgm_track', 'bgm_playing', 'volume', 'audio_error')


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def compact(status):
    # 白名单保留数值、版本和显示状态，管理接口的网络信息不发给浏览器。
    require(re.fullmatch(r'[0-9]+\.[0-9]+\.[0-9]+', status['version']) and
            re.fullmatch(r'[0-9a-f]{16}', status['build']), '设备标识格式错误')
    require(type(status['uptime']) is int and type(status['ready']) is bool, '运行状态错误')
    data = {k: status[k] for k in ('version', 'build', 'uptime', 'ready')}
    outputs = status['outputs']
    data.update({k: outputs[k] for k in KEYS if type(outputs.get(k)) in (int, bool)})
    require(data['lens_mm'] in (50, 60, 70, 80) and type(data['frames']) is int, '显示字段缺失')
    return data


def build(recording, dest):
    rows = []
    for line in recording.read_text(encoding='utf-8').splitlines():
        sample = json.loads(line)
        row = compact(sample)
        row.update(when=datetime.datetime.fromisoformat(sample['when']).isoformat(timespec='seconds'),
                   ts=round(sample['time'] * 1000))
        if rows:
            require(row['ts'] > rows[-1]['ts'] and row['build'] == rows[-1]['build']
                    and row['uptime'] >= rows[-1]['uptime'], '样本跨版本、重启或未按时间排序')
        rows.append(row)
    require(len(rows) > 1, '至少需要两条记录')
    payload = json.dumps(rows, separators=(',', ':')).replace('<', r'\u003c')
    dest.parent.mkdir(parents=True, exist_ok=True)
    dest.write_text(TEMPLATE.read_text(encoding='utf-8').replace('/* DATA */ null', payload), encoding='utf-8')
    print(dest, len(rows), 'samples')


def query(ip, ap):
    conn = ota.TankConnection(ip, 8080, timeout=3)
    try:
        conn.request('GET', '/api/status')
        res = conn.getresponse()
        require(res.status == 200, '状态请求失败')
        data = json.loads(res.read(16384))
    finally:
        conn.close()
    require(data.get('role') == 'tank' and data.get('ap') == ap, '鱼缸身份不符')
    return compact(data)


def serve(ip, port):
    require(any(ipaddress.IPv4Address(ip) in net for net in ota.IP_RANGES), '仅支持私有局域网地址')
    access = ota.KEYS / 'access.txt'
    require(access.is_file() and not access.stat().st_mode & 0o077, '请配置权限 0600 的 access.txt')
    ap = dict(s.split(' ', 1) for s in access.read_text(encoding='utf-8').splitlines() if ' ' in s).get('鱼缸热点')
    require(ap, '请先在 access.txt 填写实际鱼缸热点名')
    page = TEMPLATE.read_bytes()
    cache = {}

    class Browser(BaseHTTPRequestHandler):
        def do_GET(self):
            if self.headers.get('Host') != f'127.0.0.1:{self.server.server_port}':
                return self.send_error(403)
            if self.path == '/':
                body, mime = page, 'text/html'
            elif self.path == '/status' and self.headers.get('X-Tank-View') == '1':
                # 一个浏览器或多个标签共用读数，只有打开并显示页面才轮询。
                if time.monotonic() - cache.get('last', -10) >= 4.5:
                    cache.clear()
                    try:
                        cache['data'] = query(ip, ap)
                    except (ValueError, OSError, KeyError, TypeError, http.client.HTTPException):
                        cache['data'] = {'error': True}
                    cache['last'] = time.monotonic()
                body = json.dumps(dict(cache['data'], age=round((time.monotonic()-cache['last'])*1000))).encode()
                mime = 'application/json'
            else:
                return self.send_error(404)
            self.send_response(200)
            self.send_header('Cache-Control', 'no-store')
            self.send_header('X-Frame-Options', 'DENY')
            self.send_header('Content-Type', mime + '; charset=utf-8')
            self.send_header('Content-Length', str(len(body)))
            self.end_headers()
            self.wfile.write(body)

    with HTTPServer(('127.0.0.1', port), Browser) as server:
        print(f'http://127.0.0.1:{server.server_port}/', flush=True)
        server.serve_forever()


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--recording', type=Path, help='从已核对的多次状态记录生成独立离线页')
    parser.add_argument('--ip', default='192.168.4.1', help='鱼缸局域网地址')
    parser.add_argument('--port', type=int, default=18792)
    args = parser.parse_args()
    try:
        if args.recording:
            build(args.recording, OUT)
        else:
            serve(args.ip, args.port)
    except (ValueError, OSError, KeyError, TypeError) as exc:
        parser.error(str(exc))
