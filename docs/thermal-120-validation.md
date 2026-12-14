# Poa：120 FPS 目标下的应用内温控

## 本次范围

只修改本项目自身的渲染、采集、检测调度和温度监测。不改设备全局刷新率、系统温控、CPU/GPU 频率、其他应用或游戏数据；不改 V14-26s 模型、检测阈值、瞄准/后坐力控制器。

**120 FPS 是目标，不是硬件保证。** 系统过热降频、游戏自身负载、采集通道和推理耗时都可能使实际速度低于 120。本次未构建/安装 APK，尚无持续游戏负载下的温度或帧率实测结论。

## 已接入

- 悬浮渲染由原来的常态 60 / 菜单 90 上限改为统一 120 Hz 目标。
- 以单调时钟的绝对截止时间调度；普通睡眠误差不逐帧累加，严重超时跳过过期时间槽而不突发追帧，不忙等。
- `WindowManager.LayoutParams.preferredRefreshRate=120` 和采集 Surface 的帧率提示仅作用于本应用窗口/表面，系统可以不采纳。
- MediaProjection 不再按回调时间限流，Root 不传 `--max-fps`，按默认值 0 发布。采集 Surface 的 120 Hz 提示保留。高刷输入可能增加拷贝负载，需测温。
- `pipeline/detection_pipeline.cpp` 的 `DetectionClock` 用约 8.33 ms 的绝对时间间隔调度检测。新帧早到时可被更新帧替换，末帧仍可处理；处理超时不另等一周期。不重复消费同一帧，不以温度档位降低检测目标。
- 悬浮读数 `DET 实测/120` 为完成结果的间隔数除以时间跨度（最近一秒内，每 200 ms 左右采样），无结果超过 1 秒归零。性能页单列 P95 检测间隔，和 EGL 提交、调度间隔、运行时推理耗时分别统计。
- `PowerManager` 热状态回调、10 秒一次的 thermal headroom（10 秒预测）和电池温度采样。未知数据不会显示成正常低温；无 wake lock、无后台高频温度轮询。
- 内置四级策略：正常、精简、高温精简、系统保护优先。立即升级；温度回落并留出余量后，连续 30 秒才降低一级，避免来回抖动。
- 温控只减少玻璃装饰/重复描边及圆形细分，不改 120 目标、不改检测模型或跟踪精度。严重过热依旧由系统安全策略处理。
- 壁纸从七张全常驻改为按需驻留：当前背景保留；只有正常温度且打开主页图库时才加载其他预览。关闭图库或升温释放其他纹理。JPEG 解码移到单工作线程，最多一张位图在途，结束时回收；GL 上传仍在 GL 线程，不能承诺切换图片绝对零卡顿。
- 性能统计区分：检测率、渲染调度率、成功 EGL swap 提交率、P95 调度间隔和晚帧比例。EGL 提交率不是屏幕物理呈现率，更不是游戏 FPS。静止画面继续复用，不提交无意义重复帧。
- 性能数字刷新为 4 Hz，输入和倾斜更新仍按 120 Hz 目标调度。

## 阈值说明

任一有效信号达到更高档即进入该档：

| 档位 | Android 热状态 | headroom | 电池温度 |
|---|---:|---:|---:|
| 精简 | ≥ 1 | ≥ 0.70 | ≥ 39°C |
| 高温精简 | ≥ 2 | ≥ 0.85 | ≥ 42°C |
| 系统保护优先 | ≥ 3 | ≥ 1.00 | ≥ 45°C |

headroom 越接近 1 越接近系统严重热限制，不是剩余百分比。电池温度只是辅助信号，不代表 CPU、GPU 或外壳温度。阈值是本应用的保守绘制策略，不是设备通用安全温度认证。

## 检测 120 Hz 专项验证（本次）

`build/detect120/` 隔离测试，使用实际 ROI 入口、双线程流水线、跟踪和回调，8×8 合成输入，模拟推理休眠 1 ms。每组 4 秒，统计从首个结果至最后结果的间隔，含结束时待处理帧。

| 输入 Hz | 输入数 | 完成数 | 实测完成 Hz | P95 检测间隔 ms |
|---:|---:|---:|---:|---:|
| 60 | 240 | 240 | 59.99 | 17.274 |
| 120 | 480 | 480 | 119.97 | 9.107 |
| 165 | 660 | 481 | 120.00 | 8.611 |
| 240 | 960 | 481 | 120.00 | 8.586 |

以上不是 V14-26s 或 Android 采集真机跑分。验收看实际 DET、P95 检测间隔、推理时间和帧龄；单路推理持续超过 8.33 ms 时无法完成 120 次/秒。

