# 笔上哔哩（BiliPen）播放与渲染管线详解

> **文档基线**：`v1.0.6`（2026-12-08）  
> 本文面向需要理解或复用 **笔上哔哩** 播放器内核、音频路由与双源合成上屏架构的开发者，基于当前仓库真实代码整理，覆盖从点击起播到音频出声、视频与弹幕/字幕合成并最终推送至宿主 Canvas 的完整端到端链路。

---

## 1. 概述与运行环境约束

### 1.1 硬件与宿主环境

- **目标设备**：网易有道词典笔 ARMv7 32-bit uClibc-ng Linux 机型，运行期动态适配分辨率（如 **Y09 `640×172`**、**A6 Pro `560×170`**、**A7 / A7p `1020×240`**，128 MiB+ RAM，单核 Cortex-A7）。
- **应用宿主**：Falcon / QuickJS 轻量小程序容器（前端仅作 1:1 `<canvas>` 薄壳），启动后加载原生动态库 `libjsapi_bili_1001.so`（全库仅导出唯一符号 `custom_init_jsapis`，注册原生模块 `'bili'`）。
- **渲染约束**：宿主不直接暴露裸 Framebuffer / DRM 写权限给原生扩展，所有像素通过 JS 侧 `ctx.putImageData(imgData, 0, 0)` 上屏；原生侧内置基于 `liblvgl.a`（`ARGB8888` 直写模式）的自绘 UI 壳。

### 1.2 核心设计取舍

1. **DASH 双轨定档 360P/480P**：优先拉取 `fnval=16` 的 DASH 分离音视频流（视频仅选 `avc`/H.264 软解；音频轨为必需项，缺失视频轨时自动退化为 `has_video = 0` 纯音频播放以兼容音频/播客）。
2. **严格的嵌入式内存红线**：
   - 在线 HTTP 播放（`src_kind == 0`）包池上限 **8 MB**（音频 `2 MB` + 视频 `6 MB`），单通道 HTTP Range 预读块上限 **256 KB**；
   - 离线本地播放（`src_kind == 1`）包池上限收敛至 **1 MB**（音频 `256 KB` + 视频 `768 KB`），消除 128 MiB A6 Pro 离线起播时的瞬时内存尖峰；
   - 缩放/转码 scratch 缓冲与 `g_last_bgra` 最后一帧快照全部复用。
3. **单核防超订与局部 `-O2`**：H.264 软解固定 `thread_count = 1`，开启快速解码与非关键帧跳过环路滤波；网络线程在缓冲充足时主动 `sleep_ms(5)` 让出 CPU；原生库整体保持 `-Os` 控体积，仅对 6 个像素/字形/弹幕热点文件单独开启 `-O2`。
4. **音频主时钟 + 多外设路由安全**：音频经 `libswresample` 按当前输出路由实际采样率（`44100 Hz` 或 Type-C USB-Audio 协商后的 `48000 Hz`）重采样，经 `libsonic` 做 `0.5x ~ 2.0x` 变速不变调，以分段单调主时钟驱动音画同步；内置 0 ms 蓝牙断连监测与**三层 Becoming-Noisy 防外放熔断**。
5. **LVGL + 视频双源无撕裂合成**：视频与 LVGL UI 共用 `ui_composite_lock()` 与 `FramePool` 双缓冲，配合 `ui_snapshot`、`vdec_blit_last_frame()` 及无 HUD 影院直写快速路径保证无闪烁、零残影；JS 主循环按自适应节拍与 `seq` 去重，静止画面零拷贝跳过 `putImageData`。

---

## 2. 整体架构与线程模型

### 2.1 分层数据流

