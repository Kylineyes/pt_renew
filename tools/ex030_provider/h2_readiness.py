"""H2 同批冻结和资格复核。不签发计划、不写批准、不占现场槽、不启动目标。"""
import argparse
from contextlib import ExitStack
import json
import os
from pathlib import Path
import re
import sys

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
import h2_live_gate as gate
from h2_candidate import parse, read, require, sha
from h2_entry_check import compact
from h2_ownership import claim, positive, same
from h2_warm import binding, check_binding, hold_package
from p2_continuation import regular
from pve_probe import lock_file
from read_route import tick

BASE=gate.BASE/'transition/h2-readiness'
MAX_LOG=64*1024*1024
COMMAND='python -X utf8 -I -S -B tools/ex030_provider/h2_readiness.py --project-pve '


def cohort(files):
    # 清单不记录时钟、槽名、用户意见或任何现场许可。文件路径和换行均按本机实际字节。
    return dict(scope='h2-cohort-only',sources=sha(compact(files)),files=files,target=gate.IMAGE,
                candidate=gate.PIN,runtime=gate.RUNTIME_PIN,inputs=gate.INPUT_PIN,binding=binding(),dispatch_allowed=False)


def location(pin):
    require(type(pin) is str and re.fullmatch('[a-f0-9]{64}',pin),'冻结清单摘要无效')
    require(BASE.resolve()==BASE and not BASE.is_symlink() and not BASE.is_junction(),'冻结目录被重定向')
    return BASE/('cohort-'+pin+'.json')


def check_cohort(pin,source,*,stack=None):
    path=regular(location(pin))
    raw=read(path)
    require(sha(raw)==pin,'冻结原件已变化')
    files=gate.source_map()
    expected=cohort(files)
    require(expected['sources']==source and raw==compact(expected),'脚本、清单或制品批次变化')
    if stack is not None:
        lock_file(stack,path,pin)
        for name,digest in files.items():
            lock_file(stack,regular(Path(name)),digest)
        require(gate.sources()==source,'占用途中脚本集合变化')
    return expected


def materials(*,freeze=False):
    from h2_operator import preflight
    data=cohort(gate.source_map())
    pin=sha(compact(data))
    path=location(pin)
    with ExitStack() as stack:
        for name,digest in data['files'].items():
            lock_file(stack,regular(Path(name)),digest)
        result=preflight()
        require(all(same(data[k],result[k]) for k in ('target','candidate','runtime','inputs','sources','binding','dispatch_allowed'))
                and result['qualification']['dispatch_allowed'] is False and
                same(result['qualification'].get('binding'),data['binding']) and gate.sources()==data['sources'],
                '预检与冻结批次不一致')
        if freeze:
            require(gate.APPROVED_PLAN_SHA is gate.APPROVED_GRANT_SHA is None,'现场核准后不能重新冻结')
            BASE.mkdir(exist_ok=True)
            if not path.exists():
                claim(path,data)
        check_cohort(pin,data['sources'])
    return dict(scope=data['scope'],cohort=pin,sources=data['sources'],files=len(data['files']),
                binding=data['binding'],qualification=result['qualification'],dispatch_allowed=False)


def journal_prefix(session,journal,length=None):
    require(regular(journal).is_relative_to(gate.JOURNALS) and journal.name.endswith('_'+session+'.jsonl') and
            (length is None or (positive(length) and length<=MAX_LOG)),'操作者原日志或前缀长度不符')
    with journal.open('rb') as f:
        raw=f.read(MAX_LOG+1 if length is None else length)
    require(length is None or length==len(raw),'操作者日志前缀被截断')
    gate.operator(raw,session)
    return dict(length=len(raw),sha256=sha(raw))


def qualify():
    session,journal=gate.operator_session()
    info=materials()
    prefix=journal_prefix(session,journal)
    return dict(scope='h2-operator-only',operator=session,journal=str(journal),
                readiness=dict(cohort=info['cohort'],prefix=prefix),dispatch_allowed=False)


def tool_result(rows,cmd):
    calls=[]
    ids=[]
    for i,row in enumerate(rows):
        message=row.get('message',{})
        if row.get('type')=='message' and message.get('role')=='assistant':
            for part in message['content']:
                if part.get('type')=='toolCall':
                    ids.append(part['id'])
                    if part.get('name')=='bash' and part['arguments'].get('command')==cmd:
                        calls.append((i,part['id']))
    require(len(calls)==1,'需要原会话唯一的独立核对调用')
    index,call=calls[0]
    results=[(i,r) for i,r in enumerate(rows) if r.get('message',{}).get('role')=='toolResult'
             and r['message'].get('toolCallId')==call]
    require(call and ids.count(call)==1 and len(results)==1,'缺独立核对的唯一工具回执')
    pos,row=results[0]
    msg=row['message']
    parts=msg['content']
    require(index<pos and row.get('type')=='message' and row.get('id') and row.get('parentId')==rows[index]['id'] and
            msg.get('toolName')=='bash' and msg.get('isError') is False and len(parts)==1 and
            parts[0]['type']=='text','核对工具失败、错序或载荷不唯一')
    return rows[index],row,parse(parts[0]['text'])


