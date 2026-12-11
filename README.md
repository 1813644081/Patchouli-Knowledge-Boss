# Patchouli Knowledge Boss

《绝地潜兵 2》帕秋莉·诺蕾姬 Boss 模组的运行源码与素材工程，当前代码基线为 **0.8.11-rc.28**。

目标环境：Windows x64、HellForge 0.5.0-beta、SDK 20、游戏 Build 25480438；源码使用 C23。

用户已确认 rc.27 法阵正常显示。rc.28 为帕秋莉和小恶魔背后的法阵增加浅紫白自发光，采用当前游戏的原生发光材质，强度为 2.5。只改变法阵私有材质；96 号节点、模型、厚度、法线、碰撞、Health 和 67 个战斗源码文件与 rc.27 相同，保留已通过的炮台悬停。实际材质源码见 `assets/characters/source/circle_body_material.py`，参数见 `assets/materials/rear_circle_body.json`，详见[本轮修改与测试](docs/REAR_CIRCLE_EMISSION_RC28.md)。

自发光效果仍待游戏验收。AI、小恶魔反复召唤和决死三项没有并入本轮修改；rc.27 显示通过不代表这些问题已经修复。

## 内容

- 帕秋莉四阶段战斗、小恶魔、浮游炮、炮塔、贤者石、陨石与决死弹幕。
- 原生任务绑定与完成、实体身份与生命周期管理。
- 角色法阵命中、原生零伤害查询避障、攻击预警与巨型法阵。
- 主机权威快照与晚加入恢复。
- 原生天空参数切换与恢复，BGM、音效及音频线程生命周期。

元素盟友与实验补给背包已完整迁至同级「额外装备」工程，使用独立模组 ID `codex.extra-equipment`。本仓库及 rc.16 Boss 包只保留 Boss 相关内容。

原生 BeamWeapon 激光替换本轮暂缓，当前保留脉冲弹体激光。候选代码经过离线回归和独立封包验证；实际任务完成、撤离、结算、地形与 2–4 人联机效果仍需游戏验收。5–8 人属于实验范围，战斗中主机迁移尚不支持。

## 目录

| 路径 | 内容 |
| --- | --- |
| `src/` | 模组 C 源码、头文件及源码直接嵌入的三份动画数据 |
| `assets/characters/` | 原人物工程，以及本轮 `*_rear_circle_rc25.blend` 身体法阵工程 |
| `assets/characters/source/` | 法阵模型处理、原生LOD校验、物理类型修复和rc.28发光材质源码 |
| `assets/materials/` | 法阵身体材质的可维护参数 |
| `assets/models/` | 法阵、弹体、构造物等 GLB 素材 |
| `assets/textures/` | 贴图素材 |
| `assets/shaders/` | 巨型法阵 HLSL 源码 |
| `assets/audio/source/` | 原始 BGM、音效及保留的未引用音频 |
| `app/sdk/` | 当前代码所需的 HellForge SDK 头文件与着色器接口 |
| `tests/` | C 回归夹具与测试着色器源码 |
| `docs/TESTING.md` | 用户游戏测试清单 |

仓库用于源码和素材维护。构建、导出、封包脚本、编译器、SDK 示例、游戏解包资源、研究报告、日志、缓存和候选安装包均不收录。

模型处理的核心函数属于需保留的源码，见 [角色法阵处理源码](assets/characters/source/README.md)。rc.26 的实际修复实现与原生校验模块现已纳入仓库，文件与冻结源码包一致；外层构建、导出和封包入口仍在完整工程交付包中。

`src/*.bin` 是 `ring_warden.c` 通过 `#embed` 读取的运行时动画输入，需要与源码一同保留。`patchouli_rear_circle_rc25.blend` 与 `koakuma_rear_circle_rc25.blend` 是rc.25从真正导出的原生资源冷回读得到的可编辑模型，包含完整身体和绑定96的独立刚性法阵。较早的rc.22至rc.24模型仅作历史来源保留。原有Blender输入保留以便追溯，勿把旧文件误作本轮导出结果。几何工程继续使用rc.25模型；原生运行应搭配rc.28资源；游戏中的法阵发光参数由材质JSON定义，旧.blend预览材质不代表发光结果；独立源码交付包包含完整资源生成、冷回读和封包工具，本维护仓库遵照要求不收录构建脚本、研究中间产物或生成的游戏补丁。全部原始素材重新导出仍待补齐旧依赖。原退场语音 `voice/exit.wav` 仍缺失，未使用替代语音。

游戏测试项目见 [测试清单](docs/TESTING.md)。SDK 许可见 [LICENSE-SDK](app/sdk/LICENSE-SDK)；模型、贴图和音频的权利归各自原作者。
