# M0 → M1 交接（T2.1 ~ T2.6）

> **一句话**：T0 门禁与 M0 五条判据均已实测通过（T1.1~T1.7 全部收口，14 次 commit）；M1 从 T2.1 开始。
> 唯一事实源 `../gang.txt`；执行计划 `../PLAN.md`；**先读** [`m0-probe-report.md`](m0-probe-report.md) 的 §0（门禁结论）与 §5/§7（触摸、音频）。
> 本文件只给"接手必须知道的事实"，不重复计划正文。

## 1. 现状与目录（工程根 `bilipen-y09/`）

| 路径 | 作用 / 现状 |
| --- | --- |
| `native/bridge/bridge.c` | **唯一导出** `custom_init_jsapis()`；注册 QuickJS C 模块 `bili`（20 个方法，见 §3） |
| `native/bridge/probe.c/.h` | `probe_display()` 四级降级（cfg→fb0→sysfs→兜底）；`probe_set_paths()` 供单测注入 |
| `native/bridge/frame_pool.c/.h` | 双缓冲 + 互斥发布 + 原生 seq 去重（M1 直接复用） |
| `native/bridge/lifecycle.c/.h` | 五态状态机 + `ls_boot()`（DESTROY 下唯一重建入口） |
| `native/bridge/touch_evdev.c/.h` | evdev 只读触摸（唯一可用路径）；`probe_map_touch()` 纯函数 |
| `native/bridge/calib_frame.c/.h` | 校准帧 + 落点十字（M0 探针，M4 前移除） |
| `native/player/audio_out.c/.h` | 音频输出：**B 路 YAudioModule::writePcm** 优先、tinyalsa 回落；vctl 音量联动 |
| `native/common/json_lite.c/.h`、`clamp.h` | 无依赖 JSON 取值；数值 clamp |
| `native/tests/` | 8 个测试源（含 `test_main` 骨架）+ `CMakeLists.txt`；**HOST TESTS: 149 checks, 0 failed** |
| `native/CMakeLists.txt`、`exports.map` | 交叉构建与符号隔离（仅导出 1 个符号） |
| `native/third_party/` | FFmpeg n7.1（`decoders=aac,h264,mp3`、`protocols=[]`）、lvgl 9.2.2、libyuv、libsonic、nanopb + `device-libs/`(不入库) + `headers/` |
| `tools/` | `build_so.sh` `build_ui.ps1` `build_all.ps1` `pack_amr.py` `check_pkg.py` `check_edges.py` `frame_stat.c` `soak.sh` `deploy.sh` `pull_logs.sh` `device_lock.sh` `preflight.sh/.ps1` `test_host.sh` `sym_whitelist.txt` `expect_atoms.txt` `tests/test_pack.py` `toolchain.lock.md` |
| `ui/src/` | `app.js`（生命周期翻译）`app.json`（pages 为对象）`pages/index/index.vue`（探针页）`utils/display.js` `utils/keyboard.js` |
| 产物 | `out/libjsapi_bili_1001.so`（约 34 KB）、`out/bilipen_universal.amr`（约 28 KB） |

## 2. 已推翻 PLAN 原假设的实测真相（照旧稿写必崩）

