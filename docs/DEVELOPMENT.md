# Development

## Build

Mathematical core (any C++20 toolchain):

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

Native plug-in: Windows x64, Visual Studio 2022 (v143), CMake 3.24+ and the Autodesk 3ds Max 2027 SDK.

```powershell
.\build-max2027.ps1 -MaxSdkRoot "C:\Program Files\Autodesk\3ds Max 2027 SDK\maxsdk"
```

Output: `build-max2027/Release/OverscanModifier.dlm`. Pass `-DOVERSCAN_MAX_YEAR=2025` or `2026` to CMake to build for another release with its SDK.

GitHub Actions builds the plug-in for 3ds Max 2025, 2026 and 2027 on every push to `build-max2027` using the official SDKs. A commit message containing `[publish-alpha]` publishes a pre-release with the `.dlm`.

## Math conventions

For original size `P`, expanded size `E` and actual render `R`, use uniform scale `s = R.width/E.width` (width mode, or `R.height/E.height` for height mode). Round the other dimension upward. Physical pixel aspect is separate from image aspect. Padding in plate pixels is `(R/s-E)/2`. The Nuke inverse uses scale `1/s`, x/y translation `-left-paddingX`, `-bottom-paddingY`; reformat to the plate with pbb and crop to `[-left,-bottom,plate.width+right,plate.height+top]`. This is an edge-coordinate convention; an integration test is required in Nuke for pixel-center/filter behavior and non-square PAR. Horizontal gate multiplier is `R.width/(s*P.width)`, then `fov'=2 atan(tan(fov/2)*multiplier)`. Lens shift/asymmetric projection is intentionally not baked by the initial Standard camera adapter.

References: [Max 2027 SDK requirements](https://help.autodesk.com/cloudhelp/2027/ENU/MAXDEV-Developer/files/about_the_3ds_max_sdk/sdk_requirements.html), [Modifier SDK](https://help.autodesk.com/cloudhelp/2027/ENU/MAXDEV-CPP-API-REF/class_modifier.html), [Nuke Reformat](https://learn.foundry.com/nuke/content/reference_guide/transform_nodes/reformat.html).