```mermaid
flowchart TD
    UI["UI 交互层 (ui_lvgl)\npage_home / page_player / page_cinema / page_podcast"] -->|"open_video / seek / pause / speed"| CTRL["状态编排器 (app_controller.c)\ng_play_gen 代际管理 & 优先级调度"]

    CTRL -->|"UGC / PGC / 离线"| SDK["B 站协议与缓存层 (bili_sdk)\napi_player / api_pgc / cache_play"]
    SDK -->|"填充 PlayConfig"| DEMUX["播放引擎层 (native/player/demux.c)\npl_start / net_thread / audio_thread / video_thread"]

    DEMUX -->|"src_kind=0 HTTP Range"| AVIO_H["avio_http.c (libcurl 256KB 预读)"]
    DEMUX -->|"src_kind=1 本地文件"| AVIO_F["avio_file.c (32KB 读缓冲)"]

    DEMUX -->|"audio_q (在线2MB / 离线256KB)"| ADEC["audio_thread_fn\navcodec -> swr(动态44.1k/48k) -> sonic -> audio_out.c"]
    ADEC -->|"写入帧统计"| ACLK["audio_clock.c\nac_master_ms() 主时钟"]
    ADEC -->|"路由仲裁 + Becoming-Noisy 熔断"| HAL["SPK / Type-C USB(tinyalsa) / BT A2DP(YAudioModule)"]

    DEMUX -->|"video_q (在线6MB / 离线768KB)"| VDEC["video_thread_fn -> video_decode.c\nH.264 单核软解"]
    ACLK -->|"master_ms 对比"| SYNC["av_sync.c 分级裁决\nWAIT / RENDER / SKIP_SCALE / DROP_NONREF / RESEEK"]
    SYNC --> VDEC
    VDEC -->|"libyuv I420Scale + I420ToARGB -> g_last_bgra"| COMP["双源合成区 (ui_composite_lock)\nui_snapshot(无HUD影院可跳过) + 视频帧 + danmaku + subtitle"]

    LVGL["LVGL UI 渲染 (ui_shell.c)\nlv_timer_handler + ui_flush_cb 尾块"] -->|"vdec_blit_last_frame 回贴"| COMP
    COMP -->|"fp_begin_write / fp_commit (seq++)"| FP["FramePool 双缓冲 (bridge/frame_pool.c)"]
    FP -->|"JS 自适应节拍调 bili.pull(ab)"| CANVAS["Falcon QuickJS Canvas (index.vue)\nseq 变更时 putImageData 上屏"]
```

### 2.2 线程模型总表

| 线程 | 所属模块 | 职责与核心循环 | 退出 / 停止机制 |
| :--- | :--- | :--- | :--- |
| **宿主 JS / LVGL 主线程** | `ui/src/pages/index/index.vue`<br/>`native/bridge/bridge.c`<br/>`native/ui_lvgl/ui_shell.c` | 自适应节拍驱动 `bili.pull(ab)` → 调用 `ui_tick()`（执行 `app_ctrl_tick()` 状态同步 + `lv_timer_handler()` 重绘脏矩形）→ 检测 `seq` 变更后 `putImageData` 上屏 | `ls_transition(LS_APP_HIDE/DESTROY)` 停渲染门控，JS `ticking = false` |
| **起播编排线程 (`play_worker_fn`)** | `native/ui_lvgl/app_controller.c` | 每次切视频/分 P/重播派生短生命周期线程：查详情/断点/playurl（或离线快检）→ `pl_start` → 首段弹幕 → **等首帧解码** → 字幕/互动/推荐/评论/雪碧图 | 递增原子代际号 `g_play_gen` + `pthread_join` |
| **网络解复用线程 (`net_thread_fn`)** | `native/player/demux.c` | 打开音频/视频双 `AVFormatContext`（或本地文件），循环 `av_read_frame` 写入 `audio_q` / `video_q`，响应全轨 Seek 与视频单轨 Reseek | `pl_stop()` 置 `quit=1` + `avio_*_abort()` + 唤醒队列 `cond` 后 `pthread_join` |
| **音频解码线程 (`audio_thread_fn`)** | `native/player/demux.c` | 从 `audio_q` 取包解码、按 `ao_active_rate()` 动态重采样（`44.1/48 kHz`）、`sonic` 倍速、`write_pcm_paced()` 限速写入并推进主时钟；遇 Becoming-Noisy 立即切 `LS_PAUSED` | `pq_abort(&audio_q)` + `ao_close()` 后 `pthread_join` |
| **视频解码线程 (`video_thread_fn`)** | `native/player/demux.c`<br/>`native/player/video_decode.c` | 从 `video_q` 取包软解 H.264，结合 `ac_master_ms()` 执行同步等待/丢帧，经 `libyuv` 缩放转 `BGRA` 写入 `g_last_bgra`，叠加弹幕/字幕到 `back` 后提交到 `FramePool` | `vdec_abort_wait(1)` + `pq_abort(&video_q)` 后 `pthread_join` |
| **物理触摸兜底线程 (`touch_thread`)** | `native/bridge/touch_evdev.c` | 只读监听触摸节点（`cfg.json` → `hyn_ts` → `axs_ts` → `event2` → `EVIOCGBIT(EV_ABS)` 自动扫描 `/dev/input/event0..15`），向 `ui_feed_touch` 投递坐标 | `touch_stop()` 置 `g_stop=1` + `pthread_join` |
| **短时辅助线程** | `native/ui_lvgl/app_controller.c` | `dm_seg_worker_fn`（6 分钟弹幕段预取）、`sub_th`（字幕拉取）、`hb_worker_fn`（心跳上报） | 核对 `g_play_gen` 代际匹配后安全丢弃过期结果 |

