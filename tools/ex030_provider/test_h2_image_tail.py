"""H2 第 16 帧离线耗时探针。只量汇合后的本地处理；不预读现场、不生成意见、许可或动作。"""
from contextlib import ExitStack, redirect_stdout
from copy import deepcopy
from dataclasses import replace
from io import StringIO
from pathlib import Path
from statistics import median
import sys
from tempfile import TemporaryDirectory
from types import SimpleNamespace
from unittest.mock import patch

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
from h2_candidate import parse, read, require, sha
from h2_coordinator import Coordinator
from h2_dual import HZ, READS, check_pulse
from h2_entry_check import compact
from h2_late_build import save
from h2_ownership import claim, same, validate_clock
from h2_port import Stage
from h2_replay import Replay, STREAMS, order
from h2_reviews import EXPECTED, PERMIT
from h2_sample import check_windows, pair
from read_route import tick
from test_h2_image_clock import history
from test_h2_replay_model import Fixture, BASE

ROOT=BASE/'transition/h2-image-budget'
LABEL='before-image'


class StopBeforeOpinion(Exception):
    """本地提示已输出，必须在首次等待前中止。"""


class Probe:
    def __init__(self):
        m=self.model=Fixture()
        replay=self.replay=Replay(m.ctx,m.record,m.events,m.pulses,m.token)
        with patch('h2_replay.blob',new=lambda p:m.data[p]):
            replay.hello()
            for n in READS[:7]:
                replay.step(n)
        require(replay.ledger.next==16 and replay.seq==44,'没有连续到达首图')
        self.row=parse(m.data[m.slot/(LABEL+'.json')])
        self.files={key:m.data[m.slot/(LABEL+'.'+key)] for k in ('cli','reader') for key in [k+'.'+s for s in STREAMS]}

    def setup(self,slot):
        m,r=self.model,self.replay
        root=slot/'runtime'
        trace=root/'trace'
        trace.mkdir(parents=True)
        save(trace/'provider.stderr',b'')
        for key in ('request-16.raw','response-16.raw','rpc-16.json','received-16.json','sent-16.json',LABEL+'.sent'):
            save(trace/key,m.data[m.trace/key])
        save(slot/'A.PCB',read(m.slot/'A.PCB'))
        save(slot/EXPECTED,m.token)
        events=b''.join(compact(e)+b'\n' for e in m.events[:21])
        save(slot/'events.jsonl',events.replace(m.slot.as_posix().encode(),slot.as_posix().encode()))
        save(slot/'pulse.jsonl',b''.join(compact(e)+b'\n' for e in m.pulses[:46]))
        ctx=replace(m.ctx,root=root,slot=slot,plan_hash='0'*64,session='offline-only')
        ids=m.record['identities']
        owner=SimpleNamespace(audit=ctx.audit,slot=slot,root=root,stamp=r.stamp,server=SimpleNamespace(stderr=None),
                              native=None,runtime=ids['runtime'],children_pid=lambda role:ids[role]['pid'])
        flow=Coordinator(ctx,owner)
        flow.issued,flow.xy=r.issued,r.xy
        flow.ledger=deepcopy(r.ledger,{id(ctx.audit):ctx.audit})
        flow.reviews.verify(16,self.row['marks']['start'])
        step=Stage(flow,16)
        step.files=self.files.copy()
        cli=parse(step.files['cli.raw'])
        shot=cli['result']['screenshot']
        original=Path(shot['path'])
        copy=root/'tmp/orca-computer-use'/original.name
        copy.parent.mkdir(parents=True)
        save(copy,read(original))
        shot['path']=str(copy)
        step.files['cli.raw']=compact(cli)
        step.data['processes']=deepcopy(self.row['processes'])
        step.data['processes']['cli']['argv'][0]=step.data['processes']['cli']['image']=str(root/'bin/orca.exe')
        step.cli,step.reader='cli','reader'
        return step

    def once(self,slot,*,fault=None):
        step=self.setup(slot)
        flow,c=step.flow,step.ctx
        row=self.row
        marks=row['marks']
        end=marks['start']+HZ//2
        prompt=StringIO()
        qpc={}
        snapshots=iter(('before','after','final'))
        current=None
        def clock():
            if 'joined' not in qpc:
                return marks['guard']
            return marks['joined']+tick()-qpc['joined']
        def mark(k):
            if k=='joined':
                qpc[k]=tick()
            value=clock() if k=='checked' else marks[k]
            step.marks[k]=value
            return value
        def observe(audit,n,native,target,thread,stamp,qt,handles):
            state=dict(row[current],observed=clock())
            require(qt==state['qt'] and state['stamp']==stamp and native is None,'离线守卫与模型不一致')
            check_pulse(n,qt,target,thread,state['hwnd'],state['observed'])
            check_windows(audit,n,state,target,thread)
            return state
        def snapshot():
            nonlocal current
            current=next(snapshots)
            if current=='final':
                # 为同一静止模态保留上次的完整样本，不插入虚构新输入。
                current='after'
            state=flow.state_for(16)
            if 'joined' in qpc:
                label='last_guard' if 'checked' in step.marks else 'after_guard'
                qpc[label]=tick()
            return state
        def receive(proc,key):
            require(proc==key,'模拟通道错误')
            for suffix in ('ready','first','stdout_eof','stderr_eof','waited','complete'):
                mark(key+'_'+suffix)
        def publish(proc,args):
            require(args==self.files[proc+'.args'],'读数命令与模型不一致')
            if proc=='reader':
                with (slot/'pulse.jsonl').open('ab') as f:
                    f.write(compact(row['after']['qt'])+b'\n')
        def checked(**kwargs):
            qpc['wire']=tick()
            result=pair(**kwargs)
            qpc['pair']=tick()
            return result
        def interrupt():
            raise StopBeforeOpinion
        def review_clock():
            if fault=='marker' and (slot/(LABEL+'.request.ready')).exists():
                return end
            if fault=='request' and (slot/(LABEL+'.request.json')).exists():
                return end
            return clock()
        def write(p,data):
            if fault=='write' and p.name==LABEL+'.request.ready':
                raise OSError('仅模型：就绪标记写入失败')
            save(p,data)
        flow.now=clock
        step.mark,step.snapshot,step.receive,step.alive=mark,snapshot,receive,interrupt
        if fault=='response':
            path=step.trace/'response-16.raw'
            bad=parse(read(path))
            bad['snapshot']['screenshotBase64']='AA=='
            path.write_bytes(compact(bad))
        # 不进入 Stage.__enter__，不能创建 CLI；只在临时目录写模型，提示不向操作者发送。
        with ExitStack() as stack:
            for key,value in [('h2_coordinator.observe',observe),('h2_port.tick',clock),('h2_port.publish',publish),
                              ('h2_port.pending',lambda _:b''),('h2_port.pair',checked),('h2_reviews.tick',review_clock),
                              ('h2_reviews.save',write),('h2_operator_chain.folder',lambda _:slot)]:
                stack.enter_context(patch(key,new=value))
            stack.enter_context(patch('subprocess.Popen',side_effect=AssertionError))
            stack.enter_context(redirect_stdout(prompt))
            try:
                result=step.sample()
                require(flow.ledger.next==17 and set(result)=={'png'},'图像帧混入动作')
                step.recheck()
                qpc['verified']=tick()
                step.image(result['png'])
                raise AssertionError('不得生成模型意见')
            except StopBeforeOpinion:
                require(fault is None and prompt.getvalue().splitlines()==[
                        '请直接 read 原图并据实判断： '+(slot/(LABEL+'.png')).as_posix()],'提示早发、重复或不完整')
            except (ValueError,OSError):
                require(not prompt.getvalue(),'拒绝后仍提示实读')
                raise
            finally:
                step.close()
                require(not flow.reviews.history and flow.reviews.pending is None and not (slot/PERMIT).exists()
                        and not list(slot.glob('*.ack*')),'不应产生意见或续行')
        offsets={k:v-qpc['joined'] for k,v in qpc.items()}
        marks=step.marks
        offsets.update({k:marks[k]-marks['joined'] for k in ('checked','request','image_published','image_ready')})
        keys=('joined','after_guard','wire','pair','checked','last_guard','verified','request','image_published','image_ready')
        order(*(offsets[k]+1 for k in keys))
        require(same(parse(read(slot/(LABEL+'.json'))),step.data) and read(slot/(LABEL+'.png'))==result['png'] and
                read(slot/(LABEL+'.request.ready'))==str(marks['image_published']).encode(),'发布文件与记录不一致')
        return {k:offsets[k]-offsets[prev] for prev,k in zip(keys,keys[1:])}


