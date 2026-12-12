setlocal
cd /d %~dp0
REM del ..\Booker\addons\BookerGodotCpp\bin\~libbooker_godot_cpp.windows.debug.x86_64.dll
REM scons dev_build=yes
REM godot-cpp's generator needs Python 3.9 or newer, so the installed scons package runs on a newer Python that uv finds.
REM (Plain `scons` runs on the Python it was installed with.) Options given to this file are passed on to scons.
for /f "delims=" %%i in ('python -c "import os, SCons; print(os.path.dirname(os.path.dirname(SCons.__file__)))"') do set "PYTHONPATH=%%i"
set PYTHONDONTWRITEBYTECODE=1
uv run --no-project --python 3.12 python -m SCons target=template_debug dev_build=yes debug_symbols=yes %*
REM scons platform=windows target=editor dev_build=yes debug_symbols=yes
REM pause