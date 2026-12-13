#pragma once

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QTemporaryDir>
#include <memory>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace pt::test {
#ifdef Q_OS_WIN
// Qt 的文件框显式使用 NativeFormat。只在本测试进程内把 HKCU 映射到新建的私有文件，
// 不能依赖 TEMP 或 QSettings::setDefaultFormat 隔离 Windows 注册表。
class TestRegistry final {
public:
    bool initialize() {
        if (!directory.isValid()) return false;
        const auto path = QDir::toNativeSeparators(directory.filePath("settings.hiv")).toStdWString();
        if (RegLoadAppKeyW(path.c_str(), &hive, KEY_ALL_ACCESS, REG_PROCESS_APPKEY, 0) != ERROR_SUCCESS)
            return false;
        // 先在私有句柄下创建唯一空子键，再从进程映射读取；验证失败时不创建 QApplication。
        const auto marker = QFileInfo(directory.path()).fileName().toStdWString();
        HKEY key = nullptr;
        if (RegCreateKeyExW(hive, marker.c_str(), 0, nullptr, 0, KEY_READ, nullptr, &key, nullptr) != ERROR_SUCCESS)
            return false;
        RegCloseKey(key);
        redirected = RegOverridePredefKey(HKEY_CURRENT_USER, hive) == ERROR_SUCCESS;
        if (!redirected || RegOpenKeyExW(HKEY_CURRENT_USER, marker.c_str(), 0, KEY_READ, &key) != ERROR_SUCCESS)
            return false;
        RegCloseKey(key);
        return true;
    }
    bool hasFileDialogSettings() const {
        DWORD bytes = 0;
        return RegGetValueW(hive, LR"(Software\QtProject\OrganizationDefaults\FileDialog)", L"lastVisited",
                            RRF_RT_REG_SZ, nullptr, nullptr, &bytes) == ERROR_SUCCESS && bytes > 0;
    }
    ~TestRegistry() {
        if (redirected) RegOverridePredefKey(HKEY_CURRENT_USER, nullptr);
        if (hive) RegCloseKey(hive);
    }
private:
    QTemporaryDir directory;
    HKEY hive = nullptr;
    bool redirected = false;
};
#endif

// 四组文件框测试都需要 Qt 子控件。应用必须在私有设置就绪后构造，并在解除映射前析构。
class FileDialogTestEnvironment final {
public:
    bool initialize(int& argc, char** argv) {
#ifdef Q_OS_WIN
        if (!registry.initialize()) {
            qCritical("无法隔离测试进程的用户设置，停止测试");
            return false;
        }
#endif
        QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
        application = std::make_unique<QApplication>(argc, argv);
        return true;
    }
#ifdef Q_OS_WIN
    bool hasFileDialogSettings() const { return registry.hasFileDialogSettings(); }
#endif
private:
#ifdef Q_OS_WIN
    TestRegistry registry;
#endif
    std::unique_ptr<QApplication> application;
};
}