---

## 3. 阶段一：起播调度、选源与优先级护航

### 3.1 统一播放入参 `PlayConfig`

所有在线视频、番剧、纯音频与离线缓存视频最终都归一为 [play_config.h](../native/player/play_config.h) 中定义的 `PlayConfig` 结构体交给 `pl_start()`：

- `has_video`：`1` 为音视频双轨，`0` 为纯音频模式（例如播客或无视频轨资源）。
- `prefer_qn`：目标清晰度（默认 `16` 即 360P，可按需切 480P）。
- `dur_ms` / `start_ms`：总时长与起播断点（单位均为**毫秒**）。
- `video_url` / `video_backup` / `video_size`：视频流主备地址与字节大小。
- `audio_url` / `audio_backup` / `audio_size`：音频流主备地址与字节大小。
- `src_kind`：`0` 表示 HTTP Range 流（走 `avio_http.c`）；`1` 表示本地已缓存 `.m4s` 文件（走 `avio_file.c`）。

### 3.2 三类数据源接入路径

1. **普通 UGC 视频（`bs_video_detail` → `bs_play_info` → `bs_playurl_fetch`）**
   - 详情与分 P：优先请求 WBI 签名 `/x/web-interface/wbi/view`，遇 `-352` / `-412` 风控时自动 `bs_wbi_refresh_keys(1)` 重签一次，再失败回退无签名 `/x/web-interface/view`。
   - 断点与字幕轨：调用 `bs_play_info()` 请求 `/x/player/wbi/v2`，提取毫秒级 `last_play_time`（过滤 `<= 0` 及距结尾 5 秒内的已播完记录）与多轨字幕列表；未登录或云端无记录时回退本地 `/userdisk/bilipen/progress.json`（上限 32 条）。
   - 取流与 CDN 优选：`bs_playurl_fetch()` 请求 `/x/player/wbi/playurl`，在 [api_player.c](../native/bili_sdk/api_player.c) `parse_dash_to_norm()` 中筛选 `avc`（H.264）轨并经 `url_cdn_score()` 打分（`.bilivideo.com/` 最高优先，MCDN/PCDN 降权作备选）。
2. **番剧 / 影视 PGC（`bs_pgc_season_detail` → `bs_pgc_playurl_fetch`）**
   - 先拉取剧集信息选定 `ep_id / cid / aid`，在 [api_pgc.c](../native/bili_sdk/api_pgc.c) 中优先走 WBI 签名的 `/pgc/player/web/v2/playurl`，失败自动回退 `/ogv/player/playview`。
3. **离线缓存播放（`cp_play_offline`）**
   - 在 [cache_play.c](../native/bili_sdk/cache_play.c) 中通过 **`cs_verify_fast(bvid, cid)`** 做毫秒级快检（校验 `manifest.json` 合法性与音视频 `.m4s` 的 `stat()` 精确字节数；完整 MD5 校验 `cs_verify()` 在下载完成落盘时执行，避免单核设备每次离线起播阻塞读取数十 MB 闪存），再由 `cs_build_play_config()` 生成 `src_kind = 1` 的本地 `PlayConfig` 直接起播，并回填离线视频总时长 `dur_ms`。

### 3.3 起播优先级与首帧护航

