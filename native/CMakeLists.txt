cmake_minimum_required(VERSION 3.16)
project(bili C CXX)

set(CMAKE_C_STANDARD 11)

# CFLAGS 逐字固化（C-03 / gang.txt §6.2）。只在 CMake 定义一次，shell 层不再拼接。
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -Os -mcpu=cortex-a7 -mfpu=neon-vfpv4 -mfloat-abi=hard -fPIC -fvisibility=hidden -ffunction-sections -fdata-sections")
set(CMAKE_CXX_FLAGS "${CMAKE_C_FLAGS} -fno-exceptions -fno-rtti")
add_compile_definitions(NDEBUG=1)

# QuickJS 头（由 tools/build_so.sh 以 -DQJS_INC=<path> 传入；C-03 / C-11）
if(DEFINED QJS_INC AND EXISTS "${QJS_INC}/quickjs.h")
    include_directories("${QJS_INC}")
    message(STATUS "QuickJS include: ${QJS_INC}")
else()
    message(STATUS "QuickJS include: 未提供（T0 空壳不需要，T1.1 起必须提供）")
endif()

add_library(jsapi_bili SHARED
    bridge/bridge.c)

set_target_properties(jsapi_bili PROPERTIES
    OUTPUT_NAME "jsapi_bili_1001"
    PREFIX "lib"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/../out")

# 符号隔离（C-16）：gc-sections + 隐藏三方静态库符号 + 只导出 map 中列出的符号
target_link_options(jsapi_bili PRIVATE
    -Wl,--gc-sections
    -Wl,--exclude-libs,ALL
    -Wl,--version-script=${CMAKE_SOURCE_DIR}/exports.map)

# 基础系统库。注意（D-07）：本工具链的 sysroot 不含 zlib / OpenSSL，
# 因此 T0 空壳不链 z / crypto；这两者按 C-17 在 T0.6 以设备动态库方式接入。
target_link_libraries(jsapi_bili PRIVATE pthread m dl)
