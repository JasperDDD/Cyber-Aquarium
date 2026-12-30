"""R1.0 BAT2+ D395 50/60/70 mm 四点 M2 锁盖 PLA 结构试装 V3。单位 mm。USB 前壁 y=-51。仅使用 M3 × 16 下柱。"""
import json
from pathlib import Path
from functools import cache
import cadquery as cq

ROOT = Path(__file__).resolve().parent
import sys,math
OUT=ROOT.parents[2]/'dist'/'enclosure-v3'
LOWER=16
DZ=LOWER-16

boards = json.loads((ROOT / 'boards.js').read_text().split('=', 1)[1].strip().rstrip(';'))
board = boards['tank']
floor_top = 2.4
board_top = 20+DZ
pcb_front_shift = 4.4
screen_back = 34.7+DZ
lid_bottom = 39.4+DZ
lid_top = lid_bottom + 5
optical_y = 76.54/2 - 1.35 - 70.18/2
# No separate height-setting washers. Only the purchased hardware changes.
frame_column_length = 11
tank_stud = 6
tank_screw = 8
mount_bottom = board_top + frame_column_length
pad_height = 0.4
seat_z = screen_back - pad_height
frame_thickness = seat_z - mount_bottom
rim_top = 37.9+DZ
register_gap = 0.35
register_depth = 4
tank_width,tank_depth=82.0,93.0
# 保持 USB-C 前壁、PCB 中心、光学中心不变，深度从后方收进。
centre_y=-51+tank_depth/2
seam=29.6
def speaker():
    return block(5,28,14,-23.8,2,2.9)


tank_wall = 2.4
tank_corner = 4.4
tank_inside_r = 1.0  # 留足玻璃四角的间隙，内圆角独立设置
tank_inside = (tank_width - 2*tank_wall, tank_depth - 2*tank_wall)
def block(w,d,h,x=0,y=0,z=0):
    return cq.Solid.makeBox(w,d,h,cq.Vector(x-w/2,y-d/2,z))


def cyl(radius,height,x,y,z):
    return cq.Solid.makeCylinder(radius,height,cq.Vector(x,y,z))


def join(*parts):
    return parts[0].fuse(*parts[1:]).clean()


def countersink(part,x,y,bottom,thickness):
    """Top-side 90 degree seat for a 6 mm M3 flat head."""
    radius,entry=1.7,3.2
    depth=entry-radius
    cone=cq.Solid.makeCone(entry,radius,depth,cq.Vector(x,y,bottom+thickness),
                           cq.Vector(0,0,-1))
    return part.cut(cyl(radius,thickness+1,x,y,bottom-.5)).cut(cone)


def rounded_blank(w,d,h,z,r,*,top=0,bottom=0):
    """Concentric plan corners. Only roll over the specified free faces."""
    # Build about the mid-plane so fillet tangencies and the flat floor
    # share the same Z coordinate when tessellated at the print origin.
    part = cq.Workplane('XY').box(w,d,h).edges('|Z').fillet(r)
    if top:
        part = part.faces('>Z').edges().fillet(top)
    if bottom:
        part = part.faces('<Z').edges().fillet(bottom)
    return part.val().translate((0,0,z+h/2))


def locating_rim(inner_width,inner_depth,centre_y,split,inside_r=0):
    """Slip fit inside the base. The shoulder above it lands on the wall."""
    width=inner_width-2*register_gap
    depth=inner_depth-2*register_gap
    bottom=split-register_depth
    if inside_r:
        # Offset straight sides and arcs by the same amount. Keep the full
        # shoulder flat, with a lead-in only on the free edge of the rim.
        r=inside_r-register_gap
        outer=rounded_blank(width,depth,register_depth,bottom,r,bottom=.4)
        void=rounded_blank(width-3.2,depth-3.2,register_depth+2,bottom-1,r-1.6)
        return outer.cut(void).translate((0,centre_y,0))
    outer=block(width,depth,register_depth,0,centre_y,bottom)
    return outer.cut(block(width-3.2,depth-3.2,register_depth+2,0,centre_y,bottom-1))


def port_xy(ref):
    p = next(p for p in board['parts'] if p['ref']==ref)
    return p['pos'][0]-board['w']/2, board['h']/2-p['pos'][1]-pcb_front_shift


frame_posts = [port_xy(ref) for ref in ('H1','H2','H3','H4')]
# R1.0 BAT2+ / 345: positive depth along +Y from the original USB-C wall.
# The switch stem is Ø2, 1.70 above the board and 2.05 ahead of the
# locating holes (SKRTLAE010 drawing 1). All distances in mm.
button_z = 1.70
tip_offset = 2.05
free_play = .15
stroke_limit = .60  # V3 原胚行程，也是硅胶帽模拟范围
b3_travel = .80      # B3 空壳几何限位
# Purchased black 345 cap: OD10, neck 7.2, slot 1.5, lip .8, overall 4,
# underside opening 5.6, centre boss 3.6. Its centre ends at the lip's front.
seat_front = .30
seat_width = 1.45
seat_back = seat_front+seat_width
seat_hole = 7.50
lip_end = seat_front+1.5+.8
rubber_tip = seat_front+1.5
rubber_face = lip_end-4
guard_height = -rubber_face+.40
guard_r = 6.50
guard_bore = 5.50
lip_pocket = 5.30
lip_stop = 2.90
flange_front = 3.70
flange_t = .90
stop_depth = flange_front+flange_t+stroke_limit
boss_depth = 4.30
boss_r = 6.05
guide_end = 6.10
rod_d = 2.90
stem_bore = 3.40
disc_bore = 8.60
disc_d = 8.00


def key_data(role):
    pcb = boards[role]
    sw = next(p for p in pcb['parts'] if p['ref']=='SW1')
    assert 'SKRTLAE010' in sw['value'] and sw['layer']=='F'
    x,y=sw['pos']
    front = -51
    sy = pcb['h']/2-y-pcb_front_shift
    return (x-pcb['w']/2, front, board_top+button_z,
            sy-tip_offset-front, 11.6)


def shaft(role, radius, a, b):
    x,y,z,_,_ = key_data(role)
    return cq.Solid.makeCylinder(radius,b-a,cq.Vector(x,y+a,z),cq.Vector(0,1,0))


def axial(role,profile):
    """Revolve closed (radius, depth) sections about the SW1 centreline."""
    x,y,z,_,_=key_data(role)
    return (cq.Workplane("XY").polyline(profile).close()
            .revolve(360,(0,0),(0,1)).val().translate((x,y,z)))


def power_port(shell,role):
    # A rigid shoulder behind the silicone traps the printed slider. A second
    # shoulder behind the slider's flange receives the removable guide.
    guard=axial(role,[(guard_bore,-guard_height+.15),(guard_bore+.15,-guard_height),
                      (guard_r-.15,-guard_height),(guard_r,-guard_height+.15),
                      (guard_r,.10),(guard_bore,.10)])
    positive=shell.fuse(guard,shaft(role,boss_r,0,boss_depth))
    core=axial(role,[(0,-guard_height-.3),(guard_bore,-guard_height-.3),
                     (guard_bore,seat_front),(seat_hole/2,seat_front),
                     (seat_hole/2,seat_back),(lip_pocket,seat_back),
                     (lip_pocket,lip_stop),(2.35,lip_stop),(2.35,flange_front),
                     (lip_pocket,flange_front),(lip_pocket,boss_depth+.2),(0,boss_depth+.2)])
    return positive.cut(core).clean()


