# 设备动态库采集（T0.6 / C-17）

本目录存放**从真机拉取**、供链接期使用的设备已有动态库。

> **不入库**：工程根 `.gitignore` 的 `*.so` 规则会忽略本目录下所有 `.so*` 文件。
> 这些库**由脚本从设备拉取，不入库**——换机、刷机或清空工作区后，重跑
> `bash native/third_party/device-libs/pull_device_libs.sh` 即可原样重建。

## 1. 来源设备

| 项 | 值 |
| --- | --- |
| 设备序列号 | `7FC2800009702019`（Y09 词典笔，RV1106） |
| 连接方式 | WSL 内 `adb` 直连（`adb devices` 可见），采集脚本用 `adb -s 7FC2800009702019` |
| 系统库路径 | `/usr/lib/`（`libstdc++.so.6` 在 `/lib/`） |
| 采集时间 | T0.6 执行期 |

采集到的文件（当前实测大小）：

| 文件 | 字节 | 版本（从库内字符串实测） |
| --- | --- | --- |
| `libcurl.so.4` | 424088 | `libcurl/7.79.1` |
| `libsqlite3.so.0` | 902216 | `3.39.2` |
| `libfreetype.so.6` | 529600 | 2.10 系列（由导出符号界定，见 `../VERSIONS.md` 注 ②） |
| `libcrypto.so.1.1` | 2023684 | `OpenSSL 1.1.1l  24 Aug 2021` |
| `libssl.so.1.1` | 434400 | `OpenSSL 1.1.1l  24 Aug 2021` |
| `libz.so.1` | 74996 | `1.2.11` |

其余设备库：`/lib/libstdc++.so.6`（C++ 运行库，RV1106 上由系统提供，工程不打包）。

## 2. 采集命令（严格只读）

脚本 `pull_device_libs.sh` 只做两类操作：`adb shell find`（探测路径）与 `adb pull`（下载到本机）。
**不对真机做任何写操作**——不 `install/uninstall/start`、不 `push`、不改设备文件。

手工等价命令：

```bash
SERIAL=7FC2800009702019
OUT=native/third_party/device-libs/arm-rockchip830-linux-uclibcgnueabihf
mkdir -p "$OUT"
adb -s $SERIAL shell 'for n in libcurl.so.4 libsqlite3.so.0 libfreetype.so.6 \
    libcrypto.so.1.1 libssl.so.1.1 libz.so.1; do \
    p=$(find /usr/lib /lib /usr/lib64 -name "$n" 2>/dev/null | head -1); \
    echo "$n -> ${p:-MISSING}"; done'
for n in libcurl.so.4 libsqlite3.so.0 libfreetype.so.6 libcrypto.so.1.1 libssl.so.1.1 libz.so.1; do
    adb -s $SERIAL pull /usr/lib/$n "$OUT/$n"
done
( cd "$OUT" && sha256sum lib*.so.* > SHA256SUMS )
```

## 3. 为什么必须动态链接（C-17）

C-17 明确要求：**动态链接设备已有的 `libcrypto.so.1.1`、`libz.so.1`、`libstdc++.so.6`，禁止把这些库静态打进包**。理由与本次实测依据：

1. **体积**：`libcrypto.so.1.1` 单库 2.0 MB、`libsqlite3.so.0` 0.9 MB、`libfreetype.so.6` 0.5 MB。C-18 给整个 `.so` 的预算是 2~4 MB——静态打包任意一个都会直接击穿预算。
2. **包体积与刷机空间**：这些库真机上已存在并被系统/其它进程加载，动态链接是**零增量**复用；静态打包等于同一份代码在设备上存两遍（正文段 + 包内）。
3. **安全更新跟随系统**：`libcrypto` 属 TLS 依赖，随系统升级而不需要重新出包。
4. **符号隔离不受影响**：`native/CMakeLists.txt` 仍保留 `-Wl,--exclude-libs,ALL` + `--version-script`，动态库的符号不会污染 `jsapi_bili_1001.so` 的导出面（实测仍恰 1 个导出符号）。
5. **工具链 sysroot 里没有这些库**（实测 `cannot find -lz`），只能用设备库，这也天然排除了「误静态打包」的可能。

## 4. 为什么目录里还有 `lib<name>.so`（链接器脚本）

`native/CMakeLists.txt` 按 PLAN T0.6 的写法使用 `SHARED IMPORTED` + `IMPORTED_NO_SONAME TRUE`，
此时 CMake 会生成 `-L<本目录> -lcurl` 形式的链接参数；而设备上只有运行时名 `libcurl.so.4`，
没有开发包里的 `libcurl.so`。因此采集脚本额外写了 6 个**纯文本 GNU ld 链接器脚本**：

```
libcurl.so     内容:  INPUT(libcurl.so.4)
libsqlite3.so  内容:  INPUT(libsqlite3.so.0)
...
```

不是 `.so` 副本（不占空间）、也不是符号链接（drvfs 上符号链接不可靠）。
`ld` 按 `-L` 找到脚本、再按 `INPUT()` 打开真实文件，读其 `SONAME` 写 `DT_NEEDED`，
所以最终产物里记录的仍是 `libcurl.so.4` 这样的运行时名（可在 `readelf -d` 复核）。
同时 `native/CMakeLists.txt` 设了 `SKIP_BUILD_RPATH TRUE`，避免把构建机绝对路径写进 `.so` 的 `RPATH`。

## 5. 校验

```bash
S=native/third_party/device-libs/pull_device_libs.sh
bash $S                       # 幂等：重复执行只是重新 pull + 重写链接器脚本与 SHA256SUMS
readelf -d out/libjsapi_bili_1001.so | grep NEEDED   # 应含六个设备库名
```
