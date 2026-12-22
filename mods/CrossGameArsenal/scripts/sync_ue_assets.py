"""
UE4 Editor Python 自动资产同步脚本（CrossGameArsenal / Scout Portal Gun）。

功能（幂等执行，绝不覆盖用户已手连好的蓝图）：
1. 自动导入 mods/CrossGameArsenal/raw/*.obj 为 StaticMesh (.uasset)
2. 自动创建 DRG 低模传送门枪与蓝/橙传送门材质（含 v0.2 RenderTarget 混合参数）并绑定到网格材质槽
3. 自动创建 RT_PortalBlue / RT_PortalOrange（供 v0.2 实时透视复用）
4. 若尚未存在，自动创建 4 个蓝图骨架壳：
   - /Game/CrossGameArsenal/InitCave (Actor)
   - /Game/CrossGameArsenal/Blueprints/BP_ArsenalManager (Actor)
   - /Game/CrossGameArsenal/Blueprints/BP_PortalGunComponent (ActorComponent)
   - /Game/CrossGameArsenal/Blueprints/BP_PortalActor (Actor)

运行方式：
- 命令行：.\drg.ps1 py mods\CrossGameArsenal\scripts\sync_ue_assets.py
- 或在 UE 编辑器内：File -> Execute Python Script 选择本文件
"""

import os
from pathlib import Path
import unreal

MOD_NAME = "CrossGameArsenal"
BASE_CONTENT = f"/Game/{MOD_NAME}"
MESH_DIR = f"{BASE_CONTENT}/Meshes"
MAT_DIR = f"{BASE_CONTENT}/Materials"
BP_DIR = f"{BASE_CONTENT}/Blueprints"
DATA_DIR = f"{BASE_CONTENT}/Data"

SCRIPT_DIR = Path(__file__).resolve().parent
RAW_DIR = SCRIPT_DIR.parent / "raw"

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary


def ensure_dirs():
    for d in [BASE_CONTENT, MESH_DIR, MAT_DIR, BP_DIR, DATA_DIR]:
        if not eal.does_directory_exist(d):
            eal.make_directory(d)


def create_solid_pbr_material(name: str, rgb, roughness: float, metallic: float):
    path = f"{MAT_DIR}/{name}"
    if eal.does_asset_exist(path):
        unreal.log(f"[SKIP] Material exists: {path}")
        return eal.load_asset(path)

    factory = unreal.MaterialFactoryNew()
    mat = asset_tools.create_asset(name, MAT_DIR, unreal.Material, factory)

    c_node = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -380, -120)
    c_node.set_editor_property("constant", unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))
    mel.connect_material_property(c_node, "", unreal.MaterialProperty.MP_BASE_COLOR)

    m_node = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -380, 40)
    m_node.set_editor_property("r", metallic)
    mel.connect_material_property(m_node, "", unreal.MaterialProperty.MP_METALLIC)

    r_node = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -380, 140)
    r_node.set_editor_property("r", roughness)
    mel.connect_material_property(r_node, "", unreal.MaterialProperty.MP_ROUGHNESS)

    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    unreal.log(f"[OK] Created PBR Material: {path}")
    return mat


