"""从本版 KiCad 直连标签、PCB 焊盘与 BOM 复核电源通路。"""
import re, csv, hashlib
from pathlib import Path
from cases import NET
BOARDDIR=Path(__file__).resolve().parent.parent
def verify(board=BOARDDIR):
    sch=(board/'tank.kicad_sch').read_text()
    pcb=(board/'tank.kicad_pcb').read_text()
    with (board/'BOM.csv').open() as f:
        bom={r['Reference']:r['Value'] for r in csv.DictReader(f)}
    def xy(x,y):
        return tuple(round(float(v),5) for v in (x,y))
    labels={xy(x,y):name for name,x,y in re.findall(r'^\(label "([^"]+)" \(at (\S+) (\S+) ',sch,re.M)}
    wires={xy(a,b):xy(c,d) for a,b,c,d in re.findall(r'^\(wire \(pts \(xy (\S+) ([^)]+)\) \(xy (\S+) ([^)]+)\)',sch,re.M)}
    symbols={s.split('"')[0]:s for s in sch.split('\n(symbol "Aquarium:')[1:]}
    schematic={}
    for s in sch.split('\n(symbol (lib_id "Aquarium:')[1:]:
        ref,x,y=re.match(r'([^"]+)"\) \(at (\S+) (\S+) 0\)',s).groups()
        for a,b,n in re.findall(r'\(pin passive line \(at (\S+) (\S+) [^\n]+?\(number "([^"]+)"',symbols[ref]):
            key=xy(float(x)+float(a),float(y)-float(b))
            if key in wires and wires[key] in labels:
                schematic[ref,n]=labels[wires[key]]
    actual={}
    for fp in pcb.split('\n\t(footprint ')[1:]:
        f=fp.split('\n\t)')[0]
        ref=re.search(r'\(property "Reference" "([^"]+)"',f)[1]
        for pad in f.split('\n\t\t(pad "')[1:]:
            found=re.search(r'\(net "/([^"]+)"',pad)
            if found: actual[ref,pad.split('"')[0]]=found[1]
    expected={}
    def add(ref,values):
        for k,v in enumerate(values.split(),1):
            if v!='-':expected[ref,str(k)]=v
    add('U2','BAT_NTC VBAT VBAT GND GND USB500 - GND CHG_N VSYS VSYS ILIM VBUS TMR - ISET GND')
    add('U3','VINA GND REG_FB 3V3 3V3 BB_L2 BB_L2 BB_L1 BB_L1 VSYS_SW VSYS_SW VSYS_SW GND - GND')
    add('D1','CHG_N CHG_LED_A')
    add('R8','VBUS CHG_LED_A')
    add('F1','USB_5V VBUS')
    add('Q1','PWR_GATE VSYS VSYS_SW')
    add('Q2','PWR_HOLD GND PWR_SWITCH')
    add('SW1','GND KEY_CONTACT')
    add('D3','PWR_SWITCH PWR_KEY_N KEY_CONTACT')
    add('L1','BB_L2 BB_L1')
    add('J2','GND VBAT')
    add('J6','BAT_NTC GND')
    add('TP2','GND')
    add('TP3','3V3')
    for n in ['A4','A9','B4','B9']:expected['J1',n]='USB_5V'
    for n in ['7','8']:expected['U5',n]='VSYS_SW'
    expected['U1','39']='PWR_HOLD'
    expected['U1','2']='3V3'
    nodes={'sw':'VSYS_SW','sys':'VSYS','gate':'PWR_GATE','ps':'PWR_SWITCH','pkey':'PWR_KEY_N','fb':'REG_FB',
           'out':'3V3','en1':'USB500','vbus':'VBUS','0':'GND','vina':'VINA'}
    def nominal(t):
        token=t.lower().split()[0].replace('uf','u').replace('nf','n')
        v,u=re.fullmatch(r'([.0-9]+)([a-z]*)',token).groups()
        return float(v)*{'u':1e-6,'n':1e-9,'r':1,'':1,'k':1000,'m':1e6,'meg':1e6}[u]
    for ref,n1,n2,val in re.findall(r'^([RC]\d+) (\w+) (\w+) (\S+)',NET,re.M):
        add(ref,nodes[n1]+' '+nodes[n2])
        if val=='{gateCap}':val=re.search('gateCap=(\\S+)',NET)[1]
        assert abs(nominal(val)-nominal(bom[ref]))<1e-10,(ref,val,bom[ref])
    rows=[]
    for pin,net in sorted(expected.items()):
        assert net==actual.get(pin)==schematic.get(pin),(pin,net,actual.get(pin),schematic.get(pin))
        rows.append([*pin,bom[pin[0]],net,schematic[pin],actual[pin]])
    return rows
if __name__=='__main__':print('已核对引脚',len(verify()))
