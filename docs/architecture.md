# EVE-Viola 架构与维护约定

## 模块边界

| 模块 | 职责与依赖 |
| --- | --- |
| `eve_viola_domain` | 配置值类型、图色状态机、像素分类、小窗身份与持久状态。依赖 Qt Core/Gui，不依赖 Widgets 或原生 DLL。 |
| `eve_viola_cpp_core` | 激活策略、窗口目录、预设恢复、统计与截图调度、原生适配和诊断。依赖 domain 与原生 DLL。 |
| `eve_viola_cpp_ui` | 窗口、页面、交互控制器、状态绑定和音频设备适配。依赖 core 与 Qt Widgets/Multimedia。 |
| `eve_viola_native` | Win32/DWM/GDI 操作及原生帧的资源生命周期。公开 C API 版本为 v3。 |

`ApplicationServices` 组装每个主窗口使用的服务。`MainWindow` 负责标签导航、窗口事件和跨页面呈现。区域截取会话由
`RegionCaptureController` 管理，账号切屏与长按会话由 `AccountSwitchController`
管理。`PresetService` 负责预设快照、源窗口唯一匹配和暂缺窗口的恢复计划。
`ConfigurationPersistenceCoordinator` 管理主配置的读写和保存时机。
`ColorLogicCoordinator` 协调图色页面、账号绑定、快捷键切换与小窗状态。

## 源码目录归属

`cpp/src` 按责任组织源文件，所有应用代码和资源都归入对应目录：

| 路径 | 归属 |
| --- | --- |
| `config/` | 配置类型、校验、JSON 读写与兼容包含入口 |
| `features/` | 按业务能力组织的状态、计算和服务；`replica/` 拥有小窗状态、工作区与统计调度，`replica_list/` 保留列表负载估算 |
| `platform/` | 原生窗口操作、窗口目录和单实例机制 |
| `app/` | 应用入口、服务组装、启动、退出与激活协调 |
| `runtime/` | 运行策略、日志和性能记录 |
| `ui/` | 主窗口、页面、控件、界面控制器与音频反馈 |
| `resources/` | Qt 资源清单与随应用编译的资源源文件 |

这些目录说明源码归属；库和可执行目标的编译边界仍由 `cpp/CMakeLists.txt` 管理。

## 服务组装与应用生命周期

- `app/application_services.cpp` 按依赖顺序构造服务并连接服务之间的信号。入口持有原生网关，主窗口持有服务实例。配置、运行策略和小窗状态各保留一份，恢复和图色协调器继续引用各自需要的配置字段。涉及界面的组装代码编入 `eve_viola_cpp_ui`。
- `app/application_startup.cpp` 加载原有配置和桌宠模式，等待主窗口建好页面、托盘和监控后恢复工作区。恢复过程共用一次窗口快照，配置中的小窗发生变化时仍安排延迟保存。运行策略生效后启动快捷键。配置加载失败时保留写保护，由主窗口显示警告并恢复窗口位置。
- `app/application_shutdown.cpp` 区分隐藏到托盘、正常退出和直接析构。正常退出在清空小窗前保存一次，保存告警期间重入的关闭请求不能提前清理。若截图仍在运行，主窗口保持响应，收到空闲通知后再次关闭。直接析构取消待保存任务，不触发退出保存。强制退出始终绕过等待和保存。

## 主窗口实现归属

`ui/main_window.cpp` 保留构造入口、页面准备和呈现信号连接。具体实现按功能
放入 `ui/main_window/`，文件统一使用 `main_window_` 前缀：

| 文件后缀 | 职责 |
| --- | --- |
| `layout.cpp` | 主窗口布局、标签导航和远征计时页刷新接线 |
| `home.cpp` | 首页接线、软件选项广播、预设栏和数量摘要 |
| `region_presets.cpp` | 区域预设页接线、预设更新广播和从小窗保存区域 |
| `page_partition.cpp` | 分区页接线和各屏幕最前方游戏窗口监控 |
| `desktop_pet.cpp` | 桌宠页与账号图色开关、自定义运行模式接线 |
| `quick_switch.cpp` | 多开管理与快捷功能键两页的服务接线 |
| `window_catalog.cpp` | 共享窗口目录的刷新/失败事件接线 |
| `configuration.cpp` | 配置读写提示、页面刷新和保存请求转发 |
| `replica_lifecycle.cpp` | 转发小窗操作、接入新窗口和列表行、注销后刷新界面 |
| `replica_restore.cpp` | 预设重建入口和游戏窗口恢复监控接线 |
| `replica_sync.cpp` | 跨源小窗同步对话框与副本生成 |
| `replica_bindings.cpp` | 小窗与列表行之间的信号连接及跨页面事件接线 |
| `replica_list.cpp` | 小窗列表页接线、排序、筛选、分组和折叠同步 |
| `replica_stacking.cpp` | 重叠窗口分组、层叠顺序和合并更新定时器 |
| `replica_flash.cpp` | 按来源/区域/预设聚合闪烁状态 |
| `runtime_policy.cpp` | 摸鱼/截取模式的显示、音频和自动激活策略下发 |
| `tray.cpp` | 托盘菜单、主窗口显示与激活 |
| `shutdown.cpp` | 将窗口关闭和退出请求交给退出流程，显示等待状态并在截图空闲后重试关闭 |

这些文件实现同一个 `MainWindow` 类，共享服务与界面状态。配置或小窗所有权
由对应服务持有。页面控件、业务控制器及公共服务位于各自模块；主窗口负责
应用层接线与协调。`ReplicaLifecycleCoordinator` 统一创建、登记、关闭和注销小窗。
`ReplicaRestoreCoordinator` 负责复制、启动和预设重建、游戏窗口恢复、
区域恢复重试及图色绑定的批量应用。主窗口在协调器发出通知后刷新页面。
调整初始化流程时需保持服务依赖和信号连接顺序。

## 页面归属与界面/业务分离

每个标签页拥有独立的界面实现。首页、小窗列表、区域预设、图色逻辑、逻辑列表、
多开管理和快捷功能键位于 `ui/pages`。分区、远征计时和桌宠页面位于 `ui/`。