def create_emissive_material(name: str, param_name: str, default_rgb, default_strength: float, two_sided: bool = False):
    path = f"{MAT_DIR}/{name}"
    if eal.does_asset_exist(path):
        unreal.log(f"[SKIP] Emissive Material exists: {path}")
        return eal.load_asset(path)

    factory = unreal.MaterialFactoryNew()
    mat = asset_tools.create_asset(name, MAT_DIR, unreal.Material, factory)
    mat.set_editor_property("two_sided", two_sided)

    col_param = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -520, -120)
    col_param.set_editor_property("parameter_name", param_name)
    col_param.set_editor_property(
        "default_value",
        unreal.LinearColor(default_rgb[0], default_rgb[1], default_rgb[2], 1.0),
    )

    str_param = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -520, 100)
    str_param.set_editor_property("parameter_name", "EmissiveStrength")
    str_param.set_editor_property("default_value", default_strength)

    mul_node = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -240, 20)
    mel.connect_material_expressions(col_param, "", mul_node, "A")
    mel.connect_material_expressions(str_param, "", mul_node, "B")

    mel.connect_material_property(col_param, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(mul_node, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    unreal.log(f"[OK] Created Emissive Material: {path}")
    return mat


def must_connect(from_expr, from_pin: str, to_expr, to_pin: str):
    """强校验材质节点连线：UE 4.27 MaterialEditingLibrary 引脚名错误时只静默返回 False，必须断言！"""
    ok = mel.connect_material_expressions(from_expr, from_pin, to_expr, to_pin)
    if not ok:
        raise RuntimeError(
            f"Material connect FAILED: {type(from_expr).__name__}.'{from_pin}' -> {type(to_expr).__name__}.'{to_pin}'"
        )


def create_portal_surface_material(name: str, default_rt):
    """传送门内面材质（v0.2 实时门内透视 + 边缘光晕融合）：
    - 未配对（UseRenderTarget=0）：显示蓝/橙发光能量面
    - 已配对（UseRenderTarget=1）：通过 ScreenPosition(ViewportUV) 采样另一侧 PortalCamera 的 16:9 RenderTarget，
      并在椭圆外缘叠加一圈柔和的蓝/橙能量过渡光晕，消除硬边缘接缝。
    """
    path = f"{MAT_DIR}/{name}"
    if eal.does_asset_exist(path):
        mat = eal.load_asset(path)
        mel.delete_all_material_expressions(mat)
    else:
        factory = unreal.MaterialFactoryNew()
        mat = asset_tools.create_asset(name, MAT_DIR, unreal.Material, factory)

    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)

    # 基础能量色（未配对时与边缘光晕共用）
    col_param = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -1080, -320)
    col_param.set_editor_property("parameter_name", "PortalColor")
    col_param.set_editor_property("default_value", unreal.LinearColor(0.04, 0.58, 1.0, 1.0))

    str_param = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -1080, -140)
    str_param.set_editor_property("parameter_name", "EmissiveStrength")
    str_param.set_editor_property("default_value", 4.5)

    solid_glow = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -780, -240)
    must_connect(col_param, "", solid_glow, "A")
    must_connect(str_param, "", solid_glow, "B")

    # 实时透视采样：ScreenPosition(output 0 = ViewportUV) -> TextureSampleParameter2D(PortalRenderTarget)
    screen_pos = mel.create_material_expression(mat, unreal.MaterialExpressionScreenPosition, -1180, 120)
    tex_param = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -880, 100)
    tex_param.set_editor_property("parameter_name", "PortalRenderTarget")
    tex_param.set_editor_property("texture", default_rt)
    tex_param.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    must_connect(screen_pos, "", tex_param, "UVs")

    bright_param = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -880, 340)
    bright_param.set_editor_property("parameter_name", "RenderBrightness")
    bright_param.set_editor_property("default_value", 1.15)

    rt_lit = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -600, 140)
    must_connect(tex_param, "", rt_lit, "A")
    must_connect(bright_param, "", rt_lit, "B")

    # 椭圆边缘柔和光晕（SM_PortalSurface_Disc 的 UV 中心为 (0.5, 0.5)，外缘半径 = 0.5）
    uv_node = mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1180, 480)
    center_node = mel.create_material_expression(mat, unreal.MaterialExpressionConstant2Vector, -1180, 600)
    center_node.set_editor_property("r", 0.5)
    center_node.set_editor_property("g", 0.5)

    dist_node = mel.create_material_expression(mat, unreal.MaterialExpressionDistance, -940, 520)
    must_connect(uv_node, "", dist_node, "A")
    must_connect(center_node, "", dist_node, "B")

    sub_rim = mel.create_material_expression(mat, unreal.MaterialExpressionSubtract, -740, 520)
    sub_rim.set_editor_property("const_b", 0.38)
    must_connect(dist_node, "", sub_rim, "A")

    div_rim = mel.create_material_expression(mat, unreal.MaterialExpressionDivide, -560, 520)
    div_rim.set_editor_property("const_b", 0.12)
    must_connect(sub_rim, "", div_rim, "A")

    # Saturate 在 UE 4.27 中的输入引脚名为 ""（空字符串，不是 "Input"！）
    sat_rim = mel.create_material_expression(mat, unreal.MaterialExpressionSaturate, -380, 520)
    must_connect(div_rim, "", sat_rim, "")

    # 将实时透视画面与外缘能量环柔和融合
    rt_with_rim = mel.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, -200, 220)
    must_connect(rt_lit, "", rt_with_rim, "A")
    must_connect(solid_glow, "", rt_with_rim, "B")
    must_connect(sat_rim, "", rt_with_rim, "Alpha")

    # 总开关 UseRenderTarget：0 = 单门纯能量面，1 = 双门实时透视
    alpha_param = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -440, -20)
    alpha_param.set_editor_property("parameter_name", "UseRenderTarget")
    alpha_param.set_editor_property("default_value", 0.0)

    final_lerp = mel.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, 60, 40)
    must_connect(solid_glow, "", final_lerp, "A")
    must_connect(rt_with_rim, "", final_lerp, "B")
    must_connect(alpha_param, "", final_lerp, "Alpha")

    ok_out = mel.connect_material_property(final_lerp, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    if not ok_out:
        raise RuntimeError("Failed to connect final_lerp to MP_EMISSIVE_COLOR")

    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    unreal.log(f"[OK] Built v0.2 Portal Surface Material (ScreenPosition + Rim Glow): {path}")
    return mat


def create_render_target(name: str, width: int = 960, height: int = 540):
    """创建或更新 16:9 RenderTarget2D（与 16:9 屏幕比例一致，消除门内画面纵横比拉伸）。"""
    path = f"{MAT_DIR}/{name}"
    if eal.does_asset_exist(path):
        rt = eal.load_asset(path)
    else:
        factory = unreal.TextureRenderTargetFactoryNew()
        rt = asset_tools.create_asset(name, MAT_DIR, unreal.TextureRenderTarget2D, factory)

    rt.set_editor_property("size_x", width)
    rt.set_editor_property("size_y", height)
    rt.set_editor_property("render_target_format", unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB)
    rt.set_editor_property("clear_color", unreal.LinearColor(0.02, 0.05, 0.12, 1.0))
    eal.save_loaded_asset(rt)
    unreal.log(f"[OK] Configured RenderTarget2D: {path} ({width}x{height} 16:9)")
    return rt


def import_obj_static_mesh(obj_file: Path, asset_name: str, force_reimport: bool = False):
    mesh_path = f"{MESH_DIR}/{asset_name}"
    if not force_reimport and eal.does_asset_exist(mesh_path):
        unreal.log(f"[SKIP] StaticMesh exists: {mesh_path}")
        return eal.load_asset(mesh_path)

    if not obj_file.exists():
        raise FileNotFoundError(f"OBJ not found: {obj_file}")

    task = unreal.AssetImportTask()
    task.filename = str(obj_file)
    task.destination_path = MESH_DIR
    task.destination_name = asset_name
    task.replace_existing = True
    task.automated = True
    task.save = True

    opts = unreal.FbxImportUI()
    opts.import_mesh = True
    opts.import_textures = False
    opts.import_materials = False
    opts.import_as_skeletal = False
    opts.automated_import_should_detect_type = False
    opts.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
    opts.static_mesh_import_data.combine_meshes = True
    opts.static_mesh_import_data.auto_generate_collision = True
    task.options = opts

    asset_tools.import_asset_tasks([task])
    mesh = eal.load_asset(mesh_path)
    if mesh is None:
        raise RuntimeError(f"Failed to import StaticMesh: {mesh_path}")
    unreal.log(f"[OK] Imported StaticMesh: {mesh_path}")
    return mesh


def assign_materials_to_mesh(mesh, slot_map: dict, fallback_mat=None):
    static_mats = mesh.get_editor_property("static_materials")
    for idx, sm in enumerate(static_mats):
        slot_name = str(sm.material_slot_name)
        chosen = None
        for key, mat in slot_map.items():
            if key.lower() in slot_name.lower():
                chosen = mat
                break
        if chosen is None and fallback_mat is not None:
            chosen = fallback_mat
        if chosen is not None:
            mesh.set_material(idx, chosen)
            unreal.log(f"  Slot[{idx}] '{slot_name}' -> {chosen.get_name()}")
    eal.save_loaded_asset(mesh)


def create_blueprint_shell(name: str, folder: str, parent_class):
    path = f"{folder}/{name}"
    if eal.does_asset_exist(path):
        unreal.log(f"[SKIP] Blueprint exists (preserving user graph): {path}")
        return eal.load_asset(path)

    factory = unreal.BlueprintFactory()
    factory.set_editor_property("parent_class", parent_class)
    bp = asset_tools.create_asset(name, folder, unreal.Blueprint, factory)
    eal.save_loaded_asset(bp)
    unreal.log(f"[OK] Created Blueprint shell: {path} (parent={parent_class.__name__})")
    return bp


def main():
    unreal.log("=== CrossGameArsenal UE4 Asset Sync START ===")
    ensure_dirs()

    # 1. 先创建或更新 16:9 RenderTarget（确保材质节点可绑定有效默认贴图，防止 SM5 编译报错）
    rt_blue = create_render_target("RT_PortalBlue", 960, 540)
    create_render_target("RT_PortalOrange", 960, 540)

    # 2. 创建材质
    m_shell = create_solid_pbr_material("M_PortalGun_Shell", (0.90, 0.92, 0.95), roughness=0.32, metallic=0.05)
    m_body = create_solid_pbr_material("M_PortalGun_Body", (0.11, 0.13, 0.16), roughness=0.45, metallic=0.72)
    m_claws = create_solid_pbr_material("M_PortalGun_Claws", (0.26, 0.29, 0.34), roughness=0.30, metallic=0.88)
    m_core = create_emissive_material("M_PortalGun_Core", "CoreColor", (0.04, 0.62, 1.0), default_strength=8.0, two_sided=False)
    m_blue = create_emissive_material("M_Portal_Blue", "PortalColor", (0.04, 0.58, 1.0), default_strength=12.0, two_sided=True)
    m_orange = create_emissive_material("M_Portal_Orange", "PortalColor", (1.0, 0.36, 0.02), default_strength=12.0, two_sided=True)
    m_surface = create_portal_surface_material("M_Portal_Surface", rt_blue)

    # 3. 导入 3 个 Low-Poly 网格并绑定材质槽（已存在则跳过以免触发编辑器文件锁）
    if not eal.does_asset_exist(f"{MESH_DIR}/SM_PortalGun_LowPoly"):
        gun_mesh = import_obj_static_mesh(RAW_DIR / "SM_PortalGun_LowPoly.obj", "SM_PortalGun_LowPoly")
        assign_materials_to_mesh(
            gun_mesh,
            {
                "Shell": m_shell,
                "Body": m_body,
                "Core": m_core,
                "Claws": m_claws,
            },
            fallback_mat=m_body,
        )

    if not eal.does_asset_exist(f"{MESH_DIR}/SM_PortalRing_LowPoly"):
        ring_mesh = import_obj_static_mesh(RAW_DIR / "SM_PortalRing_LowPoly.obj", "SM_PortalRing_LowPoly")
        assign_materials_to_mesh(ring_mesh, {"Blue": m_blue, "Portal": m_blue}, fallback_mat=m_blue)

    if not eal.does_asset_exist(f"{MESH_DIR}/SM_PortalSurface_Disc"):
        disc_mesh = import_obj_static_mesh(RAW_DIR / "SM_PortalSurface_Disc.obj", "SM_PortalSurface_Disc")
        assign_materials_to_mesh(disc_mesh, {"Surface": m_surface, "Portal": m_surface}, fallback_mat=m_surface)

    # 4. 调用编辑器端 C++ 插件 AwesomeBPGen 自动生成并编译结构体、DataTable 与完整蓝图
    csv_path = SCRIPT_DIR.parent / "data" / "portal_gun_config.csv"
    if hasattr(unreal, "AwesomeBPGenLibrary"):
        unreal.log(f"[AwesomeBPGen] Running BuildScoutPortalGunMod with CSV: {csv_path}")
        ok = unreal.AwesomeBPGenLibrary.build_scout_portal_gun_mod(str(csv_path))
        if not ok:
            raise RuntimeError("AwesomeBPGenLibrary.build_scout_portal_gun_mod returned False!")
        unreal.log("[OK] AwesomeBPGen compiled and saved ST/DT and all 4 Portal Gun Blueprints!")
    else:
        unreal.log_warning("AwesomeBPGenLibrary not loaded; falling back to empty Blueprint shells.")
        create_blueprint_shell("InitCave", BASE_CONTENT, unreal.Actor)
        create_blueprint_shell("BP_ArsenalManager", BP_DIR, unreal.Actor)
        create_blueprint_shell("BP_PortalGunController", BP_DIR, unreal.Actor)
        create_blueprint_shell("BP_PortalActor", BP_DIR, unreal.Actor)

    unreal.log("=== CrossGameArsenal UE4 Asset Sync DONE ===")


if __name__ == "__main__":
    main()
