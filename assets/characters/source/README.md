# 角色法阵处理源码

这里保存实际生成 rc.32 角色资源所用的核心源码，逐字节对应完整工程中的 `tools/` 同名文件。rc.32 只修改小恶魔的头部受击体类型，保留 rc.31 的材质、几何、LOD 和法阵受击体。

- `rigid_circle_mesh.py`：角色内刚性法阵的几何、厚度、节点、LOD 和渲染标志处理。rc.26 修复位于 `attach()`：替换包围盒时保留原生模板的渲染标志 9，避免网格未登记却被 LOD 引用。
- `native_lod_validation.py`：独立解析导出的原生 unit，检查 LOD 引用范围及原生渲染登记条件。针对游戏 Build 25480438；不能直接当作其他版本的格式保证。
- `circle_physics.py` 的 repair_koakuma_head 将小恶魔头部受击体固定在 88 号头骨。validate_koakuma 检查全部 56 个受击体。之前的法阵处理继续保留。仅将绑定法阵节点的 33/25 个 actor 改为原生 keyframed 类型，并验证其余字节没有改变；避免动态物理将法阵拖入地下。

- `circle_body_material.py` 使用 SDK 为两名角色的背后法阵写入私有实体材质、法线、底色及发光贴图。参数位于 `assets/materials/rear_circle_body.json`。当前 592 字节的子材质模板和来源哈希保存在 `assets/materials/circle_emission/`，旧的 208 字节模板仅用于追溯。

模型处理模块由完整工程的导出入口传入 SDK 对象。可编辑几何继续使用 rc.25 的两个 .blend 文件。法阵材质以当前 JSON 和 SDK 导出为准，天空背景下的表现已在 rc.31 获用户确认。
