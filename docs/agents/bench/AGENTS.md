# 基准测试

1. 按问题选择[同线程派发延迟](../../../bench/bench_same_thread.c)、[跨线程往返延迟](../../../bench/bench_cross_thread.c)或[持续吞吐量](../../../bench/bench_throughput.c)。新增测量复用[计时与统计工具](../../../bench/bench_common.h)，在 [bench/CMakeLists.txt](../../../bench/CMakeLists.txt) 注册，保持 Linux 和 Windows 构建兼容。
2. 用宿主 Release 预置配置，追加 `-DNANOSIG_BUILD_BENCH=ON`。构建后运行基准，例如 macOS 上用 `ctest --preset macos-release -R '^nanosig_bench_' --no-tests=error -V`。确认目标实际运行且输出样本数或测量时长。
3. 比较结果时记录平台、编译器、构建选项和样本规模。吞吐测试的 `emitted` 计数包括入队失败的尝试，`processed` 统计实际执行的回调。分别报告两者，延迟数据仅作观测，不设硬性通过阈值。

原始输出默认留在工作区。用户要求归档时，按[历史结果](../../../bench/results/README.md)的日期和平台格式保存。