| 主题 | 计划原稿 | 实测真相（README D 编号） |
| --- | --- | --- |
| 交叉前缀 | `arm-linux-gnueabihf-` | **`arm-rockchip830-linux-uclibcgnueabihf-`**（D-05） |
| sysroot | `$TC/target` | **`$TC/<triplet>/sysroot`**，无 `target/` 层（D-06） |
| 工具链三方库 | 直接 `-lz -lcrypto` | sysroot 无 zlib/openssl/curl/sqlite/freetype；用 `device-libs/` 链接脚本（D-07/D-26），设备库需 `--no-as-needed`（D-27） |
| 导出符号 | `void custom_init_jsapis(void)` | 必须 `__attribute__((visibility("default")))`，否则 `nm -D` 为 0（D-08） |
| 符号审计 | `nm -u` | `strip` 后必须 **`nm -D -u`**（D-09） |
| FFmpeg 构建 | 原样 flag | 需注入 `-include uclibc_compat.h`（C11 `static_assert`，D-25） |
| manifest | `name` + `cert` 数组 | **`appName`** + **`cert` 对象** `{path:{size,md5}}`（D-10）；ZIP 内路径必须 POSIX（D-11） |
| 前端 CLI | `aiot-vue-cli build --mode app` | 实际 **`aiot-cli build -q`**；`app.json.pages` 必须是**对象**；`app.js` 必须 `export default class extends $falcon.App`；字面量 `require` 会被改写（D-15~D-19） |
| PowerShell | 任意版本 | **只用 pwsh 7**，禁 5.1（D-28） |
| canvas | `el.getContext('2d')` | 必须 **`createCanvasContext(el)`**（D-29）；1:1 需 `setViewPort(max(deviceWidth,deviceHeight))`（D-30） |
| 启动应用 | `start {appid} --{page}` | **不能带 `--page`**，否则黑屏且卡死实例（D-23）；证据不足时脚本按 PNG 体积判黑屏重试 |
| 触摸 | 裸事件为 A 路首选 | **A 路完全不可用**（无 `feedTouch A`）；只能走 evdev B 路（D-46），`start` 后 `abs=(640,172)` 恒等映射 |
| ImageData | `ctx.createImageData` 直接用 | 可能返回空；`pull` 必须传**显式 `new ArrayBuffer(W*H*4)`**；自检与 `_tick` 必须共用缓冲（D-40~D-42） |
| 音频 | ALSA 直出 或 宿主 writePcm | alsa-lib `default/speaker/...` 全 `rc=-2`（card 1 不存在）；定案**宿主 `YAudioModule::writePcm`**（D-50/D-54）；`pcm_writei` 成功返回帧数（D-51） |
| 系统音量 | 混音器 `DAC LINEOUT Volume` | 停在 26 不随按键变；真实来源是 **vctl SysV 共享内存 `key=0x7663746c` 偏移 +4 的 uint32**（只读附加 + 软件增益，D-53） |
| 输入法 | 自己生成 uuid；回调单对象 | `startTextEdit` **返回 uuid**；回调 **`(uuid, jsonData)`**；字段 `placeholder`（D-48）；取消时返回键会误关应用（D-55） |
| 启动探针 | 自动播/自动弹 | 改为标记文件触发 `/userdisk/bilipen/{tone_on,ime_on}`（D-56） |
| 双机型 | Y09 + Pro | 只有 Y09；**运行期动态适配 + 单机验收**（D-31） |

## 3. M1 直接依赖的现有接口（真实签名）

```c
/* frame_pool.h */
FramePool *fp_create(int W, int H); void fp_destroy(FramePool*);
uint8_t *fp_begin_write(FramePool*); void fp_commit(FramePool*);
uint32_t fp_seq(FramePool*); uint32_t fp_copy_count(FramePool*); uint32_t fp_skip_count(FramePool*);
int fp_copy_to(FramePool *fp, void *dst, size_t n);   /* n<bytes→-2；seq 未变不 memcpy */

/* lifecycle.h */
typedef enum { LS_APP_SHOW, LS_APP_HIDE, LS_APP_DESTROY, LS_SCREEN_OFF_AUDIO, LS_PAUSED } LifecycleState;
LifecycleState ls_current(void); int ls_transition(LifecycleState);
int ls_audio_allowed(void); int ls_render_allowed(void);
void ls_set_podcast_mode(int on); void ls_reset(void); int ls_boot(void);  /* ls_boot 仅 init 调用 */

/* audio_out.h */
enum { AO_BACKEND_NONE=0, AO_BACKEND_ALSA=1, AO_BACKEND_HOST=2 };
int ao_probe(void); int ao_open(int rate, int channels);            /* 固定 44100/2ch/S16 */
int ao_write(const int16_t *pcm, int frames); void ao_close(void);
int ao_backend(void); int ao_last_error(void); int ao_system_volume(void);  /* 0..100, -1 不可用 */
void ao_set_volume_percent(int percent);
int ao_selftest_tone(int ms); int ao_selftest_tone_async(int ms);
int ao_volume_dump(const char *tag); int ao_probe_devices(void);

/* json_lite.h */
int json_lite_get_int(const char *json, const char *key, int *out);
int json_lite_get_str(const char *json, const char *key, char *buf, int cap);
```

- 其它可用：`probe_display(DisplayInfo*)`、`calib_frame_draw/mark/get_px`、`probe_map_touch()`、`touch_start/stop/status/last`。
- `bili` 模块已注册：`probeDisplay init lifecycle pull feedTouch handleBack touchStart touchStop touchStats audioProbe setVolumeGain audioTone audioToneAsync audioVolumeDump audioProbeDevices systemVolume audioToneAuto imeAuto debugLog benchFrames`。
- **CMake 接入方式**：新源文件加进 `add_library(jsapi_bili SHARED ...)`（含 `bridge/ calib_frame frame_pool lifecycle touch_evdev player/audio_out common/json_lite`）；`native/` 是 include 根；三方依赖一律 `IMPORTED` 目标（`tp_static`/`tp_shared`，`if(EXISTS)` 判空降级）。
- **测试接入方式**：`native/tests/CMakeLists.txt` 的 `TEST_SRC` 追加一行 + `test_main.h` 声明 + `test_main.c` 里调用（三处）。
- 符号白名单：任何新外部符号必须登记到 `tools/sym_whitelist.txt`，否则 `build_so.sh` 以 5 退出（这是 C-02 闸门，不是障碍）。

