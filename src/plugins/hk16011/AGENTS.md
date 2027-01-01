# src/plugins/hk16011 — HK16011 CCD 光谱相机驱动

面向 HK16011 CCD 光谱相机的硬件驱动，实现 `ICameraDriver`。通过厂商 C SDK
（`libHK16011`）通信：UART 走参数协议，FX2 USB 批量端点走图像数据。

---

## SDK 概况

| 项目 | 说明 |
|------|------|
| 公开头文件 | `include/hk16011.h` —— **仅此一个**，其余 `src/` 下的头文件属 SDK 私有，外部不得 include |
| 产物 | 共享库 `bin/HK16011.dll`（Linux：`lib/libHK16011.so`）+ 导入库 `lib/HK16011.lib`；`libusb-1.0` 与 `libserialport` 已静态并入，`HK16011.dll` 只依赖系统 DLL |
| 传递依赖 | 无。插件只链 `HK16011::HK16011` 一个 target，不再手工补 `setupapi` / pthread 之类 |
| CMake 包 | `lib/cmake/HK16011/`：`find_package(HK16011 CONFIG)` + `HK16011::HK16011`。target 自动带 include 目录和 `HK16011_SHARED` 编译宏（头文件据此走 `__declspec(dllimport)`） |
| pkg-config | 没有，但也不再需要手工传 `-I` / `-L` / `-l` |
| 设备 | Cypress FX2 复合设备（VID `0x04B4` / PID `0x00F1`）：图像走 EP2 bulk，命令走同一设备的 **CDC 接口**（`/dev/ttyACM*`）。SDK 2026-12-26 起默认按 `04b4:00f1` 找串口桥；CH340（`1a86:55d4`）需 `-D` 覆盖。Windows 侧用 WinUSB（`04-driver/hk16011/inf/`） |
| 平台 | Windows / Linux 共用同一棵 SDK 树（MSVC 2022 或 g++） |

构建并安装 SDK（安装前缀就是插件要的 `HK16011_ROOT`，包里的版本是 0.3.1）：

```bash
cmake -S 04-driver -B 04-driver/build -DCMAKE_BUILD_TYPE=Release
cmake --install 04-driver/build --prefix C:/sdk/hk16011
```

**参数总量 38 个**，由 `LISTPARAMS` + 逐个 `GETINFO` 在 `HK16011_Open` 时探测并缓存。

---

## 采集：唯一真正需要记住的规则

### `ACQ fetch <n>` 要求 n 帧已全部缓存，否则 ERR 5

有界 fetch 只有在设备的 n 帧**都已经进了 DDR3 缓存**之后才会被接受，
否则固件回 **ERR 5（device busy）**。这与曝光速率直接相关：1024×64 下 8 秒
只能缓存 13 帧，所以 `burst 20` 会因等不到 20 帧而被拒。

厂商例程 `examples/capture_burst.cpp` 演示的就是正确写法 ——
`StartCapture` 之后轮询 `HK16011_GetFrameNumReady()` 直到 `>= count`，再 `StartFetch(count)`。
厂商自己的回归测试 `test_acq_fetch_insufficient` 也把这条钉死了
（1 帧缓存时 `ACQ fetch 3` → ERR 5）。**这是设计行为，不是缺陷。**

`ACQ fetch 0`（连续）没有帧数前置条件，任何时候都能用。

### 实测：正确的时序下一切正常

| 序列 | 结果 |
|------|------|
| `StartCapture(n)` → 等 `frame_num_ready >= n` → `StartFetch(n)` | N=1,1,2,3,5 全部 5/5 精确命中 |
| 同上但**不做** RESET | 6/6 命中 —— 不需要 RESET |
| 同上，Open 之后的**第一次**采集 | 3/3 命中 —— 不存在冷启动 |
| `StartCapture(0)` + `StartFetch(0)`，收到 N 帧自停 | 3/3 命中 |

