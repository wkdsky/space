"""Thin reloadable Unreal MCP bootstrap for Moon V3 creature and nest redesign."""
import importlib
import json
import sys
import traceback
from pathlib import Path
import unreal
import toolset_registry
from toolset_registry.registration import Registration

unreal.EditorPythonScripting.set_keep_python_script_alive(True)

_art_path = str(Path(unreal.Paths.project_dir()).resolve() / "Tools/Art")
if _art_path not in sys.path:
    sys.path.insert(0, _art_path)


def _impl():
    import moon_redesign_impl
    return importlib.reload(moon_redesign_impl)


@unreal.uclass()
class MoonRedesignTools(unreal.ToolsetDefinition):
    """Import and wire redesigned stylized Moon V3 creatures, animations, textures, and nests."""

    @toolset_registry.tool_call
    @staticmethod
    def apply_creatures() -> str:
        """Import redesigned Moon V3 creature textures, SkeletalMeshes, 73 animations, and stylized PBR materials."""
        try:
            return json.dumps(_impl().apply_creatures(), indent=2)
        except Exception:
            return json.dumps(dict(error=traceback.format_exc()))

    @toolset_registry.tool_call
    @staticmethod
    def apply_nests() -> str:
        """Import redesigned SpireColony, MirrorSkimmer burrow/rubble, and Riftlip fissure meshes and materials."""
        try:
            return json.dumps(_impl().apply_nests(), indent=2)
        except Exception:
            return json.dumps(dict(error=traceback.format_exc()))


_moon_redesign_reg = Registration([MoonRedesignTools])
_moon_redesign_reg.register()
unreal.log("MOON_REDESIGN_TOOLS_REGISTERED")