为避免单核 CPU 与弱网下详情页周边接口抢占起播带宽，[app_controller.c](../native/ui_lvgl/app_controller.c) `play_worker_fn()` 严格按以下时序执行：

```mermaid
sequenceDiagram
    participant UI as 用户点击卡片
    participant PW as play_worker_fn
    participant PL as demux/vdec (3线程)
    participant API as B站后端接口

    UI->>PW: app_ctrl_open_video() 递增 g_play_gen
    PW->>API: 1. bs_video_detail + bs_play_info (详情/分P/断点/字幕列表)
    PW->>API: 2. bs_playurl_fetch (仅拉取播放流 URL)
    PW->>PL: 3. pl_start(&cfg) 启动网络/音频/视频管线
    PW->>API: 4. 拉取起播位置所在 6 分钟弹幕段 (seg = start_ms/360000 + 1)
    loop 最多等待 30 x 50ms (1500ms)
        PW->>PL: 检查 vdec_decoded_count() > 0 ?
    end
    Note over PW,PL: 首帧解码出画后才释放次要请求
    PW->>API: 5. 字幕正文(若已开启) -> 点赞投币收藏关系 -> 在看人数/标签/AI总结
    PW->>API: 6. 相关推荐 -> 评论第 1 页 -> 雪碧图 videoshot
```

每个异步阶段完成后都会核对原子递增的 `g_play_gen` 是否仍为当前代际，用户在加载中途快速切换下一条视频时，旧请求结果会被静默丢弃。

---

## 4. 阶段二：自定义 AVIO 与解复用调度

### 4.1 双独立通道与 HTTP Range 预读

B 站 DASH 的音频流与视频流是两个独立 `.m4s` 文件，因此 [demux.c](../native/player/demux.c) `net_thread_fn()` 为音频与视频分别建立独立的 `AVFormatContext`（标记 `AVFMT_FLAG_CUSTOM_IO`）。

- **在线流 `avio_http.c`**：
  - 每通道分配 `32 KB` FFmpeg `AVIOContext` 缓冲与 **`256 KB` HTTP 预读块 `chunk_buf`**，同时 `http.c` 业务侧采用收敛连接池（`BS_HTTP_POOL_MAX = 2`、半开连接 GET 透明重试 1 次、退后台释放空闲连接）。
  - FFmpeg 读数据超出当前 `chunk_buf` 区间时，触发 `fetch_chunk()` 使用 `libcurl`（强制 IPv4 + `CURLOPT_NOSIGNAL=1` + `CURLOPT_SSL_VERIFYPEER=0L` 兼容空 CA 固件 + `Referer: https://www.bilibili.com/`）发起 `CURLOPT_RANGE` 分块请求，解析 `Content-Range` 自动补全总长以支持 `AVSEEK_SIZE`。
  - **主备切换与快速中止**：遇超时/网络错或 HTTP `403 / 412 / >=500` 时切至 CDN 备用地址（最多 3 轮）。`pl_stop()` 调用 `avio_http_abort()` 置原子 `quit=1`，`CURLOPT_XFERINFOFUNCTION` 立刻返回非零打断阻塞，实现毫秒级退出。
- **离线流 `avio_file.c`**：
  - 以只读二进制打开本地 `.m4s`，封装 `32 KB` `AVIOContext`，支持标准 `SEEK_* / AVSEEK_SIZE` 与 `avio_file_abort()`。

### 4.2 双队列缓冲与解复用调度

- **动态包队列上限**：
  - 在线流（`src_kind == 0`）：`audio_q = 2 MB`、`video_q = 6 MB`（合计 **8 MB**）；
  - 离线本地文件（`src_kind == 1`）：`audio_q = 256 KB`、`video_q = 768 KB`（合计 **1 MB**），显著减轻 128 MiB 机型内存压力。
- **读包优先级与单核让渡**：`net_thread_fn` 优先保障音频不断流；视频队列 `< 256 KB` 时突发连读最多 `4` 包；当音视频队列均充裕时 `sleep_ms(5)` 让出单核 CPU。
- **Seek 与单轨 Video Reseek**：
  - `pl_seek(ms)` 打断视频同步等待并递增队列 `serial` 后双轨 `av_seek_frame(..., AVSEEK_FLAG_BACKWARD)`；
  - 视频严重落后音频时在 4 秒节流冷却外触发单轨向前 `video_reseek`。

