"""无窗受控入口原件回放；已确认后的九阶段仅用历史树和虚拟端口。"""
from copy import deepcopy
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import cli_tab_entry as entry
import audit_cli_tab_run as run
import audit_cli_tab_visible as port
import test_cli_tab_visible as visible
from guest_runtime import inventory
from h2_candidate import parse, read, sha
from h2_entry_check import compact

SLOT = entry.BASE/'v1'
MODEL = 'desktop-'+'0'*32
PIN = '34b9628c3fe6765cfb9c9e7854f5588f0a25be136043d48927d6d8de2067c7ff'


def evidence(case):
    req = parse(read(SLOT/(case+'-request.json')))
    holder = parse(read(SLOT/(case+'-created.json')))['child']
    return SLOT/('verify-'+req['nonce']),req,holder,entry.audit('v1',case)


class Entry(unittest.TestCase):
    def test_cohort_and_originals(self):
        self.assertEqual(sha(compact(inventory(SLOT))),PIN)
        current = entry.cohort('v1')
        old = entry.build.verify('v1')
        self.assertIs(current['dispatch_allowed'],False)
        for key in ('source','reader','target'):
            self.assertNotEqual(current[key],old[key])

    def test_chains(self):
        nonces = set()
        for case,code in entry.CASES.items():
            with self.subTest(case=case):
                folder,req,holder,record = evidence(case)
                run.chronology(record)
                self.assertNotIn(req['nonce'],nonces)
                nonces.add(req['nonce'])
                self.assertFalse(record['query'])
                self.assertEqual(record['job_children'],10)
                self.assertEqual(record['children']['target']['wait'],code)
                self.assertEqual(parse(read(SLOT/(case+'-exit.json')))['original_wait'],code)
                self.assertEqual([record['children'][s]['wait'] for s in port.STAGES],[24]*9)
                self.assertEqual(parse(read(folder/'entry.json'))['purpose'],'verify')
                self.assertEqual((folder/'entry-consumed.json').exists(),case in (*entry.CONSUMED,'replay'))

    def test_substitution(self):
        folder,req,holder,record = evidence('letter-b')
        old_reader = entry.build.verify('v1')['reader']
        for stage in record['children']:
            for key,value in [('image',old_reader),('forced',True),('wait',None),
                              ('eof',False),('wait_object',0),('wait_handle',0),('extra',1)]:
                changed = deepcopy(record)
                changed['children'][stage][key] = value
                with self.subTest(stage=stage,key=key),self.assertRaises(ValueError):
                    entry.review(folder,req,holder,changed)
        other = evidence('net')
        for index in range(4):
            args = [folder,req,holder,record]
            args[index] = other[index]
            with self.subTest(index=index), self.assertRaises(ValueError):
                entry.review(*args)

    def test_late_or_replaced(self):
        folder,req,holder,record = evidence('menu')
        for key,value in [('parent_handle',1),('packet','0'*64),('confirmed',record['start']+20_000_000),
                          ('confirmation','show:'+record['children']['target']['packet'])]:
            changed = deepcopy(record)
            changed['children']['target'][key] = value
            with self.subTest(key=key),self.assertRaises(ValueError):
                entry.review(folder,req,holder,changed)
        for key,value in [('ended',100*record['start']),('handle',record['children']['empty']['handle'])]:
            changed = deepcopy(record)
            changed['children']['target'][key] = value
            with self.assertRaises(ValueError):
                run.chronology(changed)

    def test_never_treat_verification_as_desktop(self):
        folder,req,_,record = evidence('menu')
        target = record['children']['target']
        target['confirmation'] = 'show:'+target['packet']
        with self.assertRaisesRegex(ValueError,'消费回执'):
            run.check_ticket(folder,record)
        with self.assertRaisesRegex(ValueError,'完成读窗'):
            run.samples(folder,record,req['cohort'])


class ModelChild(visible.Fake):
    def finish(self):
        self.log.update(wait=0,wait_handle=self.log['handle'],wait_object=self.log['object'],
                        eof=True,forced=False,extra=0)


