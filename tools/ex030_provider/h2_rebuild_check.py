"""从原无窗核验器派生新版独立持有者；不生成或调用可见入口。"""
from pathlib import Path
import sys

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
from h2_rebuild import locations, verify, save
from h2_candidate import pinned, sha
from build import replace_once

VERSION='renew1'
PIN='82aec28997fc244c41674afaa899d953c481c168e2d8e52076872ad3938b64d2'
ORIGINAL='a57abffc1b4d79e93fecc9a11cfff8b0cc0bd4a3509a48a6ba7856b7cb904269'


def source():
    template=pinned(HERE/'h2_entry_check.py',ORIGINAL).decode('utf8')
    template=replace_once(template,'sys.path.insert(0,str(SELF.parent))',f'sys.path.insert(0,{str(HERE)!r})')
    template=replace_once(template,'from h2_entry_build import CHECK, ROUTE, holder_image, locations, verify',
        '''from h2_entry_build import CHECK, ROUTE, holder_image
from h2_rebuild import locations, inventory

def verify(version,pin):
    out,ev=locations(version)
    data=parse(pinned(ev/'manifest.json',pin))
    require(data['dispatch_allowed'] is False and inventory(out,ev)==data,'无窗候选变化')
    return data''')
    template=replace_once(template,"VERSION = 'v1'",f'VERSION = {VERSION!r}')
    template=replace_once(template,'552879f0f06b4b5ec71e97681bb7d1e70b2886d73e985812bf7ff42b5142e1c2',PIN)
    return template.encode('utf8')


if __name__=='__main__':
    verify(VERSION,PIN)
    _,ev=locations(VERSION)
    code=source()
    save(ev/'checker.py',code)
    print('仅生成无窗核验器',sha(code))