def summarize(rows,headroom):
    def stats(values):
        ordered=sorted(values)
        return dict(min=ordered[0],median=median(values),p95=ordered[(len(values)*95-1)//100],max=ordered[-1])
    totals=[sum(row.values()) for row in rows]
    return dict(total=stats(totals),components={k:stats([r[k] for r in rows]) for k in rows[0]},
                at_or_over=sum(t>=headroom for t in totals),reference_ticks=headroom)


def measure():
    validate_clock()
    from h2_live_gate import sources
    from h2_readiness import check_cohort
    source=sources()
    check_cohort('b063877db3b42ce46cc5508ac6c5038a182e0c83ba9444669a78397047020bd7',source)
    records=history()
    prior=next(r for r in records if r['batch']=='late' and r['frame']==2)
    probe=Probe()
    rows=[]
    for _ in range(40):
        with TemporaryDirectory(dir=ROOT,prefix='model-') as tmp:
            rows.append(probe.once(Path(tmp)))
    require(source==sources() and same(records,history()),'计时前后来源或历史依据改变')
    return dict(scope='offline-tail-only',dispatch_allowed=False,source=source,history=records,
                script=sha(read(Path(__file__)).replace(b'\r\n',b'\n')),samples=rows,
                ticks_per_second=HZ,summary=summarize(rows,HZ//2-prior['joined']))


if __name__=='__main__':
    path=ROOT/'measurement.json'
    require(not path.exists(),'不重复采集或覆盖原计时')
    result=measure()
    claim(path,result)
    print('仅离线模型，每毫秒 10000 刻度：',result['summary'],sha(read(path)))