class SamplingModel(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        visible.Visible.setUpClass()
        cls.frames = visible.Visible()

    def simulate(self, folder, mode):
        # 不创建进程或使用现场材料。时间、身份、业务数据和作业事件均为模型。
        cohort = entry.cohort('v1')
        children,readers,clock,lines = {},{},[],[]
        record = dict(children=children,job_active=1,job_terminated=0,job_owner=12,owner_birth=34,
                      start=50,collected=2000,job_children=10,query=False)
        for seq,stage in enumerate(port.STAGES,1):
            raw,frame = self.frames.pair(seq,mode)
            now = seq*100
            qt = dict(parse(raw),qpc=str(now))
            raw = compact(qt)
            reply = compact(dict(frame,qt=sha(raw),begin=now+2,finish=now+3))
            end = compact(dict(seq=seq,ack=sha(raw),uia=sha(reply),focus=qt['focus'],after=qt['tree'],
                               qpc=str(now+8),ms=0))
            lines.extend([raw,end])
            log = children[stage] = dict(pid=frame['reader'],args=[stage,'batch'],handle=seq,object=seq,
                session=2,medium=True,same_user=True,image=cohort['reader'],started=seq*100,created=seq*100+1,
                ready=seq*100+2,ended=(now+4)*100)
            readers[stage] = ModelChild(log,[reply])
            clock.extend([now+1,now+2,now+5,now+6,now+7,now+9,now+10])
            (folder/(stage+'.out')).write_bytes(f"{stage}-batch:{log['pid']}:query=false\n".encode()+reply+b'\n')
            (folder/(stage+'.err')).touch()
        log = children['target'] = dict(pid=frame['pid'],birth=frame['birth'],args=[mode],image=cohort['target'],
            handle=10,object=10,parent_handle=11,session=2,medium=True,same_user=True,started=5100,created=5200,
            sent=53,received=54,confirmed=55,ended=100000)
        plan = dict(purpose='desktop',slot=folder.as_posix(),nonce='0'*32,mode=mode,start='50',
                    image=cohort['target'],holder='12',holder_birth='34')
        (folder/'entry.json').write_bytes(compact(plan))
        ticket = compact(dict(plan,pid=str(log['pid']),birth=str(log['birth']),handle='11'))
        (folder/'entry-consumed.json').write_bytes(ticket)
        log.update(packet=sha(ticket),confirmation='show:'+sha(ticket))
        (folder/'target.out').write_bytes(b'consumed:'+sha(ticket).encode()+b'\n'+b'\n'.join(lines)+b'\n')
        (folder/'target.err').touch()
        target = ModelChild(log,lines)
        with patch.object(port,'tick',side_effect=clock):
            run.collect_samples(target,readers,folder,record,cohort)
        self.assertEqual(len(target.sent),9)
        self.assertEqual([len(child.sent) for child in readers.values()],[1]*9)
        with self.assertRaises(ValueError):
            run.collect_samples(target,readers,folder,record,cohort)
        record['job_events'] = [(code,c['pid'],code) for code in (6,7) for c in children.values()]
        return record,cohort

    def test_all_modes(self):
        for mode in port.MODES:
            with self.subTest(mode=mode),tempfile.TemporaryDirectory(dir=entry.BASE) as tmp:
                folder = Path(tmp)/MODEL
                folder.mkdir()
                record,cohort = self.simulate(folder,mode)
                self.assertEqual(run.samples(folder,record,cohort),[0.001]*9)

    def test_changed_request_exit_or_end(self):
        with tempfile.TemporaryDirectory(dir=entry.BASE) as tmp:
            folder = Path(tmp)/MODEL
            folder.mkdir()
            record,cohort = self.simulate(folder,'net')
            for stage,key,value in [('settled','approval','0'*64),('pre-b','request','0'*64),('empty','ended',5500),
                                    ('target','wait',20),('target','ended',90000),('target','forced',True)]:
                changed = deepcopy(record)
                changed['children'][stage][key] = value
                with self.subTest(stage=stage,key=key),self.assertRaises(ValueError):
                    run.samples(folder,changed,cohort)
            with (folder/'target.out').open('ab') as out:
                out.write(b'{}\n')
            with self.assertRaisesRegex(ValueError,'原行'):
                run.samples(folder,record,cohort)
