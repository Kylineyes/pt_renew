"""修复版 H2 的固定材料接口；不读取批准，不选择目标或发起现场。"""
from discard_sample import reader_args
from h2_candidate import parse, pinned, read, require, sha
from h2_entry_build import LIVE, ROUTE
from h2_entry_check import PYTHON, compact
from h2_late_build import NAMES
from h2_late_offline import check_inputs
from h2_ownership import same
from h2_rebuild_runtime import (DEST, EV, HELLO, IMAGE, OUT, PIN, PROBE, RECORD, RUNTIME_PIN, TRACE,
                                old, prior, qualification, review, verify, warm)
from guest_runtime import inventory
from p2_continuation import regular
from pve_probe import lock_file

BASE,ROOT=old.BASE,old.ROOT
TEMPLATE=warm.TEMPLATE
EXE=OUT/LIVE
INPUT=OUT/'inputs'
EVIDENCE=EV.parent/'renew1-inputs'
INPUT_PIN='a5f91afc03955ec7e029cbaffcd3df429df10dad31a543f67a731479532b80a0'
SCRIPT='97180a3c8f99d4bfdb6c18776e5ec0487fd1d5584c0aa60fa1d4bf8c8bd39749'


def inputs():
    entry=parse(pinned(regular(EV/'manifest.json'),PIN))
    items=entry['inputs']['inputs']
    require(set(items)==set(NAMES) and all(items[n]==entry['artifacts']['inputs/'+n] for n in NAMES),
            '重建输入与制品清单不一致')
    data=dict(scope='h2-renew1-inputs',dispatch_allowed=False,entry=PIN,cohort=dict(inputs=items))
    require(sha(compact(data))==INPUT_PIN,'不是本批四份合成输入')
    check_inputs(INPUT,data)
    return data


def binding():
    return dict(runtime=RUNTIME_PIN,script=SCRIPT,hello=HELLO,record=RECORD,trace=TRACE)


def check_binding(value):
    require(same(value,binding()),'握手记录或运行时跨批')


def check_package(data):
    require(same(data,parse(pinned(regular(DEST/'manifest.json'),RUNTIME_PIN))) and
            data['entry']==PIN and data['target']==IMAGE and data['script']==SCRIPT and
            data['dispatch_allowed'] is False,'非修复版预热包')


def confirm_caps(audit,cli,native,runtime_id):
    old.check_capabilities(audit,cli,native,runtime_id,regular(ROOT/HELLO/'trace/response-1.raw'))


def reader_cmd(phase):
    if phase in [p for _,p,_ in ROUTE]:
        return [OUT/'move/keys-read.exe',phase,'batch']
    return reader_args(OUT/'modal/keys-read.exe',phase,transition=True)


def hold_package(stack):
    # 原等待者在移交前占用，复核在动作预算之外完成，直到外层原等待结束才释放。
    def hold(path,digest):
        lock_file(stack,regular(path),digest)

    hold(EV/'manifest.json',PIN)
    entry=parse(pinned(EV/'manifest.json',PIN))
    hold(EVIDENCE/'manifest.json',INPUT_PIN)
    inputs()
    for name,(_,digest) in entry['artifacts'].items():
        hold(OUT/name,digest)
    hold(DEST/'manifest.json',RUNTIME_PIN)
    data=parse(pinned(DEST/'manifest.json',RUNTIME_PIN))
    check_package(data)
    root=ROOT/HELLO
    trace=root/'trace'
    files=inventory(trace)
    require(sha(compact(files))==TRACE,'原资格帧变化')
    for folder,items in ((DEST/'orcad',data['slot']),(trace,files)):
        for name,digest in items.items():
            hold(folder/name,digest)
    for path,digest in ((warm.EVIDENCE/'order.json',warm.ORDER),(EV.parent/'runtime-probe.once',PROBE),
                        (DEST/'runtime.ps1',SCRIPT),(DEST/'inputs.json',data['inputs']),
                        (DEST/'read-clock.node',data['clock']),(DEST/prior.NODE_REL,data['node']),
                        (root/'read.json',RECORD),(root/'bin/runtime.ps1',SCRIPT),
                        (root/'bin/read-clock.node',data['clock']),(root/'bin/orca.exe',data['slot']['bin/orca.exe'])):
        hold(path,digest)
    result=review()
    check_binding(result['binding'])
    return result
