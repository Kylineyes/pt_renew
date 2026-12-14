// 与 Python 的 QueryPerformanceCounter 同源，保留原始整数，不从墙钟换算。
#include <windows.h>
#include <node_api.h>

static napi_value tick(napi_env env, napi_callback_info) {
    LARGE_INTEGER counter{};
    napi_value value{};
    if (!QueryPerformanceCounter(&counter) || counter.QuadPart <= 0 ||
        counter.QuadPart > 9007199254740991LL ||
        napi_create_int64(env, counter.QuadPart, &value) != napi_ok) {
        napi_throw_error(env, nullptr, "无法读取本机性能计数器");
        return nullptr;
    }
    return value;
}

NAPI_MODULE_INIT() {
    napi_value fn{};
    if (napi_create_function(env, "tick", NAPI_AUTO_LENGTH, tick, nullptr, &fn) != napi_ok)
        return nullptr;
    return fn;
}
