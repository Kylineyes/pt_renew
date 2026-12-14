"""只为独立首选探针派生批量读取器；冻结输入和原有映像保持只读。"""
from pathlib import Path
import subprocess as sp

from build import TARGET_SHA,checked,replace_once
from guest_runtime import need
from pve_preflight import WAVE
from selection import PROBE,PROBE_SHA


def reader_source(image=PROBE,sha=PROBE_SHA,*,keys=False):
    checked(image,sha)
    code = checked(WAVE/'ex030-cache/Reader.cs',
                   '36edf56a2723fdbb73f2442934092bd790d64c045de452d06d5ff53f7bbdb16a').decode('utf-8-sig')
    code = replace_once(code,'Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"batch.exe")',
                        '@"'+str(image)+'"')
    code = replace_once(code,TARGET_SHA,sha)
    stage = '!new[]{"main","menu","x"}.Contains(args[0])' if keys else 'args[0]!="initial"'
    return replace_once(code,'!new[]{"folded","expanded","loaded","main","menu","x","values"}.Contains(args[0]) || '
                        '!new[]{"batch","current"}.Contains(args[1])',
                        stage+' || args[1]!="batch"').encode('utf-8')


def compile_reader(dest,env,*,keys_source=None,manifest=None):
    base = Path(env['SYSTEMROOT'])/'Microsoft.NET/Framework64/v4.0.30319'
    source = dest/('SelectionReader.cs' if keys_source is None else 'KeyReader.cs')
    image = dest/('select-read.exe' if keys_source is None else 'keys-read.exe')
    need(not image.exists(),'读取器位置已占用')
    with source.open('xb') as out:
        out.write(reader_source() if keys_source is None else keys_source)
    libs = ['WPF/UIAutomationClient','WPF/UIAutomationTypes','WPF/WindowsBase','System.Web.Extensions']
    options = ['/win32manifest:'+str(manifest)] if manifest else []
    sp.run([base/'csc.exe','/nologo','/optimize+','/codepage:65001','/platform:x64',*options,
            *['/r:'+str(base/(lib+'.dll')) for lib in libs],'/out:'+str(image),source],
           env=env,cwd=dest,stdin=sp.DEVNULL,timeout=30,check=True)