> 这些行曾经被误读成「`ACQ burst` 会丢最后一帧」「`fetch 1` 有固件 bug」
> 「首次采集是冷启动」「EP2 FIFO 里有脏数据」。**都不成立。**
> 真正的共同原因只有一个：早发的 `ACQ fetch` 撞上了还在进行中的采集。
> 额外排空 EP2（512 字节为单位、连读 3 次 50 ms 超时）实测每次读到 0 字节，
> 即 FIFO 里本就没有残留，排空这一步没有贡献。
>
> 上表是**有界 fetch** 的实测。它成立过，也曾因此成为驱动唯一的可用路径；
> 固件修好连续 fetch 之后（见下）驱动不再走这条路，这张表只作为对照。

### 驱动为什么一律用连续 fetch

因为**有界 fetch 需要阻塞等待**：要发出 `ACQ fetch n` 就必须先等
`frame_num_ready >= n`，而驱动跑在 GUI 线程上，一个 20 帧的连拍就是十几秒界面卡死。

驱动沿用设备自己的采集模式（0 = live、1 = single、≥2 = burst），
但**不论哪种模式一律 `StartFetch(0)`**，在第一帧曝光之前就发起；
有界帧数由 `deliverQueuedFrames()` 发满 N 帧后自行
`AbortFetch` + `AbortCapture` 收尾。`startCapture()` 永不阻塞，首帧能尽快送达。

> **连续 fetch 对 single / burst 的丢帧已经修好**（固件 `ccd.c` v1.13）。
> 曾经的症状是 single 一帧都不回、burst 恰好丢最后一帧，规律是「发起 fetch 时
> 采集是否已结束」。根因：`FRAME_WRITTEN` 里「有新帧就发」的触发块原本挂在采集环
> 继续推进的路径末尾，single 与 burst 收尾的**提前 `return` 从上方绕过了它**。
> 修法是用 `keep_capturing` 标志消掉提前 `return`，让触发块收在唯一出口，
> 发送与采集环是否收尾彻底解耦。
> 所以现在「有帧即读」是安全的，也是三种模式唯一共用的策略。

> 另一条真实存在的约束：`StartFetch` 报 `InvalidArg`（-1）时，几乎都是因为
> `image_width` / `image_height` 没被**写过**。SDK 只从 `SetParamValue` 调用里学几何
> 尺寸，单纯读取不填内部字段。驱动因此在每次开始采集前主动回写一次当前几何值（幂等）。

---

## 驱动板上电门控（`driver_ready`）

2026-12-26 固件新增只读布尔参数 `driver_ready`：驱动板已连接且 -5V LDO 已上电
（PG 输入，软件 100 ms 消抖）。它是「参数写不进去 / 采集起不来」最常见的解释：

| `driver_ready` | 固件行为 |
|----------------|----------|
| 0 | 带硬件 Apply 的 `SETPARAM`（CCD 配置、ADC/TEC、`image_width`…）回 `ERR 5 driver not ready`，**值不写入参数表**；`ACQ single/live/burst` 同样回 ERR 5；遥测与 TEC 环都不跑（`Monitor_Tick` / `TecCtrl_Tick` 不调用） |
| 0 → 1 | PG 上升沿调用 `Protocol_ApplyAll()`，把当前参数集一次性应用到硬件并启动遥测 |
| 1 → 0 | 中止采集、拉低 TEC_EN；恢复后重新应用 |

SDK 把 ERR 5 映射成 `HK16011_ErrorCode_DeviceBusy`（-11），与「采集进行中」是同一个码，
**只看错误码分不出这两种情况**，所以驱动自己读 `driver_ready`（`driverBoardReady()`）：

- `startCapture()` 在 flush 待下发参数、回写几何值**之前**先读一次，为 0 就以
  `StateInvalid` 报错返回。否则失败会先落在那次幂等的 `image_width` 回写上，
  报成「相机拒绝了 image_width」，看不出真正原因。