---

## 5. 阶段三：音频路由、蓝牙优化、防外放熔断与主时钟

### 5.1 解码、动态重采样、倍速与分路由节拍

在 `demux.c` 的 `audio_thread_fn` 中：

1. 检测到 `ser != last_serial`（Seek 后新段）时冲刷解码器与 `sonic` 缓冲并重置主时钟锚点。
2. 首个可用帧通过 `ac_anchor(pts_ms)` 锚定音频时间戳。
3. 实时读取当前输出设备实际采样率 `out_rate = ao_active_rate()`（内置扬声器/蓝牙为 `44100 Hz`，部分 Type-C USB DAC 耳机为 `48000 Hz`）；若热插拔导致采样率变化，自动重建 `SwrContext` 与 `sonicStream`。
4. 若倍速 `cur_speed != 1.0f`（`0.5f ~ 2.0f`），经 `libsonic` 变速不变调处理。
5. **分路由写入合并与 pacing**：
   - **蓝牙 A2DP 路由（`ao_is_bt_active()`）**：合并写块至 **2048 帧（~46.4 ms）**（将 `YAudioModule::writePcm` 内部 `std::promise/asio` 跨线程同步往返减半），pacing 缓冲余量提升至 **320 ms**、重锚阈值 **350 ms** 以吸收 2.4 GHz Wi-Fi/BT 共存抖动，且短时写错不再暴力销毁重建音频对象；
   - **本地扬声器 / USB 有线路由**：合并写块 **1024 帧（~23.2 ms）**，pacing 余量 `160 ms`（HOST）或 `80 ms`（tinyalsa），重锚阈值 `120 ms`。

### 5.2 跨机型音频后端、Type-C 耳机直连与防外放熔断

[audio_out.h](../native/player/audio_out.h) / [audio_out.c](../native/player/audio_out.c) 将输出路由统一抽象为三态：`AO_ROUTE_SPK`（扬声器）、`AO_ROUTE_WIRED_USB`（Type-C 数字耳机）、`AO_ROUTE_BT`（蓝牙 A2DP）：

| 路由 / 场景 | 后端与策略 | 关键机制 |
| :--- | :--- | :--- |
| **A6 Pro 扬声器**（无 `libasound.so.2`） | `AO_BACKEND_ALSA` (`libtinyalsa.so.2`) | 经 `has_bt_alsa_stack()` 门控，**严禁加载** A6 Pro 上 ABI 不兼容的精简版 `libyddal_business.so`，杜绝死机 |
| **全机型 Type-C 数字耳机**（A6 Pro / A7 / A7p） | `AO_BACKEND_ALSA` (`libtinyalsa.so.2` 直连 USB 卡) | `usb_audio_find_card()` 扫描 `/proc/asound/cards`、`card{1..7}/usbid` 与 `/dev/snd/pcmC{N}D0p`，绕过写死 `card 0` 的固件 HAL，自动协商 `44100/48000 Hz` |
| **A7 / Y09 / A7p 扬声器与蓝牙**（含 `libasound.so.2`） | `AO_BACKEND_HOST` (`YAudioModule::writePcm`) | 复用宿主音频/蓝牙 A2DP 通路，并调用反汇编验证的 4 指令无锁 getter `YBluetoothModule::Instance()->isConnected()`（缓存单例指针，0 ms 监测连接状态） |

- **三层 Becoming-Noisy 防外放熔断**：
  1. `ao_write()` 写入前实时校验 `ao_should_become_noisy(prev_route, cur_route)`（`BT/WIRED_USB -> SPK`）；一旦命中立即关闭音频句柄、置 `g_becoming_noisy`、零 PCM 写入返回；
  2. 外设路由下发生写错时立即复检路由并触发熔断；
  3. `ao_open_locked()` 重开路径比对 `g_armed_route`，杜绝自动恢复循环误开回内置扬声器。
  - 熔断触发后，`demux.c` 音频线程立即切入 `LS_PAUSED`，`app_controller.c` 主循环同步消费事件更新按钮为「继续」并弹出「蓝牙已断开，已自动暂停」/「耳机已断开，已自动暂停」。
