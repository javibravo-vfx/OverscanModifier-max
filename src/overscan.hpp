#pragma once
#include <cstdint>
#include <string>
namespace overscan {
struct Size { int w=3840,h=2160; bool operator==(const Size&) const = default; };
struct Margins { int left=70,right=70,top=50,bottom=50; bool operator==(const Margins&) const = default; };
struct Box { double x0,y0,x1,y1; };
enum class RenderMode { Width, Height, Percent, Exact };
struct Input { Size plate; Margins margin; RenderMode mode=RenderMode::Width; double value=1990; double pixelAspect=1; int exactHeight=0; };
struct Plan {
 Size plate, expanded, render; Margins margin;
 double scale, pixelAspect, inverse, paddedX, paddedY, shiftX, shiftY;
 // Nuke lower-left, edge coordinates. Both boxes are half-open.
 Box bbox, plateInRender;
 double horizontalGateMultiplier() const { return render.w / (scale * plate.w); }
 double verticalGateMultiplier() const { return render.h / (scale * plate.h); }
 bool centered() const { return margin.left==margin.right && margin.top==margin.bottom; }
};
Margins fromSize(Size plate, Size full);
Margins fromPercent(Size plate, double percent);
// One percentage per axis, with equal margins on opposite edges.
Margins fromPercents(Size plate,double width,double height);
// The full image is what a single percentage gives on both axes (within the rounding to equal margins).
bool isEvenPercent(Size plate,Size full,double percent);
Plan calculate(const Input& input);
// The same input with the render never larger than the full image. The wanted size itself is not touched,
// so lowering the overscan and raising it again gives the render back.
Input fitRender(Input input);
// Full image typed in Size mode: never smaller than the plate and with equal margins on opposite edges.
// An odd difference moves on in the direction of the edit, so a one-pixel spinner step never gets stuck.
Size centeredFull(Size plate,Size wanted,Size previous);
// Same proportions, within the pixel of rounding.
bool sameShape(Size a,Size b);
double focalFromFov(double filmWidth,double radians);
double fovFromFocal(double filmWidth,double focal);
double expandedFocal(double cropFocal,const Plan& p);
double expandHorizontalFov(double radians, const Plan& p);
// A physical camera zoom scales the intrinsic focal length, not the physical lens.
double projectionZoomMultiplier(double originalFilm,double targetFilm,double gate);
// Lens shift (a fraction of the frame) that keeps the plate in place inside the expanded frame.
double shiftMultiplier(double gate);
std::string nukePrefix(const std::string& cameraName);
// cameraName (optional) prefixes the node names, e.g. CAM_A_CG_To_Plate.
std::string nukeNodes(const Plan& p,const std::string& cameraName={});
}
