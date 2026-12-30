"""检查网表输出、网页点列压缩和时间步长敏感性，保存可复核结果。"""
import sys,json,itertools
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
import numpy as np
from cases import CASES,LEADS,LOADS,netlist
from simulate import run,stats,NUMS,WINDOWS
def check(out):
    data=json.loads((out/'data.json').read_text())['records']
    assert len(data)==len(CASES)*len(LEADS)*len(LOADS)
    for label,obj in data.items():
        wave=np.array(obj['trace'])
        assert np.isfinite(wave).all() and np.all(np.diff(wave[:,0])>0) and wave[0,0]==0 and abs(wave[-1,0]-1500)<1e-5
        assert 0<=obj['peak']<=1.501
        for avg,lo,hi in obj['win']:
            assert np.all(np.array(avg)>=lo) and np.all(np.array(avg)<=hi)
    def repeat(c):
        name=c[0];raw=netlist(c,.35,150)
        original=data[name+'-35-150']
        wave=np.array(original['trace'])
        d=run(raw)
        dv=np.array([np.max(abs(np.interp(d[:,0]*1000,wave[:,0],wave[:,k+1])-d[:,j])) for k,j in enumerate(NUMS)])
        assert dv[:-1].max()<.0021 and dv[-1]<.0011,(name,dv)
        finer=stats(run(raw.replace('0 0.25m','0 0.05m')))
        e=abs(np.array(finer['win'])[:,0,:6]-np.array(original['win'])[:,0,:6])
        assert e.max()<0.05,(name,e)
        return name,dict(max_mean_diff_V=float(e.max()),max_display_err_V=float(dv[:-1].max()),max_display_err_A=float(dv[-1]))
    with ThreadPoolExecutor(4) as ex:repeats=dict(ex.map(repeat,CASES))
    reg=0.5*(1+1e6/180000)
    ref=data['base-35-150']['win'][1][0]
    assert abs(ref[5]-reg)<.01
    assert abs((ref[1]-ref[2])-.20*(ref[10]-ref[0]/1000))<1e-4
    assert abs(ref[3]-4.4)<.01
    heavy=[obj['win'][1] for name,obj in data.items() if name.split('-')[0] in ['swload','outload']]
    low=min(q[1][1] for q in heavy)
    assert low>4
    # C3 残压对未知的断电泄放负载敏感，不能用它反推故障。
    z=[]
    for rc in ['10k','30k','100k','300k']:
        s=netlist(next(c for c in CASES if c[0]=='cut'),.35,150)
        w=stats(run(s.replace('Rsys sys 0 100k','Rsys sys 0 '+rc)))['win'][1][0]
        z.append([rc,w[1],w[3]])
    # 输入保护阈值非实物定值，查看门限变化时是否仍能触发。
    tests=[]
    for trip in [.25,.35,.45,.50,.75,1.0]:
        res=stats(run(netlist(CASES[0],.35,150,trip=trip)))
        tests.append([trip,res['win'][1][0][1],len(res['recover'])])
    print('重复验证',repeats,'最低 F1 左',low,'C3 敏感性',z,'保护门限',tests)
    result=dict(scenarios=len(data),feedback_ideal_V=reg,overload_min_F1left_V=low,repeat_50us=repeats,
                leakage_ohms_F1left_V_C3_V=z,trip_A_F1left_V_recoveries=tests)
    (out/'checks.json').write_text(json.dumps(result,indent=2,ensure_ascii=False))
if __name__=='__main__':check(Path(sys.argv[1]))