def original_power_parts(role):
    _,_,_,tip,back = key_data(role)
    end=tip-free_play
    slider=axial(role,[(0,rubber_tip),(2,rubber_tip),(2,flange_front),
                        (disc_d/2,flange_front),(disc_d/2,flange_front+flange_t),
                        (rod_d/2,flange_front+flange_t),(rod_d/2,end-1.0),
                        (1,end-1.0),(1,end),(0,end)])
    rim=[(5.10,3.90),(5.10,boss_depth),(boss_r,boss_depth),(boss_r,guide_end)]
    if back>guide_end:rim += [(2.60,guide_end),(2.60,back)]
    guide=axial(role,rim+[(stem_bore/2,back),(stem_bore/2,stop_depth),
                          (disc_bore/2,stop_depth),(disc_bore/2,3.90)])
    # Leave the two contact tips, guide bore and glue seat untouched.
    front=key_data(role)[1]
    slider=slider.fillet(.15,[e for e in slider.Edges()
        if e.geomType()=='CIRCLE' and abs(e.radius()-disc_d/2)<1e-6])
    guide=guide.fillet(.30,[e for e in guide.Edges() if e.geomType()=='CIRCLE'
        and any(abs(e.radius()-r)<1e-6 and abs(e.Center().y-front-depth)<1e-6
                for r,depth in ((boss_r,guide_end),(2.6,back)))])
    return {role+'_power_plunger':slider,role+'_power_guide':guide}


def guide_b3(role,blank):
    """从 V3 直管原胚切出 B3，返回大口贴床的打印件。凸字和三个圆点朝主板。"""
    x,y,z,_,back=key_data(role)
    front=3.90
    guide=blank.cut(shaft(role,1.80,front-.1,back+.1))
    guide=guide.cut(shaft(role,4.50,front-.1,flange_front+flange_t+b3_travel)).clean()
    bed=guide.translate((-x,-y-front,-z)).rotate((0,0,0),(1,0,0),90)
    base=guide_end-front
    marks=[]
    outlines=(
        (-4.14, [  # B
            [(-1.04, -1.75), (0.58, -1.75), (1.04, -1.3), (1.04, -0.38), (0.68, 0), (0.98, 0.34), (0.98, 1.27), (0.51, 1.75), (-1.04, 1.75)],
            [(-0.44, -1.17), (0.24, -1.17), (0.44, -0.97), (0.44, -0.48), (0.24, -0.29), (-0.44, -0.29)],
            [(-0.44, 0.29), (0.19, 0.29), (0.39, 0.48), (0.39, 0.99), (0.19, 1.17), (-0.44, 1.17)],
        ]),
        (4.14, [  # 3
            [(-1.02, 1.75), (1.02, 1.75), (1.02, -1.75), (-1.02, -1.75), (-1.02, -1.15), (0.42, -1.15), (0.42, -0.3), (-0.85, -0.3), (-0.85, 0.3), (0.42, 0.3), (0.42, 1.15), (-1.02, 1.15)],
        ]),
    )
    for dx,loops in outlines:
        wp=cq.Workplane('XY',origin=(dx,0,base))
        for loop in loops:
            wp=wp.polyline(loop).close()
        marks.append(wp.extrude(.40).val())
    marks.extend(cyl(.50,.40,dx,-4.11,base) for dx in (-1.64,0,1.64))
    return bed.fuse(*marks).clean()


@cache
def b3_parts(role):
    # 导套印刷方向与整机轴向相差 90°，顶杆和壳内圆台沿用 V3。
    rod,blank=original_power_parts(role).values()
    bed=guide_b3(role,blank)
    x,y,z,_,_=key_data(role)
    mounted=bed.rotate((0,0,0),(1,0,0),-90).translate((x,y+3.90,z))
    return rod,mounted,bed


def power_parts(role):
    rod,guide,_=b3_parts(role)
    return {role+'_power_plunger':rod,role+'_power_guide':guide}


def rubber_345(role,travel=0):
    """Purchased part, for display and swept clearance only. Dome curvature,
    marking, web thickness and flex are estimates, not measured properties."""
    assert 0<=travel<=stroke_limit
    def shift(r):
        a=max(0,min(1,(r-1.80)/1.70))
        return travel*(1-a*a*(3-2*a))
    section=[(r,rubber_face+.76*(r/5)**2+shift(r))
             for r in (i*.25 for i in range(21))]
    section += [(5,seat_front),(3.60,seat_front),(3.60,rubber_tip),(5,rubber_tip),
                (5,lip_end),(2.80,lip_end)]
    section += [(r,-.40+shift(r)) for r in (2.8,2.55,2.3,2.05,1.8)]
    section += [(1.80,rubber_tip+travel),(0,rubber_tip+travel)]
    return axial(role,section)


def fit_coupon():
    # Same pocket, local wall, shoulder and guard as the tank.
    x,y,z,_,_=key_data('tank')
    blank=block(20,2.4,20,x,y+1.2,z-10)
    return power_port(blank,'tank')


def key_cutaway(role,shell):
    # A real section of the assembled wall for the dedicated viewer.
    x,y,z,_,_=key_data(role)
    clip=block(15,8,15,x,y+1.5,z-7.5)
    cut=block(12,30,20,x+6,y+6,z-10)
    window=shell.intersect(clip)
    return {role+'_wall':window,role+'_wall_cut':window.cut(cut),
            **{name+'_cut':part.cut(cut) for name,part in power_parts(role).items()}}


def check_power(role,shell,parts,other):
    x,y,z,tip,back = key_data(role)
    plunger,guide=parts.values()
    cap=rubber_345(role)
    assert abs(tip-13.45)<1e-5
    assert abs(z-(21.7+DZ))<1e-5
    assert abs(shell.BoundingBox().ymin+guard_height-y)<1e-5
    assert abs(cap.BoundingBox().ymin-shell.BoundingBox().ymin-.4)<1e-5
    assert abs(guide.distance(shell))<1e-5 and back<=tip-1.15+.00001
    pcb=boards[role]
    top=z-button_z
    body=block(4.5,2.56,3.3,x,y+tip+.84+1.28,top)
    obstacles=[pcb_envelope(role),body,*other]
    for p in pcb['parts']:
        if p['ref']=='SW1' or p['layer']!='F':continue
        a,b,w,h=p['box']
        obstacles.append(block(w,h,12 if p['ref'].startswith('J') else 4.5,
            a+w/2-pcb['w']/2,pcb['h']/2-b-h/2-pcb_front_shift,top))
    for shape in (cap,plunger,guide):
        assert shape.isValid() and len(shape.Solids())==1
        assert shell.intersect(shape).Volume()<1e-5
        assert all(shape.distance(o)>1e-6 for o in obstacles)
    assert abs(guide.distance(plunger)-.35)<1e-5
    assert abs(guide.distance(cap)-1.30)<1e-5
    # Install both printed parts from the open rear before the board.
    for delta in (0,.3,.6,1,3,9):
        assert guide.translate((0,delta,0)).intersect(shell).Volume()<1e-6
        assert plunger.translate((0,delta,0)).intersect(shell).Volume()<1e-6
    # Central boss moves, annular mounting groove stays on the wall.
    for tr in (0,.15,.35,.55,stroke_limit):
        item=plunger.translate((0,tr,0))
        rubber=rubber_345(role,tr)
        assert rubber.isValid()
        assert all(rubber.intersect(obj).Volume()<1e-5 for obj in (shell,guide,item))
        assert rubber.distance(item)<1e-5
        assert item.intersect(shell).Volume()<1e-6 and item.intersect(guide).Volume()<1e-6
        assert all(item.distance(o)>0 for o in obstacles)
        assert abs(item.BoundingBox().ymax-(y+tip-free_play+tr))<1e-5
        if tr>.55:continue  # SW1 接触模拟到 .55，空壳行程不代表开关允许压入量。
        stem=shaft(role,1,tip+max(0,tr-free_play),tip+.84)
        assert item.intersect(stem).Volume()<1e-6
        assert abs(item.distance(stem)-max(0,free_play-tr))<1e-5
    assert plunger.translate((0,-.05,0)).intersect(shell).Volume()>0
    # B3 空壳滑动包络和轻微装配偏心。只按刚体检查，不把限位当作开关行程。
    for rad,lo,hi in [(2,1.8,3.7),(4,3.7,4.6),(1.45,4.6,12.3),(1,12.3,13.3)]:
        sweep=shaft(role,rad,lo,hi+b3_travel)
        assert all(sweep.intersect(obj).Volume()<1e-5 for obj in (shell,guide))
    for dx,dz in ((.15,0),(-.15,0),(0,.15),(0,-.15)):
        assert guide.translate((dx,0,dz)).intersect(plunger.translate((0,.55,0))).Volume()<1e-5
    assert plunger.translate((0,b3_travel-.02,0)).distance(guide)>.019
    assert plunger.translate((0,b3_travel,0)).distance(guide)<1e-5
    assert plunger.translate((0,b3_travel+.05,0)).intersect(guide).Volume()>0
    print(role,'SW1 X/Z',x,z,'tip',round(tip,2),'plunger',round(plunger.BoundingBox().ylen,2),
          'guard above button',round(guard_height+rubber_face,2),'B3 empty-shell travel',b3_travel)


