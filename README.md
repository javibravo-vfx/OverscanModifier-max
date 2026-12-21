<div align="center">
  <img src="assets/logo.png" width="96" alt="Overscan Modifier logo">
  <h1>Overscan Modifier</h1>
  <h3>Camera overscan for 3ds Max</h3>
  <p><strong>A native camera modifier that expands the render around your plate, keeps the lens matched and exports the setup to Nuke.</strong></p>
</div>

## Download

| Platform | Direct download |
| :--- | :--- |
| 3ds Max 2027 · Windows 64-bit | **[Download Overscan Modifier for Max 2027 — .dlm](https://github.com/javibravo-vfx/OverscanModifier-max/releases/latest/download/OverscanModifier-Max2027.dlm)** |
| 3ds Max 2026 · Windows 64-bit | **[Download Overscan Modifier for Max 2026 — .dlm](https://github.com/javibravo-vfx/OverscanModifier-max/releases/latest/download/OverscanModifier-Max2026.dlm)** |
| 3ds Max 2025 · Windows 64-bit | **[Download Overscan Modifier for Max 2025 — .dlm](https://github.com/javibravo-vfx/OverscanModifier-max/releases/latest/download/OverscanModifier-Max2025.dlm)** |

**Studio Installer:** install or update Overscan Modifier directly from the app catalogue (0.6.2 or later). Alternatively download the multi-version ZIP from the release and use Install from ZIP. Close Max first. If you previously installed a standalone `.dlm`, move that old copy out of the plugin search paths before restarting Max to avoid duplicate classes. Studio Installer manages its own copy in ApplicationPlugins.
 
For the standalone download, copy the `.dlm` for your 3ds Max version to its `plugins` folder and restart Max. Updates for standalone installations can be installed from the modifier's **About › Check for updates**; use Studio Installer for its managed copy.

## Watch the workflow

<p align="center">
  <a href="https://github.com/javibravo-vfx/OverscanModifier-max/raw/refs/heads/main/docs/overscan-demo.mp4"><img src="docs/screenshots/overscan-preview.gif" width="440" alt="Overscan Modifier in 3ds Max: render at half resolution with the plate framing preserved"></a>
</p>

[Watch or download the 41-second demo (MP4)](https://github.com/javibravo-vfx/OverscanModifier-max/raw/refs/heads/main/docs/overscan-demo.mp4) · Set overscan, scale the render and paste the three nodes into Nuke.

## Features

<img src="docs/screenshots/panel.png" align="right" width="230" alt="Overscan Modifier panel in 3ds Max">

- **Overscan by size, pixels or percent** — the camera lens is compensated so the plate stays exactly in place.
- **Render output** — set by width, height or scale; Render Setup follows automatically.
- **Standard, Physical, V-Ray and Corona cameras** — animated focal length supported; Corona is experimental.
- **Multiple cameras** — one plate for the whole scene, overscan per camera, **MAKE ACTIVE OUTPUT** to choose which camera drives Render Setup.
- **Safe restore** — turning the modifiers off returns Render Setup to the original resolution, in any order.
- **Viewport guides** — plate and overscan frames, resolution labels and a **NOT ACTIVE OUTPUT** warning.
- **Export to Nuke** — copy Transform, Reformat and Crop nodes, named after the camera.
- **Bake All** — bake camera keys and output so the scene works without the plug-in.

## Quick start

1. Select a camera and add **Overscan Modifier** from the Modifier List (or use **Utilities › Overscan Camera**).
2. Set the plate resolution, or pick a preset.
3. Choose the overscan and the render size.
4. Render, then paste the Nuke nodes into your comp to bring the render back to the plate.

Alpha software: test on a copy of your scene before production use.

<br clear="right">

---

[Changelog](CHANGELOG.md) · [Development](docs/DEVELOPMENT.md) · [Releases](https://github.com/javibravo-vfx/OverscanModifier-max/releases) · [MIT License](LICENSE)

Created by **Javi Bravo**. Free for personal and commercial use. 3ds Max is a trademark of Autodesk, Inc.

---

<p align="center">If this saved you time on a shot and you'd like to support the project, buy me a coffee! ☕</p>

<p align="center">
  <a href="https://ko-fi.com/R6R51FQ52H"><img src="assets/kofi-support.svg" width="212" alt="Support me on Ko-fi"></a>
</p>