- **路由严格隔离的系统音量联动**：以 `SHM_RDONLY` 只读附加 `vctl` SysV 共享内存（`key = 0x7663746c`），通过 **`ao_select_vctl_volume_for_route()`** 选取音量——只要当前路由为 `AO_ROUTE_SPK`，**严格只信 `words[1]`**（扬声器为 `0` 时绝不串读蓝牙/耳机槽位 `words[2..5]`），结合 `ao_resolve_gain_percent()` 仲裁手势音量与系统音量条，使用位移优化的 `scale_pcm_q8()`（静音 `gn == 0` 走 `memset` 快速路径）施加软件增益。

### 5.3 分段式音频主时钟

[audio_clock.c](../native/player/audio_clock.c) 通过**锚点 + 累计输出帧数**计算精确媒体时间，不依赖不稳定的壁钟累计：

$$\text{master\_ms} = \text{media\_ms} + \left\lfloor \frac{\text{acc\_frames} \times 1000}{\text{sr}} \times \text{speed} \right\rfloor - \text{hw\_delay}$$

- 切换倍速 `ac_set_speed()` 时先用旧倍速结算已播帧数到 `media_ms`，再清零 `acc_frames` 启用新倍速，彻底消除进度跳变；常规播放单调不回退，`ac_anchor()` 允许 Seek 回退。

---

## 6. 阶段四：视频软解、分级音画同步与 NEON 缩放

### 6.1 单核 H.264 软解配置

[video_decode.c](../native/player/video_decode.c) `vdec_open()` 仅接受 `AV_CODEC_ID_H264`，固定 `thread_count = 1`、开启 `AV_CODEC_FLAG2_FAST` 与 `skip_loop_filter = AVDISCARD_NONKEY`。

### 6.2 分级音画同步策略

`vdec_decode_packet()` 计算帧时间差 $d = \text{vpts\_ms} - \text{master\_ms}$，结合 [av_sync.c](../native/player/av_sync.c) 执行分级裁决：

| 条件区间 (`d = vpts_ms - master_ms`) | 同步等级 / 动作 | 具体执行与兜底保护 |
| :--- | :--- | :--- |
| **`g_rendered_count == 0`（首帧）** | 强制立即渲染 | **无条件立即出画**，防止起播阶段丢帧或 reseek 死循环导致黑屏 |
| **`d > 12000 ms`** | 超大超前 Reseek | 距上次 reseek 满 4 秒时触发网线重定位 |
| **`15 ms < d <= 12000 ms`** | `AV_WAIT` 分片等待 | 至多 `20 ms` 步长休眠至 `d <= 15 ms`；Seek/Stop 立即唤醒 |
| **`-30 ms <= d <= 15 ms`** | `AV_RENDER` 正常渲染 | 执行缩放、色彩转换并合成上屏 |
| **`-80 ms <= d < -30 ms`** | `AV_SKIP_SCALE` 轻度跳过 | 跳过本帧缩放与上屏，但**距上次渲染 `>= 500 ms` 强制保底出画** |
| **`d < -80 ms`** | `AV_DROP_NONREF` 丢非参考帧 | 启用 `AVDISCARD_NONREF` 追赶并保留 500 ms 保底刷新；持续严重落后触发单轨 `video_reseek` |

### 6.3 NEON 缩放、SAR/DAR 比例校正与视口模式

- **复用缓冲 + 直写快照**：`libyuv::I420Scale(..., kFilterLinear)` 与 `I420ToARGB()` 直接复用 scratch 缓冲并同步写入 `g_last_bgra`（避免冗余整帧拷贝）。
- **视口与三模式全屏（[viewport.c](../native/player/viewport.c) + [layout_metrics.c](../native/ui_lvgl/layout_metrics.c)）**：结合流 SAR/DAR 通过 `vp_calc_fit_rect()` 校正非 16:9 及非方像素画面比例，支持详情左侧半屏及影院全屏三模式（**适应** / **可上下平移裁切** / **拉伸**）。

---

## 7. 阶段五：弹幕/字幕直绘与 LVGL + Canvas 渲染合成链路

### 7.1 弹幕引擎与字形图集（`danmaku.c`、`font_atlas.c`）

