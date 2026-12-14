// 只检查本次已取到的缓存。拒绝时只给出类型、模式和计数，不导出标识、名称、值或快照。
public sealed partial class Ex030Node {
    static void Profile(E node, int pid, int depth, int maxDepth, int maxNodes,
                        ref int count, SortedDictionary<string,int> missing) {
        if (++count > maxNodes || depth > maxDepth || (int)node.GetCachedPropertyValue(E.ProcessIdProperty,true) != pid)
            throw new InvalidOperationException("缓存诊断范围不符");
        if (node.GetCachedPropertyValue(E.IsPasswordProperty,true) == E.NotSupported) {
            var type = (ControlType)node.GetCachedPropertyValue(E.ControlTypeProperty,true);
            string key = type.Id.ToString();
            if (true.Equals(node.GetCachedPropertyValue(E.IsValuePatternAvailableProperty,true))) key += "V";
            if (true.Equals(node.GetCachedPropertyValue(E.IsRangeValuePatternAvailableProperty,true))) key += "R";
            if (true.Equals(node.GetCachedPropertyValue(E.IsTextPatternAvailableProperty,true))) key += "T";
            int n;
            missing.TryGetValue(key,out n);
            missing[key] = n+1;
        }
        var kids = node.CachedChildren;
        if (kids != null) foreach (E child in kids)
            Profile(child,pid,depth+1,maxDepth,maxNodes,ref count,missing);
    }
    static Ex030Node ReadCached(E root, int pid, int maxDepth, int maxNodes) {
        var missing = new SortedDictionary<string,int>();
        int count = 0;
        Profile(root,pid,0,maxDepth,maxNodes,ref count,missing);
        if (missing.Count != 0) {
            var parts = new List<string>();
            foreach (var item in missing) parts.Add(item.Key+":"+item.Value);
            throw new InvalidOperationException("缺少 IsPasswordProperty，总数="+count+"，类型="+String.Join(",",parts));
        }
        return Visit(root,pid,0,maxDepth,maxNodes,new HashSet<string>());
    }
}
