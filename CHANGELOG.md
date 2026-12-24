# Changelog

Overscan Modifier for 3ds Max 2027. Alpha builds are published as GitHub releases.

## Alpha 0.1.20
- **Percent has a width and a height value, with a padlock.** Closed (default), the height follows the width. Editing the height or clicking the padlock opens it; clicking it again gives the height the width's value. Coming from Size or Pixels with an uneven overscan, both values are kept and the padlock opens.
- Clicking a Render output field and leaving it without changing the value no longer fixes the output size: at 100% it keeps following the overscan.
- Lowering the overscan (or the plate) and raising it again gives the render size back. Before, it stayed at the smallest size reached.
- Size mode: odd differences with the plate are rounded to equal margins and a size below the plate stops at the plate. Before, every other spinner step was refused and the camera stayed behind.
- When the output size comes from Render Setup and the plate or the overscan change their proportions, the output follows them instead of keeping the old ones with padding.
- Specify FOV can be switched on or off with the overscan on. Before, the overscan was lost until the modifier was turned off and on; it is now put right when the modifier's panel is opened.
- Physical camera: vertical lens shift with an overscan that is not even (Size or Pixels) is compensated by the frame width.

## Alpha 0.1.19
- V-Ray Physical Camera: lens shift is now really compensated (0.1.18 looked for the wrong parameter and did nothing). The vertical shift is measured in frame widths, as the viewport shows it.
- The panel says so when a camera's lens shift could not be compensated.

## Alpha 0.1.18
- V-Ray Physical Camera: lens shift (Tilt & Shift › Shift, horizontal and vertical) is now compensated like the Physical camera's. Corona's shift is not compensated yet.

## Alpha 0.1.17
- Physical camera: lens shift is now compensated, so the plate stays in place when the overscan is on. Before, the picture moved by the shift multiplied by the added overscan (25% shift with 50% overscan: 240 px on a 1920 plate). Animated shift included; turning the modifier off restores the original values and Bake All bakes them. Scenes saved with an older version are updated when the modifier's panel is opened. V-Ray lens shift is not compensated yet.

## Alpha 0.1.16
- Native builds for **3ds Max 2025, 2026 and 2027** in every release (`OverscanModifier-Max2025.dlm`, `-Max2026.dlm`, `-Max2027.dlm`). Check for updates downloads the build for the running Max version. Max 2025/2026 builds compile against their official SDKs. Max 2025: tested in 3ds Max and working. Max 2026: runtime validation pending.

## Alpha 0.1.15
- Viewport warning **LENS BREATHING ON** (bold orange, bottom center) when a Physical or V-Ray camera's lens breathing changes the framing compared to a pinhole camera with the same lens and film. Physical: Lens Breathing amount is not 0 and Specify FOV is off. V-Ray: the camera FOV differs from the pinhole FOV of its focal length, film and zoom (needs validation: depends on V-Ray reporting the breathing FOV). Controlled by the Warning checkbox.
- Render label shows the render scale in parentheses, e.g. `1536 x 864 (50%)`, when it is not 100%. New **Scale %** checkbox in Viewport Labels, on by default.

## Alpha 0.1.14
- Releases are now published as the latest release, so the README has a direct download link. No plug-in changes from 0.1.13.

## Alpha 0.1.13
- **Warning** checkbox in Viewport Labels (on by default) controls the NOT ACTIVE OUTPUT label and the pre-render warning. Not recommended to turn off.
- **Pre-render warning:** if the camera in the active viewport has overscan applied but Render Setup holds another camera's output, Max logs a warning (Max log) and shows it in the prompt line for 15 s. The render is not stopped. Uses the active viewport camera; a render with a locked view/other camera is not checked yet.
- **Nuke export:** node names are prefixed with the camera name (`CAM_A_CG_To_Plate`, `CAM_A_Plate_Format`, `CAM_A_Overscan_BBox`), so several cameras can be pasted in one script.
- **Corona Camera (experimental):** CoronaCam is recognised. Its FOV track is compensated when it is an angle parameter; otherwise the focal length is scaled by 1/gate (exact for the pinhole projection). The resulting camera FOV is verified after every change and the camera is reverted on mismatch. Parameter names are discovered at runtime and need validation in an installed Corona session. A Corona Camera Modifier with FOV override is not detected yet and may override the result. If the Modifier List hides CoronaCam, use Utilities > Overscan Camera.

## Alpha 0.1.12
- **MAKE ACTIVE OUTPUT** button in Render output: makes this camera drive Render Setup. Disabled when Render Setup already matches this camera's render (it is active, or another camera uses identical values). Turning modifiers on/off still hands the output over as in 0.1.11.
- Viewport: a camera whose lens is compensated but whose render does not match Render Setup shows a centered **NOT ACTIVE OUTPUT** label (double size, safe-frame yellow).
- The Plate group reads **Plate (all cameras)** when more than one camera has an Overscan modifier.