- `commitParameters()` 只在**有参数被拒**之后才再读一次，成功路径不多花往返；
  被拒时把「驱动板未连接或未上电」补进错误描述。
- 固件没有这个参数、或读取失败，一律当作就绪，交给设备自己回答 —— 不猜。

`driver_ready` 归 `Info`、带 `isDynamic` / `isExtrinsic`，CameraConfigDialog 会像遥测
一样每秒轮询它。未上电时四个 Cooling 遥测是**冻结值**（固件不再轮转 ADS1118），
界面上看到旧读数是正常的，以 `driver_ready` 为准。

`ACQ fetch` / `ACQ abort` 不访问驱动板，未上电时仍可用；`exposure_time_us` 这类
没有 Apply 的纯软件参数也照常接受。

---

## 线程模型

| 线程 | 做什么 |
|------|--------|
| Qt 线程（持有本对象） | 所有 SDK 调用；drain 帧队列并 `emit frameReady()` |
| SDK 内部 reader 线程 | 通过 C 回调交付原始帧 |

回调里只做最小工作：把裸缓冲区包成 `QImage`、推进互斥保护的队列，**不碰任何 QObject、
不 emit 任何信号**。需要唤醒 Qt 线程时用 `QMetaObject::invokeMethod(..., Qt::QueuedConnection)`，
并且用 `m_deliveryScheduled` 做「空→非空」跳变判断，一批只唤醒一次。

帧是**成批**到达的，所以 `deliverQueuedFrames()` 里必须逐帧判上限，否则
`startCapture(2)` 可能发出 3 帧 —— 契约要求的是「恰好 N 帧」。

---

## 参数映射

| SDK `HK16011_ValueType` | EZSpecCam `ParameterType` | 备注 |
|-------------------------|---------------------------|------|
| `Int` | `IntRange` | 读 `min/max/step` 的 `data.i`；带单位下拉的展示为 `FloatRange` —— 见「`exposure_time_us` 的单位下拉」 |
| `Float` | `FloatRange` | 读 `data.d` |
| `Bool` | `Boolean` | |
| `Enumeration` | `StringCollection` | `validValues` 放 **label**，设备只认 token —— 见下 |
| `String` | `String` | |

### 枚举：label 是对外的值，token 是对上设备的值

`validValues` 填的是 `data.s.label`（`Image`、`Idle`…），不是 `data.s.set`
（`image`、`idle`…）。原因不是好看：`validValues` 同时是**下拉框的数据源**、
**校验集合**和**参数当前值**的取值域，三者必须是同一个东西。

这一点如果只改 `validValues` 会立刻出问题：`def.defaultValue` 在固件不报默认值时
回退到「设备当前值」，而设备返回的是 token；`ParameterWidgetFactory::createEnumWidget()`
用 `findData(defaultValue)` 选中项，token 在 label 列表里查不到，
`setWidgetValue()` 里的 `if (index >= 0)` 于是**静默不生效** —— 下拉框停在第 0 项，
用户点确定后 `getWidgetValue()` 把错误值写回去，相机自己换了工作模式。

所以驱动维护两张映射（`m_enumLabelByToken` / `m_enumTokenByLabel`），把值统一到 label：

| 方向 | 位置 |
|------|------|
| 读设备 → 对外 | `readValue()` 经 `toShownValue()` 把 token 换成 label |
| 写入 → 暂存 | `setParameter()` / `setParameters()` 先 `toShownValue()` 再校验、暂存 |
| 暂存 → 上设备 | `fromVariant()` 把 label 换回 token；认不出来的字符串按原样下发 |

**token 仍然可以传进来。** 改之前存下的 `.ini` 里是 `string:image`，照着线上名字写的
CLI 脚本同理；这些都要继续能用，所以 `setParameter` 收 token、只是归一化后再暂存。
`fromVariant` 对认不出的字符串按原样当 token 处理，保证 token 绝不会原样进 GUI、
也绝不会以 label 的形态进设备。