| 标签页 | 界面与交互协调 | 业务与数据 |
| --- | --- | --- |
| 首页 | `ui/pages/home/HomePage`、`HomeController` | 通用 `PresetService`、配置值类型 |
| 小窗列表 | `ui/pages/replica_list/ReplicaListPage`，拥有筛选、分组、折叠与列表布局 | `features/replica_list` 统计负载估算；通用 `ReplicaController` 拥有小窗身份与顺序 |
| 区域预设 | `ui/pages/region_preset/RegionPresetPage`、`RegionPresetController` | 配置中的预设值类型与增删改函数 |
| 图色逻辑 | `ui/pages/color_rule/ColorRulePage`、`ColorRuleController`、规则和颜色容差编辑对话框 | 通用图色状态机与规则配置 |
| 逻辑列表 | `ui/pages/logic_list/LogicListPage`、`ColorLogicCoordinator` | 账号绑定计划、`LogicBindingRuntime` 与共享图色运行时 |
| 多开管理 | `ui/pages/quick_switch/QuickSwitchPage`、`QuickSwitchController` | 前后切换按键、账号昵称、循环组及顺序 |
| 快捷功能键 | `ui/pages/quick_switch/QuickFunctionKeysPage`、`QuickSwitchController` | “自动切屏”管理自动激活和长按切号。“图色逻辑控制快捷键”按起始和目标规则控制前台账号的逻辑 |
| 页面分区 | `ui/page_partition_page.*`，拥有输入、屏幕覆盖层与显示 | `features/page_partition/PagePartitionModel` 拥有线条状态和撤销历史 |
| 远征计时 | `ui/expedition_timing_page.*`，拥有输入、结果展示和剪贴板操作 | `features/expedition_timing/ExpeditionTimingService` 计算默认时长与到期文本 |
| 摸鱼桌宠 | `ui/desktop_pet_page.*`，拥有头像裁剪、浮窗和消息呈现 | `features/desktop_pet/DesktopPetSettingsStore` 读取与原子写入配置、头像 |

依赖方向为页面输入 → 页面控制器 → 业务模块/共享服务，结果通过信号或值数据
返回页面。页面控制器可以依赖 Widgets 以协调对话框；`features` 中的值数据与计算模块编入
`eve_viola_domain`，仅依赖 Qt Core/Gui，不包含 QWidget 或其他页面头文件。
业务层不通过控件读取配置，也不操作界面对象。`features/quick_switch` 中的
Windows 快捷键运行时模块编入 `eve_viola_cpp_core`，与编入 domain 的按键文本
工具及账号排序工具区分；运行时依赖 Win32、原生网关与 Qt Core，不依赖 Widgets。

像素统计算法独立放在 `cpp/src/features/replica/pixel_statistics_calculator.cpp`，包括红白蓝预设判定、任意 RGB 色值及容差匹配、
区域裁剪、图像格式适配和像素计数。`pixel_statistics_calculator.h` 定义输入/输出接口
与 `PixelStatistics` 结果类型。后续修改颜色阈值、分类规则或扫描算法优先修改该文件。
`pixel_statistics.cpp` 提供预设颜色名称、颜色目标规范化与计数查询，`pixel_statistics.h` 兼容包含计算器接口。
`PixelColorTarget` 用颜色名称或 `#RRGGBB` 与容差标识一个统计目标；默认目标为红、白、蓝。
小窗列表从 `WindowColorLogicEngine::activeColors` 获取当前生效条件在各小窗使用的颜色和容差。折叠时按筛选后的成员分别展示计数。
统计注册仍合并 `ReplicaConfig::statisticsColors` 与规则所需目标，保留跳转和中键切换可能需要的颜色。同源批次再合并目标集合，每个区域只扫描一次。
修改颜色或容差会更新注册版本，丢弃旧任务的结果。`ui/pixel_color_editor.cpp` 为小窗颜色设置和规则编辑共享选色、色值输入与容差控件。
`NativeGateway` 截图后调用计算器，`StatisticsCoordinator` 负责调度，图色状态机负责
消费结果；计算器不依赖这三者或任何 QWidget。

只供一个页面使用的代码留在该页面模块。通用标题、说明和表格初始化放在
`ui/common/page_widgets.*`；截图、窗口目录、激活、配置保存和小窗生命周期
继续复用已有服务。跨页面更新由主窗口接收信号协调，页面不直接查找其他页控件。
列表页接收控制器中的小窗顺序和只读注册表快照。主窗口在创建、关闭、恢复和排序后更新快照，
并将统计负载查询和源窗口负载变化通知接到列表页。

分区撤销只还原线条，不回退软件设置，最多保留 20 次线条改动。桌宠存储拒绝
覆盖不可读或损坏的既有配置，保持原 JSON 格式与头像缓存文件名。

## 小窗列表行实现归属

`ui/replica_row.cpp` 保留 `ReplicaRow` 构造组装和身份访问。各功能的控件创建、
信号连接与状态更新分别位于 `ui/replica_row/`：

| 文件 | 职责 |
| --- | --- |
| `replica_row_source.cpp` | 源窗口下拉框、来源名称显示、重名 HWND 区分与选中项保留 |
| `replica_row_region.cpp` | 区域文本编辑、重截/保存按钮、预设选择与容差匹配 |
| `replica_row_geometry.cpp` | 位置文本编辑、尺寸展示、缩放输入与焦点保护 |
| `replica_row_statistics.cpp` | 按生效条件展示像素数量、折叠组计数、统计间隔控件与信号 |
| `replica_row_visibility.cpp` | 显示小窗开关 |
| `replica_row_grouping.cpp` | 关闭/复制/折叠/同步动作、组代表呈现和性能估算文字 |
| `replica_row_drag_drop.cpp` | 拖动手柄、MIME 数据与拖放排序请求 |
| `replica_row_layout.cpp` | 内容面板、来源单元格和整行布局 |
| `scroll_passthrough_controls.h` | 下拉框/缩放框忽略滚轮，让事件交给列表滚动；来源弹出刷新回调 |
| `replica_row_constants.h` | 来源单元格与折叠摘要的共享宽度 |

所有实现使用同一个 `ReplicaRow` 的状态和接口。文本解析、来源匹配等仅供
单个功能使用的工具留在对应 `.cpp` 内；业务状态仍由 `ReplicaController` 与绑定层
负责。修改控件组装时需注意信号连接顺序。

## 桌宠实现归属

`ui/desktop_pet_page.cpp` 负责页面组装、设置恢复调用和析构清理。功能实现位于
`ui/desktop_pet/`，各控件具有单独的头文件：

