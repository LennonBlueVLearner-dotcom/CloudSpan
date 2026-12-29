"""Create a disposable map to check that a Blueprint-only game can cook both example classes."""
from pathlib import Path
import unreal as u

root = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
if not (root / "WalkwayProbe.uproject").is_file() or (root / "Source").exists() or (root / "Content/QA_Standalone.umap").exists():
    raise RuntimeError("Only run in a fresh project from CheckPlugins.ps1.")
assets = u.get_editor_subsystem(u.EditorAssetSubsystem)
actors = u.get_editor_subsystem(u.EditorActorSubsystem)
editor = u.get_editor_subsystem(u.LevelEditorSubsystem)
if not editor.new_level("/Game/QA_Standalone"):
    raise RuntimeError("Cannot create the test map.")


def spawn(cls, pos, pitch=0.0, yaw=0.0):
    rot = u.Rotator()
    rot.pitch = pitch
    rot.yaw = yaw
    obj = actors.spawn_actor_from_class(cls, u.Vector(*pos), rot, False)
    if not obj:
        raise RuntimeError("Spawn failed " + str(cls))
    return obj


spawn(u.PlayerStart, (0, 1910, 665), -21., -90.)
sun = spawn(u.DirectionalLight, (0, 700, 1200), -47., -75.)
comp = sun.get_component_by_class(u.DirectionalLightComponent)
comp.set_mobility(u.ComponentMobility.MOVABLE)
comp.set_intensity(4.1)
cube = assets.load_asset("/Engine/BasicShapes/Cube")
for sign in (-1, 1):
    bank = spawn(u.StaticMeshActor, (sign * 1000., 0, -250))
    mesh = bank.get_component_by_class(u.StaticMeshComponent)
    mesh.set_mobility(u.ComponentMobility.MOVABLE)
    mesh.set_static_mesh(cube)
    bank.set_actor_scale3d(u.Vector(4., 13., 5.))
for key, y in [("BP_PostBridge", 280), ("BP_FrailBridge", -280)]:
    cls = assets.load_blueprint_class("/Game/CloudSpanExamples/" + key)
    obj = spawn(cls, (-800., y, 0))
    if not obj.rebuild_walkway() or obj.get_editor_property("deck").get_instance_count() != 4:
        raise RuntimeError(key)
if not editor.save_current_level():
    raise RuntimeError("Cannot save the test map.")
u.log("CLOUDSPAN_STANDALONE_MAP_OK")
