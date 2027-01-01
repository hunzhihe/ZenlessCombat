# -*- coding: utf-8 -*-
"""
ZenlessCombat · 角色卡通材质自动构建脚本（UE Editor Python）
=====================================================================
用法（在 UE 编辑器内，先启用 Python Editor Script Plugin）：
  1. 编辑器菜单 Tools -> Execute Python Script... 选择本文件；
     或命令行（编辑器已关闭时）：
     UnrealEditor-Cmd.exe "<工程>/ZenlessCombat.uproject" -run=pythonscript -script="<本文件绝对路径>"
     （需要工程已启用 PythonScriptPlugin；未启用请先在 Plugins 里勾选并重启编辑器）
  2. 脚本读取上一级目录的 manifest.json（唯一数据源），依次执行：
       [1] 导入交付包 Resources/ 下缺失的共享贴图（T_Hair_01_M / T_Mermaid_FaceShadow_M / T_CircleDotNoise / T_HDRI_WhiteCubemap）
       [2] 校正工程已有 Ellen 贴图的色彩空间/压缩设置（_D 开 sRGB；_N 设 Normalmap 并关 sRGB）
       [3] 新建主材质 /Game/zzz/Rendering/CelShader/M_CelShader_Character（Unlit + Masked + TwoSided，19 个 Custom 节点内联全部逻辑（含 T_Mask 遮罩通道））
       [4] 新建 4 个 MI：/Game/zzz/Rendering/CelShader/MI/MI_Ellen_{Body,Face,Hair,Weapon}_Cel
       [5] 可选：设置环境变量 ZC_CEL_ASSIGN_MESH=1 时，尝试把新 MI 赋给 SK_Ellen 的 4 个材质槽
  3. 脚本【不会】修改原 /Game/zzz/Character/Ellen/.../Materials/ 下的旧 glTF MI，也不改关卡/蓝图/C++。

环境变量（可选）：
  ZC_CEL_STAGE=textures|material|instances|assign   只执行到某一阶段（默认全部）
  ZC_CEL_ASSIGN_MESH=1                              执行材质槽指派（默认 0，建议手动在编辑器里换）
  ZC_CEL_FIX_EXISTING=0                             跳过 [2] 已有贴图校正
  ZC_CEL_KEEP=1                                     不重建已存在的资产（默认重建覆盖，幂等）

本脚本只负责“生成资产”；光照驱动由配套 C++ 类 AZCCelLightDriver（ZC_Presentation）完成。
"""
import json
import os
import sys
import traceback

try:
    import unreal
except ImportError:  # 允许在普通 Python 下做语法检查
    unreal = None

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
MANIFEST_PATH = os.path.normpath(os.path.join(SCRIPT_DIR, "..", "manifest.json"))
RES_DIR = os.path.normpath(os.path.join(SCRIPT_DIR, "..", "Resources"))

STAGE = os.environ.get("ZC_CEL_STAGE", "all").lower()
ASSIGN_MESH = os.environ.get("ZC_CEL_ASSIGN_MESH", "0") == "1"
FIX_EXISTING = os.environ.get("ZC_CEL_FIX_EXISTING", "1") == "1"
KEEP_EXISTING = os.environ.get("ZC_CEL_KEEP", "0") == "1"


def log(msg):
    text = "[CelShader] " + str(msg)
    print(text)
    if unreal is not None:
        unreal.log(text)


def warn(msg):
    text = "[CelShader][WARN] " + str(msg)
    print(text)
    if unreal is not None:
        unreal.log_warning(text)


def load_manifest():
    with open(MANIFEST_PATH, "r", encoding="utf-8") as f:
        return json.load(f)


