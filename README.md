# Patchouli Knowledge Boss

《绝地潜兵 2》帕秋莉·诺蕾姬 Boss 模组的运行源码与素材工程，当前代码基线为 **0.8.11-rc.17**。

目标环境：Windows x64、HellForge 0.5.0-beta、SDK 20、游戏 Build 25480438；源码使用 C23。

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
| `assets/characters/` | 保留的人物 Blender 工程输入 |
| `assets/models/` | 法阵、弹体、构造物等 GLB 素材 |
| `assets/textures/` | 贴图素材 |
| `assets/shaders/` | 巨型法阵 HLSL 源码 |
| `assets/audio/source/` | 原始 BGM、音效及保留的未引用音频 |
| `app/sdk/` | 当前代码所需的 HellForge SDK 头文件与着色器接口 |
| `tests/` | C 回归夹具与测试着色器源码 |
| `docs/TESTING.md` | 用户游戏测试清单 |

仓库用于源码和素材维护。构建、导出、封包脚本、编译器、SDK 示例、游戏解包资源、研究报告、日志、缓存和候选安装包均不收录。

`src/*.bin` 是 `ring_warden.c` 通过 `#embed` 读取的运行时动画输入，需要与源码一同保留。人物 Blender 工程来自原有素材工程；后续 native unit/physics 修复的完整重导出尚待补齐旧导出依赖。原退场语音 `voice/exit.wav` 仍缺失，未使用替代语音。

游戏测试项目见 [测试清单](docs/TESTING.md)。SDK 许可见 [LICENSE-SDK](app/sdk/LICENSE-SDK)；模型、贴图和音频的权利归各自原作者。
