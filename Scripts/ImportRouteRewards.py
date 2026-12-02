import json
from pathlib import Path
import unreal

source = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())) / "SourceAssets/V6/RouteRewards.json"
rows = json.loads(source.read_text(encoding="utf-8"))
folder = "/Game/Roguelite/V6"
name = "DT_RouteRewards"
assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
assets.make_directory(folder)
table = assets.load_asset(folder + "/" + name) if assets.does_asset_exist(folder + "/" + name) else None
struct = unreal.load_object(None, "/Script/TP_ThirdPerson.RogueliteRouteRow")
if not struct:
    raise RuntimeError("RogueliteRouteRow is missing from the editor module")
if not table:
    factory = unreal.DataTableFactory()
    factory.set_editor_property("struct", struct)
    table = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, unreal.DataTable, factory)
if not table or not unreal.DataTableFunctionLibrary.fill_data_table_from_json_file(table, str(source), struct):
    raise RuntimeError("Could not import route rewards")
actual = set(map(str, unreal.DataTableFunctionLibrary.get_data_table_row_names(table)))
if actual != {row["Name"] for row in rows} or len(actual) != 12:
    raise RuntimeError(f"Unexpected route rows: {actual}")
if not assets.save_loaded_asset(table, only_if_is_dirty=False):
    raise RuntimeError("Could not save route rewards")
unreal.log("ROGUE_ROUTE_IMPORT verified 12 rows")