| 文件 | 职责 |
| --- | --- |
| `desktop_pet_layout.cpp` | 编辑面板、外观控件与规则文案表布局 |
| `desktop_pet_avatar.cpp` | 图片选择、解码、头像预览更新与编辑控件接线 |
| `avatar_crop_widget.*` | 圆形头像生成、缩放、偏移限制与拖动裁剪 |
| `avatar_preview_widget.*` | 头像预览绘制 |
| `avatar_painting.*` | 裁剪路径和透明背景棋盘格绘制 |
| `desktop_pet_lifecycle.cpp` | 桌宠启停、启动显示、初始位置、摸鱼信号转发 |
| `desktop_pet_messages.cpp` | 规则文案编辑、账号名提取、同文案账号合并与延迟保存 |
| `desktop_pet_settings.cpp` | 设置值与控件状态转换、头像恢复、屏幕位置校验 |
| `floating_pet_window.*` | 悬浮窗接口、组装与头像绘制 |
| `floating_pet_input.cpp` | 点击/拖动、累积滚轮缩放与右键菜单 |
| `floating_pet_messages.cpp` | 气泡测量与展示、到期关闭、临时显示后自动隐藏 |
| `floating_pet_geometry.cpp` | 头像/气泡区域、窗口尺寸与屏幕边界限制 |
| `desktop_pet_constants.h` | 头像输出尺寸、桌宠尺寸范围和气泡尺寸/时长常量 |

`desktop_pet_settings.cpp` 调用已有 `DesktopPetSettingsStore`，实际 JSON 和图片
读写由业务存储模块负责。界面模块负责头像裁剪、气泡尺寸计算以及多账号提示
合并。Qt 元对象从独立控件头文件生成。

## 小窗状态

`ui/replica_window.cpp` 负责窗口组装、身份访问和关闭/析构清理。各功能的实现
位于 `ui/replica_window/`，继续使用 `ReplicaWindow` 的接口和状态：

| 文件 | 职责 |
| --- | --- |
| `replica_window_source.cpp` | 源窗口绑定、缩略图更新、源失效处理及监控定时器 |
| `replica_window_capture.cpp` | 后台冻结请求与回调、区域选择/确认/取消、预设应用、坐标映射 |
| `replica_window_statistics.cpp` | 统计信号连接、间隔设置与协调器登记 |
| `replica_window_input.cpp` | 鼠标/键盘事件、长按定时器和 Windows 点击激活拦截 |
| `replica_window_geometry.cpp` | 宽高比、最小尺寸、缩放及逻辑/设备像素矩形 |
| `replica_window_menu.cpp` | 右键菜单和菜单动作连接 |
| `replica_window_color_logic.cpp` | 图色规则、槽位设置和统计结果送入状态机 |
| `replica_window_activation.cpp` | 点击激活、图色触发自动激活、冷却设置及相关日志 |
| `replica_window_feedback.cpp` | 图色效果派发、音频完成/失败、弹出反馈和摸鱼音频抑制 |
| `replica_window_presentation.cpp` | 绘制、源名称显示、边框/闪烁及显示抑制 |

可见且播放实时画面的小窗每 2 s 重新建立 DWM 缩略图关系，避免某次关系停留
在旧画面后持续无法恢复。先注册并配置新关系，再释放旧关系；重建失败时保留
旧关系并沿用既有源失效检查。隐藏、最小化、角色名覆盖及冻结选区（含等待截图）
期间不重建。这个低频恢复不依赖焦点或统计间隔，不调用 `PrintWindow`，不激活
源窗口，也不重置选区、图色状态或统计任务。DWM 的正常逐帧同步仍由系统负责。

Win+D 会同时最小化源游戏，单纯重建缩略图无法让暂停渲染的游戏产生新帧。
实时小窗通过可选的 v3 扩展 `eve_viola_resume_thumbnail_source` 检查源窗口。
仅在最小化时以 `SW_SHOWNOACTIVATE` 异步恢复并置于窗口栈底部，不转移前台焦点。
已经正常显示的源窗口不改变层级。该步骤遵守上述小窗显示和冻结条件，失败时
保留旧缩略图并在下一周期重试。

后台预览与主动切换共用 `native/src/window_restore.cpp`。同一游戏窗口尚未处理
的恢复请求会合并，避免第二次恢复把刚最大化的游戏变成普通窗口。枚举游戏、
建立缩略图和检查预览时会记录非最小化窗口所在的显示器及普通窗口位置。
若最大化窗口跨屏后仍指向旧屏，恢复前只平移普通窗口矩形，保留其尺寸和
最大化状态，避免先在旧屏触发 DPI 切换。用户已取消最大化、更改普通窗口位置
或原屏已断开时，沿用 Windows 当前记录。

信号连接与定时器初始化位于对应功能文件。以上文件是同一个 Qt 窗口类的
分功能实现，共享窗口状态；图色计算状态机、像素计算、统计调度和激活仲裁
由独立服务负责。

`ReplicaController` 通过 `ReplicaManager` 持有窗口，通过 `ReplicaWorkspace` 维护
顺序、持久配置和暂缺的小窗。`ReplicaBinding` 将用户操作与窗口事件写入状态，
保存配置时读取控制器快照。

`ReplicaLifecycleCoordinator` 按运行时 `ReplicaId` 将窗口和列表行一起登记到
`ReplicaRegistry`。恢复、图色和页面只查询注册表。列表页持有行控件，注册表使用
`QPointer`，旧快照中的对象销毁后查询会返回空指针。拖动顺序仍由控制器维护。

普通关闭在关闭事件返回后排队注销，防止窗口在自己的回调中被销毁。预设重建和退出
需要同步清空工作区，因此先关闭本批窗口，再按原 ID 注销，整批完成后统一通知主窗口。
期间无需调用 `processEvents()`。迟到的关闭通知找不到旧 ID 时直接返回。旧行立即
停止发送信号并隐藏，随后由 Qt 延迟删除。退出仍先保存配置并等待后台截图排空。

列表显示开关控制小窗的可见性，逻辑列表管理图色规则实例和采样。列表行展示图色摘要。
隐藏时 Qt 可能延迟位置与尺寸事件，因此位置和缩放
命令还会立即记录实际接受的几何尺寸。

恢复过程中，临时的源尺寸、裁剪和界面信号不得覆盖尚待恢复的预期区域。
恢复源窗口与新副本位置在恢复流程结束时写入状态。复制使用同一恢复流程，
保留配置并采用新小窗的位置。

## 桌宠运行模式

`DesktopPetModes` 保存可编辑的模式列表和当前选择。`desktopPetModesFromSettings` 统一处理启动恢复和旧配置迁移。主窗口在显示小窗与划线前读取当前模式。模式以稳定 ID 关联，改名和更换边框颜色不影响选择。

