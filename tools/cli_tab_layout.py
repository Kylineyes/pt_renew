"""页签避让校准。仅派生诊断主体、离屏验证和受控绑定，不启动可见窗口或签发许可。"""
import os
from pathlib import Path
import re
import sys

SELF = Path(__file__).resolve()
sys.path.insert(0,str(SELF.parent))
import cli_tab_timed_entry as prior
from cli_tab_timed_entry import timing, rejected_confirmation
from audit_cli_tab_visible import ACTIONS, B_HASH, NET_KEYS, TAB, box
from build import replace_once
from cli_tab_joint import bind_job, dump
from guest_runtime import digest, inventory
from h2_candidate import ROOT, parse, pinned, read, require, sha
from h2_ownership import positive, same, validate_clock

BASE = prior.BASE.with_name('cli-tab-layout')
BUILD = prior.BUILD.with_name('ex030-cli-tab-layout')


def paths(version):
    require(re.fullmatch('v[1-9][0-9]{0,3}',version),'非法布局批号')
    slot,dest = BASE/version,BUILD/version/'windows'
    require(slot.resolve(strict=True)==slot and dest.resolve(strict=True)==dest,'布局目录重定向')
    return slot,dest


def body():
    prior.preflight()
    source = read(prior.TIMED/'TimedFocus.cpp').decode()
    source = replace_once(source,'#include <QWindow>','#include <QWindow>\n#include <QLayout>')
    source = replace_once(source,'    window.show();','''    // 诊断窗口首次显示前一次性为文件菜单留出竖向空间。横向宽度会随 NET 来源变化。
    auto* fileMenu=window.findChild<QMenu*>("menu.F");
    auto* netDock=window.findChild<pt::NetlistBrowser*>();
    if (!fileMenu || !netDock || !netDock->widget() || !netDock->widget()->layout()) return 30;
    fileMenu->ensurePolished();
    const int reserve=fileMenu->sizeHint().height();
    if (reserve<=0 || reserve>window.height()/2) return 30;
    auto* netLayout=netDock->widget()->layout();
    const auto original=netLayout->contentsMargins();
    netLayout->setContentsMargins(original.left(),original.top()+reserve,original.right(),original.bottom());
    window.show();''')
    source = replace_once(source,'        const auto tree=snapshot(window);','''        const auto margins=netLayout->contentsMargins();
        if (margins.top()!=original.top()+reserve) return false;
        const auto tree=snapshot(window);''')
    return replace_once(source,'{"mode",mode},{"seq",++sequence}',
                        '{"mode",mode},{"seq",++sequence},{"reserve",reserve}').encode()


def contains(outer,inner):
    x,y,r,b = box(outer)
    a,c,d,e = box(inner)
    return x<=a and y<=c and r>=d and b>=e


def clearance(qt):
    """检查实际几何，不用预计菜单大小代替已展开的 popupRect。"""
    require(positive(qt.get('reserve')), '缺少首显前预留高度')
    if qt['phase'] in ('loading','empty'):
        return None
    fields = qt['tree']['fields']
    dock = qt['dock']
    require(qt['selected']==[TAB] and qt['current']==TAB and contains(fields['mainWindow']['rect'],dock),
            '网表页未选中或停靠区越界')
    for key in NET_KEYS:
        require(fields[key]['visible'] is True and contains(dock,fields[key]['rect']), '网表字段不可见或越界：'+key)
    if not qt['popup']:
        return None
    bottom = box(qt['popupRect'])[3]
    gap = min(box(fields[key]['rect'])[1] for key in NET_KEYS)-bottom
    require(gap>0, '网表内容未与文件菜单竖向分离')
    return gap


def validate_rows(rows,mode):
    require(mode in timing.MODES and len(rows)==len(timing.STAGES) and len({q['reserve'] for q in rows})==1,
            '非同一固定布局')
    require(len({(q['thread'],q['main'],q['tree']['root']) for q in rows})==1,'换窗或换线程')
    opener = 'boardCanvas' if mode=='letter-b' else 'QMenuBar'
    receivers = ('boardCanvas','menu.F','QMainWindowTabBar','',opener,'menu.F','',opener,'menu.F')
    gaps = {}
    for i,qt in enumerate(rows):
        phase = timing.STAGES[i]
        external = mode=='net' and 4<=i<=6
        loaded = i>=7
        fields = qt['tree']['fields']
        require(qt['phase']==phase and qt['mode']==mode and qt['seq']==i+1 and qt['query']==''
                and qt['receiver']==receivers[i] and qt['focus']==('boardCanvas' if i<5 else opener), '阶段或焦点变化')
        require(qt['revision']==(1 if not i else 3 if loaded else 2) and qt['boards']==int(loaded)
                and qt['commands']==int(i>0) and qt['net'] is external and qt['nets']==int(mode=='net' and i>=4),
                '业务顺序或网表不符')
        text = fields['fileInfoText']['text']
        if loaded:
            require('工作修订：3\n当前图元：2；走线：2\n' in text and '/B.PCB\n' in text and B_HASH in text,'非后继 B')
        else:
            require(text.startswith('尚未打开文件。\n') and '工作修订：' not in text, '缺空板信息')
        require(qt['popup'] is (i in (0,4,7)) and ('popupRect' in qt)==qt['popup'], '弹窗阶段不符')
        if qt['popup']:
            require(all(fields[k]['visible'] is True and fields[k]['enabled'] is enabled for k,enabled in
                        zip(ACTIONS,(i!=0,loaded,i==0 or loaded),strict=True)), '菜单可见性或启用状态不符')
        if i>=2:
            expected = '外部 NET（不与板内自动合并）' if external else '尚无网络来源'
            label = fields['netlistStatus']['name']
            require(fields['netlistSource']['value']==expected and fields['netlistClear']['enabled'] is external
                    and fields['netlistOpen']['enabled'] is True and ('/A.NET\n' in label if external else
                    label.startswith('尚无网表。')), '网表来源或状态错误')
        gap = clearance(qt)
        if gap is not None:
            gaps[phase] = gap
    return gaps


