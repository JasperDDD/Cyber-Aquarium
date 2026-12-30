"""为 BAT2+ 无电池裸板生成单变量对照工况。参数采用 SI 单位。"""
from pathlib import Path
import re
HERE = Path(__file__).resolve().parent
NET = (HERE / 'tank.cir').read_text()
DEFAULTS = dict(re.findall(r'(\w+)=([^\s]+)',NET.split('* BEGIN')[1].split('* END')[0]))
LEADS = [0.15,0.35,0.80,2.50]
LOADS = [50,150,300,450]
# id, title, explanation, ngspice parameters
CASES = [
 ('base','标准电路','SW1 按住供电，松开后没有固件保持。基准电流是负载假设，并非实测。',{}),
 ('swload','C6 支路过载','在 Q1 后额外并联 1.8 Ω，检查 U3 输入或功放支路发生重载时，U2 的限流能否保护 USB 输入。',{'rSwFault':'1.8'}),
 ('outload','3.3 V 支路过载','TP3 对地额外并联 0.68 Ω。用于比较输出短路趋势，未模拟 TPS63020 逐周期电流波形。',{'rOutFault':'0.68'}),
 ('weak','输入限流偏低','模拟 U2 的 EN1 被拉低，进入 USB100，典型限流 95 mA。R3、R4 保留原值，用内部模式覆盖。',{'usb100':'1'}),
 ('fuse','F1 接触高阻','F1 与焊点合计改为 8 Ω。该值用于对照，明显高于你测得的冷态读数，未模拟热变化。',{'fuse':'8'}),
 ('gate','Q1 未导通','保留按键和栅极动作，关闭 Q1 沟道。用于检查开关前有电、开关后无电的情况。',{'forceOpen':'1'}),
 ('buck','U3 停止转换','关闭 U3 输出，保留输入供电。可与 Q1 未导通的 C6 电压比较。',{'noU3':'1'}),
 ('cut','输入路径断开','人为假设按下期间线缆或插座回路变成 1 MΩ。这是注入的故障，断电测得的通路仍约 0.4 Ω，不支持简单的机械断路。',{'unplug':'1'}),
 ('retry','电源保护重试','假设外部电源在超过约 350 mA 一段时间后关断，约 180 ms 后重试。由计算电流触发，门限与时间均为示例。',{'trip':'0.35'}),
 ('pre','U2 之前异常取电','假设按下期间 VBUS 上有一条绕过 U2 的 1.5 Ω 支路，电源保护门限 1 A。这条支路不在设计中，不能据此认定焊接短路。',{'rInFault':'1.5','trip':'1'}),
 ('keep','固件保持供电','示例假定程序启动成功，在 130 ms 置位保持信号。只对照正常固件的松手行为。',{'hold':'1'}),
 ('delay','延后加载','与标准电路使用相同的最终负载。先以 10 mA 等效电阻启动，按下 20 ms 后在 2 ms 内加到选定负载。比较启动顺序的影响。',{'delayed':'1'}),
]
def netlist(case,lead,load,**options):
    pars=dict(DEFAULTS,lead=str(lead),iload=str(load/1000))
    for k,v in {**case[3], **options}.items():
        if k not in pars: raise ValueError(k)
        pars[k]=str(v)
    block='\n'.join('.param '+k+'='+v for k,v in pars.items())
    return re.sub(r'\* BEGIN.*?\* END',lambda m:'* BEGIN\n'+block+'\n* END',NET,flags=re.S)