没有 label 的枚举项直接显示 token 本身（当前固件没有这样的枚举）。

### 描述与分类由插件持有（SDK 不再上报）

SDK 曾经在 `HK16011_ParamDefStruct` 里带 `category`，其 `description` 也一直是固件自己
写的文案，两处现均改由插件提供。原因是它们都是**第二份事实来源**：固件一改就会和
EZSpecCam 漂移，与其让两份对不上，不如只留一份。`displayName` 仍取自 SDK。

现在唯一给 hk16011 参数写描述和归组的地方是静态表 `hk16011ParameterMetadata()`，
这张表同时是**白名单**，由 `applyParameterMetadata()` 按「先查后定」的方式套用：

| 方向 | 行为 |
|------|------|
| 固件有、静态表没有 | `qInfo` 点名后**不暴露**，从参数表和值表一并删除 |
| 静态表有、固件没有 | `qInfo` 点名后跳过，不报错 |
| 静态表没写描述 | `qInfo` 告警并回退到 SDK 的文案（`isValid()` 不接受空描述） |

前两条是为了固件增删参数时能立刻看见，而不是让 GUI 里悄悄多出或少掉一个控件；
第三条是因为 `ParameterDefinition::isValid()` 会把空描述判为非法，那样参数就直接消失了。

分组内部的顺序不用写：`order` 保持 LISTPARAMS 下标，GUI 按它排，
于是每组自然沿用固件自己的顺序。

| 类别 | 参数 |
|------|------|
| Core | `exposure_time_us` `read_mode` `readout_rate_khz` |
| Cooling | `tec_enable` `tec_set_temp` `sensor_temp` `environment_temp` `tec_voltage` `tec_current` |
| Info | `camera_name` `driver_ready` |
| Advanced | `adc_gain_r` `adc_gain_g` `adc_gain_b` `adc_offset_r` `adc_offset_g` `adc_offset_b` `tec_kp` `tec_ki` `tec_kd` `mon_dwell_ms` |
| Debug | `mock_mode` `tec_pid_enable` `tec_vcont` `cdsclk_delay` `image_width` `image_height` `bevel_left` `bevel_top` `bevel_right` `bevel_bottom` `blank_left` `blank_right` `frame_capacity` `exception_flag` `exception_cnt` |

**只读 ≠ Info。** `sensor_temp` 等四个遥测虽然只读，但归 `Cooling` —— 它们和
`tec_set_temp` 是同一件事的设定端与读数端。归组看的是参数**拿来干什么**。

**adc_\* 与 `mon_dwell_ms`（2026-10 固件改版）。** 固件把六个 adc 参数从整型码值
改成了物理量浮点：增益 [1, 6] V/V、偏移 [-300, 300] mV，描述文案随改；同时新增
`mon_dwell_ms`（ADS1118 四通道遥测轮询的通道切换稳定延时，四通道一圈 =
4×此值，下次轮转才生效）。它 pacing 的虽然是那四个 Cooling 遥测，但作为
监控环的调节旋钮归 **`Advanced`**（与 `tec_kp/ki/kd` 同组）。

**`readout_rate_khz`（2026-12 固件改版）。** 它取代原枚举 `freq_sel`
（`100k` / `50k`），现在是 10–500 kHz、10 kHz 步进的整数，单位 kHz，默认 100；
垂直脉宽由 RTL 按速率自适应展宽。写入会停止采集并软复位 CCD 流水线（与
`read_mode` 相同），但帧几何不变，所以**不在** `hk16011CriticalParameters()`
里。范围、步进和单位都由 SDK 带回，插件只补描述并归入 Core。

