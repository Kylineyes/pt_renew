// 只给固定 Qt 校准器的只读快照使用。每次从指定根新建子树，节点不持有实时 UIA 对象。
using System;
using System.Collections;
using System.Collections.Generic;
using System.Windows;
using System.Windows.Automation;
using E = System.Windows.Automation.AutomationElement;

public sealed class Ex030Node {
    // 仅声明上游 New-OrcaElementRecord 和 Get-OrcaActions 实际使用的属性。
    static readonly AutomationProperty[] Fields = {
        E.ProcessIdProperty, E.NativeWindowHandleProperty, E.RuntimeIdProperty,
        E.AutomationIdProperty, E.ClassNameProperty, E.NameProperty, E.ControlTypeProperty,
        E.LocalizedControlTypeProperty, E.BoundingRectangleProperty, E.IsEnabledProperty,
        E.IsPasswordProperty, E.IsInvokePatternAvailableProperty, E.IsValuePatternAvailableProperty,
        E.IsRangeValuePatternAvailableProperty, E.IsScrollPatternAvailableProperty,
        E.IsExpandCollapsePatternAvailableProperty, E.IsSelectionItemPatternAvailableProperty,
        E.IsTogglePatternAvailableProperty, E.IsScrollItemPatternAvailableProperty,
        ValuePattern.ValueProperty, RangeValuePattern.ValueProperty, RangeValuePattern.IsReadOnlyProperty,
        SelectionItemPattern.IsSelectedProperty, ExpandCollapsePattern.ExpandCollapseStateProperty
    };

    public int[] RuntimeId;
    public int NativeWindowHandle;
    public ControlType ControlType;
    public string LocalizedControlType, Name, AutomationId, ClassName;
    public Rect BoundingRectangle;
    public bool IsEnabled, IsPassword;
    public Ex030Node Current { get { return this; } }
    public readonly List<Ex030Node> Children = new List<Ex030Node>();
    readonly List<AutomationPattern> patterns = new List<AutomationPattern>();
    readonly Dictionary<AutomationPattern, object> values = new Dictionary<AutomationPattern, object>();

