"""计时版 letter-b 的真实中止记录。只读复算四次完整交接和第五次拒绝，不启现场。"""
from copy import deepcopy
from pathlib import Path
import runpy
import sys
from types import SimpleNamespace
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import audit_cli_tab_visible as port
import audit_cli_tab_timed as timed
import cli_tab_timed_entry as binding
from guest_runtime import inventory
from h2_candidate import parse, read, require, sha
from h2_ownership import compact, load, same
from pve_witness import event_counts

BASE,DEST = binding.paths('v1')
SLOT = BASE/'run-9a157b9c2662460b969278deb566c1b2'
FOLDER = SLOT/('desktop-'+SLOT.name[4:])
PIN = 'e87f7493f550e3bf27ba682a0b4147ef1afddce6c78a55641a842510c3c8e7bb'
FILES = 'd7bd2c03d78f0047552e2fc35b67a892b506ddff829985c08cdf63921c888fac'
CASE = 'letter-b'


def original():
    return load(FOLDER/'joint.json'),read(FOLDER/'target.out').splitlines()


def response(stage):
    return read(FOLDER/(stage+'.out')).splitlines()[1]


def replay(record,lines):
    logs = record['children']
    target = logs['target']
    guards = target['guards']
    req = load(SLOT/'letter-b-request.json')
    require(record['query'] is True and record['error']=="Reject('网表项与菜单相交，保留样本但不续行')"
            and len(lines)==10 and len(guards)==9 and 'stable' not in record and target['wait']==20,
            '不是第五帧中止')
    timed.chronology(record)
    ticket = timed.common.check_ticket(FOLDER,record)
    require(lines[0]==b'consumed:'+ticket.encode(),'缺原消费回执')
    previous = last_end = target['confirmed']
    identity = None
    results = []
    stopped_at = None
    for i,stage in enumerate(port.STAGES):
        reader = logs[stage]
        if i>=5:
            require(not {'clock','request','approval'}.intersection(reader),'拒绝后继续投递')
            continue
        raw = lines[1+2*i]
        qt = parse(raw)
        reply = response(stage)
        frame = parse(reply)
        key = (qt['thread'],qt['main'],qt['tree']['root'])
        require(identity in (None,key) and reader['request']==sha(port.packet(qt,raw,target,i+1)), '跨窗或请求变化')
        identity = key
        obs = port.compare(qt,frame)
        start,clock = int(qt['qpc']),reader['clock']
        first = guards[2*i]['at']
        for guard in guards[2*i:2*i+2]:
            require(same(guard,dict(seq=i+1,at=guard['at'],stamp=req['input'],hwnd=int(qt['main']),
                                    thread=qt['thread'])), '守卫身份或输入不符')
        timed.reader_times(frame,clock['sent'],clock['response'])
        require(last_end<=start<=first<=clock['sent'] and previous<=clock['sent']
                and 100*clock['response']<=reader['ended']<=100*clock['joined']
                and clock['joined']<start+port.LIMIT, '读端原等待或时序变化')
        if i==4:
            require(set(clock)=={'sent','response','joined'} and 'approval' not in reader
                    and obs==dict(net='未知',overlap=['netlistClear','netlistSource']), '不应补证或续行')
            try:
                port.decision(raw,reply,reader)
            except ValueError as exc:
                require(str(exc)=='网表项与菜单相交，保留样本但不续行','并非因遮挡拒绝')
            else:
                raise AssertionError('相交帧获准')
            stopped_at = clock['joined']-start
            continue
        require(reader['approval']==sha(port.decision(raw,reply,reader)), '非原续行')
        final = lines[2+2*i]
        port.check_end(raw,reply,final,clock)
        parts = timed.breakdown(start,frame,parse(final),clock,guards[2*i+1]['at'])
        previous,last_end = clock['verified'],int(parse(final)['qpc'])
        require(sum(parts.values())==previous-start and min(parts.values())>=0, '分段总时长不符')
        results.append((obs['net'],previous-start,parts['seen'],parts['after']))
    return results,stopped_at


