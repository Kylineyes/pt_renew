"""仅派生和编译无驱动 H2 对象；不链接 EXE，不创建现场，不改写已冻结离屏宿主。"""
import argparse
from pathlib import Path
import subprocess as sp
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
from build import replace_once
from h2_candidate import ROOT, QT, compiler_log, identity, parse, pinned, read, require, sha
from h2_late_build import EVIDENCE, SRC, save, verify
from h2_late_offline import BUILD, PIN

WITNESS = HERE/'H2MoveWitness.h'
BASE = EVIDENCE.parent/'h2-channel'
OUT = ROOT/'build/ex030-h2-external'


def external_source():
    # 只有一份已实测的异步重入、续行和排空实现。固定来源，裁掉整个离屏动作函数和入口。
    src = pinned(SRC,'afe32e02e38a91b535881d3f612b65f0f6a68ae3129cd0b57ea885d4a2bea8b0').decode('utf8')
    def change(old,new=''):
        nonlocal src
        src = replace_once(src,old,new)
    def remove(start,end):
        i = src.index(start)
        change(src[i:src.index(end,i+1)])
    src = '// H2 外部观察核心；只有对象文件，须由独立启动器提供入口和截止时间。\n'+src[src.index('#include'):]
    change('#include <cstdlib>','#include <cstdlib>\n#include <functional>\n#include <optional>')
    change('class Host final : public QObject {','''} // namespace
#include "H2MoveWitness.h"
namespace {
class Host final : public QObject {''')
    change('    const QByteArray test;', '''    std::optional<MoveWitness> movement;
    const qint64 businessEnd, hardEnd;
    qint64 moveEnd=0, modalEnd=0;
    static qint64 stamp() {
        LARGE_INTEGER now{};
        if (!QueryPerformanceCounter(&now) || now.QuadPart<=0) std::_Exit(13);
        return now.QuadPart;
    }''')
    change('        row["event"] = event;', '''        row["qpc"] = S::number(stamp());
        row["thread"] = int(GetCurrentThreadId());
        row["event"] = event;''')
    change('            dialog->isActiveWindow() &&', '''            GetForegroundWindow()==reinterpret_cast<HWND>(dialog->internalWinId()) &&
            GetFocus()==GetForegroundWindow() && GetWindow(GetForegroundWindow(),GW_OWNER)==reinterpret_cast<HWND>(w.internalWinId()) &&
            dialog->isActiveWindow() &&''')
    change('        return panel.initialShowsComplete()', '''        return GetForegroundWindow()==reinterpret_cast<HWND>(panel.window.internalWinId()) &&
            GetFocus()==GetForegroundWindow() && panel.initialShowsComplete()''')
    change('        // 离屏驱动仅在事件循环完成首次显示后应答；不在 Show 中创建原生句柄。',
           '        // 不在 Show 中创建原生句柄；仅记录已自然聚焦的原框。')
    change('            need(id!="0" && id!=mainId', '            need(id!="0" && id!=movement->handleId() && id!=mainId')
    change('            else answer(test=="cancel-exit");','            else phase="exit-active";')
    change('        phase="wait";', '        modalEnd=stamp()+1\'200\'000\'000LL;\n        phase="wait";')
    change('        if (!QFile::exists(Permit)) return;', '''        need(stamp()<modalEnd && stamp()<businessEnd,"原框续行已过期");
        if (!QFile::exists(Permit)) return;''')
    change('        QTimer::singleShot(40,this,[this] { answer(false); });')
    remove('    void answer(bool cancel)', '    void requestB()')
    remove('    void driveMove()', '    void showControl()')
    change('        need(controlId!="0" && controlId!=first','        need(controlId!="0" && controlId!=movement->handleId() && controlId!=first')
    change('        need(now<15\'000\'000\'000LL,"离屏总期限到达");', '''        const auto qpc=stamp();
        need(qpc<hardEnd && (verified || qpc<businessEnd),"现场阶段期限到达");
        if (phase=="move") {
            need(qpc<moveEnd,"等待外部移动超时");
            if (movement->complete()) requestB();
        }''')
    change('            panel.finish->click();','        } else if (phase=="ready") {\n            need(focused(),"原控制窗失去前景或焦点");')
    change('            if (auto* box=qobject_cast<QMessageBox*>(obj)) observeBox(box);', '''            if (auto* box=qobject_cast<QMessageBox*>(obj)) observeBox(box);
            else if (auto* d=qobject_cast<QDialog*>(obj)) {
                need(phase=="move" && movement.has_value(),"非计划对话框");
                movement->observe(d);
            }''')
    change('    explicit Host(QByteArray mode) : test(std::move(mode)) {}',
           '    Host(qint64 business,qint64 hard) : businessEnd(business),hardEnd(hard) {}')
    change('{"offscreen_driver",true}', '{"offscreen_driver",false}')
    change('{"case",S::fromLatin1(test)}','{"case","external"}')
    change('        need(!GetModuleHandleW(L"qwindows.dll"),"误加载可见平台");',
           '        need(!GetModuleHandleW(L"qoffscreen.dll"),"误加载离屏平台");')
    change('L"qoffscreen.dll"})','L"qwindows.dll"})')
    change('无法确认离屏模块','无法确认现场模块')
    change('        if (test=="early-show") panel.window.show();', '''        movement.emplace(w,*canvas,[this](const char* e,J r){log(e,r);},
                         [this](bool ok,const char* reason){need(ok,reason);});
        moveEnd=stamp()+1'800'000'000LL;''')
    change('        QTimer::singleShot(50,this,[this]{driveMove();});')
    src = src[:src.index('int main(')]+'''// 起点为父级批准的新槽起点，不能在宿主初始化时重置。此处不负责启动授权。
int runExternalH2Core(qint64 start) {
    LARGE_INTEGER hz{}, now{};
    if (!qApp || qApp->platformName()!="windows" || QByteArray(qVersion())!="6.12.0" ||
        !QueryPerformanceFrequency(&hz) || hz.QuadPart!=10'000'000 || !QueryPerformanceCounter(&now) ||
        start<=0 || start>now.QuadPart || now.QuadPart-start>=3'000'000'000LL) return 2;
    qApp->setQuitOnLastWindowClosed(false);
    // 25 分钟总预算，末 7 分钟仅允许已通过业务核验的收尾步骤。
    return Host(start+10'800'000'000LL,start+15'000'000'000LL).run();
}
'''
    for name in ('CommitFixture.h','FinishControl.h','H2MoveWitness.h'):
        change('#include "'+name+'"','#include "'+(HERE/name).as_posix()+'"')
    check_source(src+'\n'+WITNESS.read_text('utf8'))
    return src.encode('utf8')


