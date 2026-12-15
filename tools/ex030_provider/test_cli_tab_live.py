"""首批 letter-b 失败原件的只读回放。只证明在 loading 拒绝，不能代替正式成功审核。"""
from copy import deepcopy
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import cli_tab_holder as holder
import audit_cli_tab_visible as port
from guest_runtime import inventory
from h2_candidate import parse, read, require, sha
from h2_ownership import compact, load, same
from pve_witness import event_counts

SLOT = holder.location('run-8d65731c6ed34a4181172561ff4aba3e')
FOLDER = SLOT/('desktop-'+SLOT.name[4:])
PIN = '572335f5a58824a34828474f6062256e4196c571e8e6811926434a1e10251f97'
FILES = '367ab408f865bebd7cbca8ecfe6fca8f9c872c126ceddd790f1011f2bdb29d3d'
CASE = 'letter-b'


def original():
    return load(FOLDER/'joint.json'),read(FOLDER/'target.out').splitlines(),read(FOLDER/'loading.out').splitlines()


def rejection(record, target_lines, reader_lines):
    logs = record['children']
    target,reader = logs['target'],logs['loading']
    require(record['query'] is True and record['error']=="ValueError('读取期限耗尽')"
            and len(target_lines)==3 and len(reader_lines)==2 and 'stable' not in record, '非首帧超时')
    digest = holder.audit.check_ticket(FOLDER,record)
    require(target_lines[0]==b'consumed:'+digest.encode(), '非原消费回执')
    raw,final = target_lines[1:]
    qt,end = parse(raw),parse(final)
    response = reader_lines[1]
    frame = parse(response)
    require(qt['phase']=='loading' and qt['mode']==CASE and reader['request']==sha(port.packet(qt,raw,target,1))
            and reader['approval']==sha(port.decision(raw,response,reader)), '原请求或确认摘要不符')
    require(same(port.compare(qt,frame),dict(net='未知',overlap=[])) and len(frame['rows'])==107,
            '不能由隐藏网表页断言无网表')
    require(type(end['ms']) is int and end['ms']>=500 and same(end,dict(ms=end['ms'],rejected='loading',after=qt['tree']))
            and target['extra']==1 and target['eof'] is False and target['wait']==10, '拒绝行、迟到输出或退出码不符')
    first,last = target['guards']
    request = load(SLOT/'letter-b-request.json')
    for guard in (first,last):
        require(same(guard,dict(at=guard['at'],seq=1,stamp=request['input'],hwnd=frame['hwnd'],thread=frame['thread'])),
                '首帧守卫变更')
    clock = reader['clock']
    start = int(qt['qpc'])
    points = [start,first['at'],clock['sent'],frame['begin'],frame['finish'],clock['joined'],clock['approved'],last['at']]
    require(set(clock)=={'sent','joined','approved'} and all(type(n) is int for n in points) and sorted(points)==points
            and target['confirmed']<=start and last['at']<start+port.LIMIT and 100*(start+port.LIMIT)<=target['ended']
            and 100*frame['finish']<=reader['ended']<=100*clock['joined'], '不符原时序或事后补齐结束确认')
    for name in port.STAGES[1:]:
        require(not {'clock','request','approval'}.intersection(logs[name]), '失败后继续交接')
    return [(point-start)/10000 for point in points]


