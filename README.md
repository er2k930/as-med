## Environment Setup

Set `QT_DIR` and `MINGW_DIR` (adjust paths to match your local installation)

**PowerShell:**
```powershell
[Environment]::SetEnvironmentVariable("QT_DIR", "C:/Qt/6.12.1/mingw_64", "User")
[Environment]::SetEnvironmentVariable("MINGW_DIR", "C:/Qt/Tools/mingw1510_64", "User")
```

**cmd:**
```bat
setx QT_DIR "C:/Qt/6.12.1/mingw_64"
setx MINGW_DIR "C:/Qt/Tools/mingw1510_64"
```

### VS Code

* Preset: Status Bar -> `[MinGW Debug]` / `[MinGW Release]`
* Build: `F7` (or Status Bar -> Build)
* Test: Status Bar -> Run CTest
* Run / Debug: `F5` (Debug) / `Ctrl+F5` (Run)

### CLI Build & Deploy

```bat
cmake --preset mingw-release
cmake --build --preset mingw-release --parallel
ctest --preset mingw-release
```

**Package standalone release (`dist/AS_MED`):**
```bat
scripts\build_mingw.bat
```
```powershell
.\scripts\build_mingw.ps1
```