- **分段与预取**：按 `360000 ms`（6 分钟）分段拉取 B 站 Protobuf 弹幕，距离下一段不足 **15 秒** 时提前异步预取。
- **解析与调度**：`nanopb` 解析入最小堆，顶部向下分配最多 `DM_MAX_TRACKS = 8` 条轨道；透明度、轨数、速度、字号持久化于 `/userdisk/bilipen/dm_cfg.json`。
- **21 位 Unicode 开放寻址字形图集**：`font_atlas.c` 采用 `((slot + 1) << 21) | (cp & 0x1FFFFF)` 编码覆盖完整 Unicode，并设墓碑重建阈值（`FA_HASH_SIZE / 4`），配合 2 MB LRU 缓存与 1px 黑边描边直绘，零 LVGL 对象树开销。

### 7.2 CC / AI 字幕直绘与弹幕避让（`subtitle.c`）

- `sub_load_json()` 装载至多 `2048` 条 `SubCue`，通过“上次命中向后探测 2 条 + 二分 + 重叠左回扫”检索活跃字幕，按 UTF-8 边界折行最多两行，并通知弹幕引擎避让底部字幕区。

### 7.3 视频线程与 LVGL UI 的无撕裂合成

[ui_shell.c](../native/ui_lvgl/ui_shell.c) 与 [video_decode.c](../native/player/video_decode.c) 通过全局 `ui_composite_lock()` 协调双源绘制：

1. **LVGL 绘制路径（`ui_flush_cb`）**：`LV_DISPLAY_RENDER_MODE_DIRECT` 仅在 `lv_display_flush_is_last()` 时持锁备份 `g_ui_snapshot`、拷入 `FramePool` 写缓冲 `back`，并在视频页播放态调 `vdec_blit_last_frame()` 回贴最近一帧视频 + 弹幕/字幕后 `fp_commit()`。切页进出影院时由 `ui_show()` 在更新 `g_cur` 且失效旧快照后再触发 `vdec_rerender_last()`，防止残留或错位。
2. **视频推送路径（`render_frame`）**：
   - 在无 HUD 且无音量/亮度 OSD、Toast 或加载提示激活的纯净影院模式下，**跳过 `ui_copy_snapshot()`** 直接写入 `back` 提升帧率；其余场景先拷 `g_ui_snapshot` 再按 `ui_video_overlay_insets()` 避开顶底控制条写入视频；
   - 弹幕与字幕始终绘制在 `back` 缓冲而非 `g_last_bgra` 上，避免非 16:9 画面黑边留残影。

### 7.4 `FramePool` 双缓冲与 JS 自适应上屏

- **[frame_pool.c](../native/bridge/frame_pool.c)**：维护双缓冲与单调 `seq`，`fp_copy_to()` 在 `seq` 未变时零拷贝跳过。
- **[index.vue](../ui/src/pages/index/index.vue)**：采用自适应节拍拉帧复用同一块 `ArrayBuffer`，仅 `seq` 变化时 `putImageData`；顶部 `topGuard` 区分向下滑动（透传系统下拉栏）与短点/横滑（补发给 `bili.feedTouch`，避免吞掉 A6 Pro 顶部「全屏」「返回」按钮）。

---

## 8. 阶段六：生命周期门控、播放控制与特殊播放模式

### 8.1 五态生命周期机（`lifecycle.c`）

| 当前状态 | 可迁移目标 | 权限门控 | 关键副作用 |
| :--- | :--- | :--- | :--- |
| `LS_APP_DESTROY` | `LS_APP_SHOW`（仅 `ls_boot`） | 禁音频、禁渲染 | 重建 `FramePool` 与 UI |
| `LS_APP_SHOW` | `HIDE / PAUSED / DESTROY`<br/>`SCREEN_OFF_AUDIO`（仅播客） | **允许音频 & 渲染** | 进 `HIDE/DESTROY` 释放常亮、停触摸、`pl_stop()`、`ao_close()`、清理 HTTP 空闲连接池 |
| `LS_PAUSED` | `SHOW / HIDE / DESTROY`<br/>`SCREEN_OFF_AUDIO`（仅播客） | 禁音频、允许渲染 | 暂停即刻 `ao_close()`；恢复 `SHOW` 自动重开 |
| `LS_SCREEN_OFF_AUDIO` | `PAUSED / SHOW / HIDE / DESTROY` | **仅允许音频，禁渲染** | 允许纯音频播客在灭屏态继续输出 PCM |
| `LS_APP_HIDE` | `SHOW / DESTROY` | 禁音频、禁渲染 | 返回前台 `SHOW` 自动重启触摸线程、按需续播并全屏重绘 |

