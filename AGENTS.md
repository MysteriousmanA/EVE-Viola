## 所有任务的强制要求

- **模型与推理强度**。主线程和所有子任务只准使用 `gpt-6.2-astra`，推理强度必须为 `ultra`（即 `gpt-6.2astra-ultra`）。禁止降级、切换模型或降低推理强度。若主线程无法使用指定配置，停止执行并告知用户。
- **代码读取**。遵守下方 Graphify 查询顺序，通过 fastsh MCP 的 `run` 或 `run_batch` 检索代码、读取文件、定位符号和查看差异。禁止用传统 PowerShell 命令替代这些读取操作。若 fastsh MCP 不可用，说明阻碍并征得用户同意后再改用其他读取方式。Windows 构建、打包及系统验证仍按下方约定使用 PowerShell。

## 子任务委派

- 简单检索和局部改动直接在主线程完成，避免无意义拆分。
- 确需委派时，写明目标、上下文范围、边界约束和验收标准，并要求子代理遵守上述两条规则。
- 无法确保子代理继承指定模型和推理强度时，由符合要求的主线程直接执行，禁止静默降级。

## graphify

This project has a knowledge graph at graphify-out/ with god nodes, community structure, and cross-file relationships.

When the user types `/graphify`, use the installed graphify skill or instructions before doing anything else.

Rules:
- When graphify-out/graph.json exists, run `graphify query "<question>"` before your first grep, search or source-file read for a codebase question, and put this rule in every subagent prompt that explores code. Read raw files only for lines the graph or an earlier read already located. Use `graphify path "<A>" "<B>"` for relationships and `graphify explain "<concept>"` for focused concepts. These return a scoped subgraph, usually much smaller than GRAPH_REPORT.md or raw grep output.
- Dirty graphify-out/ files are expected after hooks or incremental updates; dirty graph files are not a reason to skip graphify. Only skip graphify if the task is about stale or incorrect graph output, or the user explicitly says not to use it.
- If graphify-out/wiki/index.md exists, use it for broad navigation instead of raw source browsing.
- Read graphify-out/GRAPH_REPORT.md only for broad architecture review or when query/path/explain do not surface enough context.
- After modifying code, run `graphify update .` to keep the graph current (AST-only, no API cost).
- A committed graphify-out/graph.json is rewritten whole on every build, so a large diff to it in a pull request is expected. Do not flag it as churn or suggest skipping the graph rebuild or its hooks.

## Windows 构建与打包

**每次完成代码修改后，必须在仓库根目录执行以下命令，构建并打包最新的 Release 版本。**

```powershell
.\scripts\build_qt.ps1
```