class FirstWindowsFrame(unittest.TestCase):
    def test_materials_and_permit(self):
        self.assertEqual(sha(compact(inventory(SLOT))),FILES)
        req = load(SLOT/'letter-b-request.json')
        record,_,_ = original()
        holder.validate_request(req,SLOT,CASE,holder.materials())
        self.assertEqual(read(SLOT/'consumed.json'),compact(req))
        self.assertEqual(req['permit'],PIN)
        permit = holder.validate_permit(read(SLOT/'permit.json'),PIN,SLOT.name,CASE,req['materials'],
                                        record['show_ns'],req['operator'])
        self.assertEqual(permit['operator'],'01a27b5d-b243-7673-ae9d-8f7bda4d7e55')
        self.assertEqual(permit['coordinator'],'01a27b48-773c-7673-ae9d-8f79067e6016')

    def test_outer_failure_is_not_success(self):
        req = load(SLOT/'letter-b-request.json')
        created = load(SLOT/'letter-b-created.json')
        end = load(SLOT/'letter-b-exit.json')
        record,_,_ = original()
        child = created['child']
        self.assertEqual(created['argv'],holder.argv(SLOT.name,CASE))
        self.assertEqual((record['job_owner'],record['owner_birth']),(child['pid'],child['birth']))
        self.assertEqual(created['request'],sha(compact(req)))
        self.assertEqual(record['request'],created['request'])
        self.assertTrue(same(end,dict(handle=child['handle'],object=created['object'],pid=child['pid'],late=False,
                             original_wait=1,created=sha(read(SLOT/'letter-b-created.json')),end=end['end'])))
        self.assertTrue(req['start']<=created['start']<=created['created']<=record['start']<record['collected']
                        <=end['end']<req['start']+holder.WINDOW)
        self.assertIn(b'final = receive(target,expires)',read(SLOT/'letter-b.log'))
        with self.assertRaisesRegex(ValueError,'原进程'):
            holder.review(SLOT,CASE,PIN)

    def test_exact_job_and_waits(self):
        record,_,_ = original()
        holder.audit.chronology(record)
        logs = record['children']
        counts = event_counts(record['job_events'],record['job_children'],record['job_owner'])
        self.assertEqual(counts,{c['pid']:1 for c in logs.values()})
        self.assertEqual((record['job_active'],record['job_terminated']),(1,0))
        cohort = load(SLOT/'letter-b-request.json')['materials']['cohort']
        for name,child in logs.items():
            self.assertTrue(child['medium'] is child['same_user'] is True and child['session']==2)
            self.assertEqual(child['image'],cohort['target' if name=='target' else 'reader'])
            self.assertEqual((child['handle'],child['object']),(child['wait_handle'],child['wait_object']))
            self.assertFalse(child['forced'] or 'close_error' in child or read(FOLDER/(name+'.err')))
            if name=='target':
                continue
            lines = read(FOLDER/(name+'.out')).splitlines()
            self.assertEqual(lines[0],f"{name}-batch:{child['pid']}:query=false".encode())
            self.assertEqual(child['args'],[name,'batch'])
            self.assertTrue(child['eof'] is True and child['extra']==0)
            self.assertEqual((len(lines),child['wait']),(2,0) if name=='loading' else (1,24))

    def test_first_frame(self):
        record,lines,reader = original()
        self.assertEqual(rejection(record,lines,reader),[0,1.3465,1.4366,64.0899,472.1062,487.3329,488.9951,491.6538])
        self.assertEqual(parse(lines[2])['ms'],504)
        qt = parse(lines[1])
        self.assertEqual((qt['focus'],qt['receiver'],qt['commands']),('boardCanvas','boardCanvas',0))
        self.assertEqual([qt['tree']['fields'][k]['enabled'] for k in port.ACTIONS],[False,False,True])

    def test_no_reclassification(self):
        record,lines,reader = original()
        for change in (dict(ms=499),dict(after={}),dict(rejected='empty'),dict(ack=sha(lines[1]))):
            with self.subTest(change=change),self.assertRaises(ValueError):
                rejection(record,lines[:2]+[compact({**parse(lines[2]),**change})],reader)
        for name,key,value in [('target','wait',0),('target','eof',True),('loading','approval','0'*64),
                               ('empty','request','next'),('settled','clock',{})]:
            changed = deepcopy(record)
            changed['children'][name][key] = value
            with self.subTest(name=name,key=key),self.assertRaises(ValueError):
                rejection(changed,lines,reader)
