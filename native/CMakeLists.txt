cmake_minimum_required(VERSION 3.16)
project(bili C CXX)

set(CMAKE_C_STANDARD 11)

# CFLAGS 逐字固化（C-03 / gang.txt §6.2）。只在 CMake 定义一次，shell 层不再拼接。
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -Os -mcpu=cortex-a7 -mfpu=neon-vfpv4 -mfloat-abi=hard -fPIC -fvisibility=hidden -ffunction-sections -fdata-sections")
set(CMAKE_CXX_FLAGS "${CMAKE_C_FLAGS} -fno-exceptions -fno-rtti")
add_compile_definitions(NDEBUG=1)

# 自动同步 manifest.template.json 中的版本号至原生界面（关于页等）
file(READ "${CMAKE_SOURCE_DIR}/../manifest.template.json" _MANIFEST_JSON)
string(JSON APP_VERSION_STR ERROR_VARIABLE _VER_ERR GET "${_MANIFEST_JSON}" version)
if(_VER_ERR OR NOT APP_VERSION_STR)
    set(APP_VERSION_STR "1.0.9")
endif()
add_compile_definitions(APP_VERSION_STR="${APP_VERSION_STR}")

# QuickJS 头（由 tools/build_so.sh 以 -DQJS_INC=<path> 传入；C-03 / C-11）
if(DEFINED QJS_INC AND EXISTS "${QJS_INC}/quickjs.h")
    include_directories("${QJS_INC}")
    message(STATUS "QuickJS include: ${QJS_INC}")
else()
    message(STATUS "QuickJS include: 未提供（T0 空壳不需要，T1.1 起必须提供）")
endif()

# ============================================================================
# T0.6 三方依赖：全部写成 IMPORTED 目标，禁止按裸库名链接 curl/sqlite3/... （审计缺陷 15）
#
# 目录约定与产物来源见 native/third_party/VERSIONS.md：
#   静态自建库  third_party/{lvgl-build,libyuv-build,libsonic-build,nanopb-build,ffmpeg-build}
#   设备动态库  third_party/device-libs/<triplet>/  （由 device-libs/pull_device_libs.sh 从真机 adb pull）
#   编译期头文件 third_party/headers/{curl,sqlite3,freetype,openssl,zlib}
#
# 降级策略（T0 门禁只要求空壳能编、导出恰 1 个符号）：
#   每个依赖都用 if(EXISTS <产物路径>) 判空；产物缺失时不创建该 IMPORTED 目标、不参与链接，
#   只打印一行 STATUS 提示，构建继续。因此「从未跑过 build_third_party.sh / 没 pull 过设备库」
#   的干净机器上 bash tools/build_so.sh 仍然成功（此时 NEEDED 里自然不会有对应库）。
# ============================================================================
set(TP        "${CMAKE_SOURCE_DIR}/third_party")
set(TP_TRIPLET "arm-rockchip830-linux-uclibcgnueabihf")
set(TP_DEV    "${TP}/device-libs/${TP_TRIPLET}")
set(TP_HDR    "${TP}/headers")

set(TP_TARGETS "")       # 已就绪的自建静态库目标，最终整体 PRIVATE 到 jsapi_bili
set(TP_DEV_TARGETS "")   # 已就绪的设备动态库目标（单独在 --no-as-needed 区间链接）
set(TP_SKIPPED "")       # 缺失而被跳过的依赖名（末尾统一汇总打印）

# 静态库：tp_static(<目标名> <产物路径> [INTERFACE_INCLUDE 目录])
function(tp_static name path)
    if(EXISTS "${path}")
        add_library(${name} STATIC IMPORTED)
        set_target_properties(${name} PROPERTIES IMPORTED_LOCATION "${path}")
        if(ARGC GREATER 2 AND EXISTS "${ARGV2}")
            set_target_properties(${name} PROPERTIES INTERFACE_INCLUDE_DIRECTORIES "${ARGV2}")
        endif()
        list(APPEND TP_TARGETS ${name})
        set(TP_TARGETS "${TP_TARGETS}" PARENT_SCOPE)
        message(STATUS "  依赖就绪 [静态] ${name}  <- ${path}")
    else()
        set(TP_SKIPPED "${TP_SKIPPED} ${name}(静态)" PARENT_SCOPE)
        message(STATUS "  依赖缺失 [静态] ${name}  <- ${path}  → 跳过（跑 native/third_party/build_third_party.sh 生成）")
    endif()
endfunction()

