// 固定简体中文 Qt 夹具的内存投影。只消费本次缓存，不访问窗口，不改变 Orca 的请求与快照协议。
public sealed partial class Ex030Node {
    static readonly Dictionary<int,string> Roles = new Dictionary<int,string> {
        {50000,"按钮"},{50003,"组合框"},{50004,"编辑"},{50007,"列表项目"},{50008,"列表"},
        {50009,"菜单"},{50010,"菜单栏"},{50011,"菜单项"},{50014,"滚动条"},{50017,"状态栏"},
        {50018,"选项卡"},{50019,"选项卡项目"},{50020,"文本"},{50025,"自定义"},{50026,"组"},
        {50027,"缩略图"},{50029,"项"},{50032,"窗口"},{50033,"窗格"},{50034,"标头"},
        {50036,"表格"},{50037,"标题栏"}
    };
    static string Clean(string text) {
        return System.Text.RegularExpressions.Regex.Replace(text,@"\s+"," ").Trim();
    }
    string SafeValue() {
        // 与上游相同的敏感属性和词表；遇到敏感节点直接拒绝整棵校准树。
        string haystack = Clean(String.Join(" ", LocalizedControlType, ControlType.ProgrammaticName,
                                             Name, AutomationId, ClassName)).ToLowerInvariant();
        if (IsPassword == true || System.Text.RegularExpressions.Regex.IsMatch(haystack,
            @"password|passcode|secret|one-time code|verification code|(^|[^a-z0-9])pin([^a-z0-9]|$)"))
            throw new InvalidOperationException("不投影敏感节点");
        if (!IsPassword.HasValue) return "";
        var state = (State)GetCurrentPattern(ValuePattern.Pattern);
        string value = state == null ? "" : (string)state.Value;
        if (value.Length > 500) return value.Substring(0,500)+"...";
        if (value.Length != 0) return value;
        var range = (State)GetCurrentPattern(RangeValuePattern.Pattern);
        return range == null ? "" : ((double)range.Value).ToString(System.Globalization.CultureInfo.InvariantCulture);
    }
    string[] Actions() {
        var result = new List<string>();
        foreach (var p in patterns) {
            if (p == InvokePattern.Pattern) result.Add("Invoke");
            else if (p == ValuePattern.Pattern) result.Add("SetValue");
            else if (p == RangeValuePattern.Pattern) {
                if (!((State)values[p]).IsReadOnly && !result.Contains("SetValue")) result.Add("SetValue");
            } else if (p == ScrollPattern.Pattern) result.Add("Scroll");
            else if (p == ExpandCollapsePattern.Pattern) {
                var s = ((State)values[p]).ExpandCollapseState;
                if (s == ExpandCollapseState.Collapsed || s == ExpandCollapseState.PartiallyExpanded) result.Add("Expand");
                if (s == ExpandCollapseState.Expanded || s == ExpandCollapseState.PartiallyExpanded) result.Add("Collapse");
            } else if (p == SelectionItemPattern.Pattern) result.Add("Select");
            else if (p == TogglePattern.Pattern) result.Add("Toggle");
            else if (p == ScrollItemPattern.Pattern) result.Add("ScrollToVisible");
            else throw new InvalidOperationException("未校准的模式");
        }
        return result.ToArray();
    }
    void Project(int depth, double left, double top, List<object> records, List<string> lines) {
        string role;
        if (depth > 64 || records.Count >= 1200 || !Roles.TryGetValue(ControlType.Id,out role) || role != LocalizedControlType)
            throw new InvalidOperationException("树超限或角色不属于本批");
        int index = records.Count;
        string title = String.IsNullOrWhiteSpace(Name) ? AutomationId : Name;
        string value = SafeValue();
        var selected = (State)GetCurrentPattern(SelectionItemPattern.Pattern);
        var actions = Actions();
        var r = BoundingRectangle;
        object frame = null;
        if (!r.IsEmpty && r.Width > 0 && r.Height > 0)
            frame = new { x=r.X-left, y=r.Y-top, width=r.Width, height=r.Height };
        records.Add(new { index, runtimeId=RuntimeId, automationId=AutomationId, name=Name,
            controlType=ControlType.ProgrammaticName, localizedControlType=role, className=ClassName,
            value, isSelected=selected!=null && selected.IsSelected, isDisabled=!IsEnabled,
            nativeWindowHandle=(long)NativeWindowHandle, frame, actions });
        string line = new String('\t',depth)+index+" "+role+(IsEnabled ? "" : " (disabled)");
        string label = Clean(title), clean = Clean(value);
        if (label.Length > 0) line += " "+label;
        if (clean.Length > 0 && !String.Equals(clean,title,StringComparison.OrdinalIgnoreCase)) line += ", Value: "+clean;
        string[] secondary = Array.FindAll(actions,a => a != "Invoke" && a != "ScrollToVisible");
        if (secondary.Length != 0) line += ", Secondary Actions: "+String.Join(", ",secondary);
        lines.Add(line);
        foreach (var child in Children) child.Project(depth+1,left,top,records,lines);
    }
    public object Render(double left, double top) {
        CheckChrome();
        var records = new List<object>();
        var lines = new List<string>();
        Project(0,left,top,records,lines);
        return new { elements=records.ToArray(), lines=lines.ToArray(),
            truncation=new { truncated=false, maxDepthReached=false, maxNodes=1200, maxDepth=64 } };
    }
}
