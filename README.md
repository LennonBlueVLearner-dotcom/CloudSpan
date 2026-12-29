# 云脊邮路 · CloudSpan

UE 5.9 单人建造与运输解谜。玩家在预算内补齐桥面、加装斜撑，再让双轴邮车开过峡谷。F2 进入独立的栈桥挑战，角色踩上去、跳起和断桥时，脚下的碰撞与桥梁负荷一起变化。

[离线实测与方案对比](Results/index.html)　·　[修桥送信 26 秒](Results/CloudSpan.mp4)　·　[栈桥试跑 14 秒](Results/Walkway.mp4)　·　[蓝图验桥站](Docs/验桥站.md)　·　[插件接入](Docs/插件安装.md)　·　[验证与复现](Docs/验证与复现.md)

![第四关的邮车穿越日落隘口](Results/Screens/16-Skyline.png)

## 从源码启动

Windows 下需要 UE 5.9、适配的 MSVC 与 Windows SDK、PowerShell 7。命令在本文件所在目录执行。使用独立的短英文工作路径可避开深层中间文件的路径限制。请将下方 `D:/CloudSpanWork` 换成项目专用的工作目录。

```powershell
pwsh -NoProfile -File ./Tools/Lab.ps1 -Mode Build -Work D:/CloudSpanWork
pwsh -NoProfile -File ./Tools/Lab.ps1 -Mode Play -Work D:/CloudSpanWork
```

脚本将工程输入同步到工作路径下的 `Lab`，编译时可指定 `-Engine` 和 `-Sdk`。修改持久源码请用当前目录，避免下次同步覆盖构建副本。直接打开 [CloudSpan.uproject](CloudSpan.uproject) 时需生成本地工程文件并编译。游戏使用引擎 Entry 空地图，在开始运行时生成山谷、邮车、角色、界面与关卡。打开空地图后执行 Play 即可看到完整场景。

[游戏模块](Source/CloudSpan) 包含原版关卡逻辑。若编辑器占用 F2，可从 Play 菜单选择独立游戏窗口。想让游戏自动比较造价与负荷，请按[试铺助手构建说明](Extensions/SpanAdvisor/README.md)运行扩展版。

## 先玩一局

1. **找到断点**。首关松针峡，按 **H** 看受力图，再按 **空格** 试车。全木桥假设始终完好时，最危险车位的负荷比是 154.28%。实车的中心刚驶入 2 米就达到 103.06%，在此结算断裂。
2. **花 6 点修桥**。按 **R** 返回施工，按 **1** 选支撑。左下金色接点连到它右上方相邻白点。右下金色接点连到左上相邻白点。可拖动，也可分别点击两端。**G** 显示下一步，**Z / Y** 撤销和重做。加固后共用 22 点，过车峰值降至 51.89%。
3. **发车并前往下一关**。按空格试车，**C** 跟车，**F** 换速度。送达后再按空格进入下一关。后面几关先用 **2** 补齐桥面，必要时用 **3** 换钢桥面。按 **Enter** 装配参考搭法，仍然可以撤销。按 **Tab** 自由选关。
4. **人走上去会怎样**。按 **F2** 切到 16 米栈桥。按住 **D** 直接跑会断桥，按 **R** 重来。在绿色箭头处按空格，或按 **G** 后持续按住 D 自动跳过两段红区。按 **1** 换加固桥、**2** 换危桥，**C** 看全景。**F2 / Esc** 返回原施工方案。

按 **F1** 查看帮助，**M** 静音，**F10** 隐藏界面。操作和存档说明见[玩法说明](Docs/玩法说明.txt)。四关分别保存方案和个人最低通关花费。实际过车检查与悬停预览共用离散车位。车辆和掉落动画由游戏逻辑驱动，F2 使用真实 ACharacter 与 CharacterMovement 碰撞。

| 双端对接 | 试跑越过危险段 |
|---|---|
| ![两端同时对齐的斜撑预览](Results/Screens/03-Snap.png) | ![邮差从危桥上跳起](Results/Screens/20-Leap.png) |

## 蓝图验桥站

[Examples/SpanStation](Examples/SpanStation) 保存地图、蓝图和配置，依赖主工程的示例桥与插件。先在仓库根目录运行以下命令，将这些文件组装成可独立编辑的工程。

```powershell
python -B -X utf8 ./Tools/distribute.py station --source
```

将 `Dist/CloudSpan-BlueprintStation-Source.zip` 解压到短英文路径，打开 `SpanStation/SpanStation.uproject`。首次加载请允许 UE 编译插件，进入地图后点击 **Play**。

