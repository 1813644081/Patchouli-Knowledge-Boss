# Patchouli Knowledge Boss

《绝地潜兵 2》帕秋莉·诺蕾姬独立 Boss 模组的运行源码与素材工程，当前为 **0.8.11-rc.38**。目标环境为 Windows x64、HellForge 0.5.0-beta、SDK 20、游戏 Build 25480438，使用 C23。

**玩家下载**　请在 [rc.38 Release](https://github.com/1813644081/Patchouli-Knowledge-Boss/releases/tag/v0.8.11-rc.38) 选择 **-Player.zip**。原 **-HellForge.zip** 保留用于问题排查。两份包都可独立安装，请只启用一份。见[玩家安装说明](player/README.zh-CN.md)和[版本差异](docs/PLAYER_RC38.md)。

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

原生 BeamWeapon 激光替换本轮暂缓，当前保留脉冲弹体激光。新版本的界面、连续重开、地形和 2–4 人联机效果仍需游戏验收。5–8 人属于实验范围，战斗中主机迁移尚不支持。

## 目录

| 路径 | 内容 |
| --- | --- |
| `src/` | 模组 C 源码、头文件及源码直接嵌入的三份动画数据 |
| `assets/characters/` | 原人物工程，以及保留的 `*_rear_circle_rc25.blend` 身体法阵工程 |
| `assets/characters/source/` | 法阵几何、原生 LOD、碰撞、发光材质与小恶魔退场外观的处理源码 |
| `assets/materials/` | 法阵身体材质的可维护参数 |
| `assets/models/` | 法阵、弹体、构造物等 GLB 素材 |
| `assets/textures/` | 贴图素材 |
| `icons/` 与 `hellforge-data.json` | 宝石图标原图与两种用途的会话资源定义 |
| `assets/shaders/` | 巨型法阵 HLSL 源码 |
| `assets/audio/source/` | 原始 BGM、音效及保留的未引用音频 |
| `app/sdk/` | 当前代码所需的 HellForge SDK 头文件与着色器接口 |
| `tests/` | C 回归夹具与测试着色器源码 |
| `docs/TESTING.md` | 用户游戏测试清单 |

仓库用于源码和素材维护。构建、导出、封包脚本、编译器、SDK 示例、批量游戏解包资源、研究报告、日志、缓存和候选安装包均不收录。

模型处理的核心函数属于需保留的源码，见 [角色法阵处理源码](assets/characters/source/README.md)。rc.26 的实际修复实现与原生校验模块现已纳入仓库，文件与冻结源码包一致；外层构建、导出和封包入口仍在完整工程交付包中。

`src/*.bin` 是 `ring_warden.c` 通过 `#embed` 读取的运行时动画输入，需要与源码一同保留。`patchouli_rear_circle_rc25.blend` 与 `koakuma_rear_circle_rc25.blend` 是rc.25从真正导出的原生资源冷回读得到的可编辑模型，包含完整身体和绑定96的独立刚性法阵。较早的rc.22至rc.24模型仅作历史来源保留。原有Blender输入保留以便追溯，勿把旧文件误作本轮导出结果。几何工程继续使用 rc.25 模型。游戏中的法阵材质以 rc.31 的 JSON 参数与 SDK 导出为准。旧 .blend 文件只用于查看几何。完整源码包提供资源生成、冷回读和封包工具。全部原始素材重新导出仍待补齐旧依赖。原退场语音 `voice/exit.wav` 仍缺失，未使用替代语音。

游戏测试项目见 [测试清单](docs/TESTING.md)。SDK 许可见 [LICENSE-SDK](app/sdk/LICENSE-SDK)；模型、贴图和音频的权利归各自原作者。