def holder_source(version,pin):
    code = prior.holder_source(version,pin).decode()
    for old,new in [('SELF.parents[3]', 'SELF.parents[4]'),('import cli_tab_timed_entry as binding','import cli_tab_layout as binding'),
                    ("task='EX-030-cli-tab-timed'", "task='EX-030-cli-tab-layout'"),
                    ('        self.guard(self.current)\n        self.child.send(raw)',
                     '        binding.clearance(self.current)\n        self.guard(self.current)\n        self.child.send(raw)'),
                    ('    return times\n',"    times['gaps'] = binding.validate_rows([parse(line) for line in rows],req['case'])\n    return times\n")]:
        code = replace_once(code,old,new)
    return code.encode()


def cohort(version,create=False):
    slot,dest = paths(version)
    image = dest/'tab-windows.exe'
    offline = dest.parent/'offline'
    source = dest.parent/'LayoutFocus.cpp'
    require(read(source)==body(),'布局派生源码不符')
    expected = {SELF,prior.SELF,prior.HOLDER,prior.AUDITOR,timing.SELF,SELF.with_name('build-cli-tab-layout.ps1'),
                ROOT/'tests/FileDialogTestEnvironment.h',prior.TIMED/'TimedFocus.cpp',prior.TIMED/'TimedSampler.h',
                source,image,offline/'timing.exe',*(timing.PROVIDER/p for p in ('CliTabTimed.h','CliTabEntry.cpp','CliProbeCommon.h')),
                *(ROOT/'build/ex030-target'/p for p in ('pt_ui.lib','pt_core.lib','pt_geometry.lib'))}
    rows = parse(read(slot/'files.json'))
    files = {Path(row['Path']):row['Hash'].lower() for row in rows}
    require(len(rows)==len(files) and files.keys()==expected, '布局批来源集合不符')
    for path,pin in files.items():
        require(digest(path)==pin,'材料变化：'+path.name)
    if create:
        validate_clock()
        job = bind_job()
        for mode in timing.MODES:
            timing.exercise(job,slot,offline,os.environ.copy(),mode,'timer',mode,0)
    gaps = {}
    for mode in timing.MODES:
        result = timing.replay(slot,files[offline/'timing.exe'],mode,'timer',mode,0)
        require(len(result)==9 and all(r['outcome']=='ok' for r in result),'非完整离屏交接')
        gaps[mode] = validate_rows([parse(r) for r in read(slot/(mode+'.out')).splitlines()[::2]],mode)
    code = timing.reader_source(image,files[image])
    if create:
        timing.compile_reader(dest,dict(os.environ,TEMP=str(dest),TMP=str(dest)),keys_source=code)
    require(read(dest/'KeyReader.cs')==code,'非布局版读端')
    dependencies = prior.cohort('v1')['dependencies']
    return dict(target=files[image],reader=digest(dest/'keys-read.exe'),source=sha(code),files=digest(slot/'files.json'),
                gaps=gaps,dependencies=dependencies,dispatch_allowed=False)


def verify(version,build_pin,script):
    slot,dest = paths(version)
    manifest = parse(pinned(slot/'build.json',build_pin))
    require(script==dest/'holder.py' and read(script)==holder_source(version,build_pin),'非布局版持有者')
    require(same(manifest,cohort(version)),'布局版来源或审核结果变化')
    return manifest


def main(action,version):
    slot,dest = paths(version)
    if action=='derive':
        with (dest.parent/'LayoutFocus.cpp').open('xb') as stream:
            stream.write(body())
        return
    require(action in ('bind','verify'),'仅限离屏构建或只读审核')
    script = dest/'holder.py'
    if action=='bind':
        require(os.environ.get('QT_QPA_PLATFORM')=='offscreen' and set(inventory(slot))=={'files.json'},'非离屏新批')
        dump(slot/'build.json',cohort(version,True))
        with script.open('xb') as stream:
            stream.write(holder_source(version,digest(slot/'build.json')))
    result = verify(version,digest(slot/'build.json'),script)
    print('预留后实际净距',result['gaps'],'目标',result['target'],'读端',result['reader'],'持有者',digest(script))


if __name__=='__main__':
    require(len(sys.argv)==3,'需要操作和批号')
    main(*sys.argv[1:])
