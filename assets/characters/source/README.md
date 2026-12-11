# 角色法阵处理源码

这里保存实际生成 rc.28 角色资源所用的核心源码，逐字节对应完整工程中的 `tools/` 同名文件。本轮新增私有法阵材质处理，延续已有几何、LOD 和物理修复。

- `rigid_circle_mesh.py`：角色内刚性法阵的几何、厚度、节点、LOD 和渲染标志处理。rc.26 修复位于 `attach()`：替换包围盒时保留原生模板的渲染标志 9，避免网格未登记却被 LOD 引用。
- `native_lod_validation.py`：独立解析导出的原生 unit，检查 LOD 引用范围及原生渲染登记条件。针对游戏 Build 25480438；不能直接当作其他版本的格式保证。
- `circle_physics.py`：rc.27 的实际修复。仅将绑定法阵节点的 33/25 个 actor 改为原生 keyframed 类型，并验证其余字节没有改变；避免动态物理将法阵拖入地下。

- `circle_body_material.py`：rc.28 的实际自发光实现。通过 SDK 正式读写当前 Build 的原生发光模板；只有私有法阵材质改变。参数位于 `assets/materials/rear_circle_body.json`，必要的 208 字节模板及来源哈希位于 `assets/materials/circle_emission/`。

这些是模型处理与校验的函数模块，不是编译或封包入口。`rigid_circle_mesh.py` 在 Blender 中使用 `mathutils`，由完整工程的资源导出入口传入 Community SDK 模型对象；校验模块只依赖 Python 标准库。

完整源码包还提供 SDK 导出入口、自动回归、受控基线和构建封包工具。此维护仓库继续不收录构建脚本、批量解包资源、日志与研究中间产物。rc.27 显示已获用户确认。rc.28 未改变几何、法线、物理或战斗源码，可编辑模型继续使用 rc.25 的两个 `.blend` 文件；其旧预览材质不代表本轮游戏发光效果，发光参数以 JSON 和 SDK 导出资源为准。发光效果待用户实测。
