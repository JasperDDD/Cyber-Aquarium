"""历史选件 V3.2 一体式导套。当前装配使用 B3 直管导套。单位 mm。
运行 python guide_v32.py [V3目录 输出目录]，CadQuery 2.7.0。
"""
from pathlib import Path
import hashlib
import sys
import math
import cadquery as cq
src = Path(__file__).resolve().parents[1]
out = src.parents[1]/'dist'/'guide-v32'
if len(sys.argv) > 1:
    src,out = [Path(a).resolve() for a in sys.argv[1:]]
assert src!=out and src not in out.parents
sys.path.insert(0,str(src/'cad'))
import lock_v3 as v

role='tank'
x,y,z,tip,back=v.key_data(role)
rod,original=v.original_power_parts(role).values()
seat=v.boss_depth
front=v.tank_wall+.10
ring_r=7.40
cup_r=6.40
bore_r=1.75
disc_r=4.50
stop=v.stop_depth+.10
edge_stop=stop+.20
t=stop-v.flange_front-v.flange_t
eps=1e-5
def eq(a,b):
    assert abs(a-b)<eps,(a,b)
def clear(a,b):
    vol=a.intersect(b).Volume()
    assert vol<eps,vol
def load_step(name):
    obj=cq.importers.importStep(str(src/'step'/(name+'.step'))).val()
    assert obj.isValid() and len(obj.Solids())==1
    return obj

def one_piece():
    # 从大口外缘沿外锥走到贴床端，再沿内表面返回。
    # 限位环 r2.15~3.05。挡肩外缘和杆根都避空，外裙与滑孔间有实心隔壁。
    return v.axial(role,[
        (ring_r,front),(ring_r,6.55),(3.30,11.20),(3.30,back-.22),(3.12,back),
        (1.96,back),(bore_r,back-.25),(bore_r,stop+.4),(2.15,stop),
        (3.05,stop),(3.25,edge_stop),(disc_r,edge_stop),(disc_r,3.90),
        (5.10,3.90),(5.10,seat),(cup_r,seat),(cup_r,front)])

def bed(a,ang):
    b=a.rotate((0,0,0),(1,0,0),ang)
    bb=b.BoundingBox()
    return b.translate((-(bb.xmax+bb.xmin)/2,-(bb.ymax+bb.ymin)/2,-bb.zmin))
def delta(a,q):
    return a.translate((0,q,0))
def tilt(a,deg):
    center=(x,y+v.flange_front+v.flange_t/2,z)
    return a.rotate(center,(x,center[1],z+1),deg)

