"""Run only in the disposable Blueprint project from CheckPlugins.ps1. No CloudSpan module is loaded."""
from pathlib import Path
import json
import unreal as u

root = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
if not (root / "WalkwayProbe.uproject").is_file() or (root / "Source").exists():
    raise RuntimeError("Use Tools/CheckPlugins.ps1 to supply an empty project.")
assets = u.get_editor_subsystem(u.EditorAssetSubsystem)
actors = u.get_editor_subsystem(u.EditorActorSubsystem)
tools = u.AssetToolsHelpers.get_asset_tools()
base = "/Game/CloudSpanExamples"
checks = {}
measurements = {}
create = "-MakeSpanExamples" in u.SystemLibrary.get_command_line()


def verify(label, result):
    if not result:
        raise RuntimeError("Check failed " + label)
    checks[label] = True


def value(obj, name):
    return obj.get_editor_property(name)


def surface(name, fragment):
    # The deck shader uses local cube coordinates, so rotating or moving an instance will not slide the boards.
    mat = tools.create_asset(name, base, u.Material, u.MaterialFactoryNew())
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    edit = u.MaterialEditingLibrary
    pos = edit.create_material_expression(mat, u.MaterialExpressionPreSkinnedPosition, -1100, -160)
    interp = edit.create_material_expression(mat, u.MaterialExpressionVertexInterpolator, -890, -160)
    code = edit.create_material_expression(mat, u.MaterialExpressionCustom, -615, -95)
    pin = u.CustomInput()
    pin.set_editor_property("input_name", "P")
    code.set_editor_property("inputs", [pin])
    code.set_editor_property("output_type", u.CustomMaterialOutputType.CMOT_FLOAT3)
    code.set_editor_property("description", name)
    code.set_editor_property("code", fragment)
    verify(name + "_local_position", edit.connect_material_expressions(pos, "", interp, ""))
    verify(name + "_custom_color", edit.connect_material_expressions(interp, "", code, "P"))
    verify(name + "_base_color", edit.connect_material_property(code, "", u.MaterialProperty.MP_BASE_COLOR))
    # Preserve some colour in unlit corners of a prototype level.
    glow = edit.create_material_expression(mat, u.MaterialExpressionMultiply, -320, 100)
    glow.set_editor_property("const_b", 0.075)
    verify(name + "_fill_input", edit.connect_material_expressions(code, "", glow, "A"))
    verify(name + "_fill", edit.connect_material_property(glow, "", u.MaterialProperty.MP_EMISSIVE_COLOR))
    rough = edit.create_material_expression(mat, u.MaterialExpressionConstant, -310, 330)
    rough.set_editor_property("r", 0.82)
    verify(name + "_roughness", edit.connect_material_property(rough, "", u.MaterialProperty.MP_ROUGHNESS))
    if '-CompileSpanMaterials' in u.SystemLibrary.get_command_line():
        edit.recompile_material(mat)
    verify(name + "_saved", assets.save_loaded_asset(mat, False))
    return mat


wood = """
float3 q = P * 0.01;
float x = (q.x + 0.5) * 12.0;
float lane = abs(q.y);
float f = frac(x);
float grain = sin(47.0 * q.x + 1.5 * sin(17.0 * q.y)) * 0.018;
float variation = frac(floor(x) * 0.61803 + 0.29);
float3 col = lerp(float3(0.36,0.144,0.043),float3(0.66,0.35,0.128),variation) + grain;
float joint = min(f,1.0-f);
col *= lerp(0.38,1.0,smoothstep(0.004,0.027,joint));
float3 metal = float3(0.028,0.114,0.133);
if(q.z < 0.49) col = q.z > 0.27 ? col * 0.74 : metal;
if(lane > 0.44 && q.z > 0.26) col = metal;
if(lane > 0.451 && lane < 0.479 && q.z > 0.49) col = STRIPE;
float2 bolt = float2((f-0.5)*0.12,lane-0.405);
if(q.z > 0.49 && length(bolt)<0.008) col = float3(0.075,0.072,0.057);
if(q.z > 0.49 && length(bolt+0.001)<0.0048) col = float3(0.51,0.56,0.50);
return col;
"""
rail = """
float3 c = float3(0.041,0.18,0.191);
float u = abs(P.x);
if (u > 39.0) c = float3(0.018,0.075,0.092);
if (u > 40.0 && u < 42.0) c = float3(0.94,0.41,0.047);
if (u < 39.0 && abs(P.z)<27.0) c *= 0.64;
return c;
"""
specs = [("BP_PostBridge", False), ("BP_FrailBridge", True)]
if create:
    beam = surface("M_SpanStrut", rail)
    for name, weak in specs:
        planks = surface("M_FrailDeck" if weak else "M_PostDeck", wood.replace(
            "STRIPE", "float3(0.98,0.105,0.026)" if weak else "float3(0.97,0.64,0.11)"))
        factory = u.BlueprintFactory()
        factory.set_editor_property("parent_class", u.SpanWalkway)
        bp = tools.create_asset(name, base, u.Blueprint, factory)
        verify(name + "_created", bp is not None)
        u.BlueprintEditorLibrary.compile_blueprint(bp)
        defaults = u.get_default_object(bp.generated_class())
        defaults.modify()
        defaults.set_editor_property("braces", not weak)
        defaults.set_editor_property("deck_material", planks)
        defaults.set_editor_property("brace_material", beam)
        if weak:
            section = value(defaults, "deck_section")
            section.set_editor_property("BendingKNm", 13.7)
            defaults.set_editor_property("deck_section", section)
        u.BlueprintEditorLibrary.compile_blueprint(bp)
        verify(name + "_saved", assets.save_loaded_asset(bp, False))

