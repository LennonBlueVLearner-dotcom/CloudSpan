# SpanWalkway · 可行走的桥梁示例

这是一个可选的 UE 5.9 Runtime 插件，提供 **Span Walkway** Actor，演示如何将 TwinLatch、SpanStress 接入真实关卡。内置的实例化桥面有碰撞，可以承载使用 CharacterMovement 的角色。支撑只负责表现和受力。它与《云脊邮路》的邮车关卡相互独立。

**纯蓝图项目提示**　若用预编译插件，在插件面板明确启用本插件并保存工程。编辑器 DLL 必须与引擎构建匹配。打包独立 Windows 游戏需要本机 C++ 工具链，允许 UE 为纯蓝图工程生成临时游戏和编辑器目标。保留插件描述中的 `EnabledByDefault: false`。

## 在第三人称关卡中试用

1. 关闭编辑器，将 `TwinLatch`、`SpanStress`、`SpanWalkway` 三个文件夹放入工程的 `Plugins` 目录。使用与本机引擎构建匹配的预编译包，或在有 C++ 工具链的工程中编译源码。启用 Span Walkway Example 和两个依赖。
2. 在“放置 Actor”面板搜索 **Span Walkway**。也可以新建蓝图类，在“所有类”中选择 **SpanWalkway** 作父类。把 Actor 放在起点地面，缩放保持 (1,1,1)。桥下留出空间，防止角色落在关卡原有的地板上。
3. 拖动 **End Local Cm** 向量手柄至终点。数值是相对 Actor 的局部厘米坐标，起点和终点都在桥面上表面。默认 (1600,0,0)，桥宽 280 cm，4 跨，两端带斜撑。若构造失败，在 Details 中查看 Last Error。
4. 运行 PIE，走上桥并跳起。**Grounded Characters** 只统计实际站在桥面实例上的角色。**Last Report → Peak Ratio** 是最高构件负荷比，1 表示达到游戏额定值。落地后载荷恢复。
5. 快速试断桥可将 **Braces** 关闭，将 **Break On Overload** 先关闭，将 **Character Mass Scale** 调到 32。对于 100 kg 的角色，该倍率模拟 3200 kg 行走载荷。经过中跨会触发 **On Overload**。开启断裂后再次进入超载状态，失效桥面会移除碰撞，角色可从缺口落下。用 **Rebuild Walkway** 修复前先把倍率改回 1 或打开斜撑。
6. 想观察触发位置，可从本 Actor 拖出 **Bind Event to On Overload**，用 **Print String** 显示 First Member Id 和 Ratio。再绑定 **On Break**，读取 Failure → Breaks 中的 Id、Wave、Reason、Alpha，用于触发音效、碎片、任务或存档。若在事件中立即重建，先保存需要的事件数据。

## 随包蓝图

将示例目录放在项目的 `Content/CloudSpanExamples`，保留五个文件的原始相对路径。两个蓝图均直接继承 ASpanWalkway，使用局部坐标生成的木板、螺栓、色条与斜撑材质。保留原有网格时，调整长度或移动 Actor 不会让表面图案滑动。

| 默认蓝图 | 规格 | 空桥 | 跨中单个 100 kg 试载 |
|---|---|---:|---:|
| BP_PostBridge | 两端斜撑，桥面抗弯额定值 39 kN·m | 6.68% | 8.66% |
| BP_FrailBridge | 无斜撑，桥面抗弯额定值 13.7 kN·m | 91.66% | 105.98% |

这些结果来自空白蓝图工程重开后的单次 Preview Cargo，点位为世界原点起桥的 (800,0,0) cm。试玩程序的 F2 挑战单独将危桥实例调至 14.8 kN·m，以便在中间留出落脚区。试跑用 5 cm 间隔的 Preview Cargo 标出危险段。断裂只由实际站上桥的角色载荷触发。

## 蓝图与 C++ 接入

| 功能 | 接入方式 |
|---|---|
| 角色 | Count Players 默认开启。AI 角色用 Track Character 显式登记，关闭跟踪时传 false。重复登记同一角色只计一次。角色质量来自 CharacterMovement.Mass |
| 箱子、推车 | 将物体的接触点投到桥面，调用 Set Cargo 并传唯一名称、世界接触点和质量 kg。移动时用同一个名称更新。离桥或销毁时 Remove Cargo。Set Cargo 返回 false 时检查桥状态与位置。超出桥长或桥宽的输入会清除该名称原来的载荷 |
| 只读预览 | Preview Cargo 只计算自重和这一件试载，不包含其他角色及已登记货物，不会导致掉落。无效输入时 bValid 为 false |
| 实际结算 | 每帧 PostPhysics 中自动 Sample Now。想在脚本中即时结算也可主动调用。首次持续超载只触发一次报警，恢复安全后重新允许报警 |
| 失效 | Break On Overload 为 true 时自动重新计算并提交破坏次序。Last Report 保存断裂前状态，Last Failure.Remaining 记录剩余结构。碰撞被移除后暂停新采样，直到重建 |
| 修复或改形 | 改端点、位置、角度、桥宽、材料参数、斜撑后调用 Rebuild Walkway。重建清空货物和失效记录，保留显式登记的角色。几何非法时清除旧实例并返回 false |
| 外观 | Deck Material 和 Brace Material 可直接指定材质。默认引用引擎的 100 cm 基础立方体。两个平行的视觉支撑对应一根逻辑杆，修改模型需保留同样的轴心与尺寸约定 |

```cpp
// 引入 SpanWalkway 模块和 SpanWalkway.h，Bridge 为已生成的 ASpanWalkway*。
Bridge->bBreakOnOverload = false;
const FVector Mid = Bridge->GetActorTransform().TransformPosition(Bridge->EndLocalCm * 0.5);
const FSpanReport Trial = Bridge->PreviewCargo(Mid, 3200.0);
if (Trial.bValid && Trial.bSafe && Bridge->SetCargo(TEXT("Crate01"), Mid, 3200.0))
{
    Bridge->SampleNow();  // 此刻的角色和其他箱子也一起参加结算
    // 根据 LastReport 显示状态，货物离开时调用 RemoveCargo(TEXT("Crate01"))。
}
```

## 约束

用于单机固定桥梁。支持 2 到 24 跨，每跨 50 到 2500 cm，倾角不超过 30°。最多 256 个命名货物。世界向下为重力方向。角色载荷投在桥面纵向中心线上，行走依据脚下碰撞组件，没有脚部骨骼采样。货物输入需要调用方提供接触点，组件不会扫描刚体，也不以高度判定物体是否真正接触。

此示例没有复制、导航重建、落地冲击、扭转载荷分布或破坏后的连续动力学。大量桥梁应在游戏侧按距离或活动状态开关 Tick。构件 0 至 Bays−1 为桥面，后两个 ID 为可选的左右斜撑。桥面实例索引仅在断裂前与桥面 ID 一致。受力模型用于虚拟玩法。
