# Third-party assets

## Required MVP weapons

| Asset | Source | License claimed by source | Current status |
|---|---|---|---|
| Medieval sword | [Quaternius LowPoly Medieval Weapons](https://quaternius.itch.io/lowpoly-medieval-weapons) | CC0 1.0 on the creator's itch.io page | `Sword_Big.fbx` imported as `/Game/ThirdParty/Quaternius/Sword/Sword_Long`. Original ZIP retained. |
| Automatic rifle | [Quaternius 50+ LowPoly Guns](https://quaternius.itch.io/50-lowpoly-guns) | CC0 on the creator's itch.io page and in the included `License.txt` | `AssaultRifle_1.fbx` imported as `/Game/ThirdParty/Quaternius/Rifle/Rifle_Automatic`. Original ZIP and included license retained. |

The initially listed Google Drive endpoints were quota limited. These ZIPs were retrieved from the creator's official itch.io pages instead; no unofficial mirror was used. The imported models are part of the project and the C++ character visuals load them by their asset paths.

Original archives, licenses, acquisition notes and hashes are in `Content/ThirdParty/Quaternius/OriginalPacks/`. The two FBX source files used for import are retained under `SourceAssets/ThirdParty/Quaternius/`.

| Pack | Download date | SHA-256 | Imported mesh path | Notes |
|---|---|---|---|---|
| LowPoly Medieval Weapons | 2026-10-26 | `546D6E168D71CC3EA0C5D388A7834658619AC2ACE8BE960050E5FB1DBD344A2A` | `/Game/ThirdParty/Quaternius/Sword/Sword_Long` | Imported `Sword_Big.fbx` as the fighter's longsword. |
| 50+ LowPoly Guns | 2026-10-26 | `B5915DF0F3971AD91BBBA402F31FA530098A9B7C5EA85C1B104AAD23528EE453` | `/Game/ThirdParty/Quaternius/Rifle/Rifle_Automatic` | Imported `AssaultRifle_1.fbx` as the gunner's automatic rifle. |

## Engine content

Basic cubes, spheres, camera and arena blockout use built-in Unreal Engine assets. The character weapon meshes are the two third-party imports listed above.

## Original combat presentation — 2026-11-08

The articulated character/enemy parts and combat effect instances use engine cube meshes, project-authored C++ transforms and project-authored materials. No new external character, animation or VFX asset was acquired for this update.

Seven original synthesized sounds (Swing, Hit, Kill, Hurt, Dash, Telegraph, Upgrade) are generated deterministically by `Scripts/GenerateCombatAudio.py`. There are no external recordings or samples. WAV sources and SHA-256/audio measurements are retained in `SourceAssets/CombatAudio/manifest.json`; `Scripts/ImportCombatPresentation.py` imports them into `/Game/Roguelite/Audio/` and creates the translucent combat material. Runtime playback is verified by the opt-in Feel suite. These sounds are original project assets, not third-party licensed additions.