**`tec_pid_enable` / `tec_vcont`（2027-01 固件改版）。** 前者是 PID 闭环开关
（默认 1），后者是开环 DAC 输出电压（0–2.5 V，1.25 V 对应 Vtec = 0，默认 1.25 V）。
`tec_pid_enable = 0` 时 `TecCtrl_Tick` 不再运行 PID，`tec_vcont` 直接驱动 DAC；
仅当 `tec_enable = 1` 且 PID 关闭时才立即输出，否则只保存设定值。切换闭环/开环
会复位 PID。两者都是面向调试/排障的 TEC 环路旋钮，因此归 **`Debug`**：不放进
日常使用的 `Cooling`，也不和 PID 调参 `tec_kp/ki/kd` 一起归 `Advanced`。

### isDynamic / isExtrinsic 与 parameterValue() 的实读

`hk16011ParameterMetadata()` 同时给每个参数标注 `isDynamic` / `isExtrinsic`。
四个 Cooling 遥测、Info 的 `driver_ready` 和 Debug 的 `exception_flag` /
`exception_cnt` 只读且会自行变化，两个标志都给 —— CameraConfigDialog 对
`isReadOnly && isDynamic && isExtrinsic` 的参数每 1000 ms 轮询一次；
`camera_name` / `frame_capacity` 恒定不变，两个都不给，轮询没有意义。

> `acq_state` / `frame_num_ready` 是**有意**不在静态表里的：固件仍会通过
> `LISTPARAMS` 上报它们，所以每次连接都会 `qInfo: not exposing unlisted
> parameter ...` —— 这是白名单按设计在工作，不是异常。要恢复就把表项加回
> `ParameterCategory::Debug`（并带 `isDynamic` / `isExtrinsic`），CameraConfigDialog
> 才会重新轮询它们。

`parameterValue()` 对这两类参数**每次调用都回设备实读**（与 PicamDriver /
HamamatsuDriver 同一契约），实读成功就更新缓存，失败回落到缓存。代价是
每次 GETPARAM 都是 ~9 ms 的 UART 往返：GUI 一个轮询 tick 串行读 7 个动态参数
（约 63 ms，在 1 s 周期里占比很小），读遥测期间也会短暂占住 `m_mutex`、
推迟 `deliverQueuedFrames()` —— 这是接受的取舍，**不要**在这里再加缓存或限频。

### `exposure_time_us` 的单位下拉

量程是 `[1, 2147483647] µs`，一个光秃秃的 `QSpinBox` 谁也没法手动输入，所以静态表
给它带上 `units = {us, ms, s}` 和 `unitScale = {1000, 1000000}`。

注意 `unitScale` 是**相对基准单位的累计倍率**，不是相邻档位之间的倍率。
`ParameterConstraint::getUnitIndex()` 拿它当阈值比较，`toDisplayValue()` 拿它当除数，
只有按累计理解两者才自洽：写 `{1000, 1000}` 会把 2000 µs 显示成 `2 s`。

另外，**单独一个 `unit` 字符串在 GUI 上是看不见的** ——
`ParameterWidgetFactory` 只有在 `unitRange` 同时非空（`hasUnitRange()`）时才渲染单位
下拉。raw 值始终是 µs，设备侧和 CLI 输出都不受影响。

**带单位下拉的参数一律展示为 `FloatRange`。** `applyParameterMetadata()` 在套用
`units` / `unitScale` 时把 `IntRange` 提升为 `FloatRange`：1 µs 在「s」档只有 1e-6，
整数 spin box 表示不了，而且会把缩放后的显示值截断 —— 输入 10 s 会变成 9 s
（`correctStep()` 算得 9.999999999999998，`static_cast<int>` 向零截断）。浮点微件顺带
让 1.5 s 这类亚秒值可以输入。

**线上类型与展示类型是两件事。** `m_wireTypes` 记住 `HK16011_ListParams()` 报的
`src.type`，`fromVariant()` 按它填 `HK16011_ValueStruct::type`。固件这个参数声明的是
`Int`，而 SDK 对 `Float` 用 `%.3f` 序列化，固件的 `Proto_ParseInt()` 要求整串都是数字、
遇到小数点直接 ERR 3 —— 所以 **`def.type` 不能顺着流到 SETPARAM**。写回前还会
`llround()` 到最近的整数 µs，否则浮点误差会让 10 s 变成 9,999,999 µs。

