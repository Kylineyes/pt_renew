// 开发版 Qt 窗口兼容性诊断。只查询原父进程交接的自有目标，不发输入、不枚举其它进程内容。
#define NOMINMAX
#include <windows.h>
#include <UIAutomation.h>
#include <wrl/client.h>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <vector>

namespace {
using Microsoft::WRL::ComPtr;
using Object=QJsonObject;
using Array=QJsonArray;
qint64 now() { LARGE_INTEGER t{}; QueryPerformanceCounter(&t); return t.QuadPart; }
qint64 id(void* h) { return qint64(quintptr(h)); }
Array box(RECT r) { return {int(r.left),int(r.top),int(r.right),int(r.bottom)}; }
struct Failure { int line; HRESULT result; };
#define MUST(expr) do { if (!(expr)) throw Failure{__LINE__,E_FAIL}; } while (false)
#define CALL(expr) do { HRESULT code=(expr); if (FAILED(code)) throw Failure{__LINE__,code}; } while (false)
struct Handle {
    HANDLE h=nullptr;
    ~Handle() { if (h) CloseHandle(h); }
    bool matches(DWORD pid,quint64 birth) const {
        FILETIME a{},b{},c{},d{};
        return h && GetProcessId(h)==pid && WaitForSingleObject(h,0)==WAIT_TIMEOUT
            && GetProcessTimes(h,&a,&b,&c,&d) && ((quint64(a.dwHighDateTime)<<32)|a.dwLowDateTime)==birth;
    }
};
struct Ticket {
    DWORD pid=0,stamp=0,thread=0,parentId=0;
    const QString mode=QDir::current().dirName();
    const bool passive=mode.startsWith("uia-read-");
    const bool canvas=passive || mode.startsWith("uia-canvas-");
    const bool library=canvas && (mode.endsWith("-lib") || mode.endsWith("-libclear"));
    const HWND initial=passive?GetForegroundWindow():nullptr;
    quint64 born=0,parentBorn=0;
    HWND main=nullptr,front=nullptr;
    qint64 deadline=0;
    Handle target,parent;
    void guard() const {
        LASTINPUTINFO input{sizeof(input)};
        MUST(now()<deadline && parent.matches(parentId,parentBorn) && target.matches(pid,born));
        MUST(GetLastInputInfo(&input) && input.dwTime==stamp);
        if (passive) {
            MUST(initial && initial!=main && initial!=front && GetForegroundWindow()==initial);
        } else MUST(GetForegroundWindow()==front);
    }
    void bind(int argc,char** argv,Object& output) {
        DWORD server=0,n=0;
        char data[512]{};
        const auto pipe=GetStdHandle(STD_INPUT_HANDLE);
        MUST(argc==2 && GetNamedPipeServerProcessId(pipe,&server) && ReadFile(pipe,data,sizeof(data),&n,nullptr) && n<sizeof(data));
        const auto fields=QByteArray(data,int(n)).split(':');
        MUST(fields.size()==12 && fields[0]==argv[1] && fields[0].size()==32 && fields[1].toUInt()==GetCurrentProcessId());
        parentId=fields[2].toUInt();parentBorn=fields[3].toULongLong();parent.h=HANDLE(quintptr(fields[4].toULongLong()));
        MUST(server==parentId && parent.matches(parentId,parentBorn));
        pid=fields[5].toUInt();born=fields[6].toULongLong();thread=fields[7].toUInt();
        main=HWND(quintptr(fields[8].toULongLong()));front=HWND(quintptr(fields[9].toULongLong()));
        stamp=fields[10].toUInt();deadline=fields[11].toLongLong();
        MUST(pid && born && thread && main && front && stamp && deadline>now() && deadline-now()<=50000000);
        target.h=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
        guard();
        wchar_t image[4096]{};DWORD count=4096;
        MUST(QueryFullProcessImageNameW(target.h,0,image,&count));
        output={{"nonce",QString::fromLatin1(fields[0])},{"pid",qint64(pid)},{"birth",QString::number(born)},
                {"image",QDir::fromNativeSeparators(QString::fromWCharArray(image))},{"deadline",deadline},
                {"reader",qint64(GetCurrentProcessId())},{"started",now()},{"thread",qint64(thread)}};
    }
};
struct Windows {
    DWORD pid;
    std::vector<HWND> handles;
    static BOOL CALLBACK visit(HWND h,LPARAM context) {
        auto* self=reinterpret_cast<Windows*>(context);
        DWORD owner=0;
        if (IsWindowVisible(h) && GetWindowThreadProcessId(h,&owner) && owner==self->pid) self->handles.push_back(h);
        return TRUE;
    }
};
// 只对本槽已绑定的 Qt 窗口请求取样，文件名不携带动作，全部等待计入原五秒。
void sample(const Ticket& t,int index,const QByteArray& nonce) {
    t.guard();
    const auto prefix=QString("sample-%1").arg(index);
    QFile ask(prefix+".new");
    MUST(ask.open(QIODevice::WriteOnly|QIODevice::NewOnly) && ask.write(nonce)==nonce.size() && ask.flush());
    ask.close();
    MUST(ask.rename(prefix+".ask"));
    QFile ack(prefix+".ack");
    while (!ack.exists()) { t.guard();Sleep(1); }
    MUST(ack.open(QIODevice::ReadOnly) && ack.read(33)==nonce);
    t.guard();
}

Object shellVisibility(const Ticket& t,HWND edit) {
    DWORD pid=0;
    RECT dialog{},field{},intersection{};
    wchar_t cls[64]{};
    MUST(GetWindowThreadProcessId(edit,&pid)==t.thread && pid==t.pid && IsChild(t.front,edit)
         && GetClassNameW(edit,cls,64) && QString::fromWCharArray(cls)=="Edit" && GetDlgCtrlID(edit)==1148);
    MUST(GetWindowRect(t.front,&dialog) && GetWindowRect(edit,&field) && IntersectRect(&intersection,&dialog,&field)
         && EqualRect(&field,&intersection));
    POINT point{field.left+(field.right-field.left)/2,field.top+(field.bottom-field.top)/2};
    MUST(IsWindowVisible(t.front) && !IsIconic(t.front) && IsWindowVisible(edit) && IsWindowEnabled(edit)
         && MonitorFromPoint(point,MONITOR_DEFAULTTONULL) && WindowFromPoint(point)==edit);
    return {{"edit",id(edit)},{"rect",box(field)},{"visible",true},{"centerHit",true},{"minimized",false}};
}
Object native(const Ticket& t) {
    t.guard();
    Windows set{t.pid};
    MUST(EnumWindows(Windows::visit,reinterpret_cast<LPARAM>(&set)));
    MUST(set.handles.size()==(t.main==t.front?1:2));
    Array windows;
    for (HWND h:{t.main,t.front}) {
        if (!windows.empty() && h==t.main) break;
        MUST(std::count(set.handles.begin(),set.handles.end(),h)==1);
        DWORD pid=0;
        RECT rect{};wchar_t name[1024]{},cls[256]{};
        MUST(GetWindowThreadProcessId(h,&pid)==t.thread && pid==t.pid && GetWindowRect(h,&rect));
        MUST(GetWindowTextW(h,name,1024)>0 && GetClassNameW(h,cls,256)>0);
        MUST(GetWindow(h,GW_OWNER)==(h==t.main?nullptr:t.main) && bool(IsWindowEnabled(h))==(h==t.front || t.library));
        windows.append(Object{{"hwnd",id(h)},{"owner",id(GetWindow(h,GW_OWNER))},{"enabled",bool(IsWindowEnabled(h))},
            {"name",QString::fromWCharArray(name)},{"class",QString::fromWCharArray(cls)},{"rect",box(rect)},
            {"dpi",int(GetDpiForWindow(h))}});
    }
    GUITHREADINFO gui{sizeof(gui)};
    if (t.passive) {
        MUST(GetGUIThreadInfo(t.thread,&gui) && !gui.hwndActive && !gui.hwndFocus);
        t.guard();
        return {{"windows",windows},{"front",0},{"focus",0},{"passive",true}};
    }
    MUST(GetGUIThreadInfo(t.thread,&gui) && gui.hwndActive==t.front && gui.hwndFocus
        && (gui.hwndFocus==t.front || IsChild(t.front,gui.hwndFocus)));
    Object result{{"windows",windows},{"front",id(t.front)},{"focus",id(gui.hwndFocus)}};
    if (windows.last().toObject()["class"].toString()=="#32770") result["visibility"]=shellVisibility(t,gui.hwndFocus);
    t.guard();
    return result;
}

// 未提供的属性记 null，不能当作 false。只保存目标字段，不写出普通节点名称。
QJsonValue property(IUIAutomationElement* element,PROPERTYID key) {
    VARIANT v{};
    CALL(element->GetCachedPropertyValueEx(key,TRUE,&v));
    QJsonValue result(QJsonValue::Null);
    if (v.vt==VT_I4) result=int(v.lVal);
    else if (v.vt==VT_BOOL) result=v.boolVal!=VARIANT_FALSE;
    else if (v.vt==VT_BSTR) result=QString::fromWCharArray(v.bstrVal);
    else if (v.vt==(VT_ARRAY|VT_I4)) {
        LONG lo=0,hi=0;
        if (SafeArrayGetDim(v.parray)==1 && SUCCEEDED(SafeArrayGetLBound(v.parray,1,&lo))
                && SUCCEEDED(SafeArrayGetUBound(v.parray,1,&hi)) && hi>=lo && hi-lo<64) {
            Array parts;
            for (LONG i=lo;i<=hi;++i) {
                LONG part=0;
                if (FAILED(SafeArrayGetElement(v.parray,&i,&part))) { parts={};break; }
                parts.append(int(part));
            }
            if (!parts.empty()) result=parts;
        }
    }
    VariantClear(&v);
    return result;
}
// 两种读取分列保留；允许系统默认值的结果永远不能补齐严格读取的空值。
QJsonValue current(IUIAutomationElement* element,PROPERTYID key,bool strict) {
    VARIANT v{};
    CALL(element->GetCurrentPropertyValueEx(key,strict,&v));
    QJsonValue result(QJsonValue::Null);
    if (v.vt==VT_BOOL) result=v.boolVal!=VARIANT_FALSE;
    if (v.vt==VT_I4) result=int(v.lVal);
    VariantClear(&v);
    return result;
}
struct Tree {
    const Ticket& ticket;
    bool shell=false,modal=false,netState=false;
    int count=0,maxDepth=0;
    Array nodes;
    void walk(IUIAutomationElement* item,int depth) {
        MUST(++count<=(shell?256:2048) && depth<=(shell?8:16));
        if (count%64==1) ticket.guard();
        maxDepth=std::max(depth,maxDepth);
        int pid=0,type=0;
        CALL(item->get_CachedProcessId(&pid));CALL(item->get_CachedControlType(&type));
        MUST(DWORD(pid)==ticket.pid);
        const auto nameId=property(item,UIA_AutomationIdPropertyId);
        const auto focus=property(item,UIA_HasKeyboardFocusPropertyId);
        const auto name=nameId.toString().section('.',-1);
        const bool filename=shell && nameId.toString()=="1148" && type==UIA_EditControlTypeId;
        const bool fileButton=shell && (nameId.toString()=="1" || nameId.toString()=="2") && type==UIA_ButtonControlTypeId;
        const bool field=netState && (name=="netlistStatus" || name=="netlistDetails" || name=="fileInfoText"
                                     || name=="netlistClear" || name=="netlistSearch" || name=="boardCanvas");
        const bool area=ticket.canvas && (name=="boardCanvas" || name=="libraryPreview");
        if (!depth || field || area || filename || fileButton || (!shell && (focus.toBool() || name=="boardCanvas" || name=="netlistOpen"
                || name=="copperAnalyze" || (ticket.main!=ticket.front && type==UIA_ButtonControlTypeId && depth<=5)))) {
            RECT rect{};UIA_HWND hwnd{};
            CALL(item->get_CachedBoundingRectangle(&rect));CALL(item->get_CachedNativeWindowHandle(&hwnd));
            Object row{{"depth",depth},{"runtime",property(item,UIA_RuntimeIdPropertyId)},{"hwnd",id(hwnd)},{"type",type},{"id",nameId},{"focus",focus},
                {"name",property(item,UIA_NamePropertyId)},{"class",property(item,UIA_ClassNamePropertyId)},
                {"enabled",property(item,UIA_IsEnabledPropertyId)},{"offscreen",property(item,UIA_IsOffscreenPropertyId)},
                {"modal",property(item,UIA_WindowIsModalPropertyId)},{"state",property(item,UIA_LegacyIAccessibleStatePropertyId)},
                {"rect",box(rect)}};
            if (modal && (!depth || filename || type==UIA_ButtonControlTypeId)) {
                ticket.guard();
                row["currentOffscreen"]=current(item,UIA_IsOffscreenPropertyId,true);
                row["fallbackOffscreen"]=current(item,UIA_IsOffscreenPropertyId,false);
                row["currentState"]=current(item,UIA_LegacyIAccessibleStatePropertyId,true);
            }
            if (area) row["description"]=property(item,UIA_FullDescriptionPropertyId);
            if (field || area) {
                row["value"]=property(item,UIA_ValueValuePropertyId);
                row["readOnly"]=property(item,UIA_ValueIsReadOnlyPropertyId);
                row["legacyValue"]=property(item,UIA_LegacyIAccessibleValuePropertyId);
                row["help"]=property(item,UIA_HelpTextPropertyId);
            }
            if (filename) {
                const auto value=property(item,UIA_ValueValuePropertyId);
                MUST(value.isString() && value.toString().isEmpty());
                row["value"]=value;
                row["readOnly"]=property(item,UIA_ValueIsReadOnlyPropertyId);
            }
            nodes.append(row);
        }
        ComPtr<IUIAutomationElementArray> children;
        CALL(item->GetCachedChildren(&children));
        if (!children) return;
        int size=0;CALL(children->get_Length(&size));
        for (int i=0;i<size;++i) {
            ComPtr<IUIAutomationElement> child;
            CALL(children->GetElement(i,&child));MUST(child);
            walk(child.Get(),depth+1);
        }
    }
};
void observe(const Ticket& t,Object& output) {
    ComPtr<IUIAutomation> uia;
    CALL(CoCreateInstance(__uuidof(CUIAutomation),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&uia)));
    ComPtr<IUIAutomationCacheRequest> cache;
    CALL(uia->CreateCacheRequest(&cache));
    CALL(cache->put_TreeScope(TreeScope_Subtree));
    CALL(cache->put_AutomationElementMode(AutomationElementMode_None));
    ComPtr<IUIAutomationCondition> raw;
    CALL(uia->get_RawViewCondition(&raw));CALL(cache->put_TreeFilter(raw.Get()));
    for (auto key:{UIA_RuntimeIdPropertyId,UIA_ProcessIdPropertyId,UIA_ControlTypePropertyId,UIA_NamePropertyId,UIA_ClassNamePropertyId,
            UIA_AutomationIdPropertyId,UIA_BoundingRectanglePropertyId,UIA_NativeWindowHandlePropertyId,
            UIA_HasKeyboardFocusPropertyId,UIA_IsEnabledPropertyId,UIA_IsOffscreenPropertyId,
            UIA_WindowIsModalPropertyId,UIA_LegacyIAccessibleStatePropertyId}) CALL(cache->AddProperty(key));
    ComPtr<IUIAutomationCacheRequest> focusCache;
    CALL(uia->CreateCacheRequest(&focusCache));
    CALL(focusCache->AddProperty(UIA_ProcessIdPropertyId));
    CALL(focusCache->AddProperty(UIA_RuntimeIdPropertyId));
    auto focused=[&]() {
        t.guard();
        ComPtr<IUIAutomationElement> element;
        if (t.passive) return QJsonValue(QJsonValue::Null); // 不查询其它进程的焦点对象
        CALL(uia->GetFocusedElementBuildCache(focusCache.Get(),&element));MUST(element);
        int pid=0;CALL(element->get_CachedProcessId(&pid));MUST(DWORD(pid)==t.pid);
        return property(element.Get(),UIA_RuntimeIdPropertyId);
    };
    if (t.canvas) {
        MUST(t.library==(t.main!=t.front));
        for (auto key:{UIA_FullDescriptionPropertyId,UIA_HelpTextPropertyId,UIA_ValueValuePropertyId,
                       UIA_LegacyIAccessibleValuePropertyId,UIA_ValueIsReadOnlyPropertyId}) CALL(cache->AddProperty(key));
    }
    ComPtr<IUIAutomationCacheRequest> modalCache,shellCache;
    CALL(cache->Clone(&modalCache));
    CALL(modalCache->put_AutomationElementMode(AutomationElementMode_Full));
    CALL(modalCache->Clone(&shellCache));
    CALL(shellCache->AddProperty(UIA_ValueValuePropertyId));
    CALL(shellCache->AddProperty(UIA_ValueIsReadOnlyPropertyId));
    const bool netState=QDir::current().dirName().startsWith("uia-state-");
    if (netState) {
        MUST(t.main==t.front);
        for (auto key:{UIA_ValueValuePropertyId,UIA_ValueIsReadOnlyPropertyId,
                       UIA_LegacyIAccessibleValuePropertyId,UIA_HelpTextPropertyId}) CALL(cache->AddProperty(key));
    }
    const auto before=native(t);
    output["native"]=before;
    Array rounds,timings;
    for (int i=0;i<2;++i) {
        const auto focus=focused();
        Array windows;
        for (HWND h:{t.main,t.front}) {
            if (!windows.empty() && h==t.main) break;
            t.guard();
            ComPtr<IUIAutomationElement> root;
            const bool modal=h!=t.main && !t.library;
            const bool shell=modal && before["windows"].toArray().last().toObject()["class"].toString()=="#32770";
            const auto nonce=output["nonce"].toString().toLatin1();
            if (netState || (modal && !shell) || (t.canvas && h==t.main)) sample(t,i*2,nonce);
            const auto begin=now();
            auto* request=shell?shellCache.Get():(modal?modalCache.Get():cache.Get());
            CALL(uia->ElementFromHandleBuildCache(h,request,&root));MUST(root);
            const auto cached=now();
            Tree tree{t,shell,modal,netState};tree.walk(root.Get(),0);
            const auto walked=now();
            if (netState || (modal && !shell) || (t.canvas && h==t.front)) sample(t,i*2+1,nonce);
            timings.append(Object{{"hwnd",id(h)},{"begin",begin},{"cached",cached},{"walked",walked}});
            output["timings"]=timings;
            windows.append(Object{{"hwnd",id(h)},{"count",tree.count},{"depth",tree.maxDepth},{"nodes",tree.nodes}});
            MUST(native(t)==before);
        }
        rounds.append(Object{{"windows",windows},{"focus",focus},{"after",focused()}});
        output["rounds"]=rounds;
        // 独立负对照只完成第一轮；保存部分原件并按非零退出，不伪造第二轮。
        const auto mode=QDir::current().dirName();
        if (mode=="uia-abort" || mode=="native-net-abort") {
            output["interrupted"]=true;
            return;
        }
    }
    output["same"]=rounds[0]==rounds[1];
}
}

