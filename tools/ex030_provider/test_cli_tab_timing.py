"""回放离屏管道分段计时原件。不启动程序、查询桌面或为现场签发许可。"""
from pathlib import Path
from statistics import median
import sys
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import cli_tab_timing as timing
from guest_runtime import inventory
from h2_candidate import parse, read, sha
from h2_ownership import compact

SLOT, DEST = timing.paths('v1')
PIN = '53651c845b9865ef72a9f9eac14215ab64f0b1757a2fdadd76f01caf4d76ddbb'


def first(name):
    raw,end = read(SLOT/(name+'.out')).splitlines()[:2]
    return raw,parse(end),parse(read(SLOT/(name+'.json')))['exchanges'][0]


class TabTiming(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.rows = timing.audit(SLOT,DEST)

    def test_originals(self):
        files = inventory(SLOT)
        self.assertEqual(len(files),122)
        self.assertEqual(sha(compact(files)),PIN)
        self.assertEqual(len(self.rows),30)
        self.assertEqual(sum(len(group) for group in self.rows.values()),187)
        self.assertEqual(parse(read(SLOT/'closed.json'))['wait'],33)
        self.assertIs(parse(read(SLOT/'reader.json'))['query'],False)
        for name in self.rows:
            for line in read(SLOT/(name+'.err')).splitlines():
                self.assertTrue(line.startswith((b'QFontDatabase:',b'Note that Qt no longer ships fonts.',
                                                 b'This plugin does not support',b'QFont::setPointSizeF:')))

    def test_delayed_handoff(self):
        for kind,passed in [('control',5),('timer',12)]:
            rows = [v[0] for k,v in self.rows.items() if k.startswith(kind+'-')]
            self.assertEqual(len(rows),12)
            self.assertEqual(sum(r['outcome']=='ok' for r in rows),passed)
            self.assertEqual(sum(r['outcome']=='qt-late' for r in rows),12-passed)
            self.assertTrue(all(timing.DELAY/10000<=r['send']<493 for r in rows))
            self.assertTrue(all((r['elapsed']<500)==(r['outcome']=='ok') for r in rows))
            self.assertLess(max(r['snapshot'] for r in rows),0.6)
            if kind=='timer':
                self.assertLess(max(r['elapsed'] for r in rows),496)

    def test_wakeup_and_read_are_different(self):
        for kind in ('control','timer'):
            waits,reads,seen = [],[],[]
            for name in self.rows:
                if not name.startswith(kind+'-'):
                    continue
                raw,end,clock = first(name)
                s = end['timing']
                waits.append((s['lastWake']-s['lastStart'])/10000)
                reads.append((s['readAt']-s['seen'])/10000)
                seen.append(s['seen']-int(parse(raw)['qpc']))
                self.assertLess(clock['written'],s['seen'])
                self.assertLessEqual(s['lastWake']-s['lastStart'],s['longest'])
            self.assertEqual(sum(n>=timing.LIMIT for n in seen),5 if kind=='control' else 0)
            self.assertLess(max(reads),0.014)
            self.assertAlmostEqual(median(waits),15.96445 if kind=='control' else 2.5513)

    def test_fast_modes_and_negative_cases(self):
        for mode in timing.MODES:
            name = 'fast-'+mode
            self.assertEqual([r['outcome'] for r in self.rows[name]],['ok']*9)
            lines = read(SLOT/(name+'.out')).splitlines()
            qt = [parse(line) for line in lines[::2]]
            self.assertEqual([row['revision'] for row in qt],[1]+[2]*6+[3]*2)
            self.assertEqual([row['net'] for row in qt],[False]*4+[mode=='net']*3+[False]*2)
            self.assertEqual([row['boards'] for row in qt],[0]*7+[1]*2)
            self.assertEqual(len({(r['thread'],r['main'],r['tree']['root']) for r in qt}),1)
        for name in ('duplicate','wrong','missing'):
            self.assertEqual(self.rows[name],[])
            self.assertEqual(parse(read(SLOT/(name+'.json')))['wait'],10)

    def test_boundary_and_tampering(self):
        raw,end,clock = first('timer-00')
        deadline = int(parse(raw)['qpc'])+timing.LIMIT
        def replay(data=end,marks=clock):
            return timing.check_pair(raw,compact(data),marks,'timer',1)
        self.assertEqual(replay(marks=dict(clock,verified=deadline-1))['outcome'],'ok')
        self.assertEqual(replay(marks=dict(clock,verified=deadline))['outcome'],'parent-late')
        for key,value in [('control',True),('seen',clock['sent']-1),('lastWake',deadline),('after',0)]:
            with self.subTest(key=key),self.assertRaises(ValueError):
                replay(dict(end,timing={**end['timing'],key:value}))
        for key,value in [('ack','0'*64),('uia','0'*64),('after',{}),('qpc',str(deadline)),('ms',500)]:
            with self.subTest(key=key),self.assertRaises(ValueError):
                replay({**end,key:value})
        with self.assertRaises(ValueError):
            replay(marks=dict(clock,digest='0'*64))

    def test_instrumented_reader_preserves_binding(self):
        source = read(DEST/'KeyReader.cs').decode()
        self.assertIn(sha(read(DEST/'tab-closed.exe')),source)
        self.assertNotIn(sha(read(DEST/'timing.exe')),source)
        self.assertIn('steps=new[]{lineAt,parsedAt,identityAt,nativeAt,rootAt,begin,focusAt,cacheAt,walkAt,focusEndAt,nativeEndAt}',source)
        self.assertLess(source.index('if(line==null)return 24;'),source.index('var root=E.FromHandle(hwnd)'))
        self.assertEqual(source.count('root.GetUpdatedCache(request)'),1)
        self.assertEqual(source.count('=Focus();'),2)
