"""Verify the D395 contact order using KiCad 10, the plotted X2 pads and the viewer."""
import argparse
import csv
import json
from pathlib import Path
import re
import subprocess
import tempfile
import xml.etree.ElementTree as ET
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parent
# D395N930UV0 pp. 5, 7: front view, flex below. B0/R0 are grounded for RGB565.
PANEL = """LEDA LEDK1 LEDK2 GND VCI DISP NC NC NC NC NC PCLK DE VS HS
B0 B1 B2 B3 B4 B5 G0 G1 G2 G3 G4 G5 R0 R1 R2 R3 R4 R5 GND NC NC NC NC NC GND""".split()
NET = """LED_A LED_K LED_K GND 3V3 LCD_DISP NC NC NC NC NC LCD_PCLK LCD_DE LCD_VS LCD_HS
GND B1 B2 B3 B4 B5 G0 G1 G2 G3 G4 G5 GND R1 R2 R3 LCD_R4 LCD_R5 GND NC NC NC NC NC GND""".split()
# Module pad numbers, not GPIO numbers. Includes all timing and RGB565 signals.
ESP = dict(zip("B1 B2 B3 B4 B5 G0 G1 G2 G3 G4 G5 R1 R2 R3 LCD_R4 LCD_R5 LCD_PCLK LCD_DE LCD_VS LCD_HS".split(),
               [4,5,6,7,12,17,18,19,20,21,22,8,9,10,23,33,24,25,32,31]))


def normalized(name):
    return 'NC' if name.startswith('unconnected-') else name.lstrip('/')


def pad_flashes(data):
    """Read Gerber X2 attributes (a net may be inherited from the previous pad)."""
    pins = {}
    owner = net = None
    for line in data.splitlines():
        if line.startswith('%TO.P,'):
            owner = line[6:-2].split(',')[:2]
        elif line.startswith('%TO.N,'):
            net = line[6:-2]
        elif line == '%TD*%':
            owner = net = None
        elif owner and owner[0]=='J4' and owner[1].isdigit():
            xy = re.fullmatch(r'X(-?\d+)Y(-?\d+)D03\*',line)
            if xy:
                x,y=map(int,xy.groups())
                pins[int(owner[1])] = (round(x/1e6-30,4),round(-y/1e6-30,4),normalized(net))
    return pins


def netlist(cli):
    d=ROOT
    with tempfile.TemporaryDirectory() as scratch:
        q=Path(scratch)
        subprocess.run([cli,'sch','export','netlist','--format','kicadxml','-o',str(q/'nets.xml'),
                        str(d/'tank.kicad_sch')],check=True)
        subprocess.run([cli,'pcb','drc','--refill-zones','--schematic-parity','--all-track-errors',
                        '--format','json','-o',str(q/'check.json'),str(d/'tank.kicad_pcb')],check=True)
        report=json.loads((q/'check.json').read_text())
        assert not report['schematic_parity'] and not report['unconnected_items']
        assert not [v for v in report['violations'] if v['severity']=='error']
        return {(node.get('ref'),node.get('pin')):normalized(n.get('name'))
              for n in ET.parse(q/'nets.xml').findall('./nets/net') for node in n.findall('node')}

def board_nets():
    """Read this project's KiCad 10 pad nets directly without invoking KiCad."""
    nets = {}
    for fp in (ROOT/'tank.kicad_pcb').read_text().split('\n\t(footprint ')[1:]:
        fp = fp.split('\n\t)')[0]
        ref = re.search(r'\(property "Reference" "([^"]+)"', fp)[1]
        for pad in fp.split('\n\t\t(pad "')[1:]:
            net = re.search(r'\(net "([^"]+)"', pad)
            if net:
                nets[ref, pad.split('"')[0]] = normalized(net[1])
    return nets


def verify(cli):
    nets = board_nets() if cli is None else netlist(cli)
    boards=json.loads((ROOT.parents[1]/'enclosure-v3/cad/boards.js').read_text().split('=',1)[1].strip().rstrip(';'))
    jack=next(p for p in boards['tank']['parts'] if p['ref']=='J4')
    with ZipFile(ROOT.parent/'gerber/tank-R1.0-2L-Gerber.zip') as z:
        pads=pad_flashes(z.read('tank-B_Cu.gbl').decode())
    assert len(pads)==len(NET)==len(PANEL)==40 and jack['layer']=='B'
    rows=[['D395 屏脚','屏信号','J4 座脚','PCB 网络','顶视 X/mm','顶视 Y/mm']]
    for pin,(signal,name) in enumerate(zip(PANEL,NET),1):
        j=41-pin
        x=25.25+(pin-1)*.5
        assert pads[j]==(x,61.30,name),(pin,j,name,pads[j])
        assert jack['padXY'][j-1]==[x,61.30] and normalized(jack['pins'][str(j)])==name
        assert nets['J4',str(j)]==name,(pin,j,name)
        if name in ESP:
            assert nets['U1',str(ESP[name])]==name
        rows.append([str(pin),signal,str(j),name,f'{x:.2f}','61.30'])
    assert nets['R19','1']=='LED_K' and nets['D2','1']=='LED_A'
    assert nets['R18','2']=='LCD_DISP' and nets['U3','4']=='3V3'
    return rows


if __name__=='__main__':
    if not __debug__:
        raise SystemExit('Checks require Python assertions enabled')
    parser=argparse.ArgumentParser()
    parser.add_argument('--cli',default='kicad-cli')
    parser.add_argument('--write-csv',action='store_true')
    parser.add_argument('--pcb-only',action='store_true',help='直接读取 PCB 焊盘，跳过原理图网表与 DRC')
    options=parser.parse_args()
    rows=verify(None if options.pcb_only else options.cli)
    out=ROOT/'D395-J4.csv'
    if options.write_csv:
        with out.open('w',encoding='utf-8-sig',newline='') as stream:
            csv.writer(stream).writerows(rows)
    with out.open(encoding='utf-8-sig',newline='') as stream:
        assert rows==list(csv.reader(stream))
    checks = 'PCB pads only (no schematic/DRC)' if options.pcb_only else 'netlist + DRC'
    print(f'PASS D395: screen -> FH12 -> {checks}, X2 Gerber, preview, CSV (40/40)')