# 设备动态库：tp_device(<目标名> <soname> [INTERFACE_INCLUDE 目录])
# 实测（CMake 3.28）：IMPORTED_NO_SONAME TRUE 时 CMake 生成 `-L<库所在目录> -l<name>`，
# 而设备上只有运行时名（libcurl.so.4），没有开发包的 libcurl.so。因此 device-libs 采集脚本
# 额外写一层 GNU ld 链接器脚本 libcurl.so（内容 `INPUT(libcurl.so.4)`），ld 按 -L 找到它、
# 再打开真实文件，DT_NEEDED 仍取 ELF 自带的 SONAME（产物里是 libcurl.so.4）。
# 另见 jsapi_bili 的 SKIP_BUILD_RPATH：避免把构建机目录写成 RPATH 塞进 .so。
function(tp_device name soname)
    set(p "${TP_DEV}/${soname}")
    if(EXISTS "${p}")
        add_library(${name} SHARED IMPORTED)
        set_target_properties(${name} PROPERTIES
            IMPORTED_LOCATION "${p}"
            IMPORTED_NO_SONAME TRUE)
        if(ARGC GREATER 2 AND EXISTS "${ARGV2}")
            set_target_properties(${name} PROPERTIES INTERFACE_INCLUDE_DIRECTORIES "${ARGV2}")
        endif()
        list(APPEND TP_DEV_TARGETS ${name})
        set(TP_DEV_TARGETS "${TP_DEV_TARGETS}" PARENT_SCOPE)
        message(STATUS "  依赖就绪 [设备动态] ${name}  <- ${p}")
    else()
        set(TP_SKIPPED "${TP_SKIPPED} ${name}(动态)" PARENT_SCOPE)
        message(STATUS "  依赖缺失 [设备动态] ${name}  <- ${p}  → 跳过（跑 native/third_party/device-libs/pull_device_libs.sh）")
    endif()
endfunction()

message(STATUS "三方依赖扫描（third_party= ${TP}）")

# ---- 自建静态库（C-18 裁剪范围）----
tp_static(lvgl     "${TP}/lvgl-build/liblvgl.a"                "${TP}/src/lvgl-9.2.2")
tp_static(avformat   "${TP}/ffmpeg-build/lib/libavformat.a"      "${TP}/ffmpeg-build/include")
tp_static(avcodec    "${TP}/ffmpeg-build/lib/libavcodec.a"       "${TP}/ffmpeg-build/include")
tp_static(swscale    "${TP}/ffmpeg-build/lib/libswscale.a"       "${TP}/ffmpeg-build/include")
tp_static(swresample "${TP}/ffmpeg-build/lib/libswresample.a"    "${TP}/ffmpeg-build/include")
tp_static(avutil     "${TP}/ffmpeg-build/lib/libavutil.a"        "${TP}/ffmpeg-build/include")
tp_static(yuv      "${TP}/libyuv-build/libyuv.a"               "${TP}/src/libyuv-0ec9f68/include")
tp_static(sonic    "${TP}/libsonic-build/libsonic.a"           "${TP}/src/sonic-0.2.0")
tp_static(nanopb   "${TP}/nanopb-build/libnanopb.a"            "${TP}/src/nanopb-0.4.9.3")

# ---- 设备已有动态库（C-17：动态复用，禁止静态打包）----
tp_device(curl     "libcurl.so.4"    "${TP_HDR}/curl")
tp_device(sqlite   "libsqlite3.so.0" "${TP_HDR}/sqlite3")
tp_device(freetype "libfreetype.so.6" "${TP_HDR}/freetype")
tp_device(crypto   "libcrypto.so.1.1" "${TP_HDR}/openssl")
tp_device(ssl      "libssl.so.1.1"    "${TP_HDR}/openssl")
tp_device(zlib     "libz.so.1"        "${TP_HDR}/zlib")

if(TP_SKIPPED)
    message(STATUS "三方依赖缺失而跳过：${TP_SKIPPED}")
    message(STATUS "  → T0 空壳构建不受影响；这些依赖在 T1 起真正被引用前必须补齐（见 VERSIONS.md 降级策略）")
else()
    message(STATUS "三方依赖全部就绪：${TP_TARGETS} ${TP_DEV_TARGETS}")
endif()

# LVGL 以静态库方式被下游使用，编译定义必须随 IMPORTED 目标传播，否则 T1 起
# `#include "lvgl.h"` 会走错路径、或因为找不到 lv_conf.h 而编译失败。
# 构建期与消费期必须是同一套配置（build_third_party.sh 里同款判断）。
if(TARGET lvgl)
    target_compile_definitions(lvgl INTERFACE LV_LVGL_H_INCLUDE_SIMPLE)
    if(EXISTS "${TP}/lvgl/lv_conf.h")
        target_compile_definitions(lvgl INTERFACE LV_CONF_INCLUDE_SIMPLE=1)
        target_include_directories(lvgl INTERFACE "${TP}/lvgl")
    else()
        target_compile_definitions(lvgl INTERFACE LV_CONF_SKIP=1)
    endif()