# Exercise the rebound UObject API and the reloaded archetype, not a stand-in implementation.
for name, weak in specs:
    cls = assets.load_blueprint_class(base + "/" + name)
    verify(name + "_load", cls is not None)
    u.log(f"CLOUDSPAN_CLASS {cls} default deck {value(u.get_default_object(cls), 'deck_material')}")
    verify(name + "_defaults_saved", value(u.get_default_object(cls), "deck_material") is not None)
    # The class property-copy list is regenerated when the asset loads in a new editor process.
    if create:
        continue
    obj = actors.spawn_actor_from_class(cls, u.Vector(0, 0, 0), u.Rotator(0, 0, 0), False)
    if obj:
        u.log(f"CLOUDSPAN_SPAWN {obj.get_class()} instance deck {value(obj, 'deck_material')}")
        verify(name + "_class", obj.get_class() == cls)
    verify(name + "_spawned", obj is not None)
    verify(name + "_deck_material", value(obj, "deck_material") is not None)
    verify(name + "_strut_material", value(obj, "brace_material") is not None)
    verify(name + "_braces", value(obj, "braces") == (not weak))
    verify(name + "_rebuild", obj.rebuild_walkway())
    verify(name + "_rest", value(value(obj, "last_report"), "safe"))
    verify(name + "_four_decks", value(obj, "deck").get_instance_count() == 4)
    verify(name + "_deck_applied", value(obj, "deck").get_material(0) == value(obj, "deck_material"))
    verify(name + "_strut_applied", value(obj, "struts").get_material(0) == value(obj, "brace_material"))
    verify(name + "_strut_count", value(obj, "struts").get_instance_count() == (0 if weak else 4))
    verify(name + "_both_components", isinstance(value(obj, "latch"), u.TwinLatchComponent) and
           isinstance(value(obj, "stress"), u.SpanStressComponent))
    pos = u.Vector(800., 0., 0.)
    cargo = obj.preview_cargo(pos, 100.)
    verify(name + "_100_kg", value(cargo, "valid") and value(cargo, "safe") != weak)
    measurements[name] = {"rest_ratio": value(value(obj, "last_report"), "peak_ratio"),
                          "midpoint_100_kg_ratio": value(cargo, "peak_ratio")}
    verify(name + "_cargo", obj.set_cargo("Probe", pos, 100.))
    obj.sample_now()
    verify(name + "_behaviour", value(obj, "broken") == weak)
    verify(name + "_repair", obj.rebuild_walkway() and not value(obj, "broken"))
    verify(name + "_removed", actors.destroy_actor(obj))
    u.log("CLOUDSPAN_PROBE_%s 100kg_peak=%.7f" % (name, value(cargo, "peak_ratio")))

result = {"engine": u.SystemLibrary.get_engine_version(), "empty_project": True,
          "game_module": False, "mode": "create" if create else "reopen", "passes": len(checks), "checks": checks,
          "measurements": measurements}
(root / "Reports" / "PluginCheck.json").write_text(json.dumps(result, indent=2), encoding="utf-8")
u.log("CLOUDSPAN_PROBE_OK %d" % len(checks))