### 8.2 进度保存、心跳上报、影院手势与播客模式

- **进度与连播**：每 15 秒及停播时写 `/userdisk/bilipen/progress.json` 并异步上报心跳；EOF 按 `g_loop_mode` 支持顺序连播（分 P → 队列 → 推荐）、单曲循环或播完停止。
- **全屏影院（`page_cinema.c`）**：单击显隐控制条（3 秒自动淡出），双击（450 ms 窗口）切全屏/退出；横向拖动带 `videoshot` 雪碧图预览，左侧调亮度、右侧调音量、长按 2.0x 临时倍速，裁切模式支持上下平滑调节视野。
- **纯音频播客（`page_podcast.c`）**：置 `has_video = 0` 重建为 2 线程纯音频管线，支持息屏听播客与 `15/30/45/60` 分钟定时关闭。

---

## 9. 核心文件速查表

| 分层 | 文件路径 | 核心职责 |
| :--- | :--- | :--- |
| 前端薄壳 | [ui/src/pages/index/index.vue](../ui/src/pages/index/index.vue) | `1:1 Canvas`、自适应 `bili.pull` 上屏、智能 `topGuard` 触摸分发 |
| JS 原生桥 | [native/bridge/bridge.c](../native/bridge/bridge.c) | 唯一导出 `custom_init_jsapis`，注册 `'bili'` QuickJS C 模块 |
| 帧池与生命周期 | [native/bridge/frame_pool.c](../native/bridge/frame_pool.c)<br>[native/bridge/lifecycle.c](../native/bridge/lifecycle.c) | 双缓冲 `seq` 去重；五态音频/渲染门控 |
| 触摸输入 | [native/bridge/touch_evdev.c](../native/bridge/touch_evdev.c) | 多路径 + `EVIOCGBIT(EV_ABS)` 自动扫描只读 evdev 触摸 |
| 业务总控 | [native/ui_lvgl/app_controller.c](../native/ui_lvgl/app_controller.c) | 起播编排、进度/心跳/弹幕预取、连播与 Becoming-Noisy UI 同步 |
| UI 合成与字体 | [native/ui_lvgl/ui_shell.c](../native/ui_lvgl/ui_shell.c)<br>[native/ui_lvgl/font_atlas.c](../native/ui_lvgl/font_atlas.c) | LVGL `DIRECT` 合成、`ui_composite_lock`、21 位 Unicode 字形图集 |
| 取流与离线缓存 | [native/bili_sdk/api_player.c](../native/bili_sdk/api_player.c)<br>[native/bili_sdk/cache_store.c](../native/bili_sdk/cache_store.c)<br>[native/bili_sdk/cache_play.c](../native/bili_sdk/cache_play.c) | DASH 选轨与 CDN 打分、SQLite 缓存、`cs_verify_fast` 离线快检 |
| 解复用与 AVIO | [native/player/demux.c](../native/player/demux.c)<br>[native/player/avio_http.c](../native/player/avio_http.c)<br>[native/player/avio_file.c](../native/player/avio_file.c) | 3 线程调度（在线 8 MB / 离线 1 MB 队列）、HTTP Range 预读与本地读取 |
| 音频路由与时钟 | [native/player/audio_out.c](../native/player/audio_out.c)<br>[native/player/audio_clock.c](../native/player/audio_clock.c) | A6P/Type-C/BT 三路由、0 ms 断连防外放熔断、`vctl` 严格隔离、主时钟 |
| 视频与弹幕字幕 | [native/player/video_decode.c](../native/player/video_decode.c)<br>[native/player/danmaku.c](../native/player/danmaku.c)<br>[native/player/subtitle.c](../native/player/subtitle.c) | 单核 H.264 软解、分级 sync、NEON 缩放、protobuf 弹幕与 UTF-8 字幕 |