### 两个固件侧的坑

**默认值永远是空的。** 固件的 `GETINFO` 只回 `"<min>:<max>:<step>"`，从不报默认值，
所以 SDK 交回来的 `default_value` 恒为 `Invalid`。而 `ParameterDefinition::isValid()`
对可写参数会校验 `defaultValue`，空值直接判为非法。驱动因此回退到「设备当前值」，
再退到量程下限。

**联合体只能按 `type` 读。** `HK16011_ValueStruct` 是 tagged union，
对 `Int`/`Float` 读 `data.s.set` 会把数值位当成指针解引用 —— 直接段错误。
`HK16011_FreeValue` 有类型保护（标量时是 no-op），只有 `String`/`Enumeration`
才持有堆内存。

### 遥测（Cooling 里那四个只读参数）

`sensor_temp` / `environment_temp` 是 ADS1118 上两路 NTC 的换算结果（AIN0 传感器、
AIN3 环境），`tec_voltage` / `tec_current` 来自 ADN8833 的 V/I monitor；
`mon_dwell_ms` 决定这四个通道的轮转周期。

**驱动不加任何「未实现」注记。** 原先有一套启发式：只读数值参数的读数落在自身
声明量程之外就当作固件占位值，并在 `description` 追加 `[not implemented: ...]`。
它只在 NTC 未接时才成立 —— 那时分压点悬到 Vref，查表钳位在 −50.0 —— NTC 接上后
读数变成真实温度，这条规则只会误伤。所以随 NTC 接通一并删掉了：固件报什么就显示
什么，量程外的读数也照原样显示。

---

## 采集关键参数（几何一致性）

`image_width` / `image_height` / `read_mode` 属于**关键参数**（见
`hk16011CriticalParameters()`）。SDK reader 每一帧都按当前 w/h 重新推导
`expected_bytes`，因此批量下发时只要其中一个失败，就**整批拒绝**，
避免出现「设备已改尺寸、reader 仍按旧尺寸解析」的错位。

---

## enumerate() 用 HK16011_Open

SDK 没有独立的发现接口，所以 `enumerate()` 直接 `HK16011_Open()` 再
`HK16011_Close()`，相机 id 取自 `HK16011_GetDeviceId()`。

代价是 **~500 ms/次**。实测分段：USB 打开 ~10 ms、串口打开 ~90 ms、
**`fetch_list()` ~310 ms**。串口打开里的探测会先 flush tty 输入并把 FX2 CDC
里上一次主机残留的字节排空（~50 ms），再发 `LISTPARAMS` 并跳过所有非 `OK`
行；否则上一次进程留下的半行回复会让首次枚举读错行而失败。`Open` 会预热参数
缓存，即 `LISTPARAMS` + 每个参数一次 `GETINFO`，共 38 次 UART 往返；115200
波特率下每次往返约 8–10 ms。

需要知道这个开销的几个位置：

- `enumerate()` 每次插件扫描都会执行（启动一次，用户每点一次「Scan Plugins」
  再一次），而 `AppController` 跑在 `m_controllerThread` 上，**同时负责把驱动
  的 `frameReady()` 转发出去**。实时采集中触发扫描会卡住帧转发，而 SDK 帧队列
  只有 4 帧深，扫一次就可能丢帧。
- 测试里每次 `connectAndGetId()` 都要付这一次的耗时，全套 49 个用例约 56 秒。

**另一个必须知道的副作用**：打开失败时相机会**直接从列表里消失**，
而 `PluginLoader::scan()` 完全不处理 `enumerate()` 的返回值
（`src/core/PluginLoader.cpp:106` 直接 `e.cameraIds = driver->enumerate();`，
`g_loadFailedCallback` 只用于插件**加载**失败）。也就是说枚举失败对所有驱动都是
静默的 —— 串口桥没插好、权限不足（不在 `dialout` 组）等情况都表现为「相机不见了」，
界面不给任何原因。这是本驱动接受的行为：要拿到确定答案就得走 SDK，
而 SDK 的 `Open` 同时校验 USB 设备和 UART 桥。