## Alpha 0.1.11
- **Scene plate:** the plate (resolution + pixel aspect) is shared by every Overscan modifier in the scene. Editing it or choosing a preset on one camera updates the others; overscan and render output remain per camera. A newly added modifier inherits the scene plate instead of reading another camera's expanded Render Setup output.
- **Scene base output:** one base for the whole scene, captured from Render Setup when the first camera's overscan turns on. Turning modifiers on/off in any order returns Render Setup to that base when the last one turns off. Set in Render Setup updates the base for all cameras; a manual Render Setup edit while every modifier is off becomes the new base.
- **Render Setup driver:** the camera turned on or edited last drives Render Setup. Turning it off hands the output to another camera whose overscan is still on. Opening a camera's panel no longer takes Render Setup from another camera; other cameras keep updating only their lens compensation.
- **Incoming sync:** only the camera driving Render Setup listens to it, and values written by the plugin itself are never adopted as manual edits. Fixes another camera's render Scale % changing when modifiers are toggled.

## Alpha 0.1.10
- Nuke clipboard nodes now include explicit vertically staggered positions (90 graph units apart).
- The final Crop explicitly disables black outside (`crop false`) and softness, preventing the one-pixel black border on each edge from inflating the bounding box. Plate format remains unchanged, with preserve bounding box enabled in Reformat.
- Regression: UHD 3840×2160, 20% overscan, render 2304×1296 at 50%; expected inverse scale 2, translation (-384,-216), display format 3840×2160, bbox (-384,-216,4224,2376), size 4608×2592. Use Viewer > Show Overscan to see pixels outside the plate. Actual Nuke evaluation should be verified in an installed Nuke session.

## Alpha 0.1.9
- The V-Ray-compatible modifier descriptor (confirmed visible on V-Ray and Standard cameras) is now the sole public **Overscan Modifier** entry. The previous generic descriptor remains registered as a hidden legacy class so earlier scenes can load; both class IDs, storage format and controller ID are unchanged.
- Physical and V-Ray cameras show the nominal focal length directly from the native focal-length parameter instead of reconstructing it from the FOV. Original zoom is read from the unmodified source controller; Overscan zoom shows the actual compensated camera zoom. Overscan lens remains a projection-equivalent focal length, not a write to the native lens. If a nominal parameter is unavailable, the original value is explicitly labelled as equivalent. Standard cameras retain the compact original optics panel.
- No changes to the working overscan projection compensation; the added read-only labels refresh with camera animation and optics edits.

## Alpha 0.1.8
- **Sync from Render Setup** controls only the incoming render dimensions and pixel aspect. Changing Plate, Overscan, Render Output or Camera Optics in the active modifier always applies immediately, even if incoming sync is off. Re-enabling sync observes current committed Max settings instead of overwriting them. Incoming sync runs while the modifier rollout is open; the original animation controller remains live independently of the checkbox.
- The V-Ray compatibility descriptor now uses the stable SDK deformable-object input type (the SimpleMod route) instead of a selection-dependent exact class ID. Both existing modifier IDs are preserved. This compatibility entry may also appear on other deformable objects; unsupported camera types are rejected before parameter changes. V-Ray visibility and optical behavior require testing in an installed Max/V-Ray session.
- Native fallback: select a supported camera, open Utilities > More > Overscan Camera, then Add Overscan Modifier. This uses the Max SDK stack API to add the same native modifier, only if Max accepts its input type; no MAXScript dependency or unsafe stack insertion. If Max rejects it, no stack is changed.

## Alpha 0.1.7
- Added standard plate presets: HD 720, DCI 2K, 2K Scope 2.39, Square 1:1, Vertical 9:16 and Social 4:5. Existing HD, UHD, DCI 4K and camera presets remain.
- Renamed the Plate button to **Set in Render Setup**; while overscan is applied it saves the base format for restoration, rather than replacing the active expanded render.
- Compact native numeric edits and aligned spinners; Percent button adapts to narrow panels.
- Overscan viewport label uses the same 6-pixel inset from the right and bottom frame edges.
- Live Sync still applies edits and accepts changes from Max. The idle timer reads committed settings without forcing Render Setup commits, defers while the UI is being interacted with, accepts stable external resolutions only, and refreshes optics only when values change. Explicit modifier edits still sync immediately. When Live Sync is off, the last applied projection remains active (including original animation); new edits are not automatically applied.

## Alpha 0.1.6
- New modifiers start at 100% render scale: overscan expands the actual render automatically. Existing saved settings remain unchanged.
- Native Max CustEdit and SpinnerControl fields; Enter commits and selects the value for replacement. Spinners on all numeric fields.
- Plate → Set as base output records the Plate resolution and pixel aspect for restoration when disabling the modifier. If the modifier is off, it writes the base directly to Render Setup. The active overscan render stays expanded.
- Separate Bake All section: camera animation tracks, output resolution/pixel aspect and active film-width override remain baked; remove the disabled modifier to share.
- Added a second native modifier descriptor, **Overscan Modifier (V-Ray)**, with exact input class discovery from the installed V-Ray camera instead of the generic input filter. The original class ID remains compatible with existing scenes. V-Ray modifier-list visibility and renderer projection still need runtime verification.

