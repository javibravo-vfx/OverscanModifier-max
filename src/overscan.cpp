#include "overscan.hpp"
#include <cmath>
#include <cctype>
#include <stdexcept>
#include <sstream>
#include <iomanip>
#include <locale>
#include <numbers>
#include <algorithm>
namespace overscan {
namespace {
constexpr int limit=100000;
void size(Size s){ if(s.w<1||s.h<1||s.w>limit||s.h>limit) throw std::invalid_argument("Invalid image dimensions (1-100000)"); }
int roundSafe(double v){if(!std::isfinite(v)||v<0||v>limit) throw std::invalid_argument("Value out of range"); return static_cast<int>(std::lround(v));}
int ceilRatio(std::int64_t n,std::int64_t d){auto x=(n+d-1)/d; if(x<1||x>limit)throw std::invalid_argument("Render dimensions out of range"); return static_cast<int>(x);}
}
Margins fromSize(Size p,Size f){size(p);size(f);if(f.w<p.w||f.h<p.h)throw std::invalid_argument("Overscan cannot be smaller than plate");int x=f.w-p.w,y=f.h-p.h;return {x/2,x-x/2,y-y/2,y/2};}
Margins fromPercent(Size p,double v){size(p);if(!std::isfinite(v)||v<0)throw std::invalid_argument("Invalid overscan percentage");return fromSize(p,{roundSafe(p.w*(1+v/100)),roundSafe(p.h*(1+v/100))});}
Margins fromPercents(Size p,double w,double h){const auto a=fromPercent(p,w),b=fromPercent(p,h);const int x=(a.left+a.right+1)/2,y=(b.top+b.bottom+1)/2;return {x,x,y,y};}
bool isEvenPercent(Size p,Size f,double v){const auto m=fromPercents(p,v,v);return std::abs(p.w+m.left+m.right-f.w)<=2&&std::abs(p.h+m.top+m.bottom-f.h)<=2;}
Input fitRender(Input i){
 const double w=double(i.plate.w)+i.margin.left+i.margin.right,h=double(i.plate.h)+i.margin.top+i.margin.bottom;
 if(i.mode==RenderMode::Width)i.value=std::min(i.value,w);
 else if(i.mode==RenderMode::Height)i.value=std::min(i.value,h);
 else if(i.mode==RenderMode::Percent)i.value=std::min(i.value,100.0);
 else{i.value=std::min(i.value,w);i.exactHeight=int(std::min(double(i.exactHeight),h));}
 return i;
}
Size centeredFull(Size plate,Size wanted,Size previous){
 auto axis=[](int p,int want,int old){if(want<=p)return p;if((want-p)%2==0)return want;return want<old||want>=limit?want-1:want+1;};
 return {axis(plate.w,wanted.w,previous.w),axis(plate.h,wanted.h,previous.h)};
}
bool sameShape(Size a,Size b){return std::abs(double(a.w)*b.h-double(b.w)*a.h)<=std::max(a.w+a.h,b.w+b.h);}
Plan calculate(const Input& i){
 size(i.plate);const auto m=i.margin; for(int n:{m.left,m.right,m.top,m.bottom})if(n<0||n>limit)throw std::invalid_argument("Invalid overscan margin");
 if(!std::isfinite(i.pixelAspect)||i.pixelAspect<=0||i.pixelAspect>10)throw std::invalid_argument("Invalid pixel aspect");
 if(!std::isfinite(i.value)||i.value<=0)throw std::invalid_argument("Invalid render size");
 const Size f{i.plate.w+m.left+m.right,i.plate.h+m.top+m.bottom};size(f);
 Size r; double s;
 if(i.mode==RenderMode::Exact){r={roundSafe(i.value),i.exactHeight};size(r);s=std::min(double(r.w)/f.w,double(r.h)/f.h);}
 else if(i.mode==RenderMode::Height){r.h=roundSafe(i.value); if(!r.h)throw std::invalid_argument("Invalid height");r.w=ceilRatio(std::int64_t(f.w)*r.h,f.h);s=double(r.h)/f.h;}
 else {r.w=roundSafe(i.mode==RenderMode::Percent?f.w*i.value/100:i.value);if(!r.w)throw std::invalid_argument("Invalid width");r.h=ceilRatio(std::int64_t(f.h)*r.w,f.w);s=double(r.w)/f.w;}
 size(r);if(r.w>f.w||r.h>f.h)throw std::invalid_argument("Render cannot exceed overscan size");const double inv=1/s; const double px=(r.w*inv-f.w)/2,py=(r.h*inv-f.h)/2;
 return {i.plate,f,r,m,s,i.pixelAspect,inv,px,py,-m.left-px,-m.bottom-py,{-double(m.left),-double(m.bottom),double(i.plate.w+m.right),double(i.plate.h+m.top)},{(m.left+px)*s,(m.bottom+py)*s,(m.left+px+i.plate.w)*s,(m.bottom+py+i.plate.h)*s}};
}
double focalFromFov(double filmWidth,double radians){if(!std::isfinite(filmWidth)||filmWidth<=0||!std::isfinite(radians)||radians<=0||radians>=std::numbers::pi)throw std::invalid_argument("Invalid camera optics");return filmWidth/(2*std::tan(radians/2));}
double fovFromFocal(double filmWidth,double focal){if(!std::isfinite(filmWidth)||filmWidth<=0||!std::isfinite(focal)||focal<=0)throw std::invalid_argument("Invalid camera optics");return 2*std::atan(filmWidth/(2*focal));}
double expandedFocal(double cropFocal,const Plan& p){if(!std::isfinite(cropFocal)||cropFocal<=0)throw std::invalid_argument("Invalid focal length");return cropFocal/p.horizontalGateMultiplier();}
double expandHorizontalFov(double radians,const Plan& p){if(!std::isfinite(radians)||radians<=0||radians>=std::numbers::pi)throw std::invalid_argument("Invalid perspective FOV");return 2*std::atan(std::tan(radians/2)*p.horizontalGateMultiplier());}
double projectionZoomMultiplier(double originalFilm,double targetFilm,double gate){if(!std::isfinite(originalFilm)||!std::isfinite(targetFilm)||!std::isfinite(gate)||originalFilm<=0||targetFilm<=0||gate<=0)throw std::invalid_argument("Invalid physical camera projection");return targetFilm/(originalFilm*gate);}
double shiftMultiplier(double gate){if(!std::isfinite(gate)||gate<=0)throw std::invalid_argument("Invalid physical camera projection");return 1/gate;}
// Crop black outside adds a one-pixel black border in Nuke. Disable it to
// keep the precise half-open overscan data window, with the plate as format.
// Nuke node names: letters, digits and underscores, never starting with a digit.
std::string nukePrefix(const std::string& name){std::string out;for(unsigned char c:name)out+=std::isalnum(c)?char(c):'_';
 while(out.find("__")!=std::string::npos)out.replace(out.find("__"),2,"_");
 while(!out.empty()&&out.front()=='_')out.erase(0,1);
 while(!out.empty()&&out.back()=='_')out.pop_back();
 if(out.empty())return {};
 if(std::isdigit(static_cast<unsigned char>(out.front())))out="Cam_"+out;
 return out+"_";
}
std::string nukeNodes(const Plan& p,const std::string& cameraName){const std::string n=nukePrefix(cameraName);std::ostringstream o;o.imbue(std::locale::classic());o<<std::setprecision(15);
 o<<"Transform {\n center {0 0}\n scale "<<p.inverse<<"\n translate {"<<p.shiftX<<' '<<p.shiftY<<"}\n name "<<n<<"CG_To_Plate\n xpos 0\n ypos 0\n}\nReformat {\n type \"to box\"\n box_width "<<p.plate.w<<"\n box_height "<<p.plate.h<<"\n box_pixel_aspect "<<p.pixelAspect<<"\n box_fixed true\n resize none\n center false\n pbb true\n name "<<n<<"Plate_Format\n xpos 0\n ypos 90\n}\nCrop {\n box {"<<p.bbox.x0<<' '<<p.bbox.y0<<' '<<p.bbox.x1<<' '<<p.bbox.y1<<"}\n reformat false\n intersect false\n crop false\n softness 0\n name "<<n<<"Overscan_BBox\n xpos 0\n ypos 180\n}\n";return o.str();}
}
