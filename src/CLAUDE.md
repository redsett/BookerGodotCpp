# Booker C++ (GDExtension)

Data parsing: `C:\Godot\Booker\BookerGodot\Docs\Systems\data-pipeline.md`.

- Build the GDExtension yourself after changing C++: `scons target=template_debug dev_build=yes debug_symbols=yes` in
  `BookerGodotCpp` (what `compile.bat` runs; minutes, so run it in the background). The editor loads the new DLL after a
  restart. Files with heavy loops are built optimized even in dev builds (`_fast_names` in `SConstruct`).
- `Booker_DB` parses `booker_dber_data.json`. Read fields with `dber_get(row, "column")` (reports a missing column)
  or `dber_find` (optional); the names must match DBer's columns. Files (read only the one you need):
  - `bg_booker_data_base.hpp`: `BG_Booker_Globals` and `Booker_DB`; include it for any data class. It pulls in
    `bg_booker_types_fwd.hpp` (forward declarations) and the area headers `bg_booker_types_{content,world,units}.hpp`,
    which may only use other areas' classes by pointer, `Ref<>` or `TypedArray<>`. A new class needs a forward
    declaration in `_fwd.hpp`.
  - `bg_booker_data_base.cpp`: `Booker_DB` bindings, getters, refresh, localization lookups.
  - `bg_booker_db_parse.cpp`: `try_parse_bder_data` (calls a `parse_<sheet>` per sheet, in order) and the world
    sheets; `_parse_content.cpp`: stats, items, monsters, effects, rarities; `_parse_units.cpp`: bands, castes, skills.
  - `bg_booker_db_presets.cpp`: preset items, bands, monster groups, drop rewards.
  - `bg_booker_types_{world,content,units}.cpp`: data class methods and bindings.
  - `bg_dber_read.hpp`: shared helpers (`dber_get`, `get_sheet_by_name`, `ensure_clean_path`, colors).
  - A new sheet parser: add a `parse_<sheet>` member (declare it in the header) and call it from `try_parse_bder_data`.
- `bg_tunables.*`: the `Tunables` singleton, which reads the game's `Tunables/*.ini` (the game's `tunables.md`).
  `BG_Booker_Globals`' getters for those values read it.
- `bg_attributes_logic.*`: talent tree conditions and states. `bg_hex_grid.cpp`: hex pathfinding.
  `bg_focus_layers.cpp`: gamepad focus (the game's `BG_FocusLayers.gd` mirrors it; change both).
  `bg_skeleton_retarget.cpp`: poses one skeleton from another rig (the game's `skill-presentations.md`).
  `bg_merge_skinned_meshes.cpp`: editor import option that merges a model's skinned mesh parts (same doc).
  `bg_mesh_lods.cpp`: hand-made LOD levels as Godot mesh LODs: an editor import option and `BG_MeshLods.add_levels` for
  meshes made in code (the game's `mesh-lods.md`).
  `bg_skinned_bounds.cpp`: exact bounds of a skinned model in its current pose (the game's `unit-model-3d.md`).
  `bg_battle_board_3d_builder.cpp`: native scatter pool/instance and rim/cliff skirt mesh builders for the 3D battle board,
  the split of its board-wide meshes into chunks, and the cells its ground shader's search may use.
  `bg_battle_board_3d_rocks.cpp`: the builder's rock massifs (`build_rock_mesh`; the game's `battle-board-3d-ground.md`).
  `bg_fog_of_war.cpp`: fog of war cell states (sight lines, explored cells) and the fog map the 3D board's shader reads
  (the game's `battle-board.md`).
  `bg_bounce_light.cpp`: the lighting presets' bounce light, a compositor effect that runs the lighting addon's compute
  shaders (the game's `lighting-bounce.md`).
  `bg_board_graph_gen.cpp`: the board graph generator (the game's `board-generator-graph.md`); it must keep making the
  same boards as the GDScript version (the game's `test_board_gen.gd` checks).
  `register_types.cpp`: class registration (editor-only classes and plugins at the editor level).
