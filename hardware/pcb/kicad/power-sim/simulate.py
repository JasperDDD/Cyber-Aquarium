"""批量运行 ngspice，保存分阶段统计和可交互波形。"""
import csv,hashlib,json,itertools,os,re,subprocess,tempfile,sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import numpy as np
from cases import CASES, LEADS, LOADS, HERE, NET, netlist
from verify import verify, BOARDDIR
TAGS=['adapter_V','F1_in_V','F1_out_V','C3_V','C6_V','TP3_V','gate_V','C5_V','FB_V','EN1_V','adapter_A']
NUMS=[2,3,4,5,6,7,8,9,10,11,12]
WINDOWS=[(20,90),(300,1000),(1400,1500)]
def run(text):
    with tempfile.TemporaryDirectory(prefix='tank-ng-') as tmp:
        (Path(tmp)/'run.cir').write_text(text)
        p=subprocess.run([os.environ.get('NGSPICE','ngspice'),'-n','-b','run.cir'],cwd=tmp,
                         stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,timeout=45)
        if p.returncode or re.search(r'Error|Warning|aborted|failed|timestep too small',p.stdout,re.I):
            raise ValueError(p.stdout[-1500:])
        d=np.loadtxt(Path(tmp)/'run.dat',skiprows=1)
        assert d.shape[1]==15 and d[-1,0]>=1.499999 and np.isfinite(d).all() and np.all(np.diff(d[:,0])>0),(d.shape, d[-1,0],np.min(np.diff(d[:,0])))
        assert (d[:,2:8].min()>-0.15 and d[:,2:8].max()<5.30),d[:,2:8].min(axis=0)
        return d
def compact(t,y):
    # 删除近似共线的点，每个通道保持同一时间轴，绝对偏差不超过 2 mV 或 1 mA。
    z=y/np.array([0.002]*10+[0.001])
    keep={0,len(t)-1}
    for m in [99.99,100,1100,1100.01]:keep.add(int(np.argmin(abs(t-m))))
    stack=list(zip(sorted(keep),sorted(keep)[1:]))
    while stack:
        a,b=stack.pop()
        if b<=a+1:continue
        f=(t[a+1:b]-t[a])/(t[b]-t[a])
        errs=abs(z[a+1:b]-z[a]-f[:,None]*(z[b]-z[a]))
        j=errs.argmax()
        if errs.flat[j]>1:
            c=a+1+j//z.shape[1]
            keep.add(c);stack.extend([(a,c),(c,b)])
    ids=sorted(keep)
    return np.column_stack([t[ids].round(10),y[ids].round(6)]).tolist()
def stats(d):
    t=d[:,0]*1000;y=d[:,NUMS]
    win=[]
    for a,b in WINDOWS:
        ts=np.r_[a,t[(t>a)&(t<b)],b]
        yy=np.column_stack([np.interp(ts,t,x) for x in y.T])
        mean=(np.diff(ts)@(yy[1:]+yy[:-1]))/(2*(b-a))
        win.append(np.stack([mean,yy.min(axis=0),yy.max(axis=0)]).round(6).tolist())
    # 只检测电压先下降再恢复的事件。CHG 状态无法从 VBUS 唯一计算。
    resets=[];low=False
    for ti,v in zip(t,d[:,4]):
        if v<3.05:low=True
        if low and v>3.4:resets.append(round(float(ti),4));low=False
    return dict(win=win,recover=resets,peak=float(d[:,12].max().round(6)))
def one(args):
    case,r,m=args
    key=f'{case[0]}-{round(r*100)}-{m}'
    try:
        spec=netlist(case,r,m)
        d=run(spec)
        result=stats(d)
        result['trace']=compact(d[:,0]*1000,d[:,NUMS])
        return key,result
    except Exception as e:
        raise ValueError(key+': '+str(e)) from e
def writecsv(f,rows):
    with f.open('w',encoding='utf-8-sig',newline='') as w:csv.writer(w).writerows(rows)
def build(out):
    out.mkdir(exist_ok=True,parents=True)
    rows=verify()
    writecsv(out/'nets.csv',[['元件','脚号','BOM','模型对应网络','KiCad 原理图','PCB 焊盘'],*rows])
    digest={f:hashlib.sha256((BOARDDIR/f).read_bytes()).hexdigest() for f in ['tank.kicad_sch','tank.kicad_pcb','BOM.csv']}
    print('KiCad 匹配',len(rows),'个引脚',flush=True)
    args=list(itertools.product(CASES,LEADS,LOADS))
    with ThreadPoolExecutor(5) as ex:data=dict(ex.map(one,args))
    summary=[['scenario','情形','回路电阻_Ω','负载设定_mA','阶段','窗口_ms','VBUS恢复次数_全程','仿真电源峰值_A']+
             [c+'_'+tag for tag in ['avg','min','max'] for c in TAGS]]
    for (case,r,m),(key,obj) in zip(args,data.items()):
        for j,w in enumerate(obj['win']):
            summary.append([key,case[1],r,m,['按下前','按住','松手后'][j],'%d-%d'%WINDOWS[j],len(obj['recover']),obj['peak'],*sum(w,[])])
    writecsv(out/'summary.csv',summary)
    default=data['base-35-150']['win']
    assert 4.37<default[0][0][3]<4.42 and default[0][0][5]<.01
    assert 3.23<default[1][0][5]<3.31 and default[2][0][5]<.02
    assert data['keep-35-150']['win'][2][0][5]>3.2
    assert data['gate-35-150']['win'][1][0][4]<.01
    assert data['buck-35-150']['win'][1][0][4]>4.3
    assert data['cut-35-150']['win'][1][0][1]<.2
    assert len(data['retry-35-150']['recover'])>=2
    print('最小按住期 F1 左端电压',min(obj['win'][1][1][1] for k,obj in data.items() if k.split('-')[0] in ['base','swload','outload','fuse','weak']))
    print('共',len(data),'组，每组精简后最多',max(len(o['trace']) for o in data.values()),'点')
    for case in CASES:print(case[0],data[case[0]+'-35-150']['win'][1][0][:6])
    (out/'data.json').write_text(json.dumps(dict(cases=CASES,leads=LEADS,loads=LOADS,tags=TAGS,records=data,hashes=digest,pins=len(rows)),ensure_ascii=False,separators=(',',':')))
if __name__=='__main__':build(Path(sys.argv[1]))