`RuntimePolicy` 将模式与区域截取状态合并。隐藏小窗和划线不会改写用户的显示偏好，新建小窗也遵循同一策略。只有所有临时隐藏条件解除后才恢复显示。

- `monitorLogic` 控制图色检测。关闭后停止检测、清除提示并取消 AstrBot 通知。
- 监控开启且 `triggerLogic` 关闭时，只检测条件从不满足到满足的变化。提醒经 `colorLogicNotificationRequested` 发给桌宠页，不计入规则触发次数，也不执行反馈和槽位跳转。
- 执行规则动作时，`allowJump` 只限制自动切换游戏窗口。手动切窗和规则槽位跳转保持原有行为。
- `notifyAstrBot` 按模式控制自动推送，与规则动作开关独立。桌宠气泡另有全局开关。连接信息和推送冷却由各模式共用。

桌宠菜单的“停止软件”和托盘“退出”转发到 `MainWindow::requestQuit`，复用保存配置、停止后台
服务及等待截图完成的退出流程，不受保留到托盘设置影响。

窗口状态只在开始临时隐藏时保存一次，最后一个隐藏条件解除后恢复。
分区线和图色弹窗同样遵循这些临时抑制条件。

## 配置与保存

`app_config.h` 是兼容包含入口。新代码优先
包含所需模块头文件，避免经兼容入口依赖所有配置工具。

| 路径 | 职责 |
| --- | --- |
| `config/config_types.h` | 配置值类型、默认值和范围常量，不包含存储或计算实现 |
| `config/json_config_store.*` | 分章节加载/保存、保存前完整验证、旧版本章节迁移 |
| `config/config_schema.*` | 按文件校验主配置版本、结构、标识及字段类型 |
| `config/logic_migration.*` | 将旧名称引用和历史小窗规则迁移为稳定引用与逻辑实例 |
| `config/config_transaction.*` | 目录锁、跨章节保存日志和中断恢复 |
| `config/json_document_io.*` | JSON 文件读取和单文件 `QSaveFile` 原子替换 |
| `config/serialization/region_presets_json.*` | 区域预设 JSON 转换 |
| `config/serialization/color_rules_json.*` | 图色规则 JSON 转换和旧字段兼容 |
| `config/serialization/replicas_json.*` | 小窗 JSON 转换及 `replicas.json` 章节组合 |
| `config/serialization/presets_json.*` | 整套小窗预设 JSON 转换 |
| `config/serialization/page_partition_json.*` | 分区设置与线条 JSON 转换 |
| `config/serialization/quick_switch_json.*` | 快捷键与账号列表 JSON 转换和旧单键配置兼容 |
| `config/serialization/application_options_json.*` | 软件选项 JSON 转换 |
| `config/config_validation.*` | 时间间隔和激活设置的范围验证、间隔显示文本 |
| `features/quick_switch/quick_switch_config.h` | 快捷键、循环组和账号的配置值类型 |
| `features/quick_switch/quick_switch_keys.*` | 按键编码/解码、规范化、去重和冲突排除 |
| `features/quick_switch/account_order.*` | 计算循环组顺序、前后切换目标和长按切号的账号名顺序 |
| `features/color_rule/trigger_condition.*` | 图色条件文本解析、边界计算与条件判断 |
| `features/color_rule/color_rule_config.*` | 图色规则增删改、旧小窗规则迁移 |
| `features/color_rule/color_rule_actions.*` | 反馈和动作的配置标识、历史名称、界面顺序、显示文字与帮助 |
| `features/color_rule/color_rule_transition.h` | 两套引擎共用的完成、失败和限次处理 |
| `features/region_preset/region_preset_config.*` | 区域预设增删改与重名验证 |

序列化模块只转换值数据和 `QJsonObject`/`QJsonArray`，不读写文件；快捷键与
图色条件工具不依赖 JSON 或配置存储。存储层通过这些模块组装章节，保留原文件名、
JSON 字段和迁移顺序。软件选项与快捷键仍写入 `replicas.json`，由对应序列化模块
生成字段，再由小窗章节序列化器组合；预设文件继续只保存其名称、启用标志和小窗。
`AppConfig` 汇总各章节数据。UI 中由主窗口持有，配置保存协调器按整份配置读写。
页面和协调器只接收所需字段。长期持有的引用指向配置成员，避免保留列表元素的引用，
这样整体重新赋值或加载预设后仍能看到最新数据。引用的生命周期必须短于主配置。
`PresetWorkspace` 允许修改预设、默认栏、小窗和绑定，仅读取规则与区域。
区域预设改名通过回调更新跨章节引用。颜色容差对话框仅复制通用颜色和区域列表，
确认后按区域名称写回容差，保留编辑期间发生的其他变化。
多开管理和快捷功能键共用 `QuickSwitchConfig`。
读取旧配置时保留昵称、长按键和排除秒数，忽略旧位置。两页通过 `KeyCapturePage`
监听按键，离开当前页时取消监听。

`logicShortcuts` 保存主键、修饰键掩码、起始编号 `fromRule` 和目标编号 `toRule`，默认空列表。起始为 0 表示开始，目标为 0 表示结束。两端不能相同。旧版仅有 `ruleNumber` 的条目迁移为起始编号 -1，只在已有的关联逻辑内选择目标。Windows 键盘钩子在主键首次按下时精确匹配修饰键，记录当时的前台 EVE 窗口并放行按键。匹配的组合优先于同主键的切号和长按操作。录入按键、注入事件和自动重复不会触发切换。投递前再次核对绑定，已删除的规则只在配置页保留失效提示。

`RuntimeColorRuleCompiler` 为每条已就绪的绑定保留定义编号到运行编号的映射。`LogicBindingRuntime` 核对源窗口、关联小窗和实际运行状态。指定的起始规则未运行时忽略按键。目标尚未就绪时，`ColorLogicCoordinator` 复用或添加账号绑定，准备成功后才结束起始规则。桌宠暂停的账号保持暂停。`WindowColorLogicRuntime` 取消退出规则的反馈并同步采样和边框。重复启动已运行的规则会保留反馈、触发边沿和限次记录。同一绑定内切换保留原入口。结束最后一个运行规则时停用该绑定，绑定的增减和启停沿用逻辑列表的保存流程。

`activeCycleGroup` 为 -1 时按窗口目录的原顺序前后切换，0 到 3 分别对应四个循环组。
编辑组与启用组独立。组员按窗口标题保存，离线时保留。默认按昵称排序，空昵称回退
到账号名。手动调序后按保存的成员顺序切换。启用组为空、在线不足两人或前台在组外时不切换。

