"""独立 PowerShell 进程比较纯内存预热；只取绑定包中的纯函数，没有查询窗口或调用现场的代码。"""
import os
from pathlib import Path
from statistics import median
import subprocess as sp
import sys
from tempfile import TemporaryDirectory

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
from h2_candidate import parse, pinned, read, require, sha
from h2_channel import section
from h2_dual import HZ
from h2_ownership import claim
from h2_runtime import DEST, RUNTIME_PIN
from pve_witness import SHELL
from test_h2_image_tail import ROOT

FUNCTIONS=('New-OrcaFrame','Test-OrcaSameRuntimeId','ConvertTo-OrcaImageBytes','New-OrcaScreenshotPayload',
           'Encode-ContinuationPng','Initialize-TransitionMemory','Get-OrcaScreenshotRequest','Get-FinishWindowContract')


def memory_script():
    manifest=parse(pinned(DEST/'manifest.json',RUNTIME_PIN))
    script=pinned(DEST/'runtime.ps1',manifest['script']).decode('utf-8-sig')
    data='\n'.join(section(script,'function '+n,'\n}')+'\n}' for n in FUNCTIONS)
    # 仅截取对象筛选，不模拟焦点、进程、窗口检查。相同内存片段分别在独立进程内首调或复调。
    selection=section(script,'        $cancel = @($s.elements | Where-Object','        $e = $cancel[0]')
    data+='\nfunction Select-MemoryPair($s,$contract) {\n'+selection+'    $cancel[0].name\n}\n'
    require(data.count('function ')==9 and all(token not in data for token in
            ('[OrcaDesktopWin32]','AutomationElement','Get-FinishFocus','Get-FinishThread','Get-OrcaScreenshot ',
             'Invoke-','Get-Process','Get-Content','Add-Type','EX030_','[IO.File]')),'不是仅内存函数')
    return ('''param([switch]$Warm)
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Drawing
$MaxScreenshotPngBytes=900000
'''+data+'''
Initialize-TransitionMemory
$script:transitionStage='business'
$operation=[pscustomobject]@{}
$button='QApplication.discardChangesDialog.qt_msgbox_buttonbox.QPushButton'
$sample=[pscustomobject]@{elements=@(
    [pscustomobject]@{className='QMessageBox'},
    [pscustomobject]@{className='QLabel'},
    [pscustomobject]@{className='QPushButton';name='取消';automationId=$button;isDisabled=$false;runtimeId=[int[]]@(1,2)},
    [pscustomobject]@{className='QPushButton';name='放弃更改';automationId=$button;isDisabled=$false;runtimeId=[int[]]@(1,3);actions=@('Invoke')}
)}
$bitmap=[System.Drawing.Bitmap]::new(383,158,[System.Drawing.Imaging.PixelFormat]::Format32bppRgb)
try {
    $bitmap.SetPixel(1,1,[System.Drawing.Color]::Blue)
    $frame=New-OrcaFrame 0 0 383 158
    $hz=[Diagnostics.Stopwatch]::Frequency
    $t=[Diagnostics.Stopwatch]::GetTimestamp()
    if ($Warm) {
        $null=Get-OrcaScreenshotRequest $operation
        $null=Encode-ContinuationPng $bitmap $frame
        $null=Select-MemoryPair $sample (Get-FinishWindowContract)
    }
    $a=[Diagnostics.Stopwatch]::GetTimestamp()
    $request=Get-OrcaScreenshotRequest $operation
    $b=[Diagnostics.Stopwatch]::GetTimestamp()
    $png=Encode-ContinuationPng $bitmap $frame
    $c=[Diagnostics.Stopwatch]::GetTimestamp()
    $name=Select-MemoryPair $sample (Get-FinishWindowContract)
    $d=[Diagnostics.Stopwatch]::GetTimestamp()
    if ($request.format -cne 'png' -or $null -ne $request.maxEdge -or $null -ne $request.maxScale -or
        $png.width -ne 383 -or $png.height -ne 158 -or $name -cne '取消') { throw '纯内存样本不符' }
    $sha=[Security.Cryptography.SHA256]::Create()
    try { $hash=[BitConverter]::ToString($sha.ComputeHash([Convert]::FromBase64String($png.base64))).Replace('-','') }
    finally { $sha.Dispose() }
    [Console]::Out.WriteLine((@{hz=$hz;warm=[bool]$Warm;prepare=$a-$t;request=$b-$a;png=$c-$b;select=$d-$c;
                            total=$d-$a;hash=$hash} | ConvertTo-Json -Compress))
} finally { $bitmap.Dispose() }
''').encode('utf-8-sig')


def sample(script,warm):
    env={k:v for k,v in os.environ.items() if not k.upper().startswith('EX030_')}
    result=sp.run([SHELL,'-NoProfile','-NonInteractive','-NoLogo','-File',script,*(['-Warm'] if warm else [])],
                  stdin=sp.DEVNULL,cwd=script.parent,env=env,creationflags=sp.CREATE_NO_WINDOW,capture_output=True,timeout=15)
    require(result.returncode==0 and not result.stderr,result.stderr.decode(errors='replace')[:1200])
    item=parse(result.stdout)
    require(item['hz']==HZ and item['warm'] is warm and len(item['hash'])==64 and
            0<item['total']==sum(item[k] for k in ('request','png','select')),'内存计时无效')
    return item


def summarize(rows):
    require(len(rows)==12 and len({r['hash'] for r in rows})==1 and
            [r['warm'] for r in rows]==[False,True,True,False]*3,'样本数、顺序或内存图像不一致')
    return {name:{k:median(r[k] for r in rows if r['warm'] is warm)
                  for k in ('prepare','request','png','select','total')} for name,warm in [('base',False),('warm',True)]}


if __name__=='__main__':
    dest=ROOT/'memory.json'
    require(not dest.exists(),'不覆盖原对照结果')
    body=memory_script()
    with TemporaryDirectory(dir=ROOT,prefix='pure-') as tmp:
        path=Path(tmp)/'memory.ps1'
        path.write_bytes(body)
        rows=[sample(path,warm) for warm in [False,True,True,False]*3]
        require(read(path)==body and list(path.parent.iterdir())==[path],'对照脚本变化或出现多余文件')
    result=dict(scope='pure-memory-only',dispatch_allowed=False,script=sha(body),rows=rows,medians=summarize(rows))
    claim(dest,result)
    print(result['medians'],sha(read(dest)))