- 原生回归 489 → 494 项，前后同样 11 项既有失败。17 项流水线和 3 项检测调度/统计专项均通过。
- Kotlin 全量编译检查、温控 7 项、C++ 语法、UI 烟雾与 112 次绘制检查通过。隔离目录未复制字体，UI 测试首次找不到字体，改在项目根目录运行同一测试二进制并读取原字体通过。
- 12 个源码和测试文件接入后逐一比对隔离快照相同。未构建或安装 APK。

## 早期温控版验证（采集门控已由上述新方案取代）

1. **先在 `build/thermal-check/stage` 隔离验证，再接入源码**：7 项 C++ 调度/采集门控/真实统计测试，7 项 Kotlin 温控/迟滞/采集门控测试通过。
2. Kotlin 全部主源码编译检查通过（含 Android SDK 35 API）。检查环境的 Jansi 原生彩色终端组件因共享存储 noexec 报警，但编译器退出 0，class 产出成功。
3. JNI、ImGui 渲染和 Root capture C++ 语法检查通过。
4. 7 项 Kotlin 温控测试与原有 4 项倾斜测试，共 11 项通过。
5. 原生全回归：本轮修改前 **482 项 / 11 项失败**；修改后 **489 项 / 同样 11 项失败**，新增 7 项全通过，无新增失败。
6. 现有 5 项后坐力模拟测试通过，仅作为未改坏既有行为的检查，不等于完成高后坐力实机优化。
7. ImGui 页面几何/真实交互烟雾测试通过；修复测试代码落后于现有 Draw 签名及图库上方布局导致按钮未滚入视区的问题。
8. 温控 UI 覆盖四个档位、横竖屏、七个页面，共 112 次布局/绘制检查通过。固定测试页面顶点从 2760 减少为 2640，**不代表整机功耗降幅**。
9. 445 个界面中文码点均可由随包字体覆盖。JVM AWT 字体测试受本容器 Fontconfig 缺失影响，改用 TTF cmap 解析核查，没有用该环境错误冒充字体通过。
10. 本机容器运行 5 秒纯调度验证：120.00 Hz，P95 8.426 ms，晚帧 0%，线程 CPU 时间 18.40 ms。负载仅为每帧阻塞等待 1 ms；**这是调度器测试，不是 App、GPU、模型或游戏 120 FPS 性能证明**。

### 未解决的既有 11 项原生失败

- `the_camera_is_calibrated_while_the_player_turns_it_by_hand`
- `screenrecord_frames_are_read_at_the_right_offsets`
- `screenrecord_gives_back_the_square_and_not_the_whole_display`
- `screenrecord_flips_the_rows_back_the_right_way_up`
- `screenrecord_is_told_which_file_name_means_standard_output`
- `screenrecord_ends_cleanly_when_the_stream_stops`
- `screenrecord_refuses_a_square_that_does_not_fit`
- `screenrecord_streams_through_a_pipe`
- `screenrecord_records_smaller_and_maps_the_square_back_through_the_scale`
- `screenrecord_is_started_again_when_the_stream_ends`
- `the_extra_fingers_ids_look_like_the_kernels_not_a_counter`

本轮对照确认它们修改前就存在；未将所有原因统一归为环境，也未修复这些问题。

## 构建后的真机验收（由用户构建）

在相同亮度、充电状态、画质、室温和场景下比较旧版/新版，至少运行 15–20 分钟，并分别记录冷机和热机：

- 游戏自身/Perfetto 的实际 FPS 与帧时间；不要用悬浮层 EGL 次数代替游戏 FPS。
- 面板性能页：调度目标 120、实测调度、P95 间隔（理想接近 8.33 ms）、晚帧率、检测率、帧龄、系统热状态和电池温度。
- 打开/关闭图库、切换背景、快速隐藏/恢复悬浮层，确认背景正常、纹理回收后可再次加载，菜单/倾斜/点击不失效。
- 观察持续高温时是否减少装饰且没有主动把渲染目标降为 60/90。

提升原来的 60/90 帧上限本身会增加部分工作量。因此即使删除了冗余工作，在没有上述对照测量之前，也不能声称新版一定比旧版更凉或保证稳定 120 FPS。

## 文件

- 调度和统计：`app/src/main/cpp/core/frame_cadence.h`
- 温控策略/监测：`app/src/main/java/com/aimbuddy/ThermalPolicy.kt`、`ThermalMonitor.kt`
- 渲染与面板：`OverlayView.kt`、`OverlayNative.kt`、`OverlayController.kt`、`renderer/imgui_menu.cpp`、`renderer/origin_menu.{h,cpp}`
- 生命周期/采集：`AssistService.kt`、`CaptureSession.kt`、`RootCapture.kt`、`capture/root_capture.cpp`
- 测试：`app/src/test/native/thermal_frame_test.cpp`、`app/src/test/java/com/aimbuddy/ThermalPolicyTest.kt`、`app/src/test/ui/thermal_ui_check.cpp`

本地验证日志和修改前快照保留在外部挂载项目 `build/thermal-check/`；编译产物不进入聊天同步。