长按切号在全部在线账号中按账号名从前台向后循环，跳过未触发、当前和最近查看过的账号。
达到长按阈值后，触发集合变化或排除期到期会重新选取。激活前结束本次会话，持续按住和
松键都不会再次切换。若界面计时器尚未执行就收到松键通知，则依据钩子记录的实际按住时长判断。

`ui/configuration_persistence_coordinator.*` 持有主配置存储及单次定时器。立即保存和
延迟保存都在写入前从 `ReplicaController` 获取快照。连续的小窗变更会重新开始
500 毫秒等待。重建工作区时取消待保存请求，恢复期间忽略新的延迟请求。正常退出时
在关闭小窗前保存最后一次快照。主窗口负责显示读写错误。

保存与界面刷新分离。位置、尺寸和全局选项保存不会重新下发规则，也不会取消
正在等待的自动激活。区域预设和图色规则通过各自的变更路径更新受影响对象。
重复设置相同规则或槽位是无副作用的操作。

`JsonConfigStore` 在写入之前验证全部已有章节，拒绝覆盖损坏的 JSON。主配置
加载失败时本次运行暂停保存；修复文件后需重启。桌宠配置采用同样的加载失败
保护，且保留原有头像与消息功能。

主配置各文件的根字段 `schemaVersion` 当前为 2，与应用版本及分区布局自身的
`version` 独立。无版本和版本 1 的文件按旧格式读取，先完成嵌入章节回退，再迁移
全局及槽位引用。正常保存时才写新格式。版本 2 在转换为领域对象之前按文件校验主数组、
已知字段类型、条目标识和必要几何信息。加载、保存和日志恢复共用校验入口，错误信息包含
文件和字段路径。结构损坏或版本不支持时，加载保留调用方原配置，保存拒绝覆盖。
被删除的引用仍可加载供用户修复，未知动作仍按原策略保留。

正常读写期间持有目录内的 `.config.lock`。Windows 只读目录无法创建锁时，仅在没有待恢复日志、
没有写入方且读取期间目录未变的情况下接受快照。保存先验证全部章节，跳过内容未变的文件。
写入任一章节前，先原子发布 `.config-transaction.json`，记录各变更章节原内容的
SHA-256 和目标对象。逐文件原子替换完成后才删除日志。下次加载或保存会先校验日志、
文件名和各章节状态，跳过已完成的替换，补齐缺失文件或写完剩余变更。若目标被外部
修改或日志校验失败，保留现场并报错。该机制保证遵循同一协议的读取方能恢复完整配置。
外部工具在写入期间可能读到不同批次的文件。桌宠设置独立保存。

图色规则保留原 JSON 键，写入值与界面文案分开维护。

| 字段 | 保存标识（按界面顺序） | 中文显示 |
| --- | --- | --- |
| `triggerFeedbackType` | `none`、`popup`、`audio` | 无、弹窗、播放音频 |
| `postTriggerAction` | `loop`、`reverse_wait`、`jump` | 正向循环、反向等待、切换至另一状态 |

读取时接受固定标识、原中文名称及“恢复原状态”“跳转至另一状态”“跳转至状态”等历史名称。
只有主字段为空时才读取旧字段 `triggerFeedback` 或 `conditionLimit`。未知值沿用无反馈和正向循环。
保存时将已知名称转为固定标识。未知动作保留原值，直到用户重新选择对应动作。

## 快捷切换服务实现归属

`quick_switch_service.cpp` 保留服务构造和析构。运行时实现位于
`features/quick_switch/`，统一使用 `quick_switch_` 前缀：

| 文件后缀 | 职责 |
| --- | --- |
| `service_impl.h` | 私有共享状态、原子键映射、长按会话状态和线程同步字段 |
| `key_mapping.cpp` | 键盘身份索引、键鼠方向映射、冲突优先级与映射版本检查 |
| `capture.cpp` | 录入启动/取消、已按下键忽略、可捕获输入的消费和录入通知 |
| `input_dispatch.cpp` | 通用按下/松开流程、重复键消费、普通切换请求与释放清理 |
| `keyboard_input.cpp` | 键盘钩子事件解码、左右修饰键解析、全局键盘按下/释放跟踪与合成输入过滤 |
| `trigger_hold.cpp` | 图色切号长按会话、取消/前台校验、短按方向切换或原键回放 |
| `mouse_input.cpp` | 鼠标按键解码、侧键切换和全局鼠标按下/释放跟踪 |
| `foreground.cpp` | EVE 进程识别和前台窗口判断 |
| `signal_dispatch.cpp` | 从钩子线程排队投递 Qt 信号，以 `QPointer` 检查服务生命周期 |
| `hook_thread.cpp` | 钩子注册/注销、消息循环、启动握手和线程停止/回收 |

运行时模块共享同一个私有 `Impl`，通过原子操作与钩子线程中的每键状态同步输入。
长按状态处理与录入处理返回可选结果。有结果时直接消费或传递当前事件，无结果时
继续原有调度流程。短按回放仍携带专用合成标记，避免自己的回放再次触发钩子。
非 Windows 的服务接口继续采用原有失败通知/空操作实现。

## 平台服务与线程

原生 DLL 按功能组织，`native/src/eve_viola_native.cpp` 提供 API 版本入口。

| 文件（位于 `native/src`） | 职责 |
| --- | --- |
| `eve_window_identity.cpp` | 查询窗口进程路径，确认 EVE 客户端身份；枚举和激活共用。 |
| `window_enumeration.cpp` | 任务窗口过滤、标题匹配、窗口枚举与排序、列表分配及释放。 |
| `window_thumbnail.cpp` | DWM 缩略图注册、源尺寸查询、属性更新与注销，以及最小化源窗口的后台恢复。 |
| `window_activation.cpp` | 输入线程临时连接、窗口还原、前台激活重试及失败闪烁。 |
| `window_capture_pixels.cpp` | 兼容像素缓冲截图、分阶段性能记录、缓冲分配及释放。 |
| `window_capture_frame.cpp` | DIB 帧截图、工作线程缓存、保留帧所有权及 GDI 资源释放。 |

`native_platform.h` 统一 Windows 头文件设置，`native_status.h` 提供内部返回码，
`capture_timer.h` 提供两条截图路径共用的计时工具。公开接口以
`native/include/eve_viola_native.h` 为准；API 版本为 3。截图缓存按工作线程隔离，
保留帧不会被后续截图覆盖。