# USB-C dimensions in mm. All positions originate at the actual PCB J1.
# Mating face measured on the HRO TYPE-C-31-M-12 reference STEP from KiCad.
usb_body = (8.94, 3.20, 1.00)
usb_window = (9.74, 4.00, 1.40)
usb_lip = .80
film_t = .20
film_outer = (12.6, 6.0, .55)


def usb_datum(role):
    pcb=boards[role]
    x,y=next(p['pos'] for p in pcb['parts'] if p['ref']=='J1')
    cy=pcb['h']/2-y-pcb_front_shift
    top=board_top
    front=-51
    assert abs(cy-3.65-front)<1e-5, 'J1 face must be flush'
    assert abs(pcb['depth']-y-2.45)<1e-5, 'J1 overhang must be 1.20 mm'
    return (x-pcb['w']/2,front,top+1.65)


def usb_profile(role, profile, start, end):
    x,y,z=usb_datum(role)
    width,height,radius=profile
    return (cq.Workplane('XY').box(width,end-start,height)
            .edges('|Y').fillet(radius).val().translate((x,y+(start+end)/2,z)))


def usb_port(shell,role):
    x,y,z=usb_datum(role)
    # Rear relief for the laminate. Only the rounded mouth pierces the 0.8 mm lip.
    pocket=block(14.2,3.0,7.10,x,y+usb_lip+1.5,z-3.85)
    mouth=usb_profile(role,usb_window,-.3,3.8)
    return shell.cut(pocket).cut(mouth).clean()


def usb_assembly(role):
    # Optional accessory, hidden by default. Neither shell requires it.
    # The mouth and tongue approximate the shell for the interactive viewer.
    film=usb_profile(role,film_outer,usb_lip,usb_lip+film_t).cut(
        usb_profile(role,usb_body,.6,1.1))
    sleeve=usb_profile(role,usb_body,0,7.30).cut(
        usb_profile(role,(8.40,2.66,.73),-.5,6.55))
    x,y,z=usb_datum(role)
    tongue=block(6.7,5.50,.60,x,y+4,z-.30)
    return {'usb_mask':film,'usb_sleeve':sleeve,'usb_tongue':tongue}


def pcb_envelope(role):
    pcb=boards[role]
    shift=pcb_front_shift
    top=board_top
    points=[(x-pcb['w']/2,pcb['h']/2-y-shift) for x,y in pcb['outline']]
    return (cq.Workplane('XY').polyline(points).close().extrude(1.6).val()
            .translate((0,0,top-1.6)))


def verify_usb(role,shell,cover):
    x,y,z=usb_datum(role)
    plug=usb_profile(role,(14,8,1.5),-17,-.05)
    body=usb_profile(role,usb_body,0,7.3)
    parts=usb_assembly(role)
    board=pcb_envelope(role)
    mask=parts['usb_mask']
    assert mask.isValid() and len(mask.Solids())==1
    assert abs(body.distance(shell)-.4)<1e-5
    assert plug.distance(rubber_345(role))>.01
    print(role,'USB 14x8 plug to guard horizontal gap',
          round(abs(key_data(role)[0]-x)-7-guard_r,3))
    assert abs(mask.distance(board)-.2)<1e-5
    assert mask.intersect(shell).Volume()<1e-6 and mask.intersect(body).Volume()<1e-6
    assert body.intersect(cover).Volume()<1e-6
    assert abs(board.BoundingBox().ymin-y-1.20)<1e-5
    # Bound the open area without the optional sheet. Also verify accessory fit.
    aperture=usb_profile(role,usb_window,usb_lip,usb_lip+film_t)
    opening = aperture.cut(body)
    assert 9.52 < opening.Volume()/film_t < 9.54
    assert opening.cut(mask).Volume()<1e-6
    # ±0.2 mm centre offsets in both directions and slide-in sweep.
    for dx in (-.20,.20):
        for dz in (-.20,.20):
            sweep=usb_profile(role,usb_body,0,10.30).translate((dx,0,dz))
            assert sweep.distance(shell)>.10
    for part in [shell,cover,*power_parts(role).values(),board]:
        assert plug.distance(part)>.01
    # Lower from above with the connector 3 mm behind the face, then slide forward.
    for depth in (3,2.4,1.2,.4,.0):
        assert board.translate((0,depth,0)).intersect(shell).Volume()<1e-6
    assert board.translate((0,3,11)).intersect(shell).Volume()<1e-6
    print(role,'USB-C centre',x,y,z,'PCB recess 1.20, reveal .40 per side')


# The four PCB positions are the only structural attachment to the floor.
# Dimensions in mm. Countersunk screw length includes the head.
pcb_t=1.6
lower_length=LOWER
lower_af=5
base_hole=3.4
base_entry=6.4
base_screw=tank_screw
slide=3.0
hook_t=1.5  # Both mated layers and adhesive, assumed for trial fitting.
hook_xy=[-13,13]
tank_pack_z=floor_top+hook_t


def underside_seat(shell,x,y):
    depth=(base_entry-base_hole)/2
    assert floor_top-depth>=.89
    tool=cq.Solid.makeCone(base_entry/2,base_hole/2,depth,cq.Vector(x,y,0),cq.Vector(0,0,1))
    return shell.cut(cyl(base_hole/2,floor_top+1,x,y,-.5)).cut(tool)


def lower_posts():
    # Check the full corner radius for every possible hex orientation.
    return [cyl(lower_af/3**.5,lower_length,x,y,floor_top) for x,y in frame_posts]


