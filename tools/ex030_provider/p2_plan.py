"""仅对首选或按键独立探针签发单槽、一次、限时校准计划，不打开窗口。"""
import argparse
import ctypes as ct
import os
import re
import time
from uuid import uuid4

from guest_runtime import digest,need
from p1_live import idle_stamp
from p1_plan import BASE as PRIOR,save,lifecycle
from p2_build import HERE,ROOT,SELECT,KEYS,VALUES,COMMIT,CHAIN,DISCARD,CONTINUATION,FINISH,LATE,P2,verify
from p2_check import PROBE,HELLO_SHA
from pve_build import check_machine
from pve_witness import check_events
from read_main import load_checks,input_stamp

BASE = PRIOR.parent/'p2'
BUILDS = {
    # transition 是十二帧传输协议；已消费的后台控制窗版本不再签发。
    'transition':(LATE,'69ffa8591aa5c2b7e89e6d25b8d480d55dcdad90002bf418bcb2c8a70911a37d','ex030-086de18c650a4050a5279c44ad69e7c2'),
    'finish':(FINISH,'90cc1195283eeb26d4d92448a4e11c1c8157d11f97f4f52450b589bed8b5b524','ex030-68c31c71959f49a98c9a4f3b31112977'),
    'continuation':(CONTINUATION,'9ab45316a3af2d64b72a8b7652f9f9ee1775b0446b2d12d73ab88b503f76fe64','ex030-016e6126a7424b9ba7092c9cc83ca4e3'),
    'discard':(DISCARD,'e48b9ea141ef65eccdca03dcdd9812b207b482495e089b27f29b63b9110824e3','ex030-cb87a47cc6f246f5b4728f69c500921d'),
    'chain':(CHAIN,'0b3c9c233f0fc50b9971f0e540c72fdba6f17df5cb719361761fcec394db7a9e','ex030-b92695fb6b05417f88a8e9f3117652a2'),
    'commit':(COMMIT,'924d86573171425d60b8a610605caddbfce41cc1a7ed458e38a01e041e789dc6','ex030-248eda218ed0482d8063c70d2810b47a'),
    'values':(VALUES,'e80fb763b7a09a90901b3e5a424af68516e278d92d815cb749660f5fa5c50306','ex030-b350dbab55164289bcdd3393952bc771'),
    'keys':(KEYS,'cadbb624de334d80e6200dbf1d0bafdcfeb1d224f02ec1a15ab3c816c7635324','ex030-576dc6102c07409188f5e5ea5443cfea'),
    'select':(SELECT,'5988b6d1484c9ae1ff8c562237e903cfb80ae7a9cbb5eb444f62c576748ef674','ex030-5db71b9de43c45aaa48096aa95867b10'),
}


def idle(active):
    active(2)
    return idle_stamp(ct.windll.kernel32.GetTickCount(),input_stamp())


def target(mode):
    if mode=='transition':
        from transition_build import LATE_EXE
        return LATE_EXE,LATE/'keys-read.exe','--external-late'
    if mode=='finish':
        from finish_build import EXE
        return EXE,FINISH/'keys-read.exe','--external-finish'
    if mode=='continuation':
        from continuation_build import EXE
        return EXE,CONTINUATION/'keys-read.exe','--external-continuation'
    if mode=='discard':
        from discard_sample import EXE
        return EXE,DISCARD/'keys-read.exe','--external-discard'
    if mode=='chain':
        from chain_build import EXE
        return EXE,CHAIN/'keys-read.exe','--external-chain'
    if mode=='commit':
        from commit_build import EXE
        return EXE,COMMIT/'keys-read.exe','--external-commit'
    if mode=='select':
        return PROBE,P2/'select-read.exe','--external-selection'
    if mode=='values':
        from p2_values import EXE
        return EXE,VALUES/'keys-read.exe','--external-values'
    from p2_keys import EXE
    return EXE,KEYS/'keys-read.exe','--external-keys'


def qualify(mode):
    source,build,hello = BUILDS[mode]
    data = verify(source,build)
    if mode=='transition':
        from p2_transition import check_cohort
        check_cohort(data['probe'])
    root = ROOT/hello
    audit = load_checks()[0]
    record = audit.read(root/'read.json')
    need(record['build']==build and record['passed'] is True and record['scope']=='read-build-handshake-only'
         and record['remaining']==record['job_terminated']==0 and record['job_active']==1 and record['fresh_profile']
         and record['pipe_owner'] and record['command_chain'] and record['private_acl']
         and digest(root/'trace/response-1.raw')==HELLO_SHA and all(audit.preflight().values()),'缺无窗资格或输入变化')
    if mode=='transition':
        need(record['dispatch_allowed'] is False and record['server_exit']==0 and
             all(record[k+'_wait']==0 for k in ('cli','runtime','provider','sidecar')) and
             {p.name for p in (root/'trace').glob('*.raw')}=={'request-1.raw','response-1.raw','provider-ready.raw'} and
             audit.eq(audit.read(root/'trace/request-1.raw'),dict(tool='handshake',requestId=1)),
             '连续收尾资格槽不止无窗握手或原等待异常')
    ids = record['identities']
    check_events(record['job_events'],record['job_children'],{record['launcher']['pid'],*(v['pid'] for v in ids.values())},record['job_owner'])
    lifecycle(root,ids,1)
    exe,reader,_ = target(mode)
    need(digest(reader)==data['reader'] and digest(exe)==data['probe'],'校准器或独立读数映像不符')
    return data


