# Build

Windows 10/11, x64. Toolset: MSVC v143 (VS2022). Language standard: C++20 / C11.

## Option A - Visual Studio

Open `DecryptEACPayload.sln`, select `Release | x64`, build. Output:

```
x64\Release\DecryptEACPayload.exe
```

From a Developer PowerShell with vcvars64 applied:

```
$vcvars  = 'C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat'
$msbuild = 'C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\amd64\MSBuild.exe'
cmd /c "`"$vcvars`" >nul 2>&1 && `"$msbuild`" DecryptEACPayload.sln /p:Configuration=Release /p:Platform=x64 /p:PlatformToolset=v143 /m"
```

Adjust the VS install path if yours differs.

## Option B - CMake

CMake 3.20+ shipped with VS2022:

```
$cmake = 'C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
& $cmake -S . -B build -A x64
& $cmake --build build --config Release
```

Output: `build\Release\DecryptEACPayload.exe`.

## Dependencies

No third-party libraries. System libs only: `psapi.lib`, `wininet.lib` (both via `#pragma comment(lib, ...)` in source and linked explicitly by CMake). Bundled sources: `miniz/` (zlib/zip), `Utils/kraken.cpp` (Kraken decompressor, GPLv3). The rest of the tree is MIT.

## Runtime layout

`games.json` must sit next to the executable. It carries the CDN base URL, default platform and the productId/deploymentId pairs. Extraction output goes to a timestamped folder under `C:\EAC_Dumps\<game>\`, containing the decrypted launcher DLL, kernel driver `.sys` and usermode DLL.

## CLI

```
DecryptEACPayload.exe --help
DecryptEACPayload.exe --list
DecryptEACPayload.exe --download
DecryptEACPayload.exe --extract <path-to-eac.bin>
```

With no arguments the interactive menu opens.

## Build fix applied

`Utils/kraken.cpp` defines `Kraken_Decompress`, called from `CryptoUtils.cpp`, but the upstream `.vcxproj` omitted it from `ClCompile`, so a clean build failed at link with LNK2001. It is now in the project file, the filters file, and `CMakeLists.txt`. Compiler warnings in `kraken.cpp` (int/size_t narrowing) are upstream and non-fatal.