实时预览使用 DWM 缩略图。像素统计的备用方式使用 `eve_viola_capture_frame`，通过
`PrintWindow` 渲染完整窗口后返回客户区的 DIB 视图；失败时尝试从源窗口 DC
执行 `BitBlt`。网关再按配置区域扫描像素，相同区域只扫描一次。截图子进程为备用方式单独维护线程池，连续回退时可复用整窗 DIB。备用线程空闲 8 秒后退出，随线程释放位图，即使 WGC 一直在采样也能回收。两种方式仍共用调度器的两个采样名额。

像素统计默认使用 WGC，已有配置中的 `useGraphicsCapture` 布尔值优先。采样线程按需共享一个同程序的 `--capture-worker` 子进程。子进程在单实例检查前进入管道读写循环，不创建界面，也不加载用户配置。最多两路截图并行，共用一个支持多线程访问的 D3D11 设备。子进程按完成顺序写回各批结果，整批写入期间独占输出管道。父进程在独立线程中按请求编号分发回复，将所需客户区像素直接读入统计用图像。最后一个采样线程退出时释放管道线程和子进程。Windows 作业对象在主进程退出时清理子进程。WGC 在子进程中按批次创建捕获会话，使用新帧后关闭，
空闲时没有常驻取帧循环。D3D11 设备可跨批次复用。GPU 端仍接收窗口帧，
通过 `CopySubresourceRegion` 只读回裁剪后的监测框。同批有整窗请求时共享一次整窗读回。
返回的帧尺寸始终使用完整客户区，避免破坏调度器的尺寸变化检测。手动冻结和 DWM 显示独立。

每个进程首次使用 WGC 时异步请求一次无边框权限。授权后在每次 `StartCapture` 前设置
`IsBorderRequired(false)`。等待授权、拒绝授权或接口不可用时仍正常采样。首页显示本会话的请求状态，
最终是否显示边框由 Windows 决定。

WGC 等待新帧的上限为 180 毫秒。父进程对每次后端请求另设 1.5 秒期限，覆盖排队、启动、会话创建、GPU 同步、关闭和像素传输。请求超时后丢弃迟到结果，停止向该子进程派发新任务。若另一路仍在执行，允许它在自身期限内完成，然后终止旧进程。等待重建的请求保留原期限。若共享进程崩溃，两路未完成的请求都会失败。WGC 失败时同批回退到原方式，
每个来源独立等待 30 秒再试。切换选项清除等待状态。运行日志中的
`statistics_capture_backend` 记录各来源的后端变化和原因。原方式失败会记录 `statistics_capture_failed`，本批返回不可用并释放调度名额。最小化或停止渲染时无法保证画面更新。

逻辑绑定缓存会核对上次判断就绪时各小窗实际绑定的 HWND。即使目录和小窗对象都没变，缩略图恢复后也会重新计算所需颜色并登记采样。首页依据调度器的有效登记显示空闲或采样状态。

`ActivationCoordinator` 拥有冷却、鼠标与键盘共用的输入静默期、待激活请求和触发仲裁。时钟与
实际激活操作可注入。键鼠输入活动接口供钩子线程调用，其余策略操作在应用线程
执行。`ApplicationServices` 创建一个协调器，由快捷键服务和全部小窗共享。协调器通过注入的
函数调用 `NativeGateway::activateWindow`，网关提供原生激活和资源操作。
输入静默沿用 `automaticActivationMouseQuietPeriodMs` 配置，任一键鼠按键按住时
持续抑制自动激活，全部松开后按最后一次释放重新计时；钩子退出时清理按住状态。

`WindowCatalog` 共享短期窗口快照，并用一个五秒监控器服务游戏恢复、图色绑定和分区检测。
监控刷新将同一份 `WindowSnapshot` 交给各使用方。工作区恢复和快捷键补建绑定也各自
复用本轮快照，恢复协调器不再自行枚举。显式源列表刷新、组内切换和长按切号选取目标时使用新快照。
`available` 为真时，空列表表示枚举成功且没有来源。枚举失败时报告错误，快照中的旧列表
仅供显示。下一次请求快照时重新尝试枚举。
普通列表可复用 1.5 秒内的快照。小窗检查来源是否仍存在时，共享最近 2 秒内的
枚举结果或错误。读取缓存不会刷新时间戳。原生枚举先检查标题，再查询候选窗口的
DWM 隐藏状态及进程身份。

分区设置沿用 `onlyShowWhenEveDetected`。启用且有待显示的线条和游戏窗口时，
`FrontmostWindowMonitor` 合并 Windows 窗口事件，按层级从前往后查找各屏幕上的
首个普通应用窗口，用目录已验证的句柄判断是否为 EVE。判断使用原生屏幕坐标和
DWM 可见边框，跳过最小化、隐藏和悬浮工具窗口。目录定期刷新时也会重新判断。
临时显隐只更新覆盖层，不改写保存的显示开关。

主窗口向 `StatisticsCoordinator` 注入批量统计与冻结截图回调。批量统计返回按请求顺序
排列的结果和帧尺寸，供调度器交付统计和计算工作负载。调度器使用两个捕获工作线程、
同源互斥和版本检查。
统计以当前最短间隔为基准拍，共享同一个单调时钟起点；较长间隔向上取整为
基准拍的整数倍。例如 1.5 / 3 / 6 秒分别每 1 / 2 / 4 拍采样。
每个源窗口（HWND）有固定相位，同源同拍请求合并截图。首次派发前按 HWND
排序，将源窗口均匀分散在基准拍内；例如五个 3 秒源的偏移为 0 / 600 / 1200 /
1800 / 2400 毫秒。源窗口数或基准拍改变时，按“基准拍 × 排序索引 ÷ 源窗口数”自适应重算
相位，不硬编码账号数或毫秒偏移。同源多个区域只计一个源。重排后的到期时间
不早于已有计划到期时间，避免增删账号触发提前重采；因此重排过渡期可能延长
一次采样等待。编辑区域不改变源排序，同源不同统计间隔继续共享相位并同拍合并。
迟到和执行中的过期拍不补采，也不以实际派发时间重置周期；同源截图完成后的
最短冷却仍生效，受限的采样允许延迟，后续计划到期时间仍回到该源的固定相位。
实际截图继续受两个工作线程的并发限制。
批量增删区域时，调度器在下一次派发前统一计算相位。修改区域或颜色仍立即更新
版本，使旧结果失效。排期从已有截止时间对齐，避免无关编辑推迟已到期的采样。
单次定时器直接等待最近可执行的截止时间。所有来源都忙时停表，由完成回调重新
安排。长时间暂停期间错过的拍数按时间差一次算出，性能记录中的
`scheduler.skipped_intervals` 应读取 `units` 获取跳过的拍数。
冻结画面也在后台执行，工作任务只持有原生函数表和值数据，不操作 QWidget。
小窗冻结请求与统计共用工作线程。线程被占满时，统计等到有空位才组装批次，以便
合并等待期间的区域变更。冻结请求有并发上限，取消后相同小窗的旧请求仍占据运行名额直到完成，避免
快速取消和重试堆积任务；迟到结果按请求编号丢弃。隐藏小窗或编辑待冻结画面的
区域、显示内容和缩放时取消旧请求；调整统计登记不取消交互截图。