    // 兼容原渲染函数所需的只读接口。未提供的模式返回空，不重新访问 UIA。
    public int[] GetRuntimeId() { return RuntimeId; }
    public AutomationPattern[] GetSupportedPatterns() { return patterns.ToArray(); }
    public object GetCurrentPattern(AutomationPattern pattern) {
        object value;
        return values.TryGetValue(pattern, out value) ? value : null;
    }
    public List<Ex030Node> FindAll(TreeScope scope, Condition condition) {
        if (scope != TreeScope.Children || condition != Condition.TrueCondition)
            throw new InvalidOperationException("校准只支持直接子节点遍历");
        return Children;
    }
    public sealed class State {
        public State Current { get { return this; } }
        public object Value;
        public bool IsReadOnly, IsSelected;
        public ExpandCollapseState ExpandCollapseState;
    }
    void Add(AutomationPattern pattern, State state = null) {
        patterns.Add(pattern);
        if (state != null) values.Add(pattern, state);
    }
    static T Required<T>(Hashtable data, AutomationProperty field) {
        var value = data[field.Id];
        if (!(value is T)) throw new InvalidOperationException("缺少校准属性：" + field.ProgrammaticName);
        return (T)value;
    }
    static bool Available(Hashtable data, AutomationProperty field) {
        return data[field.Id] != null && Required<bool>(data, field);
    }
    public static Ex030Node FromFields(Hashtable data, int pid) {
        if (Required<int>(data, E.ProcessIdProperty) != pid) throw new InvalidOperationException("窗口进程改变");
        var n = new Ex030Node {
            RuntimeId = Required<int[]>(data, E.RuntimeIdProperty),
            NativeWindowHandle = (int)(data[E.NativeWindowHandleProperty.Id] ?? 0),
            ControlType = Required<ControlType>(data, E.ControlTypeProperty),
            LocalizedControlType = Required<string>(data, E.LocalizedControlTypeProperty),
            Name = (string)data[E.NameProperty.Id] ?? "",
            ClassName = (string)data[E.ClassNameProperty.Id] ?? "",
            AutomationId = (string)data[E.AutomationIdProperty.Id] ?? "",
            BoundingRectangle = (Rect)(data[E.BoundingRectangleProperty.Id] ?? Rect.Empty),
            IsEnabled = Required<bool>(data, E.IsEnabledProperty),
            IsPassword = Required<bool>(data, E.IsPasswordProperty)
        };
        if (n.RuntimeId.Length == 0 || n.LocalizedControlType.Length == 0)
            throw new InvalidOperationException("窗口节点无标识或角色");
        // 仅校准 Qt 自绘字段，不在缓存转换中调用原生编辑框读值回退。
        if (n.NativeWindowHandle != 0 && (n.ControlType == ControlType.Edit ||
            System.Text.RegularExpressions.Regex.IsMatch(n.ClassName, @"^(?:WindowsForms\d+\.)?(?:Edit|RichEdit\w*)(?:\.|$)",
                System.Text.RegularExpressions.RegexOptions.IgnoreCase)))
            throw new InvalidOperationException("未校准原生编辑控件");
        if (Available(data, E.IsInvokePatternAvailableProperty)) n.Add(InvokePattern.Pattern);
        if (Available(data, E.IsValuePatternAvailableProperty))
            n.Add(ValuePattern.Pattern, new State { Value = Required<string>(data, ValuePattern.ValueProperty) });
        if (Available(data, E.IsRangeValuePatternAvailableProperty))
            n.Add(RangeValuePattern.Pattern, new State { Value = Required<double>(data, RangeValuePattern.ValueProperty),
                IsReadOnly = Required<bool>(data, RangeValuePattern.IsReadOnlyProperty) });
        if (Available(data, E.IsScrollPatternAvailableProperty)) n.Add(ScrollPattern.Pattern);
        if (Available(data, E.IsExpandCollapsePatternAvailableProperty))
            n.Add(ExpandCollapsePattern.Pattern, new State { ExpandCollapseState = Required<ExpandCollapseState>(data, ExpandCollapsePattern.ExpandCollapseStateProperty) });
        if (Available(data, E.IsSelectionItemPatternAvailableProperty))
            n.Add(SelectionItemPattern.Pattern, new State { IsSelected = Required<bool>(data, SelectionItemPattern.IsSelectedProperty) });
        if (Available(data, E.IsTogglePatternAvailableProperty)) n.Add(TogglePattern.Pattern);
        if (Available(data, E.IsScrollItemPatternAvailableProperty)) n.Add(ScrollItemPattern.Pattern);
        return n;
    }

    static Ex030Node Visit(E node, int pid, int depth, int maxDepth, int maxNodes, HashSet<string> ids) {
        if (depth > maxDepth || ids.Count >= maxNodes) throw new InvalidOperationException("校准树超限");
        var data = new Hashtable();
        foreach (var field in Fields) {
            object value = node.GetCachedPropertyValue(field, true);
            if (value != E.NotSupported) data.Add(field.Id, value);
        }
        var result = FromFields(data, pid);
        if (!ids.Add(String.Join(":", result.RuntimeId))) throw new InvalidOperationException("重复运行标识");
        var kids = node.CachedChildren;
        if (kids != null) foreach (E child in kids)
            result.Children.Add(Visit(child, pid, depth + 1, maxDepth, maxNodes, ids));
        return result;
    }
    public static Ex030Node Capture(E root, int pid, int maxDepth, int maxNodes) {
        var request = new CacheRequest { TreeScope = TreeScope.Subtree,
            TreeFilter = Automation.RawViewCondition, AutomationElementMode = AutomationElementMode.None };
        foreach (var field in Fields) request.Add(field);
        return Visit(root.GetUpdatedCache(request), pid, 0, maxDepth, maxNodes, new HashSet<string>());
    }
}
