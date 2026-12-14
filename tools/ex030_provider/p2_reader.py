"""只为独立首选探针派生批量读取器；冻结输入和原有映像保持只读。"""
from pathlib import Path
import subprocess as sp

from build import TARGET_SHA,checked,replace_once
from guest_runtime import need
from pve_preflight import WAVE
from selection import PROBE,PROBE_SHA


def reader_source():
    checked(PROBE,PROBE_SHA)
    code = checked(WAVE/'ex030-cache/Reader.cs',
                   '36edf56a2723fdbb73f2442934092bd790d64c045de452d06d5ff53f7bbdb16a').decode('utf-8-sig')
    code = replace_once(code,'Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"batch.exe")',
                        '@"'+str(PROBE)+'"')
    code = replace_once(code,TARGET_SHA,PROBE_SHA)
    return replace_once(code,'!new[]{"folded","expanded","loaded","main","menu","x","values"}.Contains(args[0]) || '
                        '!new[]{"batch","current"}.Contains(args[1])',
                        'args[0]!="initial" || args[1]!="batch"').encode('utf-8')


def compile_reader(dest,env):
    base = Path(env['SYSTEMROOT'])/'Microsoft.NET/Framework64/v4.0.30319'
    source = dest/'SelectionReader.cs'
    image = dest/'select-read.exe'
    need(not image.exists(),'读取器位置已占用')
    with source.open('xb') as out:
        out.write(reader_source())
    libs = ['WPF/UIAutomationClient','WPF/UIAutomationTypes','WPF/WindowsBase','System.Web.Extensions']
    sp.run([base/'csc.exe','/nologo','/optimize+','/codepage:65001','/platform:x64',
            *['/r:'+str(base/(lib+'.dll')) for lib in libs],'/out:'+str(image),source],
           env=env,cwd=dest,stdin=sp.DEVNULL,timeout=30,check=True)
