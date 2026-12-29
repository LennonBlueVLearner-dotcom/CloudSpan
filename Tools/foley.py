"""Import the included local PCM recordings. Skip existing assets."""
from pathlib import Path
import unreal as u

root = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
assets = u.get_editor_subsystem(u.EditorAssetSubsystem)
tools = u.AssetToolsHelpers.get_asset_tools()
for stem in ("S_Snap", "S_Set", "S_Crack", "S_Bell", "S_Pass"):
    ue_path = "/Game/CloudSpan/" + stem
    if not assets.does_asset_exist(ue_path):
        task = u.AssetImportTask()
        task.set_editor_property("filename", str(root / "Foley" / (stem+".wav")))
        task.set_editor_property("automated", True)
        task.set_editor_property("replace_existing", False)
        task.set_editor_property("destination_path", "/Game/CloudSpan")
        task.set_editor_property("save", True)
        tools.import_asset_tasks([task])
    wave = assets.load_asset(ue_path)
    if not wave:
        raise RuntimeError("Missing " + stem)
    wave.set_editor_property("looping", stem == "S_Pass")
    if not assets.save_loaded_asset(wave, False):
        raise RuntimeError("Cannot save " + stem)
u.log("CLOUDSPAN_FOLEY_OK")
