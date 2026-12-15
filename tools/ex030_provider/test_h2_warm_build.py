"""预热候选的独立构建与历史核验命令。无目标握手已消费，不提供重复采集入口。"""
import argparse
from pathlib import Path
import shutil
import sys

sys.path.insert(0,str(Path(__file__).resolve().parent))
from h2_candidate import read, require, sha
from h2_warm import DEST, RUNTIME_PIN as PIN, bound, materials, review, verify
from pve_build import check_machine


def build():
    base,script,src,meta=materials()
    require(not DEST.exists(),'已有同名候选，禁止覆盖')
    prior=bound.prior
    env=prior.environment(bound.ROOT)
    prior.check_source(prior.REPO,env)
    DEST.mkdir()
    clock=DEST/'read-clock.node'
    shutil.copyfile(bound.DEST/clock.name,clock)
    require(sha(read(clock))==base['clock'],'计时器漂移')
    runtime=DEST/'runtime.ps1'
    with runtime.open('xb') as f:
        require(f.write(script)==len(script),'候选脚本写入不全')
    prior.bundle(DEST,env,clock,runtime,src,meta)
    return verify(PIN)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__,allow_abbrev=False)
    parser.add_argument('--project-pve',required=True,action='store_true')
    parser.add_argument('action',choices=('build','verify','hello','review'))
    args=parser.parse_args()
    check_machine(True)
    if args.action=='review':
        print(review())
    elif args.action=='build':
        print('独立候选脚本：',build()['script'])
    else:
        require(args.action=='verify','本批无目标握手已消费，不重复采集')
        data=verify(PIN)
        print('仅核对预热候选：',len(data['slot']),data['script'])
