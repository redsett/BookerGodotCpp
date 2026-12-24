#!/usr/bin/env python
import sys
from pathlib import Path

# booker_paths sits next to this file; SCons doesn't put that folder on the import path by itself.
sys.path.insert(0, Dir("#").abspath)
from booker_paths import find_extension_path

# TODO: Do not copy environment after godot-cpp/test is updated <https://github.com/godotengine/godot-cpp/blob/master/test/SConstruct>.
# The Godot version the extension is built for: godot-cpp requires one, and older Godot versions won't load the DLL.
# `scons api_version=...` overrides it.
env = SConscript("godot-cpp/SConstruct", exports={"api_version": "4.8"})

# Add source files.
env.Append(CPPPATH=["src/"])
sources = Glob("src/*.cpp")

# These run their inner loops thousands of times per board (the board graph generator, the 3D board's mesh builders, the
# fog of war, the game map's measuring) or every frame (the bounce light), so they're built optimized even in dev builds (which otherwise turn
# optimization off).
_fast_names = ["bg_board_graph_gen.cpp", "bg_battle_board_3d_builder.cpp", "bg_battle_board_3d_rocks.cpp", "bg_fog_of_war.cpp",
    "bg_bounce_light.cpp", "bg_game_map_measure.cpp"]
_fast_env = env.Clone()
_fast_env["CCFLAGS"] = [f for f in _fast_env["CCFLAGS"] if f not in ("/Od", "-O0", "-Og")]
_fast_env.Append(CCFLAGS=["/O2"] if _fast_env.get("is_msvc", False) else ["-O2"])
sources = [s for s in sources if s.name not in _fast_names]
for _fast_name in _fast_names:
    sources += _fast_env.SharedObject("src/" + _fast_name)

# Find the game's gdextension file in whichever sibling folder holds it (the game folder's name varies by machine).
extension_path = find_extension_path()

# Find the addon path (e.g. project/addons/example).
addon_path = Path(extension_path).parent

# Find the project name from the gdextension file (e.g. example).
project_name = Path(extension_path).stem

# TODO: Cache is disabled currently.
# scons_cache_path = os.environ.get("SCONS_CACHE")
# if scons_cache_path != None:
#     CacheDir(scons_cache_path)
#     print("Scons cache enabled... (path: '" + scons_cache_path + "')")

# Create the library target (e.g. libexample.linux.debug.x86_64.so).
debug_or_release = "release" if env["target"] == "template_release" else "debug"
if env["platform"] == "macos":
    library = env.SharedLibrary(
        "{0}/bin/lib{1}.{2}.{3}.framework/{1}.{2}.{3}".format(
            addon_path,
            project_name,
            env["platform"],
            debug_or_release,
        ),
        source=sources,
    )
else:
    library = env.SharedLibrary(
        "{}/bin/lib{}.{}.{}.{}{}".format(
            addon_path,
            project_name,
            env["platform"],
            debug_or_release,
            env["arch"],
            env["SHLIBSUFFIX"],
        ),
        source=sources,
    )

Default(library)