def verify_tank_installation(shell,frame):
    """Fit the complete display stack from above, then slide it toward J1."""
    assert abs(floor_top+lower_length+pcb_t-board_top)<1e-6
    posts=lower_posts()
    assert len(posts)==4
    cell=block(34,50,5.2,z=tank_pack_z)
    pads=[block(26,10,hook_t,0,y,floor_top) for y in hook_xy]
    for pad in pads:
        assert pad.intersect(shell).Volume()<1e-6 and pad.distance(shell)<1e-6
        assert pad.distance(cell)<1e-6
    for cx,cy,w,d in [(0,-35.5,30,15),(-25,0,2.4,12),(25,0,2.4,12)]:
        plug=block(w,d,floor_top,cx,cy)
        assert shell.intersect(plug).Volume()>w*d*floor_top-1e-5
    recess=base_entry/2-3
    assert recess>0
    assert (tank_stud-pcb_t)+(base_screw+recess-floor_top)<lower_length
    for (x,y),post in zip(frame_posts,posts):
        head=cq.Solid.makeCone(3,1.5,1.5,cq.Vector(x,y,recess),cq.Vector(0,0,1))
        shank=cyl(1.5,base_screw,x,y,recess)
        assert shell.intersect(head).Volume()<1e-6
        assert shell.intersect(shank).Volume()<1e-6
        assert post.distance(shell)<1e-6 and post.distance(pcb_envelope('tank'))<1e-6
    fixed=[shell,*power_parts('tank').values(),block(5,28,14,-23.8,2,2.9)]
    # Use conservative boxes around the tray, glass, folded cable, brass,
    # connectors and components. J1 and SW1 have separate shaped checks.
    items=[*posts,frame,block(74.76,76.64,2.25,z=screen_back)]  # FPC checked in verify_fpc
    for x,y in frame_posts:
        items.append(cyl(3,frame_column_length,x,y,board_top))
    for p in board['parts']:
        if p['ref'].startswith('H') or p['ref'] in ('J1','SW1','J2'):continue
        a,b,w,d=p['box']
        front=p['layer']=='F'
        h={'J4':3.2,'J5':12,'J6':12}.get(p['ref'],4.5 if front else 2.5)
        item=block(w,d,h,a+w/2-35,34-b-d/2-pcb_front_shift,
                   board_top if front else board_top-pcb_t-h)
        if not front:assert all(item.distance(post)>0 for post in posts),p['ref']
        items.append(item)
    # Combined assembly starts completely above the rim, 3 mm back.
    for item in items:
        bb=item.BoundingBox()
        for y,dy,dz in [(bb.ymin+slide,bb.ylen,46),(bb.ymin,bb.ylen+slide,0)]:
            sweep=cq.Solid.makeBox(bb.xlen,dy,bb.zlen+dz,cq.Vector(bb.xmin,y,bb.zmin))
            assert all(sweep.intersect(obj).Volume()<1e-5 for obj in fixed), (bb.xmin,y,bb.zmin)
            assert sweep.distance(cell)>0
    print('tank: 4 x M3 lower spacers, floor seats, screen stack and 3 mm slide clear')


def base():
    outer=rounded_blank(tank_width,tank_depth,seam,0,tank_corner,bottom=1.6).translate((0,centre_y,0))
    shell=outer.cut(rounded_blank(*tank_inside,lid_bottom,floor_top,tank_inside_r).translate((0,centre_y,0)))
    shell=usb_port(shell,'tank')
    shell=power_port(shell,'tank')
    # SW2 guide is not a structural post. The J4 latch is closed before insertion.
    rx,ry=port_xy('SW2')
    shell=shell.fuse(cyl(2.3,15+DZ,rx,ry,0)).cut(cyl(.95,17+DZ,rx,ry,-1))
    for y in (-7,-3.5,0,3.5,7):
        shell=shell.cut(block(6,1.6,10,-tank_width/2+1,y+2,5))
    for x,y in frame_posts:
        shell=underside_seat(shell,x,y)
    return fix_base(shell.clean())


# D395N930UV0 drawing (pp. 5 and 7). X is left to right from the display
# side. Y is positive toward the antenna. The cable flips about X only.
fpc_length = 26.89
fpc_radius = 1.80              # assumed neutral-axis radius, verify on sample
fpc_insert = 4.40              # assumed latch lip to seated end
fpc_slot = .85                 # centre of slot below PCB bottom, estimate
fpc_exit = (-27., 22.)         # asymmetric relief for the left LED branch
# Developed-coordinate rectangles (s0,s1,left,right) in mm. Only the tail
# width/pitch are dimensioned. Other boundaries include the LED pigtail
# and are approximate envelopes traced from the front view.
fpc_strips = ((0,4.30,-13.2,16.5), (0,4.30,-23.3,-21.2),
              (4.30,14.80,-24.6,16.5), (14.80,16.2,-10.25,16.5),
              (16.20,None,-10.25,10.25))


def fpc_route(length=fpc_length, insertion=fpc_insert, slot=fpc_slot,
              edge=76.54/2, back=screen_back, radius=fpc_radius):
    """Fit the measured total length with two tangent bends and straight sections."""
    from math import pi, cos, sin
    j4 = next(p for p in board['parts'] if p['ref']=='J4')
    lip = -port_xy('J4')[1]+4.40  # front edge of FH12 F.Fab
    assert j4['layer']=='B' and abs(lip-37.95)<1e-5
    reach = edge-lip+insertion
    drop = back-(board_top-1.6-slot)
    # Both bends return to the initial Y. Extra run increases both straight legs.
    minimum = drop + (pi-2)*radius + reach
    run = (length-minimum)/2
    arc = pi*radius/2
    side = drop-2*radius
    assert run>0 and side>0
    s2 = run+arc
    s3 = s2+side
    s4 = s3+arc
    assert s3>16.2 and s4<length-3.1  # no bottom bend in the wide part or fingers
    def yz(s):
        if s<run: return -edge-s, back
        if s<s2:
            t=(s-run)/radius
            return -edge-run-radius*sin(t), back-radius*(1-cos(t))
        if s<s3: return -edge-run-radius, back-radius-(s-s2)
        if s<s4:
            t=(s-s3)/radius
            return -edge-run-radius*cos(t), back-drop+radius*(1-sin(t))
        return -edge-run+(s-s4), back-drop
    assert abs(yz(length)[0]+lip-insertion)<1e-5
    assert abs(yz(length)[1]-(board_top-1.6-slot))<1e-5
    return yz,(run,s2,s3,s4),minimum


def verify_fpc(shell,frame):
    from itertools import product
    from math import dist
    p=next(p for p in board['parts'] if p['ref']=='J4')
    assert p['pins']['40']=='LED_A' and p['pins']['1']=='GND'
    assert all(abs(p['padXY'][39-i][0]-35-(-9.75+.50*i))<1e-5 for i in range(40))
    # Check the entire passage, not just a centered 20.5 mm tail.
    # This envelope reaches left of the LED offshoot and below the tray.
    relief=block(45,8,9,-4.0,-41.8,mount_bottom-1)
    assert frame.intersect(relief).Volume()<1e-6
    yz,turns,minimum=fpc_route()
    mesh=[]
    for sa,sb,left,right in fpc_strips:
        sb=sb or fpc_length
        ss=sorted(set([sa,sb]+[s for s in turns if sa<s<sb]+
                      [i/10 for i in range(1,269) if sa<i/10<sb]))
        mesh.append([left,right,[[round(q,5) for q in yz(s)] for s in ss]])
    stats=[]
    # Drawing limits for length. Other limits are trial-fit assumptions.
    # A compliant bend is required. Fits which would pull the FPC taut fail.
    for length,inset,slot,edge,back in product(
            (26.39,27.39),(3.10,4.60),(.70,1.00),(37.92,38.62),
            (screen_back-.20,screen_back+.20)):
        path,(s1,s2,s3,s4),need=fpc_route(length,inset,slot,edge,back)
        assert s2<5.7  # estimated beginning of component island, verify on actual panel
        assert s3>16.2
        assert length-s4>3.1
        assert -path(s2)[0]<48.6-1  # outer bend to inner wall
        # The only overlap in X with the USB extension is the LED wing.
        # Keep its bottom above the laminate, its front behind the J1 body.
        assert path(14.8)[1]-.165>board_top+.5
        assert -path(s2)[0]+.165<51-7.30
        # Contact tail must be straight as it crosses the PCB edge.
        assert -path(s4)[0]>38.4+.2
        assert path(s4)[1]+.165<board_top-1.6
        # 0.5 mm includes lateral outline / seating error on each side.
        assert fpc_exit[0]<-24.6-.5 and fpc_exit[1]>16.5+.5
        # Top tangent and bend pass through the cut even at max seating error.
        assert edge>=37.8
        stats.append((length-need,s1,s2,s3,length-s4,-path(s2)[0],path(14.8)[1]))
    # At the 44 mm opening of the previous design the -23.2 sample hit the tray.
    for s in (2.2,3.,3.6,4.):
        assert not frame.isInside((-23.2,*yz(s)),1e-6)
    for a,b,points in mesh:
        # Folded cable is already latched while the whole stack travels.
        # Bounds include lateral placement error and 0.33 mm cable thickness.
        y0=min(y for y,z in points)-.165
        y1=max(y for y,z in points)+.165
        z0=min(z for y,z in points)-.165
        z1=max(z for y,z in points)+.165
        travel=block(b-a+1,y1-y0+slide,z1-z0,(a+b)/2,(y0+y1+slide)/2,z0)
        assert all(travel.distance(obj)>0 for obj in [shell,*power_parts('tank').values()])
        ribbon=block(b-a+1,y1-y0,z1-z0,(a+b)/2,(y0+y1)/2,z0)
        assert all(ribbon.distance(post)>0 for post in lower_posts())
        for x in [a-.5,b+.5]:
            for y,z in points:
                if z>mount_bottom-.17 and y>-42.2:
                    assert not frame.isInside((x,y,z),1e-6)
    # Reference outer envelope of the FPC on the straight portion beside J1.
    wing=block(7.1,.33,10,-21.8,yz(10)[0],yz(14.8)[1]-.165)
    assert wing.distance(shell)>0
    assert wing.distance(usb_profile('tank',usb_body,0,7.3))>0
    assert wing.distance(pcb_envelope('tank'))>0
    assert all(wing.distance(q)>0 for q in power_parts('tank').values())
    assert abs(sum(dist(yz(i*fpc_length/1000),yz((i+1)*fpc_length/1000))
                   for i in range(1000))-fpc_length)<.001
    ranges=[[round(min(g),4),round(max(g),4)] for g in zip(*stats)]
    print('D395 min run, free length, limits',minimum,fpc_length-minimum,ranges)
    return dict(strips=mesh,nominalLength=fpc_length,nominalMinimum=minimum,
                turns=turns,exit=fpc_exit,radius=fpc_radius,insertion=fpc_insert,
                rangeKeys=['free','start','upperEnd','lowerStart','straightEnd','forward','wingZ'],
                ranges=ranges)


