"""从固定模板派生独立修复版验证链。只生成或核对脚本和输入清单，不签发。"""
from pathlib import Path
import re
import sys

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
import h2_renew as batch
from h2_candidate import ROOT, pinned, read, require, sha
from h2_ownership import claim, compact
from h2_late_build import save
from p2_continuation import regular

DEST=ROOT/'build/priority-one/h2-renew1'
MODULES=('h2_live_gate','h2_readiness','h2_coordinator','h2_dual','h2_port','h2_sample','h2_reviews',
         'h2_operator_chain','h2_operator','h2_live_owner','h2_observe','h2_replay','review_h2')
TEMPLATES='3e5f7cbe2482cf50e02249c3542b530e4fe67ed57e6becb35495a1beb2319f6e'


def once(text,original,replacement):
    require(text.count(original)==1,'模板锚点不唯一：'+original)
    return text.replace(original,replacement)


def render(name,text):
    # 只改模块连接、脚本定位、输入清单和冻结位置；共用原时限、批准语义及全局一次门。
    for mod in MODULES:
        text=re.sub(r'(?m)^( *)(from|import) '+mod+r' ',r'\1\2 r1_'+mod+' ',text)
    for mod in ('h2_runtime','h2_warm'):
        text=text.replace('from '+mod+' import ','from h2_renew import ')
    text=text.replace('from h2_authority import ','from h2_renew_authority import ')
    if name not in ('h2_operator_chain','h2_reviews') and 'from h2_entry_check import ' in text:
        text=once(text,'from h2_entry_check import ','from h2_renew import ')
    if name in ('h2_operator','h2_live_owner'):
        text=once(text,'BASE as ENTRY','EV as ENTRY')
    if name in ('h2_live_owner','h2_operator','h2_readiness','review_h2'):
        text=once(text,'sys.path.insert(0,str(',f'sys.path.insert(0,{str(HERE)!r})\nsys.path.insert(0,str(')
    if name=='h2_live_owner':
        text=once(text,'from h2_late_build import INPUT, NAMES, save','from h2_late_build import NAMES, save')
        text=once(text,'from h2_late_offline import EVIDENCE, PIN as INPUT_PIN, check_inputs',
                  'from h2_renew import INPUT, EVIDENCE, INPUT_PIN, check_inputs')
        text=once(text,'    return dist,node,launcher',
                  "    lock_file(stack,regular(dist/'out/cli/index.js'),data['slot']['out/cli/index.js'])\n    return dist,node,launcher")
    if name=='h2_live_gate':
        text=once(text,'from h2_late_offline import PIN as INPUT_PIN','from h2_renew import INPUT_PIN')
        text=once(text,'HERE=Path(__file__).resolve().parent','from h2_renew_chain import HERE, checked_paths')
        text=once(text,"p.name!='h2_authority.py'","p.name!='h2_renew_authority.py'")
        text=once(text,'paths.append(HERE/TEMPLATE)',
                  "paths.extend([HERE/TEMPLATE,HERE/'h2-rebuild-cli.cjs',*checked_paths()])")
    if name=='h2_readiness':
        text=once(text,"BASE=gate.BASE/'transition/h2-readiness'", "from h2_renew import EV\nBASE=EV.parent/'readiness'")
        text=once(text,"HERE/'h2_authority.py'","gate.HERE/'h2_renew_authority.py'")
        text=once(text,'tools/ex030_provider/h2_readiness.py','build/priority-one/h2-renew1/r1_h2_readiness.py')
    if name=='h2_operator_chain':
        text=once(text,"script='h2_operator_probe.py' if name.startswith('check-') else 'h2_operator.py'",
                  "locations(name)\n    script='r1_h2_operator.py'")
    return text.encode('utf8')


def scripts():
    raw={k:read(regular(HERE/(k+'.py'))).replace(b'\r\n',b'\n') for k in MODULES}
    require(sha(compact({k:sha(v) for k,v in raw.items()}))==TEMPLATES,'原验证链发生变化')
    files={DEST/('r1_'+k+'.py'):render(k,v.decode('utf8')) for k,v in raw.items()}
    for path,data in files.items():
        compile(data,str(path),'exec')
    return files


def checked_paths():
    files=scripts()
    require(DEST.resolve(strict=True)==DEST and set(DEST.iterdir())==set(files),'独立脚本目录或集合不符')
    for path,data in files.items():
        require(read(regular(path))==data,'派生脚本有变化：'+path.name)
    manifest=regular(batch.EVIDENCE/'manifest.json')
    require(set(batch.EVIDENCE.iterdir())=={manifest} and
            pinned(manifest,batch.INPUT_PIN)==compact(batch.inputs()),'输入清单变化')
    return [*files,manifest]


def build():
    from h2_live_gate import ONCE
    from h2_renew_authority import APPROVED_PLAN_SHA, APPROVED_GRANT_SHA
    require(not ONCE.exists() and APPROVED_PLAN_SHA is APPROVED_GRANT_SHA is None,'批准或消费后禁止派生')
    files=scripts()
    manifest=batch.inputs()
    for path in (DEST,batch.EVIDENCE):
        require(path.resolve()==path and not path.exists(),'非全新目录')
    DEST.mkdir()
    batch.EVIDENCE.mkdir()
    claim(batch.EVIDENCE/'manifest.json',manifest)
    for path,data in files.items():
        save(path,data)


if __name__=='__main__':
    batch.prior.check_machine(True)
    require(sys.argv[1:] in (['build'],['verify']),'仅接受派生或只读核对')
    if sys.argv[1]=='build':
        build()
    print('只读复核项数',len(checked_paths()),'未放行')