def verify(g,b,tray,lids):
    for a,k in [(front,2.5),(seat,4.3),(t,.70),(back,11.6),(tip,13.45),
                (v.free_play,.15),(rod.BoundingBox().ylen,11.5),(stop,5.30),
                (g.BoundingBox().ylen,9.10),(g.distance(b),0),
                (g.distance(rod),.30),(rod.distance(original),.25)]:eq(a,k)
    cap=v.rubber_345(role)
    clear(g,b)
    eq(g.distance(cap),1.30)
    # 与凸台端面对接。外环四等分位置留胶，胶层不能改变圆台的定位深度。
    surface=math.pi*(ring_r**2-cup_r**2)
    contact=sum(f.Area() for f in g.Faces() if f.geomType()=='PLANE' and
                f.BoundingBox().ylen<eps and abs(f.Center().y-y-front)<eps)
    eq(contact,surface)
    band=g.intersect(v.block(18,.01,18,x,y+front+.005,z-9))
    eq(band.Volume(),surface*.01)
    eq(delta(band,-.11).intersect(b).Volume(),band.Volume())
    print('PASS radial clearances, bore .30, disc .50, locating lip .20, outer cup .35 mm')
    print('PASS glue annulus projects on wall',round(surface,3),'mm2, gap .10 mm. Not a press fit.')
    pcb=v.pcb_envelope(role)
    body=v.block(4.50,2.56,3.3,x,y+tip+.84+1.28,v.board_top)
    obstacles=[pcb,body,tray,*lids,*v.lower_posts(),*v.usb_assembly(role).values(),
               v.block(43,5.4,19,-4,-40.30,16.4),v.speaker()]
    for slot in v.anchors:obstacles.extend(v.hardware(slot))
    for p in v.board['parts']:
        if p['ref']=='SW1' or p['layer']!='F':continue
        a0,b0,w,d=p['box']
        obstacles.append(v.block(w,d,12 if p['ref'].startswith('J') else 4.5,
             a0+w/2-v.board['w']/2,v.board['h']/2-b0-d/2-v.pcb_front_shift,v.board_top))
    dist=[g.distance(o) for o in obstacles]
    assert min(dist)>.2,dist
    print('PASS clearance to PCB, SW1 body, tray, and 50/60/70 lids', [round(d,3) for d in dist[:6]])
    # 对比空壳内推杆行程与开关触发区间。超过触发区间时不假定开关可继续被压缩。
    eq(rod.BoundingBox().ymax,y+tip-.15)
    for q in (0,.1,.15,.25,.35,.45,.55,.60,.65,.69,.70):
        cur=delta(rod,q)
        clear(cur,g)
        clear(cur,b)
        assert cur.distance(pcb)>eps and cur.distance(body)>eps
        if q<t-eps:assert cur.distance(g)>eps
        else:eq(cur.distance(g),0)
        if q<=.60:
            rubber=v.rubber_345(role,q)
            for part in (g,b,cur):clear(rubber,part)
            eq(rubber.distance(cur),0)
        if q<=.55:
            sw=v.shaft(role,1,tip+max(0,q-v.free_play),tip+.84)
            clear(cur,sw)
            eq(cur.distance(sw),max(0,v.free_play-q))
    for bound,guide in ((.60,original),(.70,g)):
        eq(delta(rod,bound).distance(guide),0)
        assert delta(rod,bound+.02).intersect(guide).Volume()>.01
        assert delta(rod,-.02).intersect(b).Volume()>.01
    print('PASS 11 rod positions. V3 .60 / V3.2 .70 travel. Hard stop +.02 clashes in both.')
    print('PASS cap model through .60; simulated SW1 only up to .55. No assumption on permissible switch overtravel.')
    # 连续扫掠覆盖头、挡肩、杆身和细端（保守包络），仅针对未装板的滑动几何。
    for r,d0,d1 in [(2,1.8,3.7),(4,3.7,4.6),(1.45,4.6,12.3),(1,12.3,13.3)]:
        env=v.shaft(role,r,d0,d1+t)
        clear(env,b)
        clear(env,g)
    print('PASS continuous rigid rod envelope through .70, empty shell')
    # 分开测试偏心与轻微倾斜。没有假定实物误差分布。
    for dx,dz in ((.15,0),(-.15,0),(0,.15),(0,-.15)):
        off=g.translate((dx,0,dz))
        clear(off,b)
        for q in (0,.55,.70):
            clear(delta(rod,q),off)
        assert min(l.distance(off) for l in lids)>.25
    print('PASS guide offset +/- .15 in X or Z, 0/.55/.70 mm travel')
    for degree in (-1.5,1.5):
        moved=delta(tilt(rod,degree),.55)
        assert moved.intersect(original).Volume()>eps
        clear(moved,g)
        print('PASS isolated rod vs guide at tilt',degree,'deg, displacement .55 mm. V3 clash mm3',
              round(moved.intersect(original).Volume(),5),'V3.2 gap mm',round(moved.distance(g),4))
    # 敏感性试算，等效台阶提前 .10 时的接触差值，不预设打印精度。
    for guide,q in [(original,.60),(g,.70)]:
        eq(delta(rod,q).distance(guide),0)
        print('mechanical margin after .55 travel, nominal/.10 early',round(q-.55,2),round(q-.65,2))
    # 从壳顶放入总成并推向前壁，先不装板。
    entry=v.block(14.8,11.50,28,x,y+10+7.55,z-7.4)
    assert entry.distance(b)>0 and entry.distance(cap)>0
    skirt=v.shaft(role,ring_r,front,seat+10).cut(v.shaft(role,cup_r,front-.1,seat+11))
    for obj in (b,cap):clear(skirt,obj)
    for rad,d0,d1 in ((2,1.8,3.7),(4,3.7,4.6),(5.10,3.9,4.3),(ring_r,4.3,11.6),(1.45,11.6,13.3)):
        sweep=v.shaft(role,rad,d0,d1+10)
        for obj in (b,cap):clear(sweep,obj)
    for q in (0,.1,.3,1,3,7,12):clear(delta(g,q),rod)
    print('PASS insert through open top, slide toward front wall with or without rod')
    lane=v.block(16,130,100,x,0,-10)
    for obj in (pcb,tray,body):
        local=obj.intersect(lane)
        assert local.Volume()>eps
        # PCB 和开关在导套端部之后，托盘装入后始终高于导套顶缘。
        assert (local.BoundingBox().ymin>g.BoundingBox().ymax or
                local.BoundingBox().zmin>g.BoundingBox().zmax)
    orig=v.power_parts
    try:
        v.power_parts=lambda role: dict(rod=rod,guide=g)
        v.verify_tank_installation(b,tray)
    finally:v.power_parts=orig
if __name__=='__main__':
    print('CadQuery',cq.__version__,'V3 345 guide V3.2. Nominal CAD, units mm.')
    out.mkdir(exist_ok=True,parents=True)
    path='tank_power_plunger.stl'
    ref=(src/'stl'/path).read_bytes()
    tmp=out/('ref_'+path)
    cq.exporters.export(bed(rod,90),str(tmp),tolerance=.04,angularTolerance=.16)
    assert tmp.read_bytes()==ref
    print('PASS plunger byte match',path,hashlib.sha256(ref).hexdigest())
    a=one_piece()
    assert len(a.Solids())==1 and a.isValid()
    stem='tank_power_guide_V32'
    step=out/(stem+'.step')
    cq.exporters.export(a,str(step))
    g=cq.importers.importStep(str(step)).val()
    assert len(g.Solids())==1 and g.isValid()
    eq(g.Volume(),a.Volume())
    print('PASS STEP roundtrip mm3', round(g.Volume(),4))
    b=load_step('base_82x93')
    tray=load_step('tray_75p3x80p5')
    lids=[load_step(f'lid_{n}_M2_V3') for n in (50,60,70)]
    verify(g,b,tray,lids)
    cq.exporters.export(bed(a,-90),str(out/(stem+'.stl')),tolerance=.006,angularTolerance=.06)
    assert (out/(stem+'.stl')).read_bytes()==(src/'legacy'/'v32'/(stem+'.stl')).read_bytes()
    print('PASS one-piece guide byte match')
    for tag,part in [('wall',b.intersect(v.block(19,10,18.9,x,y+2,z-11))),('guide',g),
                     ('cap',v.rubber_345(role)),('rod',rod),('old',original)]:
        cq.exporters.export(part,str(out/(tag+'-mounted.stl')),tolerance=.006,angularTolerance=.07)
    print('PASS. Not tested on a physical print; glue, actual travel, forces and switch life unknown.')
