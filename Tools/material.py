"""Create the game's vertex-colour material with an engine commandlet."""
import unreal as u
base = "/Game/CloudSpan"
assets = u.get_editor_subsystem(u.EditorAssetSubsystem)
if not assets.does_asset_exist(base + "/M_Gouache"):
    tools = u.AssetToolsHelpers.get_asset_tools()
    m = tools.create_asset("M_Gouache", base, u.Material, u.MaterialFactoryNew())
    m.set_editor_property("two_sided", True)
    m.set_editor_property("shading_model", u.MaterialShadingModel.MSM_UNLIT)
    ml = u.MaterialEditingLibrary
    col = ml.create_material_expression(m, u.MaterialExpressionVertexColor, -360, 0)
    if not ml.connect_material_property(col, "", u.MaterialProperty.MP_EMISSIVE_COLOR):
        raise RuntimeError("Vertex colour connection failed.")
    ml.recompile_material(m)
    if not assets.save_loaded_asset(m):
        raise RuntimeError("Save failed")
# A hybrid material keeps the illustrated vertex palette while receiving real UE shadows.
if not assets.does_asset_exist(base + "/M_GouacheSun"):
    tools = u.AssetToolsHelpers.get_asset_tools()
    lit = tools.create_asset("M_GouacheSun", base, u.Material, u.MaterialFactoryNew())
    lit.set_editor_property("two_sided", True)
    lit.set_editor_property("shading_model", u.MaterialShadingModel.MSM_DEFAULT_LIT)
    lit.set_editor_property("tangent_space_normal", False)
    edit = u.MaterialEditingLibrary
    def expr(kind, x, y):
        return edit.create_material_expression(lit,kind,x,y)
    def connect(source, dest, key):
        if not edit.connect_material_expressions(source,"",dest,key):
            raise RuntimeError("Cannot connect "+key)
    def output(source, pin):
        if not edit.connect_material_property(source,"",pin):
            raise RuntimeError("Cannot connect "+str(pin))
    color = expr(u.MaterialExpressionVertexColor,-790,0)
    for offset, amount, pin in [(0,.69,u.MaterialProperty.MP_BASE_COLOR),(240,.49,u.MaterialProperty.MP_EMISSIVE_COLOR)]:
        mul = expr(u.MaterialExpressionMultiply,-430,offset)
        mul.set_editor_property("const_b",amount)
        connect(color,mul,"A")
        output(mul,pin)
    zero = expr(u.MaterialExpressionConstant,-410,460)
    zero.set_editor_property("r",0.)
    one = expr(u.MaterialExpressionConstant,-240,520)
    one.set_editor_property("r",1.)
    output(zero,u.MaterialProperty.MP_SPECULAR)
    output(one,u.MaterialProperty.MP_ROUGHNESS)
    normal = expr(u.MaterialExpressionConstant3Vector,-830,790)
    normal.set_editor_property("constant",u.LinearColor(0,0,1,1))
    flip = expr(u.MaterialExpressionTwoSidedSign,-820,660)
    combine = expr(u.MaterialExpressionMultiply,-390,695)
    connect(normal,combine,"A")
    connect(flip,combine,"B")
    output(combine,u.MaterialProperty.MP_NORMAL)
    edit.recompile_material(lit)
    if not assets.save_loaded_asset(lit):
        raise RuntimeError("Save failed for M_GouacheSun")
u.log("CLOUDSPAN_MATERIAL_OK")