## Alpha 0.1.5
- Film width inherits from the correct source by default. Standard uses the global Render Setup aperture; native Physical and V-Ray Physical use the camera's own sensor. Camera presets only suggest film width; an explicit override is required to apply it. Existing scenes with an active 0.1.4 film override retain that override on migration.
- Native Physical and V-Ray adapter (experimental): discover documented parameter tracks by non-localized names and known camera types; use the FOV controller in explicit FOV mode, or the zoom controller in focal-length mode. Crop zoom compensation preserves the original physical lens/DOF parameters; the displayed lens is the equivalent projection lens. Native source curves remain referenced and restored when disabling the modifier. Physical aperture uses the SDK system-unit conversion. Unsupported or incompatible parameter layouts fail closed rather than modifying global aperture. Animated Specify FOV switches and animated sensor overrides are not supported; inherited animated sensor is allowed. Camera-specific lens shift/distortion, focus breathing, Alembic camera export, and renderer-specific behavior require native runtime validation.
- Camera Optics now has aligned film and lens values, read-only camera type/source, independent Override, compact 16px mode icons with labels, and a separate About rollout collapsed by default (Javi Bravo, version, GitHub, updater). Viewport labels and Nuke export remain separate.
- Bake converts wrapped native projection tracks to native sampled animation tracks; after baking, remove the modifier to share the scene. The baked modifier cannot be accidentally re-enabled.
- Validation: the Windows SDK build and mathematical tests are not a 3ds Max runtime test. Test on a copy of the tracked camera, compare the plate frame, verify both FOV modes, override on/off, global aperture unchanged for local-sensor cameras, and export/re-import Alembic before production use. Corona cameras are not yet supported by the optical adapter.

## Alpha 0.1.4
- Standard perspective Free/Target camera: a native FOV controller retains the original track and evaluates `2*atan(tan(originalFOV/2)*gate)` at requested time, including subframes. The stack's master enable/disable switches the compensation and restores the prior output/aperture when they still match the modifier's settings. Original transform and FOV keys are not intentionally rewritten, except migration of legacy static Apply scenes. Removing an active modifier restores its source controller.
- Bake samples the expanded FOV at every frame of the current animation range into a native default float controller, or sets a single static value. Confirm the operation and remove the now-disabled modifier before sending a scene to a machine without the plugin. Subframe interpolation after Bake is approximate; use the live controller for exact subframe projection.
- Render dimensions are bounded by the overscan dimensions. Pixel mode is symmetric per edge (left/right and top/bottom); exact odd/asymmetric sizes are not supported for the Standard camera lens adapter.
- Compact group boxes inspired by native Max camera parameters, dedicated viewport-label and Nuke-export sections, plate label on by default for new modifiers. Render label is centered along the top, overscan at bottom right, plate inside the cyan frame. Existing saved label choices remain intact.
- Alpha: build and core tests do not constitute a native camera/renderer run. Verify on a duplicate scene first. Physical, V-Ray and Corona camera adapters as well as multi-camera global output arbitration are not yet validated.

## Alpha 0.1.3
- Native 108-DLU command-panel width, section dividers and three overscan mode icons.
- Plate presets use active image dimensions and film width for specific acquisition modes. HD/UHD/DCI generic presets keep current film width. Verify the actual show plate and crop against camera metadata.
- Explicit editable crop focal length and film width; extended focal length is calculated as crop focal divided by the horizontal gate multiplier, then applied to the Standard camera and read back.
- Live sync (300 ms) commits/refreshes Render Setup and follows external size and pixel-aspect edits. Exact external resolution is preserved via centered padding rather than stretching the plate.
- Output sync works independently of camera lens adapter; unsupported lenses report a warning. Standard camera aperture is a global Render Setup setting.
- Sources: ARRI ALEXA Mini, ALEXA 35 and Mini LF official technical data; Sony VENICE official technical data; RED V-RAPTOR 8K VV technical specifications.
- Separate viewport label toggles: render resolution centered and larger, overscan at lower right, plate resolution off by default. The Guides checkbox controls all frame overlays.

## Alpha 0.1.2
- Plugin updates button: finds versioned Max 2027 release assets on GitHub.
- Downloads only after user confirmation; validates the release SHA-256 checksum.
- Waits for Max to close before atomically replacing the installed DLM, keeping one .bak backup. Windows may prompt for elevation for Program Files.
- This is separate from the Auto update checkbox for camera/render parameters.

## Alpha 0.1.1
- Initial plate/output uses current Render Setup, with zero overscan.
- Auto update (on by default) applies valid edits after a short typing pause or when leaving a field. Turn it off for preview/manual Apply.
- Compact, horizontally adaptive rollup; inactive overscan inputs hidden.
- Camera viewport displays original plate (cyan), expanded render boundary (yellow), and three planned resolutions. Preview is labeled when not applied; enable Safe Frames for exact composition.
- Standard camera film width (Render Setup aperture) and lens in mm; original lens shown after application.
- Restore returns native settings and disables auto update. Camera and renderer limits from 0.1.0 still apply.

## 0.1.0
- Initial native modifier source preview and portable core tests.
