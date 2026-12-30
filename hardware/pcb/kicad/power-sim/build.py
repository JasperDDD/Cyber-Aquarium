"""生成单页、可复现工程和 CSV，亦可从包内 data.json 重建单页。"""
import argparse,base64,json,shutil,tempfile,zipfile,hashlib
from pathlib import Path
from cases import HERE,NET
NAME='鱼缸-R1.0-BAT2-电源仿真'
def page(raw,output):
    html=(HERE/'page.html').read_text()
    html=html.replace('__MAP__',base64.b64encode((HERE/'probes.png').read_bytes()).decode()).replace('__JS__',(HERE/'view.js').read_text())
    html=html.replace('__DATA__',raw).replace('__NET__',json.dumps(NET))
    assert not any(k in html for k in ('__MAP__','__DATA__','__NET__','__JS__'))
    output.write_text(html,encoding='utf-8')
def pack(results,dest):
    dest.mkdir(exist_ok=True,parents=True)
    raw=(results/'data.json').read_text()
    page(raw,dest/(NAME+'.html'))
    shutil.copyfile(results/'summary.csv',dest/(NAME+'-数据.csv'))
    files=['tank.cir','cases.py','simulate.py','verify.py','build.py','page.html','view.js','probes.png','README.md','check.py']
    with zipfile.ZipFile(dest/(NAME+'-工程.zip'),'w',zipfile.ZIP_DEFLATED,compresslevel=8) as z:
        for item in files:z.write(HERE/item,'power-sim/'+item)
        for item in ['data.json','summary.csv','nets.csv','checks.json']:
            z.write(results/item,'power-sim/results/'+item)
        for item,checksum in json.loads(raw)['hashes'].items():
            p=HERE.parent/item
            assert hashlib.sha256(p.read_bytes()).hexdigest()==checksum
            z.write(p,item)
        z.write(dest/(NAME+'.html'),NAME+'.html')
    print('已生成',dest/(NAME+'.html'))
if __name__=='__main__':
    ap=argparse.ArgumentParser()
    ap.add_argument('--dest',type=Path,default=HERE/'out')
    ap.add_argument('--from-results',type=Path)
    args=ap.parse_args()
    if args.from_results:pack(args.from_results,args.dest)
    else:
        from simulate import build
        from check import check
        with tempfile.TemporaryDirectory() as temp:
            result=Path(temp)
            build(result)
            check(result)
            pack(result,args.dest)