def holder():
    # All four seats are in the same continuous web, including the offset H4.
    result=rounded_blank(75.3,80.5,rim_top-mount_bottom,mount_bottom,1.5).translate((0,-1.75,0))
    # Preserve the right shoulder at H4. Open a further 5 mm to the left.
    left,right=fpc_exit
    result=result.cut(block(right-left,10,10,(left+right)/2,-42.8,mount_bottom-1))
    # Round the two outward corners of the cable exit before cutting the
    # rectangular display pocket. Do not fill either side of the 49 mm gap.
    ends=[e for e in result.Edges() if e.BoundingBox().zlen>6
          and abs(e.Center().y+42)<1e-6 and min(abs(e.Center().x-x) for x in fpc_exit)<1e-6]
    assert len(ends)==2
    result=result.fillet(1.2,ends)
    result=cq.Workplane(obj=result).faces('>Z').edges().fillet(.6).val()
    result=result.cut(block(78,79,6,0,.88,seat_z))
    result=result.cut(block(46,54,10,z=mount_bottom-1))
    # J5 and its cable may stand 12 mm above the board. This recess joins
    # the main aperture; the full-height seat around H4 stays intact.
    result=result.cut(block(10,8.5,10,25.5,-23.9,mount_bottom-1))
    for x,y in frame_posts:
        result=countersink(result,x,y,mount_bottom,frame_thickness)
    return result.clean()


def prism_stop(size):
    """One L-shaped stop. Flat inner faces stay 0.5 mm off the prism."""
    a=size/2+.5
    thickness=2.4
    b=a+thickness
    end=size/2-10
    stop=(cq.Workplane('XY',origin=(0,0,lid_top))
          .polyline([(a,a),(a,end),(b,end),(b,b),(end,b),(end,a)]).close().extrude(5))
    outer_corner=cq.selectors.NearestToPointSelector((b,b,lid_top+2.5))
    stop=stop.edges('|Z').edges(outer_corner).fillet(thickness)
    tips=[e for e in stop.edges('|Z').vals()
          if min(e.Center().x,e.Center().y)<end+1e-6]
    assert len(tips)==4
    stop=stop.val().fillet(1,tips)
    return cq.Workplane(obj=stop).faces('>Z').edges().fillet(.65).val()


def lid(size):
    # Same registered outer footprint for both optical sizes.
    assert size in (50,60,70)
    plate=rounded_blank(tank_width,tank_depth,lid_top-seam,seam,tank_corner,top=1.6).translate((0,centre_y,0))
    plate=plate.cut(rounded_blank(*tank_inside,lid_bottom-seam+1,seam-1,tank_inside_r).translate((0,centre_y,0)))
    plate=plate.cut(rounded_blank(size-5,size-5,7,lid_bottom-1,3).translate((0,optical_y,0)))
    parts=[plate]
    stop=prism_stop(size)
    for angle in (0,90,180,270):
        parts.append(stop.rotate((0,0,0),(0,0,1),angle).translate((0,optical_y,0)))
    for sign in (-1,1):
        for end in (-1,1):
            # Solid corner islands under the four 5 x 5 mm elastomer pads.
            parts.append(rounded_blank(7.6,7.6,5,lid_bottom,1.3).translate((sign*(size/2-2.5),optical_y+end*(size/2-2.5),0)))
    return fix_lid(join(*parts))


def battery_fit(role, shell):
    from math import cos, sin, pi
    pcb=boards[role]
    top=board_top
    shift=pcb_front_shift
    j=next(p for p in pcb['parts'] if p['ref']=='J2')
    assert j['layer']=='B' and j['pins']=={'1':'GND','2':'VBAT'}
    assert j['value'].startswith('S2B-PH-K-S')
    # Work from the actual footprint pads, including flip and rotation.
    pins=[(x-pcb['w']/2, pcb['h']/2-y-shift) for x,y in j['padXY']]
    (x,y),(u,v)=pins
    dx,dy=round((y-v)/2,5),round((u-x)/2,5)
    assert (dx,dy)==(0,1)
    mid=((x+u)/2,(y+v)/2)
    z=top-1.6-4.8
    def envelope(start,end):
        w,d=(5.9,end-start)
        return [mid[0]+dx*(start+end)/2,mid[1]+dy*(start+end)/2,z+2.4,w,d,4.8]
    body,plug=envelope(-1.35,6.25),envelope(6.25,8.25)
    cell_z=tank_pack_z
    battery=block(34,50,5.2,z=cell_z)
    label=block(30.6,35,.3,z=cell_z+5.2)
    sensor=block(2,4,1,-34/3,0,cell_z+5.2)
    assert shell.distance(battery)>0
    obstacles=[shell,battery,label,sensor]
    obstacles.extend(lower_posts())
    # The R1.0 USB-C tongue enters the front wall after a 3 mm slide.
    # Test a swept envelope for the connected socket and the dressed wire.
    # The wire follows the board here. Its actual slack needs a trial fit.
    def clear_slide(part):
        bb=part.BoundingBox()
        sweep=cq.Solid.makeBox(bb.xlen,bb.ylen+slide,bb.zlen,
                               cq.Vector(bb.xmin,bb.ymin,bb.zmin))
        assert sweep.distance(shell)>1e-6, (role,'slide',bb.xmin,bb.ymin)
        assert all(sweep.distance(p)>1e-6 for p in (battery,label,sensor))

    for p in pcb['parts']:
        if p['layer']!='B' or p['ref']=='J2':continue
        a,b,w,d=p['box']
        h=3.2 if p['ref']=='J4' else 2.5
        obstacles.append(block(w,d,h,a+w/2-pcb['w']/2,pcb['h']/2-b-d/2-shift,top-1.6-h))
    for cx,cy,cz,w,d,h in [body,plug]:
        part=block(w,d,h,cx,cy,cz-h/2)
        clear_slide(part)
        assert all(part.distance(obj)>1e-6 for obj in obstacles)
    # Pass a loose plug along the insertion axis before putting the PCB in
    # the case. Check a 10 mm approach against components on the bottom.
    approach=envelope(6.25,16.25)
    cx,cy,cz,w,d,h=approach
    assert all(block(w,d,h,cx,cy,cz-h/2).distance(obj)>0 for obj in obstacles[4:])
    # Example dressing only. Wire OD, flex radius and actual lead lengths
    # are estimates. Use conservative boxes enclosing each circular bend.
    leads=[]
    for px,py in pins:
        h=z+2.4
        start=(px+8.25*dx,py+8.25*dy,h)
        route=[start]
        angles=[pi*j/16 for j in range(1,9)]
        route.append((px,23.8,h))
        route.extend((px,23.8+3*sin(a),h-3+3*cos(a)) for a in angles)
        route.append((px,26.8,6.1))
        for start_pt,end_pt in zip(route,route[1:]):
            a,b,c=[min(q,t)-.62 for q,t in zip(start_pt,end_pt)]
            ext=[abs(q-t)+1.24 for q,t in zip(start_pt,end_pt)]
            sweep=cq.Solid.makeBox(*ext,cq.Vector(a,b,c))
            clear_slide(sweep)
            assert all(sweep.distance(obj)>1e-6 for obj in obstacles), (role,start_pt)
        leads.append([[round(n,4) for n in p] for p in route])
    gap=round(z-(cell_z+5.2),2)
    assert gap>1.0
    print(role,'J2 to pouch',gap,'mm, plug and sample wire route clear through 3 mm slide')
    return dict(body=body,plug=plug,pins=pins,leads=leads,gap=gap)


