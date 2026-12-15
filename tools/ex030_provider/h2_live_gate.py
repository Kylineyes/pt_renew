"""H2 现场前置门。正式批准与计划是两份独立钉住的原件，没有生成批准或计划的功能。"""
import os
from pathlib import Path
import re
import subprocess as sp
import time

from continuation_review import journal_path
from h2_authority import APPROVED_GRANT_SHA, APPROVED_PLAN_SHA
from h2_candidate import WAVE, parse, read, require, sha
from h2_dual import HZ
from h2_entry_check import PIN, compact
from h2_late_offline import PIN as INPUT_PIN
from h2_ownership import positive, same
from h2_runtime import BASE, IMAGE, ROOT
from h2_warm import RUNTIME_PIN, TEMPLATE, binding
from p2_continuation import regular
from pve_witness import SHELL
from read_route import tick

ONCE=BASE/'h2-external.once'
JOURNALS=Path.home()/'.pi/agent/sessions'
HERE=Path(__file__).resolve().parent


def pins():
    require(all(type(pin) is str and re.fullmatch('[a-f0-9]{64}',pin) for pin in
                (APPROVED_PLAN_SHA,APPROVED_GRANT_SHA)) and APPROVED_PLAN_SHA!=APPROVED_GRANT_SHA,
            '未分别核准正式计划与独立现场批准')
    return APPROVED_PLAN_SHA,APPROVED_GRANT_SHA


def source_map():
    # 批准文件只存两项独立摘要，不参与自身的递归摘要计算。
    paths=[p for p in HERE.glob('*.py') if not p.name.startswith('test_') and p.name!='h2_authority.py']
    paths.append(HERE/TEMPLATE)
    paths.extend((HERE.parent/'async_product_client').glob('*.py'))
    paths.extend(HERE.parent.glob('audit_h2_*.py'))
    paths.extend(WAVE/p for p in ('h2_native.py','h2_session.py','ex030-orca/timing/audit_p1.py',
                                 'ex030-cache/fixture.py','ex030-external/baseline.py'))
    return {str(p):sha(read(regular(p))) for p in paths}


def sources():
    return sha(compact(source_map()))


def locations(name):
    require(re.fullmatch('ex030-[a-f0-9]{32}',name),'非正式 H2 槽名')
    slot,root=BASE/name,ROOT/name
    require(all(p.resolve()==p and not p.is_symlink() and not p.is_junction() for p in (slot,root)),
            '正式槽路径重定向')
    return slot,root,BASE/(name+'.plan.json'),BASE/(name+'.approval.json')


def operator(raw,session):
    require(0<len(raw)<=64*1024*1024 and raw.endswith(b'\n'),'操作者日志不完整或超长')
    rows=[parse(line) for line in raw.decode('utf-8-sig').encode().splitlines() if line]
    require(rows and rows[0]['type']=='session' and rows[0]['id']==session and
            sum(r['type']=='session' for r in rows)==1,'不是本次独立操作者原日志')
    model=level=None
    assistants=0
    ids=set()
    for row in rows:
        require(row.get('id') and row['id'] not in ids,'操作者日志缺原记录标识或重复')
        ids.add(row['id'])
        if row['type']=='model_change':
            model=row['provider'],row['modelId']
            require(model==('cyxbmw','gpt-6.2-sol'),'操作者曾切换模型')
        elif row['type']=='thinking_level_change':
            level=row['thinkingLevel']
            require(level=='high','操作者曾切换推理强度')
        msg=row.get('message',{})
        if msg.get('role')=='assistant':
            require(model and level and (msg.get('provider'),msg.get('model'))==model and
                    msg.get('thinkingLevel')==level,'操作者实际回复与模型或推理记录不符')
            assistants+=1
    require(model and level and assistants,'缺少操作者实际模型或推理记录')


def validate(name,plan,approval,session,journal,source,now):
    from h2_readiness import audit_inspection
    request,grant=validate_documents(name,plan,approval,session,journal,source,now)
    audit_inspection(request,grant,now)
    return request,grant


def validate_documents(name,plan,approval,session,journal,source,now):
    digest,grant=pins()
    require(sha(plan)==digest and sha(approval)==grant,'计划或独立批准不符')
    p,g=parse(plan),parse(approval)
    start=g['start']
    require(type(g.get('confirmation')) is dict and g['confirmation'] and positive(start) and
            positive(g['confirmed']) and positive(g['prepare_until']) and
            start-300*HZ<g['confirmed']<=start<=now<g['prepare_until']==start+300*HZ and
            type(g['stamp']) is int and 0<=g['stamp']<=0xffffffff and
            all(re.fullmatch('[a-f0-9]{8}-(?:[a-f0-9]{4}-){3}[a-f0-9]{12}',s) for s in (g['issuer'],session)) and
            g['issuer']!=session,'自批、输入标记不符或超过准备截止')
    expected=dict(name=name,scope='h2-external-once',scenario='H2',start=str(start),target=IMAGE,candidate=PIN,
                  runtime=RUNTIME_PIN,operator=session,journal=str(journal),inputs=INPUT_PIN,sources=source,
                  dispatch_allowed=True)
    independent=dict(plan=digest,run=name,operator=session,journal=str(journal),model='cyxbmw/gpt-6.2-sol',
                     thinking='high',windows_session=2,idle_confirmed=True,issuer=g['issuer'],confirmed=g['confirmed'],
                     start=start,stamp=g['stamp'],prepare_until=start+300*HZ,confirmation=g.get('confirmation'),
                     readiness=g.get('readiness'))
    require(same(p,expected) and same(g,independent) and plan==compact(p) and approval==compact(g),
            '不属于本次 H2 或批准、来源及计划字段不完整')
    from h2_readiness import check_readiness
    check_readiness(g,source)
    return dict(name=name,start=start,plan=digest,grant=grant,image=IMAGE,binding=binding()),g


