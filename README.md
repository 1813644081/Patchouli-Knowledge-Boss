# Patchouli Knowledge Boss

《绝地潜兵 2》帕秋莉·诺蕾姬独立 Boss 模组的运行源码与素材工程。当前主分支对应 **玩家版 1.1.1**，适用于 Windows x64、HellForge 0.5.0-beta、SDK 20 和游戏 Build 25480438。

[下载 1.1.1 玩家版](https://github.com/1813644081/Patchouli-Knowledge-Boss/releases/download/1.1.1/Patchouli-Knowledge-Boss-1.1.1-Player.zip) · [所有安装包](https://github.com/1813644081/Patchouli-Knowledge-Boss/releases) · [玩家安装说明](player/README.zh-CN.md) · [变更与测试](docs/PLAYER_RC38.md)

**1.1.1 阶段转换与终符**　转阶段时，游戏顶部的原生斜纹横幅会显示「Phase 2」「Phase 3」或「Phase 4」。提示从转阶段起计时 20 秒，排队超时后不再补播。终符开始时显示「Last Spell」，持续到帕秋莉死亡或任务中止。

原生接近警报「Unknown Energy Source Detected」继续保留。进入 100 米范围时触发，超过 115 米时收起。帕秋莉和小恶魔仍然没有自定义血条。

阶段与终符警报已通过游戏内实测。1.1.1 沿用实测通过的安装包，HellForge 里显示「原生阶段警报测试 2」，内部版本为 1.1.0-phase.2。已安装该测试包的玩家无需重新导入。

新模型版调整了帕秋莉的角色骨架、受击体、悬浮姿势和退场效果。决死轰炸间隔为 1.05 秒。星图与部署地图继续使用自定义宝石。单人历史记录和旧版界面改动见下方文档。

rc.37 已完成一局光能族难度 10 单人独立斩杀。目标登记、决死后完成、撤离点激活、登机和胜利结算均已确认。

rc.38 将星图与简报的透明宝石和战斗目标栏的红色蒙版分开加载，并将独立任务的「解决猎杀器」改为「击杀帕秋莉」。保留上一版的战斗和任务流程。普通版及诊断版编译、16 组离线回归及 SDK 会话图标回读已通过，三处界面仍需游戏内复测。

[界面改动和实测结果](docs/RC38_UI.md) · [实机测试清单](docs/TESTING.md) · [斩杀任务修复](docs/RC37_HUNT.md)

## 内容

- 帕秋莉四阶段战斗、小恶魔、浮游炮、炮塔、贤者石、陨石与决死弹幕。
- 原生任务绑定与完成、实体身份与生命周期管理。
- 角色法阵命中、原生零伤害查询避障、攻击预警与巨型法阵。
- 主机权威快照与晚加入恢复。
- 原生天空参数切换与恢复，BGM、音效及音频线程生命周期。

元素盟友与实验补给背包已完整迁至同级「额外装备」工程，使用独立模组 ID `codex.extra-equipment`。本仓库仅保留 Boss 相关内容。

原生 BeamWeapon 激光替换本轮暂缓，当前保留脉冲弹体激光。连续重开、复杂地形和 2–4 人联机仍需进一步验证。5–8 人属于实验范围，战斗中主机迁移尚不支持。

## 目录

| 路径 | 内容 |
| --- | --- |
| `src/` | 模组 C23 源码、原生横幅所需的 Windows x64 汇编文件、头文件及三份内嵌动画数据 |
| `assets/characters/` | 当前帕秋莉工程 [patchouli_model5.blend](assets/characters/patchouli_model5.blend) 和历史 `*_rear_circle_rc25.blend` 身体法阵工程 |
| `assets/characters/source/` | 法阵几何、原生 LOD、碰撞、发光材质与小恶魔退场外观的处理源码 |
| `assets/materials/` | 法阵身体材质的可维护参数 |
| `assets/models/` | 法阵、弹体、构造物等 GLB 素材 |
| `assets/textures/` | 贴图素材 |
| `icons/` 与 `hellforge-data.json` | 宝石图标原图与两种用途的会话资源定义 |
| `assets/shaders/` | 巨型法阵 HLSL 源码 |
| `assets/audio/source/` | 原始 BGM、音效及保留的未引用音频 |
| `app/sdk/` | 当前代码所需的 HellForge SDK 头文件与着色器接口 |
| `tests/` | C 回归测试、Windows x64 调用约定测试及测试着色器源码 |
| `docs/TESTING.md` | 用户游戏测试清单 |

仓库用于源码和素材维护。构建、导出、封包脚本、编译器、SDK 示例、批量游戏解包资源、研究报告、日志、缓存和候选安装包均不收录。

模型处理的核心函数属于需保留的源码，见 [角色法阵处理源码](assets/characters/source/README.md)。rc.26 的实际修复实现与原生校验模块现已纳入仓库，文件与冻结源码包一致；外层构建、导出和封包入口仍在完整工程交付包中。

动画输入保存在 src 的三份 .bin 文件中，编译时会直接嵌入 DLL。帕秋莉的当前可编辑模型沿用 Model.5 的骨架、贴图和受击体。小恶魔的可编辑模型见 [koakuma_rear_circle_rc25.blend](assets/characters/koakuma_rear_circle_rc25.blend)。更早的帕秋莉工程仅作历史参考。缺失的退场语音 voice/exit.wav 未使用其他素材替代。

游戏测试项目见 [测试清单](docs/TESTING.md)。SDK 许可见 [LICENSE-SDK](app/sdk/LICENSE-SDK)；模型、贴图和音频的权利归各自原作者。