int main(int argc,char** argv) {
    Ticket ticket;Object output;
    HRESULT init=E_FAIL;
    DPI_AWARENESS_CONTEXT saved=nullptr;
    int code=0;
    try {
        ticket.bind(argc,argv,output);
        saved=SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);MUST(saved);
        init=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);CALL(init);
        observe(ticket,output);
        ticket.guard();
        if (output.value("interrupted").toBool()) code=6;
    } catch (Failure f) {
        if (output.isEmpty()) return 2;
        output["失败行"]=f.line;output["HRESULT"]=int(f.result);code=3;
    }
    if (SUCCEEDED(init)) { CoUninitialize();output["uninitialized"]=true;output["initialized"]=int(init); }
    if (saved) {
        const auto previous=SetThreadDpiAwarenessContext(saved);
        const bool restored=previous && AreDpiAwarenessContextsEqual(GetThreadDpiAwarenessContext(),saved);
        output["restored"]=restored;
        if (!restored) code=4;
    }
    output["finished"]=now();
    // 负对照在实际采集、释放 COM 和恢复 DPI 后丢弃结果。只留故障标记，绝不作为 UIA 回执。
    const auto mode=QDir::current().dirName();
    if (code==0 && (mode=="native-loss-empty" || mode=="native-loss-error" || mode=="native-loss-timeout")) {
        if (!output.value("same").toBool() || output.value("rounds").toArray().size()!=2) return 8;
        const Object fault{{"mode",mode},{"nonce",output.value("nonce")},{"reader",output.value("reader")},
                           {"pid",output.value("pid")},{"deadline",ticket.deadline},{"finished",output.value("finished")}};
        QFile marker("fault.json");
        const auto bytes=QJsonDocument(fault).toJson(QJsonDocument::Compact);
        if (!marker.open(QIODevice::WriteOnly|QIODevice::NewOnly) || marker.write(bytes)!=bytes.size() || !marker.flush()) return 5;
        marker.close();
        if (mode=="native-loss-empty") return 0;
        if (mode=="native-loss-error") return 7;
        // 此时不再触碰 GUI。让原等待真实超时，有界自退仅供创建者回收。
        const auto remaining=ticket.deadline+2500000-now();
        if (remaining>0) Sleep(DWORD(remaining/10000+1));
        return 8;
    }
    QFile result("uia.json");
    const auto bytes=QJsonDocument(output).toJson(QJsonDocument::Compact);
    if (!result.open(QIODevice::WriteOnly|QIODevice::NewOnly) || result.write(bytes)!=bytes.size() || !result.flush()) return 5;
    return code;
}
