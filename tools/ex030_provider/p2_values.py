"""P2 原框字段校准。只写 X=20、Y=15 各一次；两次写之间单独投递 Tab。"""
from build import ROOT,replace_once
from guest_runtime import digest,need
from p2_reader import reader_source
from read_build import HERE

EXE = ROOT/'build/ex030-p2-values/keys.exe'
SHA = '57169729f5115a03973d111621584e0c569d3fb91fd3103d11dae933f2bbf8c1'
WRITES = {'set-x':('X','20'),'set-y':('Y','15')}
ROUTE = (('m','main','menu'),('t','menu','x'),('set-x','x','filled'),('tab','filled','y'),('set-y','y','values'))
STEPS = [(action,stage,2+2*i) for i,(action,stage,_) in enumerate(ROUTE)]
NEXT = {action:target for action,_,target in ROUTE}
# 焦点、X、Y、Qt 键事件数、字段变化次数
STATES = {'main':('canvas','','',0,0),'menu':('canvas','','',2,0),'x':('x','0','0',4,0),
          'filled':('x','20','0',4,1),'y':('y','20','0',6,1),'values':('y','20','15',6,2)}


def value_reader():
    return replace_once(reader_source(EXE,SHA,keys=True).decode(),'{"main","menu","x"}',
                        '{"main","menu","x","filled","y"}').encode()


def value_targets(dest):
    need(digest(EXE)==SHA and (dest/'KeyReader.cs').read_bytes()==value_reader(),'字段探针或读取器源码改变')
    return dict(probe=SHA,reader=digest(dest/'keys-read.exe'),reader_source=digest(dest/'KeyReader.cs'))


def value_cli(src):
    start = src.index("  if (argv[10] === '--full-tree' && argv[1] === 'click'")
    end = src.index("  throw new Error('不是限定的首次选线或键盘参数')",start)
    return replace_once(src,src[start:end],"""  if (argv[10] === '--full-tree' && process.env.EX030_KEYS === 'values' && !process.env.EX030_SELECT) {
    if (argv[1] === 'press-key' && argv[11] === '--key' && ['m','t','tab'].includes(argv[12]) &&
        argv.length === 13) return argv
    if (argv[1] === 'set-value' && argv[11] === '--element-index' && /^[1-9][0-9]*$/.test(argv[12]) &&
        argv[13] === '--value' && ['20','15'].includes(argv[14]) && argv.length === 15) return argv
  }
""")


def value_script(image=EXE,sha=SHA):
    from p2_keys import key_script
    text = key_script(image,sha).decode('utf-8-sig')
    for old,new in [
        ('if (key=="tab")','if (key=="tab" || key=="set-x" || key=="set-y")'),
        ("$env:EX030_KEYS -ceq 'm-t-tab')", """$env:EX030_KEYS -ceq 'values')
    $caps.supports.actions.setValue = $caps.supports.actions.pressKey"""),
        ("$i -ge 3 -or !$s -or $env:EX030_PROBE_ONLY -or $env:EX030_KEYS -cne 'm-t-tab'",
         "$i -notin @(0,1,3) -or !$s -or $env:EX030_PROBE_ONLY -or $env:EX030_KEYS -cne 'values'"),
        ("@('m','t','tab')[$i]", "@('m','t',$null,'tab')[$i]"),
        ("} elseif ($i -eq 2) { $focusId = 'QApplication.moveTrackDialog.moveDeltaX' }", """} elseif ($i -eq 3) {
        $null = Get-MoveField $s 'X' '20'
        $null = Get-MoveField $s 'Y' '0'
        $focusId = 'QApplication.moveTrackDialog.moveDeltaX'
    }"""),
        ('function Invoke-OrcaOperation($Operation) {',(HERE/'values.ps1').read_text('utf-8')+"""
function Invoke-OrcaOperation($Operation) {
    if ($Operation.tool -ceq 'set_value') { return Invoke-CalibrationValue $Operation }"""),
    ]:
        text = replace_once(text,old,new)
    return text.encode('utf-8-sig')


def check_writes(qt,n):
    writes = qt['writes']
    need(len(writes)==n and len(qt['keys'])>=(0,4,6)[n],'字段事件数量不符')
    for item,(axis,value),count in zip(writes,list(WRITES.values())[:n],(4,6)[:n],strict=True):
        ms = item['ms']
        need(type(ms) is int and qt['keys'][count-1]['ms']<=ms<=qt['ms'] and
             (count!=4 or len(qt['keys'])<=4 or ms<qt['keys'][4]['ms']) and
             item==dict(field=axis.lower(),before=axis.lower(),keyCount=count,value=value,ms=ms),
             '字段值、次序或焦点变化')