def operator_session():
    require(tuple(os.environ.get(k) for k in ('PI_PROVIDER','PI_MODEL','PI_REASONING_LEVEL'))==
            ('cyxbmw','gpt-6.2-sol','high'),'不是指定现场操作者')
    journal=regular(journal_path())
    session=os.environ['PI_SESSION_ID']
    require(journal.is_relative_to(JOURNALS) and journal.name.endswith('_'+session+'.jsonl') and
            journal.stat().st_size<=64*1024*1024,'操作者日志位置不符或过大')
    with journal.open('rb') as stream:
        operator(stream.read(64*1024*1024+1),session)
    return session,journal


def confirmation(grant,*,preparing):
    """只读签发会话的指定用户原行。回放核原时钟，不以今天的时间重发许可。"""
    from async_product_client.review import wall_ns
    ref=grant['confirmation']
    path=regular(Path(ref['journal']))
    offset,length=ref['offset'],ref['length']
    require(path.is_relative_to(JOURNALS) and path.name.endswith(grant['issuer']+'.jsonl') and
            path!=Path(grant['journal']) and positive(offset) and positive(length) and length<=16384 and
            positive(ref['start_wall_ns']) and set(ref)=={'journal','offset','length','sha256','id','start_wall_ns'},
            '空闲确认没有独立原件')
    with path.open('rb') as f:
        header=parse(f.readline(65536))
        f.seek(offset-1)
        require(header['type']=='session' and header['id']==grant['issuer'] and f.read(1)==b'\n','确认来源不属于签发会话')
        line=f.readline(length+1)
        require(len(line)==length and line.endswith(b'\n') and sha(line)==ref['sha256'],'确认原行已改变')
        if preparing:
            tail=f.read(4*1024*1024+1)
            require(len(tail)<=4*1024*1024 and (not tail or tail.endswith(b'\n')) and
                    not any(parse(row).get('message',{}).get('role')=='user' for row in tail.splitlines() if row),
                    '空闲确认后有新用户指令或签发记录不完整')
    row=parse(line)
    message=row['message']
    parts=message['content']
    require(row['type']=='message' and row['id']==ref['id'] and message['role']=='user' and
            len(parts)==1 and parts[0]['type']=='text' and parts[0]['text'].strip().rstrip('。') in
            ('保持空闲','桌面空闲','确认桌面空闲','确认桌面空闲，允许本次 H2'),
            '不是本批明确的桌面空闲确认')
    wall=wall_ns(row['timestamp'])
    start_wall=ref['start_wall_ns']
    require(positive(message['timestamp']) and abs(message['timestamp']*1_000_000-wall)<=1_000_000_000 and
            0<=start_wall-wall<300_000_000_000 and
            abs(start_wall-wall-(grant['start']-grant['confirmed'])*100)<=1_000_000_000,'确认时间早于本批准窗口或时钟不符')
    if preparing:
        now=tick()
        require(grant['start']<=now<grant['prepare_until'] and
                abs(time.time_ns()-start_wall-(now-grant['start'])*100)<=1_000_000_000,'准备期已过或原时钟变化')


def read_authority(name):
    pins()
    _,_,plan,approval=locations(name)
    session,journal=operator_session()
    request,grant=validate(name,read(regular(plan)),read(regular(approval)),session,journal,sources(),tick())
    confirmation(grant,preparing=True)
    return request,grant


def no_conflict():
    # 仅在正式准备期检查项目目标和校准器同名冲突；不记其他进程，不接管旧窗口。
    script="""$ErrorActionPreference='Stop'
    $names=@('ex030-host','entry-check','keys-read','discard','pulse','pt-renew')
    if (Get-Process | Where-Object { $_.ProcessName -in $names }) { exit 3 }
    exit 0"""
    r=sp.run([SHELL,'-NoProfile','-NonInteractive','-Command',script],stdin=sp.DEVNULL,capture_output=True,
             timeout=10,creationflags=sp.CREATE_NO_WINDOW)
    require(r.returncode==0 and not r.stdout and not r.stderr,'存在冲突进程或查询失败')