按住 **C** 看两座桥，在起点按 **T**。100 kg 的箱子放到两座桥的跨中，A 桥负荷从 6.68% 升到 8.66%，B 桥从 91.66% 升到 105.98%，断桥并亮红灯。**Y** 卸货，**R** 重建。按住 **D** 过 A 桥，途中用 **空格** 跳起。用 **W** 换到 B 桥车道再试一次。详见[试玩说明](Docs/验桥站试玩.txt)或[四步实录](Results/index.html#inspection)。

| 空桥，试载车停在岸上 | 同时放置两个相同的箱子 |
|---|---|
| ![空载时的两座栈桥](Results/Screens/Station-Empty.png) | ![加固桥保留货箱，危桥断开](Results/Screens/Station-Cargo.png) |

**查看接线**　在地图 `/Game/SpanStation/L_Inspection` 中保留了可编辑的关卡蓝图。打开关卡蓝图后按 Home，按中文注释依次找到加货、卸货、重建、事件、读数和相机切换。[资产与接线说明](Docs/验桥站.md)列出了入口和迁移步骤。玩法逻辑写在蓝图里，底层计算来自三个运行时插件。工程没有手写的 C++ 游戏模块。

## 可选扩展 · 试铺助手

第四关有 8 段桥面，每段可用木材或钢材。固定参考支撑后，[SpanAdvisor](Extensions/SpanAdvisor/README.md) 会分帧比较 256 种铺法。按 **B** 打开助手，**Tab** 切换参考支撑，左右键比较方案，回车套用。按 **V** 查看第 5 段换成钢材后第 4 段超载的例子。[试铺结果与复现](Extensions/SpanAdvisor/工程接入.md)列出了四套方案的价格、负荷和钢材位置。

![第四关的四种可行铺法](Extensions/SpanAdvisor/Results/05-Compare.png)

## 把技术用到自己的游戏

| 功能 | 入口 | 实际接法 |
|---|---|---|
| **TwinLatch** | [使用手册](Plugins/TwinLatch/README.md) · [公开 API](Plugins/TwinLatch/Source/TwinLatch/Public/TwinLatchComponent.h) | 独立运行时组件。读取插槽，选中稳定的屏幕候选点。按两个端点求出含偏心轴心与轴向缩放的网格变换。预览和提交时核对占用、连接方向、容量与净空。适用于横梁、管道、梯子等直线构件 |
| **SpanStress** | [使用手册](Plugins/SpanStress/README.md) · [公开 API](Plugins/SpanStress/Source/SpanStress/Public/SpanStressComponent.h) | 独立运行时组件。输入空间接点、梁截面和支座，移动载荷可重复查询。一次扫描得到整条路线的首次超限、各杆峰值和全程最高值。拆件前可预演失效波次，确认后按版本提交 |
| **SpanWalkway** | [蓝图用法](Plugins/SpanWalkway/README.md) · [公开 API](Plugins/SpanWalkway/Source/SpanWalkway/Public/SpanWalkway.h) | 可选组合示例。放置 Actor，拖拽另一端。实例化桥面有碰撞，支持角色、登记的 AI、手动更新的箱子和推车。订阅 On Overload、On Break 实现报警、任务或修复 |
| **SpanAdvisor** | [使用手册](Extensions/SpanAdvisor/Plugins/SpanAdvisor/README.md) · [公开 API](Extensions/SpanAdvisor/Plugins/SpanAdvisor/Source/SpanAdvisor/Public/SpanAdvisorComponent.h) | 可选扩展。给定支撑、材料、预算和移动载荷，比较方案并检查锁定材料。依赖 SpanStress |

**最短接入路径**　把 [Plugins](Plugins) 下的三个目录拷入目标项目的 `Plugins`，显式启用并编译插件。将五个示例资产一起放到 `Content/CloudSpanExamples`。拖入 **BP_PostBridge** 或 **BP_FrailBridge**，起点放在地面，保持单位缩放。桥下留出净空。100 kg 角色走向危桥中央会触发断裂。F2 的危桥实例单独调整了额定值，跨中可以落脚。

要启用试铺功能，再复制 [SpanAdvisor](Extensions/SpanAdvisor/Plugins/SpanAdvisor) 到目标项目的 `Plugins` 并启用。仅使用试铺求解器时，只需 SpanStress 和 SpanAdvisor。纯蓝图工程打包 Windows 程序也需安装 C++ 工具链，让 UE 自动生成并构建游戏与编辑器目标。见[安装和纯蓝图打包说明](Docs/插件安装.md)。

## 实验留下了什么

- **对接稳定性**。两个候选点近似等距时，光标在分界线左右交替偏移 1.5 像素。240 次合成采样中，逐次取最近点切换 239 次，保留上一次选择并设置切换余量后切换 0 次。另测主动切换和移出范围。
- **预览与结算一致性**。4 关 × 2 套结构 × 4 档步长，共 32 次过车，加入长帧。加固方案的峰值和全木方案的首断位置都与预览一致。[车位记录](Results/Data/Crossings.csv) 和 [480 组方案对比](Results/index.html#tuning) 可用于关卡调参。
- **独立复算**。另写一套使用世界坐标积分与稠密矩阵的参考程序，核对 2,696 个车位读数、85 根杆的峰值和 480 组方案。从 10 厘米改为 1 厘米采样后，480 组中没有方案改变通车判定，前三关全木桥首次超载分别提前 9、5、6 厘米。[复算记录](Results/Data/SolverReview.json)
- **角色接触**。危桥直跑、辅助跳跃、加固桥直跑在 [7 档回放](Results/Data/CharacterRates.csv)和 [6 档常规按键测试](Results/Data/LiveRates.csv)中得到相同的通关或跌落结果。脚下组件、接触载荷、碰撞移除与重建另有[逐帧记录](Results/Data/CollisionTrace.csv)。
- **成本**。本机 Win64 Development 计时中，第四关 18 个接点、31 件构件，移动双轴载荷单次中位 10.5 µs，重新建模并扫描完整路线中位 3.72 ms。仅在悬停目标变化时预览，不要在每帧反复扫描全程。[基准数据](Results/Data/Benchmark.csv)

研究背景与外部资料见[技术选型](Docs/技术选型.md)。[验证与复现](Docs/验证与复现.md)记录测量条件、构建命令、数据口径和已知限制。

这是本地单人技术样例。求解使用固定支座、小变形线性静力和游戏额定值。无联机复制、冲击、疲劳、屈曲和连续破坏动力学，不用于现实结构安全评估。

## 许可

本项目的原创代码、文档和示例采用 [MIT + NO CLAUDE 1.0](LICENSE)（`LicenseRef-MITNC-1.0`）。再分发时请保留版权声明和许可全文，遵守第 2 条对 Anthropic 等主体的限制。Unreal Engine、引擎资源和第三方内容仍受各自的许可条款约束。