class CelBuilder(object):
    def __init__(self, manifest):
        self.m = manifest
        self.asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
        self.mel = unreal.MaterialEditingLibrary
        self.eal = unreal.EditorAssetLibrary
        self.mat = None
        self.scalar_expr = {}
        self.vector_expr = {}
        self.tex_samples = {}
        self.geom_expr = {}
        self.node_expr = {}
        self.extra = {}
        self.cube_asset = None
        self._x = -2600
        self._y = 0

    # ---------- 小工具 ----------
    def _next_pos(self):
        self._y += 260
        if self._y > 4000:
            self._y = 0
            self._x += 320
        return self._x, self._y

    def _create(self, cls, x=None, y=None):
        if x is None or y is None:
            x, y = self._next_pos()
        return self.mel.create_material_expression(self.mat, cls, x, y)

    def _connect(self, src_expr, src_out, dst_expr, dst_inputs):
        """dst_inputs: 候选输入脚名列表，逐个尝试（兼容不同引擎版本的脚命名）。"""
        if isinstance(dst_inputs, str):
            dst_inputs = [dst_inputs]
        last_err = None
        for pin in dst_inputs:
            try:
                ok = self.mel.connect_material_expressions(src_expr, src_out, dst_expr, pin)
                if ok:
                    return pin
                last_err = "connect 返回 False, pin='%s'" % pin
            except Exception as e:  # noqa
                last_err = str(e)
        raise RuntimeError("连接失败 %s -> %s (%s)" % (src_expr.get_name(), dst_expr.get_name(), last_err))

    # ---------- [1] 导入共享贴图 ----------
    def import_resources(self):
        tex_dir = self.m["paths"]["textureDir"]
        for res in self.m["resources"]:
            src = os.path.join(RES_DIR, res["file"])
            dest_name = res["importAs"]
            asset_path = "%s/%s" % (tex_dir, dest_name)
            if not os.path.isfile(src):
                warn("缺少资源文件 %s，跳过 %s" % (src, dest_name))
                continue
            if self.eal.does_asset_exist(asset_path) and KEEP_EXISTING:
                log("已存在，保留：%s" % asset_path)
            else:
                task = unreal.AssetImportTask()
                task.set_editor_property("filename", src)
                task.set_editor_property("destination_path", tex_dir)
                task.set_editor_property("destination_name", dest_name)
                task.set_editor_property("automated", True)
                task.set_editor_property("replace_existing", True)
                task.set_editor_property("save", True)
                self.asset_tools.import_asset_tasks([task])
                log("导入贴图 %s -> %s" % (res["file"], asset_path))
            tex = unreal.load_asset(asset_path)
            if tex is None:
                warn("无法加载导入后的贴图 %s" % asset_path)
                continue
            self._configure_texture(tex, res)
            self.eal.save_loaded_asset(tex)
            if res.get("kind") == "cube":
                self.cube_asset = tex

    def _enum(self, enum_cls_name, member):
        cls = getattr(unreal, enum_cls_name, None)
        if cls is None:
            return None
        return getattr(cls, member, None)

    def _configure_texture(self, tex, res):
        try:
            tex.set_editor_property("srgb", bool(res.get("srgb", False)))
        except Exception as e:
            warn("设置 %s srgb 失败：%s" % (tex.get_name(), e))
        comp = res.get("compression")
        if comp == "Masks":
            v = self._enum("TextureCompressionSettings", "TC_MASKS") or self._enum("TextureCompressionSettings", "TC_BC7")
            if v is not None:
                try:
                    tex.set_editor_property("compression_settings", v)
                except Exception as e:
                    warn("设置 %s compression 失败：%s" % (tex.get_name(), e))
        elif comp == "Normalmap":
            v = self._enum("TextureCompressionSettings", "TC_NORMALMAP")
            if v is not None:
                try:
                    tex.set_editor_property("compression_settings", v)
                except Exception as e:
                    warn("设置 %s compression 失败：%s" % (tex.get_name(), e))
        elif comp == "Default":
            v = self._enum("TextureCompressionSettings", "TC_DEFAULT")
            if v is not None:
                try:
                    tex.set_editor_property("compression_settings", v)
                except Exception as e:
                    pass
        if res.get("address") == "Clamp":
            v = self._enum("TextureAddress", "TA_CLAMP")
            if v is not None:
                for prop in ("address_x", "address_y"):
                    try:
                        tex.set_editor_property(prop, v)
                    except Exception:
                        pass
        if res.get("mips") == "NoMipmaps":
            # 曲线图集等「按行槽位采样」的贴图：禁 mip，避免高 mip 时相邻槽位被平均导致串色
            v = self._enum("TextureMipGenSettings", "TMGS_NO_MIPMAPS")
            if v is not None:
                try:
                    tex.set_editor_property("mip_gen_settings", v)
                except Exception as e:
                    warn("设置 %s 无 mip 失败：%s" % (tex.get_name(), e))
        if res.get("kind") == "cube":
            # .hdr 导入后默认是 Texture2D，这里改成立方体贴图
            v = self._enum("TextureShape", "TS_CUBE")
            if v is not None:
                try:
                    tex.set_editor_property("texture_shape", v)
                    log("%s 已设为 TextureCube" % tex.get_name())
                except Exception as e:
                    warn("设置 %s texture_shape=Cube 失败（请在编辑器手动把 Texture Shape 改为 Cube）：%s" % (tex.get_name(), e))
            try:
                tex.post_edit_change()
            except Exception:
                pass

    # ---------- [2] 校正已有 Ellen 贴图 ----------
    def fix_existing_textures(self):
        for item in self.m.get("existingTextureFixes", []):
            tex = unreal.load_asset(item["asset"])
            if tex is None:
                warn("工程里未找到贴图 %s，跳过" % item["asset"])
                continue
            self._configure_texture(tex, {"srgb": item.get("srgb"), "compression": item.get("compression")})
            self.eal.save_loaded_asset(tex)
            log("校正已有贴图 %s (srgb=%s, compression=%s)" % (tex.get_name(), item.get("srgb"), item.get("compression")))

    # ---------- [3] 主材质 ----------
    def build_material(self):
        mat_dir = self.m["paths"]["materialDir"]
        mat_name = self.m["paths"]["materialName"]
        mat_path = "%s/%s" % (mat_dir, mat_name)
        if self.eal.does_asset_exist(mat_path):
            if KEEP_EXISTING:
                log("主材质已存在，跳过重建（ZC_CEL_KEEP=1）：%s" % mat_path)
                self.mat = unreal.load_asset(mat_path)
                return
            self.eal.delete_asset(mat_path)
            log("删除旧主材质以重建：%s" % mat_path)

        mat = self.asset_tools.create_asset(mat_name, mat_dir, unreal.Material, unreal.MaterialFactoryNew())
        if mat is None:
            raise RuntimeError("创建主材质失败：%s" % mat_path)
        self.mat = mat

        # 材质属性：Unlit + Masked + 双面
        for prop, val in (
            ("material_domain", self._enum("MaterialDomain", "MD_SURFACE")),
            ("blend_mode", self._enum("BlendMode", "BLEND_MASKED")),
            ("shading_model", self._enum("MaterialShadingModel", "MSM_UNLIT")),
            ("two_sided", True),
            ("opacity_mask_clip_value", 0.333),
        ):
            if val is None:
                continue
            try:
                mat.set_editor_property(prop, val)
            except Exception as e:
                warn("设置材质属性 %s 失败：%s" % (prop, e))
        try:
            mat.set_editor_property("used_with_skeletal_mesh", True)
        except Exception as e:
            warn("设置 used_with_skeletal_mesh 失败：%s" % e)

        self._create_parameters()
        self._create_geometry_nodes()
        self._create_texture_samples()
        self._create_custom_nodes()
        self._wire_texture_uvs()
        self._connect_outputs()

        try:
            self.mel.layout_material_expressions(mat)
        except Exception:
            pass
        self.mel.recompile_material(mat)
        self.eal.save_loaded_asset(mat)
        log("主材质已生成并保存：%s（参数 %d 标量 / %d 向量 / %d 贴图采样 / %d Custom 节点）" % (
            mat_path, len(self.scalar_expr), len(self.vector_expr), len(self.tex_samples), len(self.node_expr)))

    def _create_parameters(self):
        for item in self.m["parameters"]["scalars"]:
            x, y = self._next_pos()
            e = self._create(unreal.MaterialExpressionScalarParameter, x, y)
            e.set_editor_property("parameter_name", item["name"])
            e.set_editor_property("default_value", float(item["default"]))
            self.scalar_expr[item["name"]] = e
        for item in self.m["parameters"]["vectors"]:
            d = item["default"]
            x, y = self._next_pos()
            e = self._create(unreal.MaterialExpressionVectorParameter, x, y)
            e.set_editor_property("parameter_name", item["name"])
            e.set_editor_property("default_value", unreal.LinearColor(float(d[0]), float(d[1]), float(d[2]), float(d[3])))
            self.vector_expr[item["name"]] = e

    def _create_geometry_nodes(self):
        mapping = {
            "TEXCOORD0": unreal.MaterialExpressionTextureCoordinate,
            "N_GEOM": unreal.MaterialExpressionVertexNormalWS,
            "TANGENT_WS": unreal.MaterialExpressionVertexTangentWS,
            "VIEW_WS": unreal.MaterialExpressionCameraVectorWS,
            "REFLECTION_WS": unreal.MaterialExpressionReflectionVectorWS,
            "WORLDPOS": unreal.MaterialExpressionWorldPosition,
            "CAMPOS": unreal.MaterialExpressionCameraPositionWS,
        }
        for key, cls in mapping.items():
            x, y = self._next_pos()
            self.geom_expr[key] = self._create(cls, x, y)
        # 世界空间法线 -> 视角空间（材质金属 Matcap 采样用）
        try:
            x, y = self._next_pos()
            tr = self._create(unreal.MaterialExpressionTransform, x, y)
            tr.set_editor_property(
                "transform_source_type",
                getattr(unreal.MaterialVectorCoordTransformSource, "TRANSFORMSOURCE_WORLD"),
            )
            tr.set_editor_property(
                "transform_type",
                getattr(unreal.MaterialVectorCoordTransform, "TRANSFORM_VIEW"),
            )
            self._connect(self.geom_expr["N_GEOM"], "", tr, ["", "Input"])
            self.geom_expr["N_VIEW"] = tr
        except Exception as e:
            warn("创建 Transform(World->View) 失败，Matcap 失效：%s" % e)
            x, y = self._next_pos()
            up = self._create(unreal.MaterialExpressionConstant3Vector, x, y)
            up.set_editor_property("constant", unreal.LinearColor(0.0, 0.0, 1.0, 0.0))
            self.geom_expr["N_VIEW"] = up

    def _create_texture_samples(self):
        for spec in self.m["textureSamples"]:
            x, y = self._next_pos()
            if spec["class"] == "cube":
                cls = unreal.MaterialExpressionTextureSampleParameterCube
            else:
                cls = unreal.MaterialExpressionTextureSampleParameter2D
            e = self._create(cls, x, y)
            e.set_editor_property("parameter_name", spec["param"])
            default_tex = spec.get("default")
            if default_tex:
                tex = unreal.load_asset(default_tex)
                if tex is not None:
                    try:
                        e.set_editor_property("texture", tex)
                    except Exception as ex:
                        warn("设置 %s 默认贴图失败：%s" % (spec["param"], ex))
                else:
                    warn("默认贴图不存在：%s" % default_tex)
            self.tex_samples[spec["key"]] = e

    def _resolve(self, src):
        if "scalar" in src:
            return self.scalar_expr[src["scalar"]]
        if "vector" in src:
            return self.vector_expr[src["vector"]]
        if "geom" in src:
            return self.geom_expr[src["geom"]]
        if "tex" in src:
            key = src["tex"]
            out = src.get("out", "RGB")
            samp = self.tex_samples[key]
            if out == "RGB":
                return samp
            return self._get_channel_mask(samp, out, key)
        if "node" in src:
            return self.node_expr[src["node"]]
        if "transform_t2w" in src:
            return self._ensure_tangent_to_world(src["transform_t2w"])
        raise RuntimeError("未知输入源：%r" % (src,))

    def _get_channel_mask(self, samp_expr, channel, key):
        cache_key = "MASK_%s_%s" % (key, channel)
        if cache_key in self.extra:
            return self.extra[cache_key]
        x, y = self._next_pos()
        mask = self._create(unreal.MaterialExpressionComponentMask, x, y)
        for c in ("r", "g", "b", "a"):
            try:
                mask.set_editor_property(c, c == channel.lower())
            except Exception:
                pass
        # UE 5.8：TextureSample 的默认输出 pin "" 为 RGB（3 分量）；若要取 A 通道必须从 "RGBA" 引脚引出，
        # 否则 RGB（float3）接 Mask 0001 会触发材质编译错误：Not enough components in (float3) for component mask 0001
        src_out_pin = "RGBA" if channel.upper() == "A" else ""
        self._connect(samp_expr, src_out_pin, mask, ["", "Input"])
        self.extra[cache_key] = mask
        return mask

    def _ensure_tangent_to_world(self, node_name):
        if "NM_T2W" in self.extra:
            return self.extra["NM_T2W"]
        try:
            x, y = self._next_pos()
            tr = self._create(unreal.MaterialExpressionTransform, x, y)
            tr.set_editor_property(
                "transform_source_type",
                getattr(unreal.MaterialVectorCoordTransformSource, "TRANSFORMSOURCE_TANGENT"),
            )
            tr.set_editor_property(
                "transform_type",
                getattr(unreal.MaterialVectorCoordTransform, "TRANSFORM_WORLD"),
            )
            self._connect(self.node_expr[node_name], "", tr, ["", "Input"])
            self.extra["NM_T2W"] = tr
            log("已创建切线->世界空间转换节点（法线贴图生效）")
            return tr
        except Exception as e:
            warn("创建 Transform(Tangent->World) 失败，法线贴图分支将退化为几何法线：%s" % e)
            x, y = self._next_pos()
            zero = self._create(unreal.MaterialExpressionConstant3Vector, x, y)
            zero.set_editor_property("constant", unreal.LinearColor(0.0, 0.0, 0.0, 0.0))
            self.extra["NM_T2W"] = zero
            return zero

    def _create_custom_nodes(self):
        out_enum = {
            "float1": getattr(unreal.CustomMaterialOutputType, "CMOT_FLOAT1"),
            "float2": getattr(unreal.CustomMaterialOutputType, "CMOT_FLOAT2"),
            "float3": getattr(unreal.CustomMaterialOutputType, "CMOT_FLOAT3"),
        }
        for spec in self.m["nodes"]:
            x, y = self._next_pos()
            c = self._create(unreal.MaterialExpressionCustom, x, y)
            c.set_editor_property("code", spec["code"])
            c.set_editor_property("output_type", out_enum[spec["output"]])
            try:
                c.set_editor_property("description", spec["name"])
            except Exception:
                pass
            # UE 5.8：FCustomInput.Input 是受保护属性，Python 不能直接 set_editor_property("input", ...)。
            # 先只填 input_name 建立命名输入 pin，再用 MaterialEditingLibrary.connect_material_expressions 按 pin 名连线。
            custom_inputs = []
            pending_connections = []
            for item in spec["inputs"]:
                src_expr = self._resolve(item["from"])
                ci = unreal.CustomInput()
                ci.set_editor_property("input_name", item["pin"])
                custom_inputs.append(ci)
                pending_connections.append((src_expr, item["pin"]))
            c.set_editor_property("inputs", custom_inputs)
            for src_expr, pin_name in pending_connections:
                self._connect(src_expr, "", c, [pin_name])
            self.node_expr[spec["name"]] = c

    def _wire_texture_uvs(self):
        for spec in self.m["textureSamples"]:
            samp = self.tex_samples[spec["key"]]
            uv = spec["uv"]
            if "geom" in uv:
                uv_expr = self.geom_expr[uv["geom"]]
                self._connect(uv_expr, "", samp, ["UVs", "Coordinates"])
            elif "node" in uv:
                self._connect(self.node_expr[uv["node"]], "", samp, ["UVs"])
            elif "append" in uv:
                parts = uv["append"]
                x, y = self._next_pos()
                app = self._create(unreal.MaterialExpressionAppendVector, x, y)
                # A = 方位角 (float1)
                p0 = parts[0]
                if "node" in p0:
                    self._connect(self.node_expr[p0["node"]], "", app, ["A"])
                elif "constant" in p0:
                    cx, cy = self._next_pos()
                    k = self._create(unreal.MaterialExpressionConstant, cx, cy)
                    k.set_editor_property("r", float(p0["constant"]))
                    self._connect(k, "", app, ["A"])
                # B = 0.5 常量 (float1)
                p1 = parts[1]
                cx, cy = self._next_pos()
                k = self._create(unreal.MaterialExpressionConstant, cx, cy)
                k.set_editor_property("r", float(p1.get("constant", 0.5)))
                self._connect(k, "", app, ["B"])
                self._connect(app, "", samp, ["UVs"])
            else:
                warn("贴图采样 %s 没有 UV 描述，使用默认 UV0" % spec["key"])

    def _connect_outputs(self):
        outs = self.m["materialOutputs"]
        self.mel.connect_material_property(self.node_expr[outs["EmissiveColor"]], "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
        self.mel.connect_material_property(self.node_expr[outs["OpacityMask"]], "", unreal.MaterialProperty.MP_OPACITY_MASK)

    # ---------- [4] 材质实例 ----------
    def build_instances(self):
        mat_path = "%s/%s" % (self.m["paths"]["materialDir"], self.m["paths"]["materialName"])
        mat = unreal.load_asset(mat_path)
        if mat is None:
            raise RuntimeError("找不到主材质 %s（先跑材质阶段）" % mat_path)
        mi_dir = self.m["paths"]["instanceDir"]
        made = {}
        for inst in self.m["instances"]:
            name = inst["name"]
            path = "%s/%s" % (mi_dir, name)
            if self.eal.does_asset_exist(path):
                if KEEP_EXISTING:
                    log("MI 已存在，跳过：%s" % path)
                    made[name] = unreal.load_asset(path)
                    continue
                self.eal.delete_asset(path)
            mi = self.asset_tools.create_asset(name, mi_dir, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
            if mi is None:
                warn("创建 MI 失败：%s" % path)
                continue
            self.mel.set_material_instance_parent(mi, mat)
            for k, v in inst.get("scalars", {}).items():
                self.mel.set_material_instance_scalar_parameter_value(mi, k, float(v))
            for k, v in inst.get("vectors", {}).items():
                self.mel.set_material_instance_vector_parameter_value(
                    mi, k, unreal.LinearColor(float(v[0]), float(v[1]), float(v[2]), float(v[3]))
                )
            for k, tex_path in inst.get("textures", {}).items():
                tex = unreal.load_asset(tex_path)
                if tex is None:
                    warn("MI %s 的贴图参数 %s 找不到资产 %s" % (name, k, tex_path))
                    continue
                self.mel.set_material_instance_texture_parameter_value(mi, k, tex)
            self.mel.update_material_instance(mi)
            self.eal.save_loaded_asset(mi)
            made[name] = mi
            log("MI 已生成并保存：%s" % path)
        return made

    # ---------- [5] 可选：赋给 SK_Ellen 材质槽 ----------
    def assign_mesh(self, made):
        mesh_path = self.m["paths"]["mesh"]
        sk = unreal.load_asset(mesh_path)
        if sk is None:
            warn("找不到骨骼网格 %s，无法指派材质，请手动换材质" % mesh_path)
            return
        slot_map = self.m["meshAssignment"]["slots"]
        subsystem = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem) if hasattr(unreal, "SkeletalMeshEditorSubsystem") else None
        if subsystem is None or not hasattr(subsystem, "set_material"):
            warn("当前引擎未暴露 SkeletalMeshEditorSubsystem.set_material，请手动在 SK_Ellen 的材质槽里选新 MI")
            return
        try:
            mats = sk.get_editor_property("materials")
            for idx, entry in enumerate(mats):
                slot_name = str(entry.get_editor_property("material_slot_name"))
                replacement = None
                for old, new in slot_map.items():
                    if slot_name == old or slot_name.startswith(old):
                        replacement = made.get(new)
                        break
                if replacement is not None:
                    subsystem.set_material(sk, replacement, idx)
                    log("SK_Ellen 槽[%d] %s -> %s" % (idx, slot_name, replacement.get_name()))
            self.eal.save_loaded_asset(sk)
        except Exception as e:
            warn("自动指派材质失败，请手动在 SK_Ellen 里把 4 个槽换成 MI_*_Cel：%s" % e)


def main():
    if unreal is None:
        print("此脚本必须在 UE 编辑器 Python 环境里运行（unreal 模块不可用）。")
        return 1
    log("开始：manifest = %s" % MANIFEST_PATH)
    manifest = load_manifest()
    builder = CelBuilder(manifest)

    steps = []
    if STAGE in ("all", "textures"):
        steps.append(("导入/校正贴图", builder.import_resources))
        if FIX_EXISTING:
            steps.append(("校正已有贴图设置", builder.fix_existing_textures))
    if STAGE in ("all", "material"):
        steps.append(("生成主材质", builder.build_material))
    if STAGE in ("all", "instances"):
        steps.append(("生成材质实例", builder.build_instances))
    if STAGE in ("all", "assign") and ASSIGN_MESH:
        def _assign():
            made = {}
            for inst in manifest["instances"]:
                p = "%s/%s" % (manifest["paths"]["instanceDir"], inst["name"])
                a = unreal.load_asset(p)
                if a:
                    made[inst["name"]] = a
            builder.assign_mesh(made)
        steps.append(("指派材质槽", _assign))

    failed = []
    for title, fn in steps:
        log("=== %s ===" % title)
        try:
            fn()
        except Exception as e:  # noqa
            failed.append((title, e))
            unreal.log_error("[CelShader][ERROR] %s 失败：%s\n%s" % (title, e, traceback.format_exc()))

    if failed:
        warn("以下阶段失败：%s" % ", ".join(t for t, _ in failed))
        return 1
    log("全部阶段完成。下一步：")
    log("  1) 在关卡放一个 AZCCelLightDriver（或默认挂在测试地图），SunLight 指向 DirectionalLight；")
    log("  2) 打开 SK_Ellen，把 4 个材质槽指向 /Game/zzz/Rendering/CelShader/MI/MI_Ellen_*_Cel；")
    log("  3) PIE 查看卡通明暗；若方向/脸影不对，见交付包 README 的调参清单。")
    return 0


if __name__ == "__main__":
    sys.exit(main())