def check_write_log(records):
    last = records[-1]
    check_writes(last,2)
    prior = 0
    for row in records:
        current = len(row['writes'])
        need(prior<=current<=prior+1 and row['writes']==last['writes'][:current] and
             row['keyCount']==len(row['keys']) and row['pid']==last['pid'] and row['thread']==last['thread'] and
             row['main']==last['main'],'字段历史回退、跳步或窗口变化')
        if current!=prior:
            item = last['writes'][prior]
            need(not row['ready'] and row['focus']==row['phase']==item['field'] and
                 row['keyCount']==item['keyCount'] and row['ms']>=item['ms'] and row['move'] and
                 (row['x'],row['y'])==('20','0' if current==1 else '15'),'缺字段变化的原始信号')
        prior = current


def fields(snap,qt):
    elements = snap['elements']
    need(len(elements)==len(snap['treeLines'])==13 and snap['windowId']==int(qt['other']) and
         snap['windowTitle']=='移动所选自由走线' and snap['truncation']['truncated'] is False,'不是完整移动框')
    result = {}
    for axis in ('X','Y'):
        matches = [e for e in elements if e['automationId']=='QApplication.moveTrackDialog.moveDelta'+axis]
        need(len(matches)==1,'移动字段缺失或重复')
        item = matches[0]
        index,value = item['index'],qt[axis.lower()]
        need(type(index) is int and 0<index<len(elements) and elements[index] is item and
             item['className']=='QLineEdit' and item['controlType']=='ControlType.Edit' and
             item['isDisabled'] is False and item['value']==value and 'SetValue' in item['actions'] and
             item['runtimeId'] and item['frame'] and snap['treeLines'][index]==
             f"\t{index} 编辑 {item['name']}, Value: {value}, Secondary Actions: SetValue",'字段记录或回读值不符')
        result[axis] = item
    need(result['X']['runtimeId']!=result['Y']['runtimeId'],'字段身份重复')
    return result


def check_continuity(previous,snap,qt):
    # 只跨代核对运行标识，不带入先前的元素索引。
    if qt['phase'] not in ('x','filled','y','values'):
        return None
    current = {axis:item['runtimeId'] for axis,item in fields(snap,qt).items()}
    need((previous is None if qt['phase']=='x' else current==previous),'移动框两个读数之间字段身份改变')
    return current


def binding(action,snap,qt):
    if action not in WRITES:
        return None,dict(key=action),'computer.pressKey'
    axis,value = WRITES[action]
    need(qt['phase']==qt['focus']==axis.lower() and qt[qt['focus']]=='0','写入目标非初值焦点')
    item = fields(snap,qt)[axis]
    return (item['index'],value),dict(element=item,value=value),'computer.setValue'


def check_transition(audit,action,snap,req,res,cli,runtime,before,post,n,*,chain=False):
    from p2_keys import check_key_receipt,check_response
    a,b = before['qt'],post['qt']
    need((action,a['phase'],n-1-(2 if chain else 0)) in STEPS and b['phase']==NEXT[action],'字段动作或后验阶段不符')
    if action in WRITES:
        _,extra,_ = binding(action,snap,a)
        need(audit.eq(req,dict(requestId=n,app='pid:'+str(a['pid']),tool='set_value',windowId=before['hwnd'],
                               windowBounds=None,noScreenshot=True,restoreWindow=False,**extra)),'原字段请求不符')
        meta = dict(path='accessibility',actionName='setValue',fallbackReason=None,delivery='foreground')
        verified = dict(meta,verification=dict(state='verified',property='value'))
        check_response(audit,snap,res,cli,runtime,n,meta,verified)
        need(before['stamp']==post['stamp'] and before['windows']==post['windows'] and a['ms']<b['ms'] and
             a['keys']==b['keys'] and a['writes']==b['writes'][:-1] and b['writes'][-1]['ms']>=a['ms'] and
             a['thread']==b['thread'] and a['focus']==b['focus'],'写入时原框、输入或字段事件变化')
    else:
        check_key_receipt(audit,action,snap,req,res,cli,runtime,before,post,n)
        need(a['writes']==b['writes'],'按键改变了字段')
    if action in WRITES or action=='tab':
        old,new = fields(snap,a),fields(res['snapshot'],b)
        for axis in old:
            need(audit.eq(new[axis],dict(old[axis],value=b[axis.lower()])), '原框字段身份或位置改变')
