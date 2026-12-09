# ADR-0001: 启动期存储目录失败以返回码 + 本地化提示处理

## 状态

Accepted

## 日期

2026-10-30

## 背景

启动早期需要在用户目录下准备三类路径：AppData（设置、日志、崩溃转储）、前端资源目录、WebView2 用户数据目录。

原实现在 `wWinMain` 与 `InitWebView2` 中直接调用抛异常重载 `std::filesystem::create_directories(path)`，而 `wWinMain` 内没有任何 catch，崩溃报告与文件日志也要在此之后才初始化。因此目录无法创建时（安全软件拦截、磁盘受限、同名文件占位），进程在写日志和显示窗口之前就直接终止：没有日志、没有提示、没有崩溃转储，用户只能看到程序"闪退"。

评审中同时确认了第二个问题：仅把抛异常改成"检查后 `return`"并不够。`InitWebView2` 原本返回 `void`，早退后调用方仍会恢复桌面 overlay、启动 8ms 刷新定时器并解锁 `ACH_CTR_FIRSTRUN`，最终留下一个只有背景色、没有任何界面的空窗口——失败状态既不可见也不终止。

## 决策

1. 启动期目录准备统一走 `EnsureDirectoryExists(path, DWORD& errorCode)`（[include/Utils.h](../../include/Utils.h)）：
   - 使用 `error_code` 重载，不抛异常；
   - 以 `GetFileAttributesW` 判定"目录存在即成功"，不依赖 `create_directories` 的返回值；
   - 失败时返回可供 `FormatMessageW` 直接使用的 Win32 错误码。
2. 启动期致命错误统一由 `ShowFatalError(owner, buttons, zhText, enText)` 呈现：按系统 UI 语言选择文案，标题与图标固定，避免各站点各写一份中英分支。
3. WebView2 初始化失败必须终止：`InitWebView2` 返回 `bool`，失败时 `PostQuitMessage(1)`；调用方跳过所有依赖界面的初始化；退出码 `1` 与其它启动期致命错误一致，并仍走 `wWinMain` 尾部的正常清理路径。

## 考虑过的替代方案

### 在 `wWinMain` 外层包一层 try/catch

- 能避免进程直接终止，但拿不到"哪个目录、哪个错误码"，也无法区分可恢复与致命错误；后续仍要补一套结构化上下文。
- 未采纳：只解决"进程不死"，不解决可诊断性。

### 直接判断 `create_directories` 的 `error_code`

- 实测（MSVC 14.51，已存在的目录）：返回 `false` 且 `ec` 为空，与"创建失败"无法区分；必须额外判定文件属性。
- 未采纳：会把所有已存在目录误判为失败。

### 路径被同名文件占用时保留 `ERROR_ALREADY_EXISTS`（183）

- 实测即为 183，系统文案是"当文件已存在时无法创建该文件"，与真实原因（此处应是一个目录，却被文件占用）不符。
- 未采纳：改为判定属性后报 `ERROR_DIRECTORY`（267，"目录名称无效"）。

### 启动前对目录做写探测

- 更彻底，但对只读共享目录与受限令牌会误报，且与项目既有的"已存在即可用"约定冲突。
- 未采纳，残余风险记为 [DEBT-008](../tech-debt.md)。

## 后果

- 成功路径：仍调用 `create_directories`（它自身对已存在目录不做创建动作），是否可用以属性判定为准，不看它的返回值。
- 失败路径：写一条 `[System] Failed to initialize ... Win32 error: <code>` 日志（仅限日志已初始化之后），弹本地化提示框，进程以退出码 `1` 结束，且不启动 overlay、刷新定时器与首启成就。
- 三类可观测失败均已实机验证（`--instance=` 隔离实例，不触碰默认实例的数据）：

  | 场景 | 错误码 | 提示框出现 | 退出 |
  | :--- | :--- | :--- | :--- |
  | AppData 被同名文件占用 | 267 | 启动后 215ms | 341ms，退出码 1，未创建 `logs/` |
  | AppData 因 ACL 拒绝创建 | 5（走 `ec` 回退） | 208ms | 331ms，退出码 1，未创建目录 |
  | WebView2 用户数据目录被同名文件占用 | 267 | 441ms | 579ms，退出码 1，日志中无环境创建记录 |

- 仍未覆盖：目录存在但当前令牌不可写时程序继续启动，设置与日志的写入会静默失败，见 [DEBT-008](../tech-debt.md)。

## 验证

- `python scripts/test_startup_directories.py`：编译真实 `src/Utils.cpp`（`/W4 /WX`），覆盖新建、已存在、嵌套创建、文件占用（断言 `ERROR_DIRECTORY`）、空路径（断言 `ERROR_INVALID_NAME`）、拒绝写入的目录（视为成功）及其子目录（断言 `ERROR_ACCESS_DENIED`）。
- 变异测试：删除"存在即成功"判定后测试失败 4 项；文件占用改回 `ERROR_ALREADY_EXISTS` 后测试失败 1 项。
- 实机验证方法：用 `--instance=<test-id>` 隔离实例，分别以同名文件占住 `WebView2Data`、占住实例根目录，或对 `instances/` 临时拒绝写入，然后按进程 PID 定位提示框、点击"确定"并记录退出码；验证后删除实例目录并复位 ACL。

## 参考

- [include/Utils.h](../../include/Utils.h)、[src/Utils.cpp](../../src/Utils.cpp)：`EnsureDirectoryExists`
- [src/ControllerMeta.cpp](../../src/ControllerMeta.cpp)：`ShowFatalError`、`ShowStartupDirectoryError`、`InitWebView2`
- [scripts/test_startup_directories.py](../../scripts/test_startup_directories.py)、[scripts/tests/directory_test.cpp](../../scripts/tests/directory_test.cpp)
- [DEBT-008](../tech-debt.md)：目录存在但不可写时的残余风险