def check_source(text):
    for bad in ('int main(', '->click(', '->trigger(', 'driveMove', 'focusPrimitive', 'moveSelectedTrack',
                'answer(', 'activateWindow', 'setFocus(', 'SetForegroundWindow', 'QTest', 'setText("20")',
                'setText("15")','--offline-h2', 'early-show', 'cancel-exit'):
        require(bad not in text, '外部对象含自驱动或错误入口：'+bad)
    for required in ('w.requestOpenFile(path("B.PCB"))','w.inspectFile(path("C.PCB"))','panel.window.show();',
                     'w.close();','panel.window.close()', 'movement->complete()', 'int runExternalH2Core('):
        require(text.count(required)==1,'关键步骤不唯一：'+required)


def recipe():
    prior = verify(BUILD,PIN)['cohort']['compiler']
    flags = prior['argv'][:prior['argv'].index('/showIncludes')+1]
    return dict(prior,argv=flags+['/c',(OUT/'host.cpp').as_posix(),'/Fohost.obj'],cwd=OUT.as_posix())


def inspect():
    require(OUT.resolve(strict=True)==OUT and {p.name for p in OUT.iterdir()}=={'host.cpp','host.obj'},'对象目录异常或存在可执行入口')
    expected = recipe()
    require(read(OUT/'host.cpp')==external_source(),'无驱动源已改变')
    raw = read(BASE/'compile.log')
    args,headers = compiler_log(raw)
    require(args==expected and read(BASE/'compile.exit')==b'0' and WITNESS in headers,'非本批编译命令、观察器或退出异常')
    obj = read(OUT/'host.obj')
    require(obj.startswith(b'\x64\x86') and b'runExternalH2Core' in obj, '未生成 x64 外部观察对象')
    return dict(scope='external-object-only',visible_allowed=False,prior=PIN,command=args,log=identity(raw),
                source=identity(read(OUT/'host.cpp')),object=identity(obj),headers={str(p):identity(read(p)) for p in sorted(headers)})


def compile_only():
    cmd = recipe()
    require(not OUT.exists() and OUT.resolve()==OUT and BASE.resolve()==BASE,'构建目录已有内容或重定向')
    BASE.mkdir(parents=True,exist_ok=True)
    OUT.mkdir()
    save(OUT/'host.cpp',external_source())
    save(BASE/'compiler.json',cmd)
    with (BASE/'compile.log').open('xb') as log:
        result = sp.run([r'C:\Program Files\PowerShell\7\pwsh.exe','-NoLogo','-NoProfile','-NonInteractive','-File',
                         HERE/'compile-h2-core.ps1'],cwd=OUT,stdin=sp.DEVNULL,stdout=log,stderr=sp.STDOUT,
                         creationflags=sp.CREATE_NO_WINDOW,timeout=90)
    save(BASE/'compile.exit',result.returncode)
    result.check_returncode()
    data=inspect()
    save(BASE/'core.json',data)
    print('仅对象：',data['object'],'包含文件：',len(data['headers']),'清单：',sha(read(BASE/'core.json')))


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    group=parser.add_mutually_exclusive_group(required=True)
    group.add_argument('--compile',action='store_true')
    group.add_argument('--verify')
    args=parser.parse_args()
    if args.compile:
        compile_only()
    else:
        require(parse(pinned(BASE/'core.json',args.verify))==inspect(),'对象或保护输入已变')
        print('无驱动对象已核，未链接或启动')