区域预设的“调整区域”通过独立的单线程池按需获取一张整窗定格画面。即使两个采样线程都在等待 WGC，
预览也可以对同一个窗口调用原生截图。后台统计仍保持两线程上限、同源互斥和原采样间隔。
预览线程空闲约一秒后退出。取消后立即重开时，最多保留一个待处理请求，旧结果按编号丢弃。
对话框关闭后取消等待，正常退出程序时仍等待已开始的截图完成。

停止调度立即失效登记和冻结请求，不在界面线程等待。正常退出在事件循环中
等待 `idle`，随后销毁小窗和服务；直接销毁协调器时仍保留线程等待屏障，以
保证资源安全。手动冻结和预设预览仍在主进程中调用 `PrintWindow`，异常源窗口可能延长这些操作的退出等待时间。等待期间正常关闭流程继续处理界面事件。

主窗口的“强制退出”在等待期间仍可使用。按钮按下时，`ApplicationShutdown::forceQuit` 直接调用
`TerminateProcess` 结束当前进程，跳过配置保存、托盘清理、后台等待、对象析构和日志刷新。
鼠标按下时按钮不抢焦点，以免输入框失焦触发保存。尚未写入的更改会丢失。

性能记录中的 `scheduler.result_age` 表示派发到结果交付的单调时钟耗时。
调整捕获后端或扫描算法时，应比较捕获、扫描、延迟和失败指标。

## 验证与维护