脚本默认调用 [`scripts/deploy_qt.ps1`](scripts/deploy_qt.ps1)，将程序和运行依赖打包到 `D:\Programming\Mycode\C&C++\EVE-Viola\dist-cpp\` 下的 `EVE-Viola` 子目录，并自动执行脱离 Qt SDK 的 Windows 启动烟测。最终打包时禁止使用 `-SkipDeploy`。交付前确认脚本成功、烟测通过，且 `dist-cpp\EVE-Viola\EVE-Viola.exe` 与本次 Release 构建一致。若失败，明确说明失败环节，避免将旧包当作新版本交付。

当前机器使用 Qt 6.11.2 MSVC 2022 x64，默认位置为 `D:\Programming\Qt\6.11.2\msvc2022_64`。脚本会定位 MSVC x64 和 Qt 自带的 CMake，临时切换到 UTF-8 代码页，并在构建后抽查主窗口的头文件依赖。Qt 安装在其他位置时传入 `-QtRoot`。

日常开发沿用增量构建。若依赖检查失败、修改头文件后相关对象未重编，或旧构建目录曾出现中文包含文件前缀乱码，执行一次 `.\scripts\build_qt.ps1 -CleanBuild`，随后跑完整回归。仅用 CMake `--fresh` 重新配置仍可能复用旧对象。手动检查依赖时使用 `CMakeCache.txt` 中 `CMAKE_MAKE_PROGRAM` 指定的 Ninja。

已经配置 `qt-release` 时，可以在加载了 MSVC x64 工具链的开发者终端里增量构建。CMake 可执行程序目标名是 `EVE-Viola`，定义在 [`cpp/CMakeLists.txt`](cpp/CMakeLists.txt)。

```powershell
& 'D:\Programming\Qt\Tools\CMake_64\bin\cmake.exe' --build --preset qt-release --target EVE-Viola cpp_main_window_test cpp_single_instance_test
```

上述 CMake 命令仅用于开发期间的增量验证，交付前仍须运行打包命令。Release 产物位于 `build\qt-release\cpp\EVE-Viola.exe`，调试版位于 `build\qt-debug\cpp\EVE-Viola.exe`。构建目录中运行时需要 Qt 的 `bin` 目录和同目录的 `eve_viola_native.dll`。遇到 `C1902` 或打包启动失败时参阅 [构建故障记录](docs/qt-msvc-build-troubleshooting.md)。

## 程序版本

当前源码版本为 `1.3.0`。核对版本时查看根目录 [`CMakeLists.txt`](CMakeLists.txt) 的 `project(VERSION ...)`、[`cpp/src/app/main.cpp`](cpp/src/app/main.cpp) 的 `setApplicationVersion` 和 [`cpp/resources.rc`](cpp/resources.rc) 的 Windows 版本资源。交付前可用 PowerShell 读取刚构建的文件版本和修改时间。Qt 运行环境可用时，`EVE-Viola.exe --version` 应输出 `EVE-Viola 1.3.0`。

```powershell
$violaExe = Get-Item -LiteralPath '.\dist-cpp\EVE-Viola\EVE-Viola.exe'
$violaExe | Select-Object FullName, LastWriteTime
$violaExe.VersionInfo | Select-Object ProductVersion, FileVersion
```

## 回归测试

构建完成后运行 CTest。使用 `-N` 可列出当前预设实际注册的测试名。跨模块改动或交付前运行完整回归。

```powershell
& 'D:\Programming\Qt\Tools\CMake_64\bin\ctest.exe' --preset qt-release --output-on-failure
```

单独验证主窗口、启动和单实例时可按名称筛选。

```powershell
& 'D:\Programming\Qt\Tools\CMake_64\bin\ctest.exe' --preset qt-release -R '^(cpp_main_window_test|cpp_app_smoke|cpp_single_instance_test)$'
```

`cpp_main_window_test` 的单项失败详情在 `build\qt-release\cpp\main_window_test-results.xml`。遇到超时先查到具体用例并串行复跑，避免把负载波动当成功能退化。`cpp_main_window_test` 和 `cpp_app_smoke` 使用 Qt 的 `offscreen` 平台。涉及系统标题栏、置顶、DPI 或多屏位置的改动，还需在 Windows 桌面会话中验证。

`cpp_desktop_pet_widgets_test` 使用本机回环模拟服务。若受限环境下失败，先定位具体用例，再在允许本机回环的 Windows 会话中离屏复跑，记录两次结果。

## 性能与实时性

- 优化常驻任务时，优先消除空闲轮询、重复枚举和重复计算。保持用户配置的采样间隔、同源冷却、并发上限及过期结果丢弃语义。涉及规则时验证样本过期、重新触发和切换来源。
- 修改采样、像素扫描或图色逻辑时，分别检查空闲唤醒和活跃时的交付延迟。先核对颜色计数、交付数量、失败与跳过次数，再比较 CPU、平均耗时和 P95。注明测量范围与负载。
- 无客户端时，在已加载 MSVC x64、Qt `bin` 已加入 `PATH` 的终端运行下列独立基准。该目标按需构建，耗时随机器负载变化。

```powershell
& 'D:\Programming\Qt\Tools\CMake_64\bin\cmake.exe' --build --preset qt-release --target eve_viola_runtime_benchmark
.\build\qt-release\cpp\eve_viola_runtime_benchmark.exe
```

- 有客户端时，可用 `.\scripts\profile_performance.ps1 -DurationSeconds 30` 实测。比较版本时保持客户端数量、窗口尺寸、采样区域和间隔一致。`-CompareLegacy` 仅比较截图后端。报告中的 CPU 属于采样进程，`scheduler.result_age` 从派发算到交付。原始报告含窗口标题，分享时使用汇总数据。
- 指标定义、复测方法和历史结果见[架构与维护约定](docs/architecture.md)。历史耗时仅供同条件对照。

## Windows 原生标题栏验证

从仓库根目录启动刚构建的 Release。`--smoke-exit-ms` 使用临时配置和独立的单实例键，下面的测试窗口会在 30 秒后退出。

```powershell
$violaOriginalPath = $env:Path
$violaOriginalPlatform = $env:QT_QPA_PLATFORM
try {
    $env:Path = "D:\Programming\Qt\6.11.2\msvc2022_64\bin;$env:Path"
    $env:QT_QPA_PLATFORM = 'windows'
    Start-Process -FilePath '.\build\qt-release\cpp\EVE-Viola.exe' -ArgumentList '--smoke-exit-ms', '30000'
} finally {
    $env:Path = $violaOriginalPath
    $env:QT_QPA_PLATFORM = $violaOriginalPlatform
}
```

- 检查右上角从左到右是置顶、最小化、最大化／还原、关闭。图钉点亮后切到另一个普通窗口，确认主窗口仍在上层，图钉仍可见且可点击。再次点击图钉，确认恢复普通层级。
- 移动窗口，并分别检查最大化、最小化后恢复、还原和关闭。有不同 DPI 的显示器时，把窗口移到另一块屏幕，确认图钉仍紧邻最小化按钮。
- 自动化时等原生标题栏和按钮矩形出现后再断言。若 `SetWindowPos` 返回成功但 `WS_EX_TOPMOST` 未变化，先确认测试运行在允许窗口层级变更的 Windows 桌面会话，再用实际状态验证。本机调试时用过的 `build\verify-titlebar-pin.ps1` 属于临时产物，全新工作区可按上述步骤复验。
