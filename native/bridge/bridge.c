/*
 * 宿主注册入口：整个 .so 唯一导出符号（C-16），无参无返回。
 *
 * 注意（D-08）：C-16 要求全量 -fvisibility=hidden，而 ELF 的 version-script
 * 无法把 hidden 符号提升为导出符号——若本函数不带 visibility("default")，
 * nm -D --defined-only 会得到 0 个符号，T0.3 的"恰 1 个导出"判据必然失败。
 * 因此这里的 default 可见性是刻意的，不是遗漏，请勿删除。
 */
__attribute__((visibility("default"))) void custom_init_jsapis(void)
{
    /* T1.1 起在此注册 bili.probeDisplay；T1.3 注册 init/lifecycle/pull。 */
}