def check_pcb_seating(role, shell, z_top, shift):
    pcb = boards[role]
    board_envelope = pcb_envelope(role)
    assert board_envelope.intersect(shell).Volume() < 1e-5
    for part in pcb['parts']:
        if part['layer'] != 'B':
            continue
        a,b,w,d = part['box']
        height = {'J2':5.0, 'J4':3.2}.get(part['ref'],2.5)
        item = block(w,d,height,a+w/2-pcb['w']/2,pcb['h']/2-b-d/2-shift,z_top-1.6-height)
        assert shell.intersect(item).Volume()<1e-5,part['ref']


def verify_tank_rim(shell,cover,size):
    # 从底壳顶面截取实际承力区，只计与盖体接触的区域。
    plane=block(tank_width+2,tank_depth+2,.2,y=centre_y,z=seam-.2)
    seat=shell.intersect(plane)
    bearing=seat.translate((0,0,.2)).intersect(cover).Volume()/.2
    assert bearing>670
    assert cover.intersect(shell).Volume()<1.e-6
    for dx,dy in [(0.20,0),(-.20,0),(0,.20),(0,-.20)]:
        assert cover.translate((dx,dy,0)).intersect(shell).Volume()<1e-6
    # A full seat under each 5 mm square pad, with the original prism clearance.
    for sx in (-1,1):
        for sy in (-1,1):
            pad=block(5,5,.8,sx*(size/2-2.5),optical_y+sy*(size/2-2.5),lid_top)
            assert pad.intersect(cover).Volume()<1e-6
            assert abs(pad.translate((0,0,-.8)).intersect(cover).Volume()-20)<1e-5
    print('tank lid',size,'bearing mm2',round(bearing,2))


def verify(board_base,frame,covers):
    def separated(a,b):
        assert a.intersect(b).Volume()<1e-5
    glass=block(74.76,76.64,2.25,z=screen_back)
    check_pcb_seating('tank',board_base,board_top,pcb_front_shift)
    verify_tank_installation(board_base,frame)
    # Screen seats in the tray before the module enters the case.
    sweep=block(74.76,76.64,30,z=screen_back)
    separated(sweep,frame)
    separated(sweep,board_base)
    separated(frame,block(8,6.6,12,25,-23.9,board_top))
    separated(glass,board_base)
    separated(board_base,frame)
    for part in board['parts']:
        if part['layer']!='F' or part['ref'].startswith('H'):
            continue
        a,b,w,d=part['box']
        body=block(w,d,12 if part['ref'] in ('J5','J6') else 4.5,
                   a+w/2-35,34-b-d/2-pcb_front_shift,board_top)
        separated(body,frame)
        for x,y in frame_posts:
            separated(cyl(5/3**.5,frame_column_length,x,y,board_top),body)
    for x,y in frame_posts:
        brass=cyl(5/3**.5,frame_column_length,x,y,board_top)
        for item in (glass,frame,board_base):
            separated(brass,item)
        assert frame.distance(brass)<1e-5
        assert abs(brass.distance(cyl(lower_af/3**.5,lower_length,x,y,floor_top))-pcb_t)<1e-5
        top=seat_z
        head=cq.Solid.makeCone(3,1.5,1.5,cq.Vector(x,y,top),cq.Vector(0,0,-1))
        separated(head,frame)
        separated(head,sweep)
    assert screen_back-(board_top+12)>2.6  # J5/J6 now clear the tray cutouts
    for size,cover in covers.items():
        verify_tank_rim(board_base,cover,size)
        optic=block(size,size,size,0,optical_y,lid_top+.8)
        separated(cover,optic)
        assert abs(cover.distance(optic)-.5)<1e-5
        separated(cover,frame)
        separated(cover,glass)
        separated(cover,board_base)
        assert cover.distance(board_base)<1e-5
        assert abs(cover.BoundingBox().zmax-(lid_top+5))<1e-5
        # 盖裙也沿玻璃侧面下包，分开验证顶面和周向两项间隙。
        assert cover.distance(glass)>1.20
        ceiling=cover.intersect(block(82,93,10,y=centre_y,z=lid_bottom))
        assert abs(ceiling.distance(glass)-2.45)<1e-5
        assert all(shape.isValid() and len(shape.Solids())==1 for shape in (board_base,frame,cover))



# 底壳壁顶承重，四个插舌由横向 M2 锁住。装屏托前从底壳上方装入螺母。
# 沿用原四点底座。盖舌厚度增加 0.15 mm，容纳 0.20 mm 名义插入余量。
tab_thickness = 2.55
wall_recess = 2.75
axis_z=seam-6.4
nut_af,nut_thickness=4.,1.60
slot_start,slot_end=3.95,5.85
slot_width=4.28
slot_depth=slot_end-slot_start
seat_top=seam-.40
walls=[(-51,1),(-51+tank_depth,-1)]
# 前后孔距不同，避免上盖反装后棱镜偏离显示中心。
anchors=[(sign*arm,y,side) for (y,side),arm in zip(walls,(10.,23.)) for sign in (-1,1)]
def along(a,r,lo,hi):
 x,y,d=a
 return cq.Solid.makeCylinder(r,hi-lo,cq.Vector(x,y+lo*d,axis_z),cq.Vector(0,d,0))
def wedge(a,r1,r2,lo,hi):
 x,y,d=a
 return cq.Solid.makeCone(r1,r2,hi-lo,cq.Vector(x,y+lo*d,axis_z),cq.Vector(0,d,0))
def across_lock(a,verts,beg,end):
 x,y,d=a
 wp=cq.Workplane('XZ',origin=(x,y+d*beg,axis_z))
 return wp.polyline(verts).close().extrude(-d*(end-beg)).val()