endif()

add_library(jsapi_bili SHARED
    bridge/bridge.c
    bridge/probe.c
    bridge/calib_frame.c
    bridge/frame_pool.c
    bridge/lifecycle.c
    bridge/action_queue.c
    bridge/touch_evdev.c
    player/audio_out.c
    player/audio_clock.c
    player/av_sync.c
    player/perf_stat.c
    player/video_decode.c
    player/viewport.c
    player/danmaku.c
    player/subtitle.c
    player/dm_seg.pb.c
    player/play_config.c
    player/avio_http.c
    player/avio_file.c
    player/demux.c
    ui_lvgl/layout_metrics.c
    ui_lvgl/theme.c
    ui_lvgl/dither.c
    ui_lvgl/font_atlas.c
    ui_lvgl/ui_shell.c
    ui_lvgl/nav_icons.c
    ui_lvgl/page_home.c
    ui_lvgl/page_player.c
    ui_lvgl/page_cinema.c
    ui_lvgl/page_search.c
    ui_lvgl/sprite_preview.c
    ui_lvgl/page_podcast.c
    ui_lvgl/page_login.c
    ui_lvgl/page_space.c
    ui_lvgl/app_controller.c
    ui_lvgl/gesture.c
    bili_sdk/http.c
    bili_sdk/auth_qr.c
    bili_sdk/wbi.c
    bili_sdk/api_player.c
    bili_sdk/api_feed.c
    bili_sdk/api_interact.c
    bili_sdk/api_search.c
    bili_sdk/search_history.c
    bili_sdk/dislike_store.c
    bili_sdk/api_space.c
    bili_sdk/api_pgc.c
    bili_sdk/image_url.c
    bili_sdk/cache_store.c
    bili_sdk/cache_play.c
    common/app_prefs.c
    common/json_lite.c
    common/log_util.c)

# 仅对 6 个像素/字形计算热点文件局部开启 -O2（保持全局 -Os 控制包体）
set_source_files_properties(
    player/video_decode.c
    player/danmaku.c
    player/subtitle.c
    ui_lvgl/dither.c
    ui_lvgl/font_atlas.c
    bridge/frame_pool.c
    PROPERTIES COMPILE_OPTIONS "-O2")

# native/ 作为 include 根，使 #include "bridge/probe.h" / "common/json_lite.h" 解析一致。
target_include_directories(jsapi_bili PRIVATE "${CMAKE_SOURCE_DIR}")

set_target_properties(jsapi_bili PROPERTIES
    OUTPUT_NAME "jsapi_bili_1001"
    PREFIX "lib"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/../out"
    # 设备改用 -L<device-libs> 解析 -l<name>：CMake 默认会把该目录写成 rpath 塞进 .so，
    # 那是构建机路径，真机上无意义且会被打包检查误判，这里显式关掉。
    SKIP_BUILD_RPATH TRUE
    INSTALL_RPATH "")

# 符号隔离（C-16）：gc-sections + 隐藏三方静态库符号 + 只导出 map 中列出的符号
target_link_options(jsapi_bili PRIVATE
    -Wl,--gc-sections
    -Wl,--exclude-libs,ALL
    -Wl,--version-script=${CMAKE_SOURCE_DIR}/exports.map)

# 基础系统库（工具链 sysroot 自带；系统基础库允许按名字链接）。
# 注意（D-07）：本工具链 sysroot 不含 zlib / OpenSSL / curl / SQLite / FreeType，
# 它们一律走上方的设备动态库 IMPORTED 目标，不再出现在这里。
set(TP_SYS_LIBS pthread m dl)

target_link_libraries(jsapi_bili PRIVATE ${TP_TARGETS} ${TP_SYS_LIBS})

# 设备动态库单独链接（C-17）。空壳阶段没有任何代码引用三方符号；若用默认 --as-needed，
# ld 会把设备库的 DT_NEEDED 丢掉，于是「依赖确实接进来了」在 readelf 上不可见。
# 这里用 push-state/--no-as-needed/pop-state 只对设备库强制保留 NEEDED，
# 系统库 pthread/m/dl 仍走默认策略（不引入多余 NEEDED）。
if(TP_DEV_TARGETS)
    target_link_libraries(jsapi_bili PRIVATE
        "-Wl,--push-state,--no-as-needed" ${TP_DEV_TARGETS} "-Wl,--pop-state")
    message(STATUS "设备动态库强制保留 NEEDED：${TP_DEV_TARGETS}")
else()
    message(STATUS "设备动态库未采集：NEEDED 只会剩系统库（用 device-libs/pull_device_libs.sh 补齐）")
endif()