> 曾经试过用 libusb 直接探测 VID/PID 绕开这段开销（约 1 ms），但那样只能确认
> USB 在位、确认不了 UART 桥，反而更容易出现「列出来了却连不上」。

---

## 构建

```bash
export HK16011_ROOT=C:/sdk/hk16011      # 04-driver 的安装前缀
cmake --preset msvc-release             # 或 linux-debug
```

SDK 自带 CMake 包（`<prefix>/lib/cmake/HK16011/`），插件只写两条：
`find_package(HK16011 CONFIG QUIET HINTS "${HK16011_ROOT}")` 和
`target_link_libraries(... HK16011::HK16011)`。没有自定义探测脚本，也不再手工列
archive 与系统库：

| 关注点 | 处理方式 |
|--------|----------|
| 定位 | `HK16011_ROOT`（环境变量 → 同名 cache 变量）作为 `HINTS`；也可用 `-DHK16011_DIR=<prefix>/lib/cmake/HK16011` 或 `CMAKE_PREFIX_PATH` |
| 依赖传递 | include 目录与 `HK16011_SHARED` 宏由 target 带过来；libusb / libserialport 已并进 DLL，不需要再补 `setupapi`、pthread |
| 部署 | 插件模块单独进 `plugins/drivers/`；`HK16011.dll` 只拷到**可执行文件目录**（Windows 按 exe 目录解析插件依赖），Linux 用 RUNPATH 指向 SDK 的 lib 目录。**SDK 的库不能放进 `plugins/drivers/`** —— `PluginLoader` 会把该目录里每个文件都当插件去 `load()` |
| 缺失时 | `find_package` 失败 → 插件带 `WARNING` 跳过；`-DEZSPECCAM_REQUIRE_HK16011=ON` 升级为硬错误 |

**注意：仓库内任何被 Git 跟踪的文件都不得写死该路径**（见根 `AGENTS.md` 的「构建可移植性」）。

---

## 测试

`tests/test_hk16011_driver/`，编译期直接编入驱动源码（不通过 QPluginLoader）。
已注册进 ctest；**没接硬件时全部用例 `QSKIP`**，因此 CI 上是安全的。
驱动板已连接但未上电时，写硬件参数与采集类用例通过 `REQUIRE_DRIVER_READY()`
同样 `QSKIP`（固件会回 ERR 5，跑不出结果），只有 `test_startCaptureFailsWhenDriverNotReady`
反向只在未上电时才跑。

两处测试注意事项：

- 帧等待超时给到 15 秒：1024×64 下曝光本身要几百毫秒，且设备偶有秒级延迟，
  紧超时会让测试变脆。
- 参数往返用例会改动设备状态，务必在结束时把原值写回。

测试的 `CMakeLists.txt` 只写一个 `find_package(HK16011 CONFIG QUIET)`：插件那个
子目录先跑过同一个包，`HK16011_DIR` 已经进了 cache，因此两边解析到的一定是同一个
SDK，不会各自漂移。早期版本自己从 `$ENV{HK16011_ROOT}` 重新推导，
于是只要 SDK 是靠 `-D` 或上一轮 configure 遗留在 cache 里的值定位的，
测试 target 就会静默地 `return()` 掉 —— 插件照常编译，测试压根不存在，
`ctest` 里也看不到，只剩一个过期的旧二进制躺在 `bin/Debug/` 里。

