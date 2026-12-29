# SpanStress 使用手册

UE 5.9 运行时 Actor 组件。适用于玩家搭设的梁架、平台、桥面和支架，需要蓝图能直接查询的负荷、危险部位和拆除后果。使用游戏线程，无 Tick、物理刚体、网络或外部库依赖。只做虚拟玩法判定，严禁用于现实建造和安全评估。

**纯蓝图项目提示**　若用预编译插件，在插件面板明确启用本插件并保存工程。编辑器 DLL 必须与引擎构建匹配。打包独立 Windows 游戏需要本机 C++ 工具链，允许 UE 为纯蓝图工程生成临时游戏和编辑器目标。保留插件描述中的 `EnabledByDefault: false`。

## 安装

把整个 SpanStress 目录复制到 C++ 项目，路径为 `Plugins/SpanStress/SpanStress.uplugin`。在项目里启用并编译 Development Editor。蓝图里添加 **Span Stress** 组件。C++ 模块添加 `"SpanStress"` 依赖，包含 `#include "SpanStressComponent.h"`。和 TwinLatch 可分别使用。

## 运行时流程

1. **Set Frame** 传所有接点、构件和重力向量。默认建议 Z 向下，填 (0, 0, -9.81)。UE 坐标按厘米传入，重力用 m/s²。只有成功才会替换旧结构并递增版本。一个接点可连接多根梁，它们刚性连接。两根梁只在端点使用相同 ID 时传力，空间上交叉不会自动生成节点。
2. **Evaluate** 输入当前载荷数组。空数组仍会计算自重。固定结构反复查询时复用分解结果，只有结构几何、支座、材料或重力变化时才调 Set Frame。负荷可放在接点或梁的任意位置。车轮在梁上时设置 bOnMember，Id 填构件编号，Alpha 从 A 端的 0 连续变化到 B 端的 1。
3. 先检查 **bValid**，异常时读取 Error 并停止本次判定。**bSafe** 同时要求没有脱离的构件、没有落在无支撑接点上的荷载、没有构件超限。未使用的空接点本身不会触发崩塌。
4. **Forecast** 的 RemoveId 传要拆的构件 ID。传 -1 表示只加载，不预拆。函数返回波次、原因、剩余结构和消失的荷载下标，组件保持不变。悬停时建议仅在构件或负荷变化后重算。
5. **Apply Failure** 传预览的 BasedOnRevision、同一拆除意图、最新权威荷载和波次上限。函数重新计算并原子地更新组件。失败不改变原结构。成功后按 Breaks 的 ID 删除碰撞或触发下坠表现，依 DroppedLoadIndices 修正游戏对象。再次 Evaluate 前须移除已消失的荷载。组件保留接点以便重建。
6. 要预测加梁后的受力，使用第二个组件构造临时方案。确认后才改主组件。新建、删除、升级、库存结算、撤销与联机广播由游戏层维护。示例见 CloudSpan 工程的 RidgeRoute.cpp、RidgeLogic.cpp。

## 批量预测移动载荷

蓝图节点 **Evaluate Cases** 只读取当前结构。传入有序的 **Span Load Case** 数组，每一项的 Loads 含该时刻所有接点和梁上外力。在桥面上时两根车轴同时属于同一项。自重始终由组件加入，空的 Loads 代表车辆尚未上桥。若数组本身为空或其中某一次输入非法，整个结果 bValid 为 false。

- `FirstUnsafeIndex` 是第一个未通过的下标，安全时为 -1。FirstUnsafe 是该时刻的完整报告。
- `WorstIndex` 和 Worst 取全程最高负荷比，完全相同时保留先出现的时刻。即使前面已经超载，仍继续计算完好结构的假设工况。游戏实际断裂流程应停在第一次失败。
- `CaseRatios` 和 `CriticalIds` 可直接画时序图。MemberPeaks 按构件 ID 排列，每根杆件的 State 和 CaseIndex 对应它自己最危险的时刻，多根杆的峰值不一定同时发生。
- 输出保留 Revision，结构变更后丢弃旧结果。在同一帧只提交需要预览的方案。超大路径分批调用时，给返回下标加上批次起点。
- 最多 4096 个工况，所有工况外力合计不超过 262144。工况数乘接点和构件总数不得超过 30 万，乘分解存储项数不得超过 2400 万。大批量求解会占用游戏线程。

示例游戏把预测与实车都放在每 10 cm 一个车位的序列中。车轮超出路面时不施力。车轮正好压在梁端时按接点力装配，避免在支座外侧算出不存在的截面。同一根梁相同 Alpha 的点载先相加。若承载这项力的构件被移除，该项随构件一起失去。希望力一直附着在接点上时，请直接输入接点载荷。

## 单位与调参

