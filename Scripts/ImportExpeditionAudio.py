"""UE 5.8 commandlet. Import only masters named by the original expedition score."""
import hashlib
import json
from pathlib import Path
import re

import unreal

ROOT = Path(__file__).resolve().parents[1]
TARGET = "/Game/Roguelite/Audio"
manifest = json.loads((ROOT / "SourceAssets/ExpeditionAudio/manifest.json").read_text(encoding="utf-8"))
entries = manifest["sounds"]
# A project-local opt-in limits this commandlet session to new one-shots.
# Full imports retain all existing validation and replacement behaviour.
if unreal.SystemLibrary.get_command_line().lower().split().count('-expeditionfoley'):
    entries = [e for e in entries if re.fullmatch(r"SFX_(?:Weapon[0-5]V[12]|Step(?:Stone|Board|Iron|Water)[LR]|Land(?:Stone|Board|Iron|Water))", e["name"])]
    if len(entries) != 24:
        raise ValueError("Incomplete movement and variant bank")
owned = {"SFX_" + s for s in ("Dash","Hit","Hurt","Kill","Swing","Telegraph","Upgrade")}
tasks = []
for row in entries:
    name = row["name"]
    if name in owned or not re.fullmatch(r"(?:MUS|AMB|SFX)_[a-zA-Z0-9_]+",name):
        raise ValueError(f"Invalid or duplicate asset {name}")
    owned.add(name)
    path = ROOT / "Saved/ExpeditionAudio" / (name + ".wav")
    if not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest() != row["sha256"]:
        raise ValueError(f"Missing or changed master {name}. Run Scripts/ExpeditionAudio.py.")
    task = unreal.AssetImportTask()
    for key, value in {"filename":str(path), "destination_path":TARGET, "destination_name":name,
                       "automated":True, "replace_existing":True, "save":False}.items():
        task.set_editor_property(key,value)
    tasks.append(task)

tools = unreal.AssetToolsHelpers.get_asset_tools()
for first in range(0,len(tasks),8):
    batch = tasks[first:first+8]
    tools.import_asset_tasks(batch)
    for index,task in enumerate(batch, first):
        row = entries[index]
        name = row["name"]
        path = f"{TARGET}/{name}"
        sounds = task.get_objects()
        if len(sounds)!=1 or not isinstance(sounds[0], unreal.SoundWave) or sounds[0].get_path_name()!=path+"."+name:
            raise RuntimeError(f"SoundWave import failed for {path}")
        sound = sounds[0]
        sound.set_editor_property("looping",row["looping"])
        # Keep the inaudible stems ticking at the same sample position.
        if row["looping"]:
            sound.set_editor_property("virtualization_mode", unreal.VirtualizationMode.PLAY_WHEN_SILENT)
        sound.set_editor_property("compression_quality",84 if row["looping"] else 76)
        length = sound.get_editor_property("duration")
        if abs(length - row["samples"]/manifest["sampleRate"]) > .001:
            raise RuntimeError(f"Unexpected length for {path}: {length}")
        if not unreal.EditorAssetLibrary.save_loaded_asset(sound,only_if_is_dirty=False):
            raise RuntimeError(f"Save failed for {path}")
        unreal.log(f"EXPEDITION_AUDIO imported={name} looping={row['looping']} seconds={length:.4f}")
unreal.log(f"EXPEDITION_AUDIO COMPLETE assets={len(tasks)}")
