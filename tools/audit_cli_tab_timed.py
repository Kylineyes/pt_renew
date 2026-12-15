"""页签计时版：查询后、续行前检查读端时钟，下一请求前检查 Qt 末段；退出后再从原件复算。"""
import math

import audit_cli_tab_run as common
from audit_cli_tab_visible import LIMIT, STAGES
from h2_candidate import parse, read, require
from h2_ownership import positive, tick

chronology = common.chronology

READER = ('line','parsed','identity','native','root','begin','focus','cache','walk','focusEnd','nativeEnd')
QT = ('published','lastStart','lastWake','seen','readAt','before','after')


def ordered(*points):
    require(all(positive(t) for t in points) and all(a<=b for a,b in zip(points,points[1:])),
            '分段时间戳无效或倒序')


def reader_times(frame, sent, received):
    steps = frame.get('steps')
    require(type(steps) is list and len(steps)==len(READER), '缺读端时间戳')
    ordered(sent,*steps,frame['finish'],received)
    stamps = dict(zip(READER,steps,strict=True))
    require(positive(frame['begin']) and stamps['begin']==frame['begin'], '首焦点计时起点不一致')
    built,walked = frame['built'],frame['walked']
    require(all(type(v) in (int,float) and math.isfinite(v) for v in (built,walked))
            and 0<=built<=walked<500 and built<=(stamps['cache']-stamps['focus']+1)/10000
            and walked<=(stamps['walk']-stamps['focus']+1)/10000, '缓存或遍历耗时与 QPC 矛盾')
    return stamps


def qt_times(end, start, guard, received):
    timing = end.get('timing')
    require(type(timing) is dict and set(timing)=={*QT,'control','count','longest'}
            and timing['control'] is False and positive(timing['count']) and positive(timing['longest'])
            and 'rejected' not in end and 'expired' not in end, '非高精度成功回执')
    ordered(start,*(timing[k] for k in QT),int(end['qpc']),received)
    ordered(start,guard,timing['seen'])
    last = timing['lastWake']-timing['lastStart']
    require(last<=timing['longest']<=timing['lastWake']-timing['published']
            and (timing['count']!=1 or last==timing['longest']) and received-start<LIMIT,
            'Qt 等待统计矛盾或超时')
    return timing


class ReaderPort:
    def __init__(self, child):
        self.log,self.finish,self.send = child.log,child.finish,child.send
        self.child = child

    def receive(self,deadline):
        line = self.child.receive(deadline)
        clock = self.log['clock']
        clock['response'] = tick()
        reader_times(parse(line),clock['sent'],clock['response'])
        return line


class TargetPort:
    def __init__(self, child, readers):
        self.log,self.finish = child.log,child.finish
        self.child,self.readers = child,readers
        self.start = None
        self.seq = 0

    def send(self, line):
        # 原守卫包含在 send 中；写端返回和读端取走数据之间不假定先后关系。
        self.clock = self.current['clock']
        self.child.send(line)
        self.clock['flushed'] = tick()
        ordered(self.start,self.clock['sent'],self.clock['response'],self.clock['joined'],self.clock['approved'],
                self.log['guards'][-1]['at'],self.clock['flushed'])
        require(self.clock['flushed']-self.start<LIMIT,'续行写入超时')

    def receive(self,deadline):
        line = self.child.receive(deadline)
        now = tick()
        qt = parse(line)
        if self.start is None:
            self.start = int(qt['qpc'])
            self.seq += 1
            # 原交接器在随后发送请求时才创建 clock。
            self.current = self.readers[STAGES[self.seq-1]].log
        else:
            ordered(self.clock['flushed'],now)
            self.clock['returned'] = now
            qt_times(qt,self.start,self.log['guards'][-1]['at'],now)
            self.start = None
        return line


def collect_samples(target,readers,folder,record,cohort):
    wrapped = {stage:ReaderPort(child) for stage,child in readers.items()}
    common.collect_samples(TargetPort(target,wrapped),wrapped,folder,record,cohort)


def breakdown(start,frame,end,clock,guard):
    """各段不重叠；时间差保留原始 10 MHz 计数，写入完成另核，不把它当成接收起点。"""
    ordered(start,clock['sent'],clock['response'],clock['joined'],clock['approved'],guard,
            clock['flushed'],clock['returned'],clock['verified'])
    require(clock['verified']-start<LIMIT,'父级复核达到截止')
    steps = reader_times(frame,clock['sent'],clock['response'])
    qt = qt_times(end,start,guard,clock['returned'])
    points = dict(sent=clock['sent'],**steps,finish=frame['finish'],response=clock['response'],
                  joined=clock['joined'],approved=clock['approved'],guard=guard,seen=qt['seen'],
                  readAt=qt['readAt'],before=qt['before'],after=qt['after'],end=int(end['qpc']),
                  returned=clock['returned'],verified=clock['verified'])
    segments = {}
    for key,value in points.items():
        segments[key] = value-start
        start = value
    return segments


def samples(folder,record,cohort):
    times = common.samples(folder,record,cohort)
    segments = {}
    logs = record['children']
    guards = logs['target']['guards']
    require(len(guards)==2*len(STAGES),'守卫数量不符')
    rows = read(folder/'target.out').splitlines()[1:]
    for i,stage in enumerate(STAGES):
        qt,end = map(parse,rows[i*2:i*2+2])
        frame = parse(read(folder/(stage+'.out')).splitlines()[1])
        clock = logs[stage]['clock']
        require(100*clock['response']<=logs[stage]['ended'],'读取器等待先于响应')
        segments[stage] = breakdown(int(qt['qpc']),frame,end,clock,guards[i*2+1]['at'])
    return dict(total=times,segments_qpc=segments)