def nut_prism(a,lift=0):
 # 尖角朝下、两平边竖直。lift > 0 时包含从上方落到底的完整扫掠体。
 w=nut_af/2
 r=nut_af/math.sqrt(3)
 verts=[(0,-r),(w,-r/2),(w,lift+r/2),(0,lift+r),(-w,lift+r/2),(-w,-r/2)]
 return across_lock(a,verts,slot_start,slot_start+nut_thickness)

def top_slot(a):
 # 两斜面按螺母实际对边定位孔高，槽宽余量不改变落座高度。尖角下方留清根槽。
 x,y,d=a
 w=slot_width/2
 z=lambda u: (u-nut_af)/math.sqrt(3)
 root=.50
 verts=[(-w,7),(-w,z(w)),(-root,z(root)),(-root,z(0)-.25),
        (root,z(0)-.25),(root,z(root)),(w,z(w)),(w,7)]
 channel=across_lock(a,verts,slot_start,slot_end)
 # 顶口 5.28 × 2.40，0.60 高的斜面引导螺母，保留外侧盖舌槽及内挡墙。
 mouth=(cq.Workplane('XY',origin=(x,y+d*(slot_start+slot_depth/2),seat_top-.60))
        .rect(slot_width,slot_depth).workplane(offset=1.20)
        .rect(slot_width+2,slot_depth+1).loft(ruled=True).val())
 return channel.fuse(mouth).clean()

def fix_base(b):
 # 内侧窄槽放螺母，外侧宽槽放盖舌。左右封闭，保留原螺丝轴线。
 for a in anchors:
  x,y,d=a
  seat=block(14,5.75,seat_top-(seam-13.),x,y+d*4.075,seam-13.)
  notch=block(10.70,3.75,11.80,x,y+d*.875,seam-10.80)
  b=b.fuse(seat).cut(notch)
  b=b.cut(top_slot(a)).cut(along(a,1.20,2.3,7.25))
 return b.clean()
def tab(a):
 x,y,d=a
 ear=block(10,tab_thickness,10.8,x,y+d*tab_thickness/2,seam-10.4)
 ear=cq.Workplane(obj=ear).edges('|Y and <Z').fillet(.65).val()
 return ear.cut(wedge(a,2.5,1.25,-.2,1.05)).cut(along(a,1.25,.9,3.3))
def fix_lid(l):
 for a in anchors:l=l.fuse(tab(a))
 return l.clean()
def hardware(a,head=4.0):
 # 90° 沉头。螺杆总长含头。螺母内孔只模拟名义外螺纹包络。
 seat=2.30-head/2
 screw=wedge(a,head/2,1,seat,seat+head/2-1).fuse(along(a,1,seat+head/2-1,seat+6))
 nut=nut_prism(a).cut(along(a,1.,slot_start-.1,slot_end+.1))
 return screw,nut

def check_top_slot(b,a):
 x,y,d=a
 # 螺母底角从高于底壳壁顶的位置落下，两端极限和居中都应无干涉。
 sweep=nut_prism(a,lift=12)
 seated=nut_prism(a)
 for dy in (0,(slot_depth-nut_thickness)/2,slot_depth-nut_thickness):
  assert sweep.translate((0,d*dy,0)).intersect(b).Volume()<1e-6
 assert seated.distance(b)<1e-6
 assert seated.translate((0,0,-.1)).intersect(b).Volume()>.1
 # 抬离 V 底后仍由两平行侧壁防转。尝试旋转到对角横置时必须被挡住。
 for dz in (.4,2.0):
  turned=seated.rotate((x,y,axis_z),(x,y+1,axis_z),30).translate((0,0,dz))
  assert turned.intersect(b).Volume()>.01
 assert nut_af<slot_width<2*nut_af/math.sqrt(3)

def check_locks(b,t,covers):
 for a in anchors:
  x,y,d=a
  check_top_slot(b,a)
  for h in (3.8,4.0):
   screw,nut=hardware(a,h)
   assert screw.intersect(b).Volume()<1e-5
   assert screw.intersect(nut).Volume()<1e-6 and nut.intersect(b).Volume()<1e-6
   for part in [t,pcb_envelope('tank'),*power_parts('tank').values(),rubber_345('tank'),
               usb_profile('tank',usb_body,0,7.3)]:
    assert screw.distance(part)>.3 and nut.distance(part)>.3
   for l in covers.values():
    assert screw.intersect(l).Volume()<1e-6 and nut.intersect(l).Volume()<1e-6
    assert abs(screw.distance(l))<1e-5
    assert l.translate((0,0,.60)).intersect(screw).Volume()>.01
   for delta in (0,1,3,5,7):
    q=screw.translate((0,-d*delta,0))
    assert q.intersect(b).Volume()<1e-6 and all(q.intersect(cover).Volume()<1e-6 for cover in covers.values())
  for dx,dz in [(0,.15),(0,-.15),(.15,0),(-.15,0)]:
   assert along(a,1,0,6.4).translate((dx,0,dz)).intersect(b).Volume()<1e-6
  assert abs(tab(a).distance(b)-(wall_recess-tab_thickness))<1e-5
  for dx in (-.25,.25):
   assert tab(a).translate((dx,0,0)).intersect(b).Volume()<1e-6
  print('lock',a,'screw axis',axis_z,'gap',tab(a).distance(b))
 # 托盘和玻璃从上方装入时，沿后壁上方越过，不从窄槽内强行推入。
 glass=block(74.76,76.64,2.25,z=screen_back)
 for l in covers.values():
  for part in [t,glass]:
   print('cover to module nominal gap',l.distance(part))
   assert l.distance(part)>.78
   for dx,dy in [(0,.55),(0,-.55),(.55,0),(-.55,0)]:
    assert l.translate((dx,dy,0)).distance(part)>.22
  # 盖内侧直壁相对机构包络验证。插舌在套合前必须能从上方沿槽下行。
  for item in [*power_parts('tank').values(),usb_profile('tank',usb_body,0,7.3),
               rubber_345('tank'),pcb_envelope('tank'),speaker()]:
   assert l.distance(item)>.1
  for dz in (.1,2,5,9,12,18):
   raised=l.translate((0,0,dz))
   assert raised.intersect(b).Volume()<1e-5 and raised.distance(t)>.5 and raised.distance(glass)>.5
  # 排线最前按原图 32 组试装边界 42.803 另留 0.165 半厚，且已就位，不再后移。
  fpc=block(43,5.4,19,-4,-40.30,16.4)
  assert fpc.distance(l)>.8 and fpc.distance(b)>.8
  for p in board['parts']:
   if p['ref'].startswith('H'):continue
   x,y,w,d=p['box'];front=p['layer']=='F';high=12 if p['ref'] in ('J5','J6') else 4.8 if front or p['ref']=='J2' else 3.2
   obstacle=block(w,d,high,x+w/2-35,34-y-d/2-pcb_front_shift,board_top if front else board_top-pcb_t-high)
   assert obstacle.distance(l)>.20,p['ref']
 s=speaker()
 for part in [b,*lower_posts(),pcb_envelope('tank'),block(34,50,5.2,z=tank_pack_z),*power_parts('tank').values()]:
  assert s.distance(part)>0.40
 assert s.distance(pcb_envelope('tank'))>1.49
 # 下方挡壁和电池，装入时的整个 PCB 外框，包含 USB 舌板。
 for dx in (0,3):
  assert pcb_envelope('tank').translate((0,dx,0)).distance(s)>1.49
 print('PASS speaker to PCB',s.distance(pcb_envelope('tank')),'speaker to cell',s.distance(block(34,50,5.2,z=tank_pack_z)))
 print('PASS M2 vertical insertion, V seat, rotation stops, mechanical lift stop, FPC, skirt')

