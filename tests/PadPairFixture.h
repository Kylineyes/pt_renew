#pragma once
#include <QByteArray>

namespace pt::test {
// 全部为本项目合成输入；无原软件或用户板图内容。混合换行与 DOS 尾用于逐字节只读核对。
inline QByteArray padPairBoard() {
    QByteArray bytes="PCB FILE 4\r\nFT\n0 0 2000 0 8 11\nFT\n2000 0 2000 1400 8 11\n"
        "FT\n2000 1400 0 1400 8 11\nFT\n0 1400 0 0 8 11\n";
    for (int i=0;i<5;++i) {
        const auto x=QByteArray::number(i<3 ? 300+i*600 : 900+(i-3)*600),y=QByteArray::number(i<3 ? 500 : 1000);
        bytes+="COMP\nU"+QByteArray::number(i+1)+"\nPAIR\nX\n"+x+' '+y+" 10 0 1 7\n"+x+' '+y+" 10 0 1 7\n"
            +x+' '+y+" 2 2 2\nCP\n"+x+' '+y+" 100 100 2 0 0 1\n1\nENDCOMP\n";
    }
    return bytes+"ENDPCB\r\n\x1a";
}
inline QByteArray routePreviewBoard(bool nonGrid=false) {
    auto bytes=padPairBoard();
    if (nonGrid) bytes.replace("900 500", "913 537");
    return bytes;
}
inline QByteArray routeRuleBoard(const QByteArray& scenario) {
    auto bytes=padPairBoard();
    QByteArray records;
    if (scenario=="middle" || scenario=="hidden-via") {
        if (scenario=="middle") records="FT\n600 500 900 1000 20 1\n";
        else {
            bytes.replace("900 1000 100 100 2 0 0 1","900 1000 100 100 2 20 0 13");
            records="FV\n600 500 40 20\nFT\n600 500 900 1000 20 6\n";
        }
    }
    if (scenario=="third") bytes.replace("1500 500","600 500");
    if (scenario=="unowned") records="FT\n600 500 700 500 20 1\n";
    if (scenario=="keepout") records="FF\n550 490 650 510 12\n";
    bytes.replace("ENDPCB",records+"ENDPCB");return bytes;
}
inline QByteArray trackContinueBoard(int layer=1) {
    auto bytes=padPairBoard();
    if (layer==6) bytes.replace("100 100 2 0 0 1","100 100 2 0 0 6");
    bytes.replace("ENDPCB","FT\n300 500 600 500 12 "+QByteArray::number(layer)+"\nENDPCB");
    return bytes;
}
inline QByteArray padPairNet() { return "(\nA\nU1-1\nU2-1\nU3-1\n)\n(\nB\nU4-1\nU5-1\n)\n"; }
inline QByteArray manualSequenceNet(bool same=false) {
    return same ? QByteArray("(\nA\nU1-1\nU2-1\nU3-1\nU4-1\nU5-1\n)\n") : padPairNet();
}
}