## 4. 构建与验证命令（当前唯一可用）

| 目的 | 命令 |
| --- | --- |
| 一条命令出包（**pwsh 7**） | `pwsh -NoProfile -File tools/build_all.ps1 -Clean` |
| 只编原生 `.so` | `wsl.exe -d wslmanp -e bash -lc 'cd /mnt/e/a7kaifa/bilinext/bilipen-y09 && bash tools/build_so.sh'` |
| 宿主单测 | 同上路径 `bash tools/test_host.sh` → 必须 `HOST TESTS: N checks, 0 failed` |
| 打包逻辑测试 | `python -m pytest tools/tests -q`（Windows，期望 4 passed） |
| 真机部署（带设备锁） | `bash tools/deploy.sh {install\|start\|shot\|uninstall\|all}`；**禁止带页名**；并发被 `/tmp/.bilipen_device.lock` 挡住 |
| 校准帧/落点判据 | `python tools/check_edges.py evidence/<ts>/shot.png --expect 640x172 --cross` |
| 帧分位 | `wsl ... 'gcc -O2 tools/frame_stat.c -o /tmp/fs && /tmp/fs < frames.txt'`（≥300 样本） |
| soak | `bash tools/soak.sh`（BACK 触发 handleBack→finish 再 start，非 uninstall） |
| 探针开关 | `adb shell 'touch /userdisk/bilipen/tone_on'` / `ime_on`（重启应用生效） |

- Node 16：`C:\tools\node16`（解析顺序 `NODE16_HOME` → 该路径 → PATH）；系统 PATH 上是 v24，**不可用**。
- WSL 发行版名 `wslmanp`；交叉工具链 `TC=/root/a7tc/arm-rockchip830-linux-uclibcgnueabihf`。
- 设备：`7FC2800009702019`（Y09）；一次只允许一个任务动设备。

## 5. M1 开工红线与待办

**U 项状态（详见 PLAN §9）**

| 已定案 | 结论 |
| --- | --- |
| U-01 | A：cfg.json `/etc/miniapp/resources/cfg.json` 可用，`source=0` |
| U-02 | **B**：裸触摸不可用，走 evdev |
| U-03 | A：`maxX=640 > maxY=172`，直接映射 |
| U-04 | A：`global` 可用，回调字段 `text` + `editConfirmed` |
| U-05 | **部分**：B 路（`YAudioModule::writePcm`）已定案；**端到端延迟未测 → M1 实测** |
| U-09 | 定案：`registerCModuleLoader(name, JSModuleDef*(*)(JSContext*, const char*))`，无 `host_get_js_context` |
| U-10 | 定案：`appName/version/appid/icon/quickjs/cert(对象)` 六键，真机 install `ret=0` |
| U-15 | 定案：atom 校验用**字节包含**（`release` 模式已验证） |

**未定案（M1 内须处理）**：U-06（视频超前 >+15 ms 的等待上限，T2.4/M1 门禁前）、U-08（`bili.init` 字段集，T3.9）、U-11（保活语义，T3.9）、U-14（FreeType 字体，T3.1）。U-07/U-12/U-13/U-16 属 M2/M3。

**红线（违反即返工）**：C-23 禁 `signal/sigaction`、`exit/abort`、`chdir`、`EVIOCGRAB`；C-44 **禁 `avformat_open_input("http…")`**（一律 `PlayConfig` + libcurl 自定义 AVIO）；C-42 时间单位毫秒（`_ms`）；C-38 预读 6~10 s / 8 MB 环形池 / 3 s 无数据或 403·412 切 backup；C-24 单帧 22 ms。

**T2.1 第一批改动（按序）**

1. 新建 `native/player/play_config.h`（`PlayConfig`、`pc_from_playurl_json()`、`pc_first_url()`）→ `play_config.c`（复用 `json_lite`，纯函数，可宿测）
2. 新建 `native/player/avio_http.h/.c`（libcurl + `avio_alloc_context` 自定义 read/seek；FFmpeg 已 `--disable-protocols`，无内置 http）
3. 新建 `native/player/demux.h/.c`（`pl_start/pl_stop/pl_seek/pl_avio_open/pl_avio_close`；`has_video==0` 时只建网络+音频两线程）
4. 新建 `native/tests/test_play_config.c`，接三处测试骨架
5. 改 `native/CMakeLists.txt`（加 3 个源）、`tools/sym_whitelist.txt`（avformat/avcodec/curl 新符号）、必要时 `bridge.c` 增加播放入口（JSAPI 名字先与 `PLAN.md` 附录 A.1 对齐再落地）
6. 先跑 `bash tools/test_host.sh` 全绿，再上真机拉流；**不要**在 T2.1 就动视口/弹幕（T2.5/T2.6）