class TimedWindowsStop(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        script = DEST/'holder.py'
        binding.verify('v1','588c27f74ef8d968a1b940dd7b98c65e8e47116e0ac4541233f424c2bda82927',script)
        cls.holder = SimpleNamespace(**runpy.run_path(str(script)))

    def test_materials_and_original_wait(self):
        self.assertEqual(sha(compact(inventory(SLOT))),FILES)
        record,_ = original()
        req = load(SLOT/'letter-b-request.json')
        self.holder.validate_request(req,SLOT,CASE,self.holder.materials())
        self.assertEqual(read(SLOT/'consumed.json'),compact(req))
        self.assertEqual(req['permit'],PIN)
        permit = self.holder.validate_permit(read(SLOT/'permit.json'),PIN,SLOT.name,CASE,req['materials'],
                                              record['show_ns'],req['operator'])
        self.assertEqual(permit['operator'],'01a27ca1-80b1-725b-ab59-ef7365c441be')
        self.assertEqual(permit['coordinator'],'01a27b48-773c-7673-ae9d-8f79067e6016')
        created = load(SLOT/'letter-b-created.json')
        end = load(SLOT/'letter-b-exit.json')
        child = created['child']
        self.assertEqual(created['argv'],self.holder.argv(SLOT.name,CASE))
        self.assertEqual((record['job_owner'],record['owner_birth']),(child['pid'],child['birth']))
        self.assertEqual(record['request'],created['request'])
        self.assertEqual(created['request'],sha(compact(req)))
        self.assertTrue(same(end,dict(handle=child['handle'],object=created['object'],pid=child['pid'],late=False,
                             original_wait=1,created=sha(read(SLOT/'letter-b-created.json')),end=end['end'])))
        self.assertTrue(req['start']<=created['start']<=created['created']<=record['start']<record['collected']
                        <=end['end']<req['start']+self.holder.WINDOW)
        with self.assertRaisesRegex(ValueError,'原进程'):
            self.holder.review(SLOT,CASE,PIN)

    def test_job(self):
        record,_ = original()
        logs = record['children']
        counts = event_counts(record['job_events'],record['job_children'],record['job_owner'])
        self.assertEqual(counts,{child['pid']:1 for child in logs.values()})
        self.assertEqual((record['job_active'],record['job_terminated'],len(counts)),(1,0,10))
        cohort = load(SLOT/'letter-b-request.json')['materials']['cohort']
        for name,child in logs.items():
            self.assertEqual(child['image'],cohort['target' if name=='target' else 'reader'])
            self.assertTrue(child['medium'] is child['same_user'] is child['eof'] is True and child['session']==2)
            self.assertEqual((child['handle'],child['object']),(child['wait_handle'],child['wait_object']))
            self.assertFalse(child['forced'] or child['extra'] or 'close_error' in child or read(FOLDER/(name+'.err')))
            if name!='target':
                rows = read(FOLDER/(name+'.out')).splitlines()
                self.assertEqual(child['args'],[name,'batch'])
                self.assertEqual(rows[0],f"{name}-batch:{child['pid']}:query=false".encode())
                self.assertEqual((child['wait'],len(rows)),(0,2) if name in port.STAGES[:5] else (24,1))

    def test_four_complete_one_stopped(self):
        record,lines = original()
        self.assertEqual(replay(record,lines),([('未知',1119686,5299,2950),('未知',997938,4866,3300),
                                               ('空',999001,4648,6622),('空',981927,1638,3788)],994717))
        qt = [parse(raw) for raw in lines[1::2]]
        self.assertEqual([q['revision'] for q in qt],[1,2,2,2,2])
        self.assertEqual([q['receiver'] for q in qt],['boardCanvas','menu.F','QMainWindowTabBar','','boardCanvas'])
        self.assertTrue(all(q['focus']=='boardCanvas' and not q['boards'] and not q['nets'] for q in qt))
        self.assertTrue(same(qt[2]['tree'],qt[3]['tree']))
        self.assertEqual([q['commands'] for q in qt],[0,1,1,1,1])
        self.assertEqual([qt[4]['tree']['fields'][k]['enabled'] for k in port.ACTIONS],[True,False,False])
        self.assertEqual([len(parse(response(s))['rows']) for s in port.STAGES[:5]],[107,101,99,99,105])

    def test_overlap(self):
        _,lines = original()
        qt = parse(lines[-1])
        x,y,right,bottom = port.box(qt['popupRect'])
        self.assertEqual([x,y,right,bottom],[583,146,865,272])
        overlap = {}
        for name in port.NET_KEYS:
            a,b,c,d = port.box(qt['tree']['fields'][name]['rect'])
            w,h = min(right,c)-max(x,a),min(bottom,d)-max(y,b)
            if w>0 and h>0:
                overlap[name] = (w,h)
        self.assertEqual(overlap,{'netlistClear':(82,26),'netlistSource':(82,26)})

    def test_no_borrowed_or_late_ack(self):
        record,lines = original()
        for name,key,value in [('pre-b','approval','0'*64),('dismissed','request','next'),('target','wait',0),
                               ('settled','clock',{}),('empty','approval','0'*64)]:
            changed = deepcopy(record)
            changed['children'][name][key] = value
            with self.subTest(name=name,key=key),self.assertRaises(ValueError):
                replay(changed,lines)
        with self.assertRaises(ValueError):
            replay(record,lines[:-1]+[lines[-3]])
        with self.assertRaises(ValueError):
            replay(record,lines+[lines[-2]])
