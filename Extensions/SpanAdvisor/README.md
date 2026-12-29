# 试铺助手

在固定支撑的桥上比较木桥面和钢桥面。助手对每套方案计算造价和全程最高负荷，允许玩家锁定部分用料。主工程保留原版玩法，扩展在独立目录生成带助手的工程。

## 从哪里开始

* 按下方命令编译并启动第四关，用左右键比较方案。要查看第 5 段换钢后邻段的负荷变化，启动换料实验。
* [工程接入与实测说明](工程接入.md)列出了输入回放、解算记录和复现方法。其中的独立版命令适用于自行生成的完整扩展工程。
* 单独移植时将 [SpanStress](../../Plugins/SpanStress) 和 [SpanAdvisor](Plugins/SpanAdvisor) 复制到目标项目的 `Plugins` 并启用。[组件使用手册](Plugins/SpanAdvisor/README.md)覆盖蓝图接入、搜索时间预算、模型限制与版本校验。
* [换料比较截图](Results/08-Steel.png)、[单次完整查询的实测数据](Results/Search.csv)、[空工程加载记录](Results/Host.json)以及[1 cm 复核](Results/Independent.json)均来自本机运行。

## 从仓库编译和运行

本目录为增量源文件，主目录的 CloudSpan.uproject 保持原版玩法。试铺助手使用独立存档。运行以下命令时，从含有原版 CloudSpan.uproject 的目录开始，使用 PowerShell 7、Python 3.12 和 UE 5.9 工具链。Work 指定供当前工作单独使用的短英文路径，可按需替换。

```powershell
pwsh -NoProfile -File ./Extensions/SpanAdvisor/Tools/Lab.ps1 -Mode Build -Work D:/CloudSpanWork
pwsh -NoProfile -File ./Extensions/SpanAdvisor/Tools/Lab.ps1 -Mode Play -Work D:/CloudSpanWork -Extra "-SpanLevel=4 -SpanAssist"
pwsh -NoProfile -File ./Extensions/SpanAdvisor/Tools/Lab.ps1 -Mode Play -Work D:/CloudSpanWork -Extra "-SpanCompare"
```

以下命令可选，分别执行算法检查、输入回放和打包。

```powershell
pwsh -NoProfile -File ./Extensions/SpanAdvisor/Tools/Lab.ps1 -Mode AdvisorAudit -Work D:/CloudSpanWork
pwsh -NoProfile -File ./Extensions/SpanAdvisor/Tools/Lab.ps1 -Mode AdvisorTest -Work D:/CloudSpanWork
pwsh -NoProfile -File ./Extensions/SpanAdvisor/Tools/Lab.ps1 -Mode Package -Work D:/CloudSpanWork
```

[stage.py](Tools/stage.py) 从原版 1.0.1 创建带扩展的 Advisor/Edition，写入新的模块依赖和少量接口。若基础版与预期不符会停止。工具将 Edition 同步到 Advisor/Lab 后交给引擎构建。不在这两个生成目录里维护源文件，重复构建可能覆盖改动。要单独修改游戏，请把生成的 `Advisor/Edition` 复制到另一处。

* [RidgeAdvisor.cpp](Game/RidgeAdvisor.cpp) 只提取固定支撑，把桥面恢复为木材基线，再为每段提供一个钢材选项。车轮在桥面上的各个时刻构成载荷序列。
* [RidgeAdviceDesk.cpp](Game/RidgeAdviceDesk.cpp) 处理输入、限制切换以及提交。建议使用私有快照生成。提交时重查桥、插槽、预算与正常试车规则，整套改动记为一步。
* [RidgeAdvicePanel.inl](Game/RidgeAdvicePanel.inl) 显示桥梁侧视图、负荷最高处、车位和价格选择。红色标记代表最吃力的构件，数值超过 100% 的方案无法套用。
* [validate.py](Tools/validate.py) 通过原版独立 Python 模型复核每一套材料布置。[check_locks.py](Tools/check_locks.py) 则比较使用 10 cm 和 1 cm 采样时全部锁定组合的排序。

## 检查发行材料

这些检查需要先通过 [release.py](Tools/release.py) 生成相应压缩包。仓库只提供源文件与测试记录。

```powershell
pwsh -NoProfile -File ./Extensions/SpanAdvisor/Tools/CheckKit.ps1 -Work D:/CloudSpanWork -Archive ./Dist/SpanAdvisor-UE59-Win64.zip
pwsh -NoProfile -File ./Extensions/SpanAdvisor/Tools/CheckSource.ps1 -Work D:/CloudSpanWork -RepeatDense
pwsh -NoProfile -File ./Extensions/SpanAdvisor/Tools/CheckGame.ps1 -Work D:/CloudSpanWork
python -B -X utf8 ./Extensions/SpanAdvisor/Tools/verify_extension.py --release D:/CloudSpanWork/Advisor/Release
```

插件检查在新的纯内容工程中通过 UE Python 反射接口调用组件，不需要项目 C++ 模块。源码检查依赖已生成的 Edition 和 Lab，并核对新解压工程的代码与资源。Win64 检查验证解压程序，运行六类回放和两个真实启动入口，临时禁止存档。最后一条命令检查本次交付的四个 ZIP 及其随附测试记录，如自行重新打包，先更新对应记录。发行包生成见 [release.py](Tools/release.py)。

主体程序为 Win64 Development。完整模式分多帧处理，第四关首次比较可能需要几秒。所有结论只针对本游戏中的虚拟材料、固定支撑布局和载荷采样。