| 输入 | 单位和含义 |
|---|---|
| FSpanJoint.Id、FSpanMember.Id | 各自唯一的非负整数。建议按存档生成稳定 ID |
| Position、OffsetCm | 世界空间厘米，输出为相对原位置的位移 |
| bFixed | 锁定三方向位移与三方向转角。自由端的六个自由度一起求解 |
| MassKgPerM | 整根逻辑构件每米质量，0 关闭自重。多根视觉梁对应一根逻辑梁时填合计值 |
| AxialRigidityKN | EA，轴向刚度参数，kN |
| BendingRigidityKNm2 | EI，两个弯曲方向使用相同数值，kN·m² |
| TorsionalRigidityKNm2 | GJ，扭转刚度参数，kN·m² |
| TensionKN、CompressionKN、ShearKN | 拉、压、剪三项游戏限值，均填正数，kN |
| BendingKNm、TorsionKNm | 弯矩和扭矩游戏限值，均填正数，kN·m |
| ForceKN | 世界空间力，kN。例如 1000 kg 静载在地球重力下约为 (0,0,-9.81) |
| ReactionKN、ReactionKNm | 支座反力和支座反力矩。自由节点应近似为零，可作为平衡残差检查 |
| RotationRad | 世界坐标小转角向量，弧度 |
| PeakAlpha | 引发最大比值的位置，沿该构件 A 到 B 参数化。并列时位置可能不唯一 |

刚度描述变形与分担，强度描述何时触发游戏破坏。增加 EI 会改变相邻梁受力分配。只改 BendingKNm 会改变判定阈值。不要把二者混用。

## 可核对的最小示例

```cpp
// Solver 是已注册的 USpanStressComponent*。
FSpanJoint A, B;
A.Id = 1;
A.bFixed = true;
B.Id = 2;
B.Position = FVector(400, 0, 0);
FSpanMember M;
M.Id = 10;
M.A = 1;
M.B = 2;
M.Section.MassKgPerM = 0.0;
M.Section.BendingRigidityKNm2 = 5000.0;
M.Section.BendingKNm = 60.0;
FString Error;
if (!Solver->SetFrame({A, B}, {M}, FVector(0, 0, -9.81), Error)) return;

FSpanLoad L;
L.Id = 2;
L.ForceKN = FVector(0, 0, -10);
const FSpanReport Report = Solver->Evaluate({L});
if (!Report.bValid) return;
// 预期根部弯矩 40 kN·m，峰值 2/3，末端 Z 位移约 -4.267 cm。
L.ForceKN.Z = -20;
const FSpanForecast Risk = Solver->Forecast(-1, {L});
if (!Risk.bComplete || Risk.Breaks.IsEmpty()) return;
FSpanForecast Applied;
if (Solver->ApplyFailure(Risk.BasedOnRevision, -1, {L}, 16, Applied))
{
    // Applied.Breaks[0].Id == 10。此处再触发游戏掉落、音效或 Chaos。
}
```

## 如何看待结果

**支撑与求解。** 从固定接点搜索所有可达构件。悬浮子图从求解矩阵剔除，标为 Detached。每个受支撑的自由接点保留三个平移和三个小转角。梁的 12×12 局部矩阵包括轴向、扭转和两个弯曲平面。局部转到世界坐标后，用逆 Cuthill–McKee 重排、对角缩放和对称天际线 Cholesky 分解，移动载荷只需回代。

**移动载荷。** 均布自重采用一致端力和端弯矩。轴向点载使用线性插值，横向点载用三次 Hermite 形函数转换成等效结点力和力矩。还原内力时减去等效载荷，分段累加实际外力。检查梁端、点载左右及区间内的弯矩极值。搜索弯矩模平方导数的下降过零点，避免只看端点导致漏报。同一张报告的各项最大值可能发生在不同位置。AxialKN 取绝对值最大的轴力，拉为正、压为负。

**失效约定。** 五个限值独立比较，取最高比值，超过 1 + 10⁻⁸ 判超载。若指定拆除，首先产生第 0 波。每一波先处理全部悬浮构件，其他时候只移除当前最薄弱的一根，再重新分配荷载。近似并列时优先选择较小 ID。波次是游戏逻辑顺序，没有真实时间单位。Remaining.bSafe 指剩余结构，货物是否掉落应另查 DroppedLoadIndices。

**预算。** 单次输入最多 512 接点、1536 根杆和 4096 个荷载。每杆长度 1–100000 cm，最多 128 波。存储轮廓上限 150 万个 double，估计分解循环上限 4800 万，过密图和病态输入会返回错误。这是防止意外卡顿的拒绝上限，不表示任何上限以内的图都能逐帧求解。长桥、稠密结构、多次连锁破坏应另行压测，切勿在公共 Tick 中反复 Set Frame 或 Forecast 全图。

**局限。** 不支持任意铰接、预应力、索仅受拉、失稳、塑性、真实破坏动力学与材料规范。几何位置、强度和稳定 ID 由接入方提供。不计算物理世界碰撞，不自动决定能否行车。结构稳定与路面连续是两个检查。样例使用准静态离散车位扫描，在相邻采样点之间没有连续时间安全证明。
