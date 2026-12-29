# TwinLatch 使用手册

UE 5.9 运行时 Actor 组件。可独立用于桥面、横梁、可伸缩梯、直管、传送带。没有编辑器依赖，不启动 Tick。每个施工区放一份组件，注册的对象是接口和连接的数值快照。

**纯蓝图项目提示**　若用预编译插件，在插件面板明确启用本插件并保存工程。编辑器 DLL 必须与引擎构建匹配。打包独立 Windows 游戏需要本机 C++ 工具链，允许 UE 为纯蓝图工程生成临时游戏和编辑器目标。保留插件描述中的 `EnabledByDefault: false`。

## 放进现有项目

1. 将整个 TwinLatch 目录放到项目的 Plugins 目录内。确认路径为 `Plugins/TwinLatch/TwinLatch.uplugin`。在项目中启用插件，用项目所用引擎版本重编 Development Editor。
2. 蓝图中添加 **Twin Latch** 组件。C++ 中在模块 Build.cs 添加 `"TwinLatch"`，包含 `#include "TwinLatchComponent.h"`。示例工程只通过公共头调用。
3. 为可连接的静态网格体设置插槽。可用 **Read Socket** 取世界位置、朝外 X 方向和本地 Z 所指的上方。在待安装的网格上再用 **Read Part Sockets** 读取本地两个端点。输入两枚不同的插槽和伸缩规则，只有返回 true 时才使用 OutPart。也可以从地形点、关卡标记或自己的建造数据直接生成 FTLAnchor。每个插槽都使用唯一非负整数 ID，禁止复用数组下标作为可变存档 ID。
4. **Restore** 接收全量锚点和已存在的 FTLLink 连接。首次使用提供空连接数组。失败时保留之前的表。它会核对引用、数量、重复占用和自连，供受信任的关卡或存档加载。外部输入必须经过游戏规则校验、Preview 和 Commit。
5. 让鼠标输入调用 **Pick World** 或 **Pick**。第一次选择传 StartId = -1。选定第一端后传本次起点。用上一帧返回值作 Previous，鼠标离开或切换构件后传 -1。V 等主动换点操作只在按下的那一帧把 Cycle 设为 1。
6. **Preview** 输出两个稳定 ID、长度、变换、版本号和原因。只有 Reason 为 Ok 才允许操作。显示预览 Actor 时关闭它的碰撞或把它加入 Ignore。提交时传入同一组件生成的提案和服务器持有的构件参数。
7. **Commit** 通过后，使用它返回的 Transform 放置网格。若生成 Actor 失败，立刻调用 **Release** 返还占用。拆件也要 Release，再销毁对应的游戏 Actor。
8. 若承载锚点的对象移动，重新读取位姿，先校验已有件，再 Restore 并更新已装配物体。组件不会暗中追踪物体或替你搬动已安装网格。

## 参数与边界

| 字段 | 约定 |
|---|---|
| Id / LinkId | 锚点和连接各自有一套非负编号。-1 代表无结果 |
| Position / LocalA / LocalB | UE 厘米。局部端点是相对将要变换的网格轴心的位置，不是预览 Actor 当前世界位置 |
| TypeMask / Accepts | 正整数位掩码。两端及部件必须共享同一位。例：1 支撑、2 桥面、3 两者都接受 |
| Capacity | 该接口容许的不同连接数。两点间最多一条无向连接 |
| MinFacingCos | -1 全向，0 朝外半球，0.866 约为正向 30° 锥角。第二端方向取反 |
| MinScale / MaxScale | 纵向倍率范围。两者同为 1 时要求刚好匹配长度 |
| bUniformScale | 关闭时自动识别 ±X、±Y、±Z 中的一条主轴，仅伸长这一轴。打开后允许任意两点，三轴一起缩放，截面也会变大或变小 |
| LocalUp | 构件局部上方，默认 +Z。若与构件方向共线，会选一条稳定的备用轴。需要特定截面方向时显式指定 |
| RollDegrees | 绕 A 到 B 方向的附加滚转。两个 Up 在垂直于杆的平面内对齐并取平均。竖直极点处退回稳定参考轴 |
| HalfWidthCm / HalfHeightCm | 净空盒的世界半宽、半高。沿连接线居中，独立于网格资产包围盒 |
| EndInsetCm | 净空盒两端各向里退让的距离，应小于当前长度的一半 |
| Channel / Ignore | 按通道检查阻挡。默认 Visibility。只在打开 bCheckClearance 后检测。忽略列表按 Actor 生效 |
| Revision | Restore、成功提交或释放后递增。旧提案返回 Outdated，刷新预览再提交 |

## 选点与贴合

Pick 只需要屏幕点，不要求物理碰撞。像素坐标应统一使用同一玩家视口的相对坐标。默认进圈半径 36 px、退出半径 46 px、切换余量 7 px。优先保留圈内旧点，只有新点明显更近才切换。深度和稳定 ID 依次打破平局。不可用或出圈的旧点立即放弃。切换余量随分辨率或 UI 比例一起缩放。地形遮挡可由游戏端过滤，或在 Pick World 启用 bRequireLineOfSight，并将接口所属 Actor 加入 Ignore 或把接口放在外表面。空 AllowList 表示全部。

Pick World 只对靠近光标的候选进行附加校验。若希望显示不可用的红色构件和具体原因，用 Pick 选到候选后再 Preview。《云脊邮路》在靠玩家一侧的铆钉上显示标记，逻辑连接使用横截面中心。这样可以将左右两根视觉支撑合并为一个游戏构件。

设世界端点为 P、Q，局部端点为 a、b。倍率为 |Q−P| / |b−a|。先按模式构造缩放 S，再由局部方向、LocalUp 和两端 Up、Roll 确定旋转 R，最后以 P−R(Sa) 作为世界平移。这样即使资产轴心位于梁的侧面，两端仍能同时落位。确保将 Transform 赋给提供插槽的那个组件。若它是 Actor 的根组件，可直接设置 Actor 世界变换。

净空盒沿世界 A 到 B 排布，宽、高按对齐后的横截面给出，不会自动跟着均匀缩放，也不会自动读取碰撞体。检查非矩形构件可在提交前增加追踪或多盒检测。当前不处理负缩放、非一致缩放父节点造成的剪切或曲线构件。曲线路径可以分段或使用样条网格。

## 最小 C++ 调用

```cpp
// Latch 是已注册的 UTwinLatchComponent*。
FTLAnchor Left, Right;
Left.Id = 10;
Left.Position = FVector(0, 0, 100);
Right.Id = 11;
Right.Position = FVector(300, 400, 100);
if (!Latch->Restore({Left, Right}, {})) return;

FTLPart Beam;
Beam.LocalA = FVector(-110, 41, -28);
Beam.LocalB = FVector(290, 41, -28);
Beam.MinScale = 0.75;
Beam.MaxScale = 1.50;
const FTLFit Ghost = Latch->Preview(10, 11, Beam, {});
if (!Ghost.IsValid()) return;
const FTLFit Installed = Latch->Commit(77, Ghost, Beam, {});
if (!Installed.IsValid()) return;
// Installed.Transform 的 X 倍率为 1.25，应用到带上述两个局部端点的对象。
// 拆除时调用 Latch->Release(77)。
```

## 多人项目

客户端预测只能作显示。服务器收到玩家的端点 ID 和构件种类后，自行核对区域权限、费用、可达性、库存与版本，再用受信任的 Part、Ignore、碰撞通道和最新锚点重新调用 Preview / Commit。只复制确认后的 ID 与状态。组件没有自动复制、RPC、存档或权限管理。
