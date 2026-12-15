// 固定原创建者的 QPC。仅资格握手可不设起点，不能借其投递。
public static class H2Budget {
    private static long origin;
    public static bool Initialize(long start) {
        long now=System.Diagnostics.Stopwatch.GetTimestamp();
        if (System.Diagnostics.Stopwatch.Frequency!=10000000 || start<=0 || now<start || now-start>=3000000000L)
            return false;
        return System.Threading.Interlocked.CompareExchange(ref origin,start,0)==0;
    }
    public static bool Frame(int n,long now) {
        return n>=1 && n<=26 && origin>0 && origin<=now &&
            now-origin < (n==1 ? 3000000000L : n<21 ? 10800000000L : 15000000000L);
    }
    public static bool Issue(long start,long now,bool finish) {
        return start>=origin && now>=start && now-start<5000000L && Frame(finish ? 21 : 2,now);
    }
}