def plan(mode,name,owner,issued):
    need(re.fullmatch('ex030-[0-9a-f]{32}',name) and owner and type(issued) is int and issued>0,'无效计划参数')
    need(BASE.resolve()==BASE and ROOT.resolve()==ROOT and BASE.is_dir(),'证据根变化')
    from p2_values import STEPS
    exe,reader,arg = target(mode)
    from chain_build import ROUTE
    actions = {'chain':[a for a,_,_ in ROUTE],'commit':['commit'],'select':['select'],'keys':['m','t','tab'],'values':[step[0] for step in STEPS]}
    actions['discard'] = ['discard-original','discard-exit']
    actions['continuation'] = ['before-image','authorize','after-image','discard-original','exit-image','discard-exit']
    actions['finish'] = ['control-image','finish','exit-image','discard-exit']
    actions['transition'] = actions['continuation'][:4]+actions['finish']
    sources = {f.name:digest(f) for f in HERE.glob('*.py')}
    if mode in ('continuation','finish','transition'):
        for dep in ('async_product_client/core.py','async_product_client/review.py',
                    'audit_h2_tree.py','audit_h2_batch.py'):
            sources[dep] = digest(HERE.parent/dep)
    return dict(mode=mode,run=name,owner=owner,issued=issued,session=2,build=BUILDS[mode][1],
                root=str(ROOT/name),slot=str(BASE/name),argv=[str(exe),arg],reader=str(reader),
                actions=actions[mode],board=load_checks()[0].BOARD_SHA,
                sources=sources,**({'layout':'late-control'} if mode=='transition' else {}))


def fresh(permit):
    name = permit['run']
    need(not any(p.exists() for p in (BASE/name,ROOT/name,BASE/(permit['build']+'.once'),
                                      BASE/(name+'.refused.json'))),'已有计划拒绝、消费或旧槽，禁止重发')


def reserve(mode):
    need(not (BASE/(BUILDS[mode][1]+'.once')).exists(),'本构建已消费，禁止再次签发')
    qualify(mode)
    idle(load_checks()[2])
    permit = plan(mode,'ex030-'+uuid4().hex,os.environ['PI_SESSION_ID'],time.perf_counter_ns())
    fresh(permit)
    path = BASE/(permit['run']+'.plan.json')
    save(path,permit)
    print(permit['run'],digest(path))


def load(mode,name,sha,*,review=False):
    need(re.fullmatch('ex030-[0-9a-f]{32}',name),'无效槽名')
    path = BASE/(name+'.plan.json')
    need(digest(path)==sha,'非父级原计划')
    audit = load_checks()[0]
    permit = audit.read(path)
    expected = plan(mode,name,permit['owner'],permit['issued'])
    if review and permit['sources']!=expected['sources']:
        # 各批均已逐文件对照当时 Git（含 Windows 换行）。仅允许按各自原摘要复核，绝不重签。
        approved = {
            # d74ea99：延后首次显示，75 项已逐一核对；只允许该槽只读复核。
            '59577438cd6430bfc95892246ee50694044881877b1c70a0bd0ff915d1f00fbb':
                '09611d3d60f80a75b724f27b3731dd7b36c9332703968b7e33b9362c4416fdb1',
            'ec925b85ddf65d1fc8e3ab11da84fe319a5c7bd8fea1ccb3732a6e88eb49df7c':
                '308718ce743f083e94ce9719942d2cb9d0200bd70f28d5a29eabe4424da25304',
            '76de44ff4f304b5ee502dd365207953b6d11a1d6973c9af9804c762d3e9bed4b':
                '64aeb0489e4d44fcbddeb33c5e3e7bc5e1009d35d16d5d53c6a12a31aff8667a',
            'bbb202ea2ad09906c5fc51b722cca94325184e53d848e8125066ccdcd104c1b3':
                'a44758b18b826420710354cf187872f66a0eda9f6e799b0f02959f2d9930b5af',
            '6cfca0fca17f11594afba5b8c822c888e355cdbff131d01bec5b3747e440c805':
                '0573113c24c1fd31c9d6fbbb29728206fc5413630d5be6d5403a55be9964f5b2',
            '579e6a4a2fb1cc2bc52e242e1495eeb8156985f7e235c2b5e74eb2c0d5686611':
                '4402c8e5e4db44495103f71b6109cebebf295079e30aeaae73434657436c355a',
            'b40d47adc3069bdf7f81cef8fa9a12bcb1ba27d4bc0bc9f99b2f44349721c15e':
                '0cc99165d12b9561fad7f0de34a809018db011adc9e8fdeca4daf6d3c2ba56d0',
            '50b908c23d2af340dab1a10935d1b3f5d1fef74d7d44817a8f0a237bb8936fb2':
                '29a5d9ae45ea0f7ddee45ef11b8a3424f33572165d2f912488712a9f58b4da61',
            '3774473de048ae1821351f3fdf38b59d2ef0097398fe55ed7dd8c1af39abb4db':
                '38f24de39e8e6c7841379d2d50d21da0fd54ef62fa29ca0dd0ddbdc59dc027e8',
        }
        need(approved.get(sha)==audit.digest(audit.typed(permit['sources']).encode()),'非已核验的历史源码集合')
        expected['sources'] = permit['sources']
    need(digest(path)==sha and audit.eq(permit,expected),'计划或源码漂移')
    return permit


if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--project-pve',action='store_true')
    parser.add_argument('--mode',choices=BUILDS,required=True)
    parser.add_argument('--reserve',action='store_true')
    args = parser.parse_args()
    check_machine(args.project_pve)
    if args.reserve:
        reserve(args.mode)
    else:
        print('未签发，仅重核制品：',len(qualify(args.mode)['slot']))
