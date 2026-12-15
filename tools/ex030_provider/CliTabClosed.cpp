// 资格构建专用：强制链接 Windows 路径以检查依赖，不调用 Qt 初始化或显示窗口。
#include <cstring>

int tabWindowsBody(int argc,char** argv);

namespace {
int (*volatile linkedBody)(int,char**) = &tabWindowsBody;
}

int main(int argc,char** argv) {
    if (argc!=2 || (std::strcmp(argv[1],"letter-b") && std::strcmp(argv[1],"menu") && std::strcmp(argv[1],"net")))
        return 2;
    return linkedBody ? 33 : 34;
}