构建和 CTest 命令见 [README](../README.md#测试)。测试入口由
`cpp/CMakeLists.txt` 与 `native/CMakeLists.txt` 定义；历史构建结果不代表当前
工作区的验证状态。

| 维护范围 | 主要测试入口 |
| --- | --- |
| 状态、临时模式、预设恢复与窗口目录 | `cpp_architecture_services_test`、`cpp_replica_manager_test`、`cpp_replica_workspace_test` |
| 配置保护、迁移与分章节保存 | `cpp_app_config_test`、`cpp_config_modules_test`、`cpp_page_feature_services_test` |
| 图色规则、像素计算与后台统计 | `cpp_color_logic_engine_test`、`cpp_pixel_statistics_test`、`cpp_statistics_coordinator_test` |
| 原生接口、截图资源与 DWM 恢复 | `cpp_native_import_test`、`cpp_native_gateway_test`、`eve_viola_core_tests`、`eve_viola_capture_tests` |
| 小窗、列表、页面与桌宠交互 | `cpp_replica_window_test`、`cpp_main_window_test`、`cpp_page_partition_page_test`、`cpp_expedition_timing_page_test`、`cpp_desktop_pet_widgets_test` |
| 快捷输入、音频、性能记录与应用生命周期 | `cpp_quick_switch_service_test`、`cpp_audio_feedback_manager_test`、`cpp_performance_recorder_test`、`cpp_single_instance_test`、`cpp_app_smoke` |

真实多客户端 CPU、GPU 和音频设备行为需在桌面场景测量。性能采样入口为
`scripts/profile_performance.ps1`；`-CompareLegacy` 比较旧像素复制接口与 DIB
帧接口，两者都使用完整窗口捕获。
使用 `-CompareWgc` 可按同一配置先测原方式，再测 WGC。查看 `wgc.capture` 的尝试和失败次数、
`wgc.fallback` 的回退批数以及包含回退开销的 `statistics.total`。不传对照参数时按配置选择后端。
可在 Windows 桌面单独构建并运行 `eve_viola_capture_check`，用被遮挡的测试窗口验证颜色、尺寸变化和边缘裁剪。
采样工具等待预热任务全部返回后开始计量。测量窗口结束时停止交付，报告用
`in_flight_at_stop` 和 `drain_ms` 标出尚未完成的批次及等待时间。批次和 CPU
统计包含这段收尾，交付数量只计算窗口内收到的结果。CPU 时间包含采样工具和截图子进程。预热失败单列在含预热的总数中。

没有游戏客户端时，可在已加载 MSVC x64 的 PowerShell 中运行独立基准。
该目标按需构建，耗时不作为 CTest 通过条件。

```powershell
& 'D:\Programming\Qt\Tools\CMake_64\bin\cmake.exe' --build --preset qt-release --target eve_viola_runtime_benchmark
$env:Path = "D:\Programming\Qt\6.11.2\msvc2022_64\bin;$env:Path"
.\build\qt-release\cpp\eve_viola_runtime_benchmark.exe
```

像素基准使用固定种子的 1920×1080 RGB 图像和预编译颜色计划，输出计数与
21 次扫描的中位耗时。批量登记基准覆盖 30 个来源、300 个区域到首次派发。
定时基准使用真实 Qt 事件循环和即时返回的模拟截图，每个来源交付两次，
记录调度定时器触发次数，以及相对计划时刻的交付延迟。比较版本时应在同机、
相近负载下重复运行，先核对颜色计数和交付数量，再比较耗时。此处延迟不含
真实窗口截图、工作线程排队、音频或屏幕显示。实机还应检查
`scheduler.lateness`、`scheduler.worker_wait`、`scheduler.result_age` 与失败次数。

`scripts/deploy_qt.ps1` 保留分发目录中的配置和日志，并在清除 Qt SDK 路径
变量后使用 Windows 平台插件检查启动。开发测试使用的 `offscreen` 插件不属于
分发包。

### 2026-12-04 实机对照

Windows x64 Release、Qt 6.11.2，使用同一版测量工具和 DIB 捕获后端，对照改动前后的
统计调度与像素计算。5 个未最小化的 EVE 客户端各采集完整的 2560×1521 客户区，
使用内置颜色和 1500 毫秒间隔。按旧、新、新、旧运行，每轮预热 3 秒后测量 30 秒。

| 指标 | 改前第 1 轮 | 改前第 2 轮 | 改后第 1 轮 | 改后第 2 轮 |
| --- | ---: | ---: | ---: | ---: |
| 采样进程 CPU（单核为 100%） | 29.74% | 29.96% | 12.40% | 13.59% |
| 平均像素扫描（毫秒） | 90.98 | 87.57 | 26.89 | 28.99 |
| 派发至交付均值（毫秒） | 133.58 | 127.20 | 66.90 | 68.19 |
| 各来源交付耗时 P95 的最大值（毫秒） | 285 | 191 | 90 | 92 |
| 窗口内交付数量 | 90 | 91 | 95 | 95 |

四轮均无失败或不可用结果。改前第 2 轮结束时还有一批正在执行，计入扫描耗时，
未计入交付。两版原生捕获平均耗时均约 40 毫秒，主要节省来自扫描。
交付耗时从调度派发开始计算，画面变化到下一次采样的等待仍取决于采样间隔和同源冷却。
这些数字只描述本次负载下的采样进程，不能直接推算整机、游戏或完整界面的 CPU 占用。

同机独立基准中，登记 300 个区域到首次派发的中位耗时由 3.08 降至 0.28 毫秒。
单源 6 秒间隔交付两次，调度定时器触发由 7 次降至 2 次。十源各交付两次时，
触发由 26 次降至 20 次，交付延迟 P95 由 20 降至 15 毫秒。定时结果随系统负载波动。

## 区域图色逻辑与源窗口实例

区域预设新建时分配 UUID，改名和覆盖编辑保留 ID。普通小窗的 `regionPresetId`
记录关联，`regionPresetName` 缓存显示名。图色条件、切换目标和实例的窗口映射键
使用 `region-preset-id:<id>`。实际小窗 ID 保持原值，以保留位置、尺寸锁和手动微调。
`logicRegionTemplates` 将预设的区域和统计间隔转换为运行时采样配置；这些配置不会保存到普通小窗列表。
无 ID 的旧预设按名称生成确定的 UUID，重复读取结果一致。旧 `region-preset:<name>`
按原名称迁移，找不到时保留缺失标记。已有 ID 的引用只按 ID 解析，删除后同名重建需要
手动重选。未指定关联的小窗保留按区域匹配的兼容路径。

用户主动选择“自定义”时，小窗保存可选布尔字段 `customRegion: true`，并清除预设 ID 和名称。
刷新、重启、恢复休眠小窗及切换整套预设时都保留该选择。重新选择预设会解除自定义状态。
旧配置没有该字段时沿用原匹配行为。普通自定义小窗不参与坐标推断，已有图色实例通过
`windowIds` 建立的明确关联仍有效，继续提供图色采样所需的容差和显示边距。

`LogicListPage` 展示 `LogicBindingConfig`，每份实例只选一个源窗口。
`ui/color_logic_coordinator.cpp` 负责规则广播、区域设置和小窗状态同步。
`ui/color_logic_bindings.cpp` 负责同一协调器的绑定编辑、快捷键切换与刷新防重入。
快捷键需要补建目标时，`ReplicaRestoreCoordinator::tryBindings` 暂存原绑定、小窗状态和
休眠记录。目标窗口全部就绪后才更新运行规则。切换成功才提交布局，失败时通过生命周期
协调器同步移除本次新建的小窗，恢复已有窗口和休眠记录。准备期间抑制中间刷新与延迟保存。
规则页和逻辑列表页创建时读取当前状态，之后订阅刷新通知。页面销毁后，运行时仍会同步
小窗、规则和采样。重新创建页面不会触发枚举或重置规则。
枚举失败时暂停来源选择和小窗补建。已有绑定只有在来源身份仍匹配且小窗句柄通过检查时
才能继续运行。停用、删除、样本过期和来源失效仍然生效。待补建请求留到下次成功枚举处理。
桌宠临时停用的账号只影响传给运行时的绑定副本。编辑绑定时先同步采样，再通知主窗口
安排保存并更新游戏窗口恢复监控。
`planLogicBinding` 展开入口逻辑及跳转链，为所有区域生成实例专属窗口标识，并重映射跳转编号。
`planLogicReplicas` 用配置与实时窗口快照计算绑定关联、复用和所需窗口。
`planLogicReplicaRestore` 根据活动及暂缺的小窗计算恢复动作。恢复协调器成批应用计划，
更新小窗及列表行的状态，由主窗口刷新分组与筛选。`LogicBindingRuntime` 验证源窗口和区域范围，同一定义
可绑定多个来源，各实例独立维护采样和状态。

`WindowColorLogicEngine` 使用调用方提供的单调时间维护最新采样、有效期、组合条件、待执行令牌、触发次数和跳转状态。
每个运行时规则实例独立执行滚动限次。`triggerLimitCount` 为 0 时不限次，否则只保留最近 `triggerLimitSeconds` 秒内发出触发令牌的时间，反馈失败或取消也不返还次数。
常驻和摸鱼提醒共用限次记录，摸鱼提醒仍不增加常驻触发计数。采样失效、条件解除和中键切换均保留限次记录。实例重建或程序重启后重新计数。
达到上限时不发令牌，不排队，也不增加定时器。反向等待和摸鱼提醒只响应新的条件边沿，循环和跳转在后续采样仍满足且有剩余次数时可再次触发。
`colorRuleTransition` 根据后续动作和执行结果决定是否等待新样本重试、跳转或结束闪烁。
本地槽位引擎切换到另一槽，共享窗口引擎按规则编号切换。目标仍有未完成反馈时保留令牌，
在收到新的匹配样本前，该反馈不能再次推进规则。过期和重复令牌不会触发跳转。
`WindowColorLogicRuntime` 连接采样与反馈，反馈完成前重新检查有效条件，并处理模式切换、音频和弹窗完成回调。
完成后按引擎返回的 `WindowLogicCompletion` 清除闪烁或同步采样。
引擎按小窗索引关联规则和所需颜色，保留规则顺序及暂未启用的跳转目标。
无关小窗的样本不触发刷新。新样本到达时先处理过期状态，再判断是否重新满足条件。
运行时仅为最近到期的样本或账号提示设置单次定时器，两者都没有时停表。
逻辑定义及实例绑定保存在 `colorRules.json`；运行时窗口及重映射编号不持久化。
高级逻辑页面、状态机和配置加载入口已移除，旧文件不再读取。