def qualification_receipt(grant):
    # qualify 运行时最后一行就是本次命令。返回后紧邻的成功工具行才证明它完成了。
    from async_product_client.review import wall_ns
    prefix=grant['readiness']['prefix']
    with regular(Path(grant['journal'])).open('rb') as f:
        raw=f.read(prefix['length'])
        line=f.readline(65537)
    require(sha(raw)==prefix['sha256'] and len(line)<=65536 and line.endswith(b'\n'),'资格命令前缀变化或缺完整回执')
    call,row,result=tool_result([parse(raw.splitlines()[-1]),parse(line)],COMMAND+'qualify')
    expected=dict(scope='h2-operator-only',operator=grant['operator'],journal=grant['journal'],
                  readiness=grant['readiness'],dispatch_allowed=False)
    require(same(result,expected) and wall_ns(call['timestamp'])<=wall_ns(row['timestamp'])<=
            grant['confirmation']['start_wall_ns'],'操作者资格来自其他批次或晚于原起点')


def check_readiness(grant,source,*,stack=None):
    ref=grant.get('readiness')
    require(type(ref) is dict and set(ref)=={'cohort','prefix'} and type(ref['prefix']) is dict and
            set(ref['prefix'])=={'length','sha256'},'缺独立核准的同批清单或操作者前缀')
    prefix=journal_prefix(grant['operator'],Path(grant['journal']),ref['prefix']['length'])
    require(same(ref['prefix'],prefix),'操作者原日志前缀与独立核准不符')
    qualification_receipt(grant)
    check_cohort(ref['cohort'],source,stack=stack)


def hold_sources(stack,request,grant):
    # 由等待者在移交就绪前占用，保持到外层原等待结束。日志仍须允许原 Pi 追加。
    require(gate.pins()==(request['plan'],request['grant']),'批准摘要与本次请求不符')
    _,_,plan,approval=gate.locations(request['name'])
    lock_file(stack,regular(plan),request['plan'])
    lock_file(stack,regular(approval),request['grant'])
    require(read(approval)==compact(grant),'独立批准交接变化')
    authority=regular(HERE/'h2_authority.py')
    lock_file(stack,authority,sha(read(authority)))
    check_readiness(grant,parse(read(plan))['sources'],stack=stack)
    check_binding(request.get('binding'))
    held=hold_package(stack)
    check_binding(held.get('binding'))
    gate.confirmation(grant,preparing=True)


def report(request,grant,checked):
    return dict(scope='h2-issuer-check-only',cohort=grant['readiness']['cohort'],run=request['name'],
                plan=request['plan'],grant=request['grant'],issuer=grant['issuer'],operator=grant['operator'],
                checked=checked,dispatch_allowed=False)


def audit_inspection(request,grant,now):
    """独立签发方须确实完成核对。只读其确认行后的原工具记录，不接受转述或本地回执文件。"""
    from async_product_client.review import wall_ns
    ref=grant['confirmation']
    path=regular(Path(ref['journal']))
    require(path.is_relative_to(gate.JOURNALS) and path.name.endswith('_'+grant['issuer']+'.jsonl') and
            positive(ref['offset']) and positive(ref['length']),'独立核对来源不符')
    with path.open('rb') as f:
        f.seek(ref['offset']+ref['length'])
        raw=f.read(4*1024*1024)
    # 回放时允许原会话继续追加，只查确认后首 4 MiB 内的完整行。
    rows=[parse(line) for line in raw.split(b'\n')[:-1] if line]
    call,row,result=tool_result(rows,COMMAND+'inspect --run '+request['name'])
    checked=result['checked']
    require(positive(checked) and request['start']<=checked<=now<grant['prepare_until'] and
            same(result,report(request,grant,checked)),'核对回执非本次双摘要或晚于原启动')
    wall=ref['start_wall_ns']+(checked-request['start'])*100
    begin,end=wall_ns(call['timestamp']),wall_ns(row['timestamp'])
    require(ref['start_wall_ns']-1_000_000_000<=begin<=end and begin-1_000_000_000<=wall<=end+1_000_000_000 and
            end<=wall+(now-checked)*100+1_000_000_000,'独立核对的墙钟与原创建时钟不符')


def inspect(name):
    """仅签发会话可交叉核对已钉住的两份原件。即使通过也不代替原操作者入场检查。"""
    gate.pins()
    from h2_operator_chain import folder
    slot,root,plan,approval=gate.locations(name)
    unused=(slot,root,folder(name),gate.ONCE)
    require(not any(p.exists() for p in unused),'正式机会已消费或目录不新')
    info=materials()
    raw=read(regular(plan))
    approved=read(regular(approval))
    g=parse(approved)
    request,grant=gate.validate_documents(name,raw,approved,g['operator'],Path(g['journal']),info['sources'],tick())
    require(os.environ.get('PI_SESSION_ID')==grant['issuer'] and
            gate.journal_path()==Path(grant['confirmation']['journal']),'不是原独立签发会话')
    with ExitStack() as stack:
        hold_sources(stack,request,grant)
        require(not any(p.exists() for p in unused),'复核期间现场已被占用')
    checked=tick()
    require(request['start']<=checked<grant['prepare_until'],'复核完成已过准备期')
    return report(request,grant,checked)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__,allow_abbrev=False)
    parser.add_argument('--project-pve',required=True,action='store_true')
    parser.add_argument('action',choices=('freeze','verify','qualify','inspect'))
    parser.add_argument('--run')
    args=parser.parse_args()
    require((args.run is not None)==(args.action=='inspect'),'仅独立复核需要已核准的槽名')
    if args.action=='inspect':
        result=inspect(args.run)
    elif args.action=='qualify':
        result=qualify()
    else:
        result=materials(freeze=args.action=='freeze')
    print(json.dumps(result,ensure_ascii=False,indent=2))