覆盖范围：`enumerate` / 连接与重连 / 非法 id / 断开、逐个参数定义合法性、
枚举的 label 与 token 双向换算、枚举写入是否真的到达设备（靠重连后复读）、
`exposure_time_us` 单位换算、
16 个已验证可回读参数各一个用例、只读参数与 Cooling 遥测、越界与未知参数拒绝、
批量语义与关键参数整批拒绝、单帧 / 定量 / 实时采集、`driver_ready` 的定义与
只读、未上电时采集被拒。共 49 项。

---

## 反模式

- **不要**在 `frame_num_ready` 达到目标帧数之前就发有界的 `ACQ fetch <n>`（n ≥ 1）—— 固件回 ERR 5。
  这条容量校验**仍然有效**，只是驱动已经不用有界 fetch 了（见上）。
  要判断丢帧是不是这条规则造成的，先确认驱动走的是 `StartFetch(0)`。
- **不要**把「连续 fetch 在 single/burst 下丢帧」当成固件缺陷 —— 已修（`ccd.c` v1.13）。
  旧结论（burst 恰好丢最后一帧、single 一帧不回）是 v1.13 之前的现象；
  现在三种模式都用 `StartFetch(0)`，有帧即读。
- **不要**在帧回调里 emit Qt 信号或访问 QObject。
- **不要**对回调收到的帧调用 `free()` 或 `HK16011_FreeFrame()`：push 模式下
  帧由 SDK 在回调返回后自己释放（`hk16011_frame.cpp` 的 `dispatch_frame`），
  插件在这里只做 `memcpy`。`HK16011_FreeFrame` 只针对 `HK16011_FetchFrame`
  拉上来的帧（本驱动走 push，不用拉模式）；将来若改用拉模式，**必须**用
  `HK16011_FreeFrame` —— 跨 CRT 的 `free()` 会破坏库自己的堆。
- **不要**读取联合体里与 `type` 不匹配的成员。
- **不要**让 `HK16011_ValueStruct` 指向一个活不过本次调用的缓冲区。
  `data.s.set` 是 `const char *`，如果它指向 `fromVariant()` 内部的局部 `QByteArray`，
  函数一返回就悬垂，SDK 随后会把**已释放的内存**格式化进命令里。真实踩过的表现是
  下发 `SETPARAM read_mode read_mode`，固件回 ERR 3 —— 而同样的值用探针程序（传的是
  静态字符串）永远成功，因为静态存储期不会失效。缓冲区由调用方持有
  （见 `writeValue()` 里的 `QByteArray storage`）。
- **不要**只把 `validValues` 换成 label 而不同时归一化读回来的值 ——
  下拉框会静默停在第 0 项，并把错误值写回去。
- **不要**在 CMakeLists 里写死 SDK 的绝对路径，也不要手工列 SDK 的 include 目录、
  `.lib` 列表或系统库 —— 用 `HK16011::HK16011`。
- **不要**把 `HK16011.dll` / `libHK16011.so` 拷进 `plugins/drivers/`：`PluginLoader`
  会把该目录里每个文件都当插件 `load()`，这个普通共享库会被报成 plugin load
  failure（`test_app_controller` 的 `loadFailSpy.count() == 0` 就是这么红的）。
  它只该待在可执行文件目录（Windows），或由 RUNPATH 找到（Linux）。
- **不要**为遥测（`sensor_temp` 等四个）断言具体数值 —— 读数跟着实际温度与 TEC 驱动走。
- **不要**指望设备替 EZSpecCam 决定分类 —— 那份分类已经从 SDK 里删掉了，
  新增参数要自己往 `hk16011ParameterMetadata()` 里加，否则它不会出现在界面上。
- **不要**把 `SETPARAM` / `ACQ` 的 `DeviceBusy`（-11）直接当成「采集进行中」——
  驱动板未上电（`driver_ready = 0`）回的是同一个码。先读 `driver_ready` 再下结论。
- **不要**在 `startCapture()` 里先回写几何值再判 `driver_ready`：未上电时那次回写会
  先失败，错误信息就指向了错误的地方。顺序固定为「先查就绪，再 flush / 回写」。