def sample_pair(b,l):
    # 取右后锁点原始几何；盒底和盖舌均保留到接缝承托面，试配时勿靠螺丝硬拉。
    # 下件齐平截到螺母座底部，避免首层只有一道薄壁。上件在分缝以上
    # 的背面补齐 0.15 mm，让试片能平躺印。孔位、槽口和有效盖舌与成品相同。
    clip=block(19,10,18,23,38,seam-13)
    cb=b.intersect(clip).clean()
    cl=l.intersect(clip).fuse(block(19,tab_thickness,5,23,42-tab_thickness/2,seam)).clean()
    return cb,cl

def more_checks(b,l,pair,size):
    eps=1.e-5
    glass=block(74.76,76.64,2.25,z=screen_back)
    prism=block(size,size,size,0,optical_y,lid_top+.8)
    cable=block(43,5.4,19,-4,-40.30,16.4)
    # 中央连续净空和两条中轴的开窗尺寸分别检查，四角不算通光区。
    clear=size-13
    assert l.intersect(block(clear,clear,10,0,optical_y,lid_bottom-1)).Volume()<eps
    for width,depth in ((size-5,1),(1,size-5)):
        assert l.intersect(block(width,depth,7,0,optical_y,lid_bottom-1)).Volume()<eps
        assert l.intersect(block(width+.1,depth+.1,7,0,optical_y,lid_bottom-1)).Volume()>.45
    for dx in (-.35,0,.35):
        for dy in (-.35,0,.35):
            assert prism.translate((dx,dy,0)).distance(l)>.14
    print('PASS',size,'mm cube, seat',size+1,'mm, 0.5 mm per side, 4 pads, axis opening',size-5,'mm, verified clear square',clear,'mm')
    assert abs(l.distance(glass)-1.22)<eps
    assert abs(l.intersect(block(82,93,10,y=centre_y,z=lid_bottom)).distance(glass)-2.45)<eps
    cb,cl=pair
    assert cb.intersect(cl).Volume()<eps and abs(cb.distance(cl))<eps
    assert l.translate((0,0,.20)).intersect(b).Volume()<eps
    for h in (3.8,4.0):
        clashes=[]
        for i,a in enumerate(anchors):
            x,y,d=a
            screw,nut=hardware(a,h)
            # 校核螺母沿轴向在 1.9 mm 槽内的两个极限，螺纹几何按 Ø2 外廓简化。
            for pos in (0,(slot_depth-nut_thickness)/2,slot_depth-nut_thickness):
                moved=nut.translate((0,pos*d,0))
                assert moved.intersect(b).Volume()<eps and moved.intersect(screw).Volume()<eps
                assert moved.distance(cable)>.80
            depth=2.30-h/2+6
            assert depth>=slot_end and depth+(wall_recess-tab_thickness)<6.95
            # 正常及收掉盖舌名义轴向间隙的螺杆极限位置均避免撞板、排线和屏幕。
            for shift in (0.,wall_recess-tab_thickness):
                q=screw.translate((0,shift*d,0))
                assert q.intersect(b).Volume()<eps and q.distance(cable)>.80
                assert q.distance(glass)>1 and q.distance(pcb_envelope('tank'))>.3
                assert q.distance(usb_profile('tank',(14,8,1.5),-17,-.05))>1.
                assert q.distance(speaker())>1.
            # 头部接触以外，单独检查螺杆能挡住刚体上提。
            stop=along(a,1,1.32,5.8)
            for dx,dy in [(0,0),(.15,.10),(-.15,-.10)]:
                moved=l.translate((dx,dy,.65))
                assert moved.intersect(stop).Volume()>.01
            clashes.append(round(l.translate((0,0,.65)).intersect(stop).Volume(),4))
            if i==3:
                assert cl.intersect(screw).Volume()<eps and cb.intersect(nut).Volume()<eps
                assert cl.translate((0,0,.65)).intersect(stop).Volume()>.01
        print('PASS 4 lock shafts and coupon: head',h,'tip depth',round(depth,2),
              'min projection beyond nut',round(depth-slot_end,2),'rigid lift conflicts mm3',clashes)
    # 检查四点装好后，轻微前后、左右偏移时，两端都仍有机械止挡。
    print('PASS substrate clearance, top-load path, screw length and aperture — nominal geometry only')

def save(part,sub,name,angle=.14,linear=.02,pose='normal'):
    assert part.isValid() and len(part.Solids())==1
    # 后壁切片中 +Y 为外观面，旋转到孔朝上，平整内面贴床。
    s=part.rotate((0,0,0),(1,0,0),90) if pose=='face_up' else part
    bb=s.BoundingBox()
    s=s.translate((-(bb.xmin+bb.xmax)/2,-(bb.ymin+bb.ymax)/2,-bb.zmin))
    cq.exporters.export(s,str(OUT/sub/(name+'.stl')),tolerance=linear,angularTolerance=angle)
    q=OUT/'step'/(name+'.step')
    cq.exporters.export(part,str(q))
    test=cq.importers.importStep(str(q)).val()
    assert len(test.Solids())==1 and test.isValid() and abs(test.Volume()-part.Volume())<.01
    print('PASS STEP',name,[round(n,3) for n in (bb.xlen,bb.ylen,bb.zlen)],'mm',round(part.Volume()/1000,3),'cm3')

def save_b3():
    # 保留打印坐标和凸字朝向。发布的 STEP、STL 与独立试配件一一对应。
    _,mounted,bed=b3_parts('tank')
    assert bed.isValid() and len(bed.Solids())==1
    assert abs(bed.BoundingBox().zmin)<1e-6 and abs(bed.BoundingBox().zlen-7.7)<1e-6
    stl=Path('stl/tank_power_guide_B3.stl')
    step=Path('step/tank_power_guide_B3.step')
    cq.exporters.export(bed,str(OUT/stl),tolerance=.008,angularTolerance=.09)
    cq.exporters.export(mounted,str(OUT/step))
    assert (OUT/stl).read_bytes()==(ROOT.parent/stl).read_bytes()
    for path in (OUT/step,ROOT.parent/step):
        restored=cq.importers.importStep(str(path)).val()
        assert restored.isValid() and len(restored.Solids())==1
        assert restored.cut(mounted).Volume()<1e-5 and mounted.cut(restored).Volume()<1e-5
    print('PASS B3 STL byte match and mounted STEP roundtrip')

def build():
    for f in ('stl','step'):
        (OUT/f).mkdir(parents=True,exist_ok=True)
    b=base();t=holder()
    covers={n:lid(n) for n in (50,60,70)}
    pair=sample_pair(b,covers[70])
    check_top_slot(pair[0],anchors[-1])
    print('BAT2+ / D395 / V3 50, 60, 70 mm cubes, four metal screws, nominal assembly (mm)')
    verify(b,t,covers)
    check_power('tank',b,power_parts('tank'),[t,*covers.values()])
    save_b3()
    verify_fpc(b,t)
    battery_fit('tank',b)
    check_locks(b,t,covers)
    lower=block(90,105,lid_bottom-10,0,centre_y,10)
    ref=covers[70].intersect(lower)
    for n,l in covers.items():
        verify_usb('tank',b,l)
        more_checks(b,l,pair,n)
        # 比较盖裙和四个锁耳的完整占用体积，确保三个盖子有相同的机械接口。
        part=l.intersect(lower)
        assert part.cut(ref).Volume()<1e-5 and ref.cut(part).Volume()<1e-5
        print('PASS interface',n,'total nominal height including 0.8 mm pads',lid_top+.8+n)
        save(l,'stl','lid_'+str(n)+'_M2_V3')
    save(b,'stl','base_82x93',.16,.03)
    save(t,'stl','tray_75p3x80p5')
    save(pair[0],'stl','01_M2_wall')
    save(pair[1],'stl','02_M2_lid_tab',pose='face_up')
    print('PASS nominal checks. Actual printing, torque, strength, creep and optical performance untested.')
if __name__=='__main__':build()
