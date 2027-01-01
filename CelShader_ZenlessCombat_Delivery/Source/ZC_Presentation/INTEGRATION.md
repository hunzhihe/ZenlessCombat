# AZCCelLightDriver 接入说明（ZC_Presentation）

> 交付包把 C++ 类放在 `Source/ZC_Presentation/`，与你工程现有模块结构对应；**不会自动写入工程**，由你自行拷贝。

## 1. 拷贝位置

```
Source/ZC_Presentation/Public/ZCCelLightDriver.h
Source/ZC_Presentation/Private/ZCCelLightDriver.cpp
```

- 目标模块：`ZC_Presentation`（表现层，职责含镜头/特效/打击感反馈；依赖方向 `ZC_Core ← ZC_Combat ← ZC_Characters ← ZC_Presentation`，本类只用 `Engine` + 日志分类 `LogZCPresentation`，不新增模块依赖）。
- **无需修改 `ZC_Presentation.Build.cs`**：`Engine` 与 `ZC_Core` 已在 `PublicDependencyModuleNames` 中；`ZCLogChannels.h` 的 `LogZCPresentation` 由 `ZC_Core` 导出，可直接使用。
- 头文件里的 `ZC_PRESENTATION_API` 与现有 `ZCCombatCameraDirector.h` 写法一致。

## 2. 编译

- 任选：Rider / VS 重新 Build `ZenlessCombatEditor`，或编辑器内 Live Coding（Ctrl+Alt+F11）。
- 生成的反射代码会自动出现在 `Intermediate/Build/...`；若 `ZCCelLightDriver.generated.h` 找不到，先执行一次 "Generate Project Files" 再编译。
- 预期无新增警告。若 `TWeakObjectPtr` 作 TMap 键编译出错（极少数引擎配置），把 `MeshMIDCache` 改为 `TMap<TObjectPtr<UMeshComponent>, FCelBindingList>` 并改用强引用即可（网格生命周期由关卡持有，不会泄漏）。

## 3. 关卡放置

1. 打开测试地图（`/Game/Map/ZZZTest` 或你的测试关）。
2. 放置类 `ZCCelLightDriver`（Place Actors → 搜索 `CelLightDriver`）。
3. 选中该 Actor：
   - `SunLight` → 选关卡里的 DirectionalLight（主光）。**方向约定**：`Cel_SunVector = SunLight 的 ForwardVector`（光的传播方向），材质里 `L = -Vector`；旋转灯时阴影/亮面跟着动。
   - `MoonLight` → 可留空；放了第二盏 DirectionalLight 时选它，并把它强度调大于太阳强度即可整体切到月光（材质自动按强度选主光）。
   - `Auto Collect Characters` 默认开启：自动驱动关卡里所有 `ACharacter` 的骨骼网格中使用 `_Cel` 材质的槽位（玩家/敌人/队友都算）。
   - 非 ACharacter 的展示模型（如单独的 SkeletalMeshActor）加到 `ExtraTargets`。
4. 编辑器里改完灯或旋转角色后，点 Details 面板上的 **Apply Lighting Once** 可直接预览（不用 PIE）。

## 4. 运行时行为

- 每帧（Tick）：
  1. 读 Sun/Moon：`ForwardVector`、`GetLightColor()`、`Intensity`。
  2. 遍历所有 `ACharacter` 的 `GetMesh()`；只为材质名含 `_Cel` 或路径含 `CelShader` 的槽位调用 `CreateDynamicMaterialInstance(Slot)` 生成 MID（缓存复用，槽位数变化才重建）。
  3. 写入 8 个参数：`Cel_SunVector`、`Cel_SunColor`、`Cel_SunIntensity`、`Cel_MoonVector`、`Cel_MoonColor`、`Cel_MoonIntensity`、`Cel_FaceForward`、`Cel_FaceRight`（后两个取每个角色 Actor 的 Forward / Right）。
- 首次构建 MID 时会打日志：`LogZCPresentation: [CelLight] ... 扫描 4 个材质槽，创建 4 个卡通材质 MID`，可据此确认驱动器命中了角色。
- 未挂驱动器时：材质参数走默认值（`Cel_SunVector=(0.4,0.2,-1)`、强度 1），仍有卡通明暗，但转头/转灯不会变化。

## 5. 回滚

删除 `ZCCelLightDriver.h / .cpp`、关卡里移除该 Actor 即可；本类不保存任何持久数据，也不改角色/战斗资产。

## 6. 后续可选升级

- 角色数量多时，把 8 个参数切到 `MPC_DirectionalAndSkyLight`（`Cel_Sun*` 等改读 CollectionParameter），`Cel_FaceForward/Cel_FaceRight` 继续留 MID；参数名不变，只改材质节点来源与驱动写入目标。
- 需要虚拟正交阴影（原包 `RT_Shadow_StaticMesh_LOD*`）时，在本驱动器里加 4 级正交 SceneCapture + 采样函数；当前版本默认 `Band` 明暗，不依赖 RT。
