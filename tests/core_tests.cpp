#include "overscan.hpp"
#include <cmath>
#include <iostream>
#include <random>
#include <stdexcept>
using namespace overscan;
void check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
void near(double a,double b){check(std::abs(a-b)<1e-8,"numeric mismatch");}
int main(){Input i;auto p=calculate(i);check(p.render==Size{1990,1130},"half render");near(p.shiftX,-70);near(p.shiftY,-50);near(p.inverse,2);check(nukeNodes(p).find("box {-70 -50 3910 2210}")!=std::string::npos,"Nuke bbox");i.value=1600;p=calculate(i);check(p.render==Size{1600,909},"rounded render");near(p.shiftY,-50.56875);i.margin={3,17,11,1};p=calculate(i);check(!p.centered(),"asymmetric");check(fromSize({1920,1080},{1923,1085})==Margins{1,2,3,2},"odd margins");check(fromPercent({1920,1080},10)==Margins{96,96,54,54},"percentage");
 i={{3840,2160},{192,192,108,108},RenderMode::Width,2112,1};p=calculate(i);
 near(expandedFocal(40,p),40.0/1.1);near(projectionZoomMultiplier(36,36,1.1),1/1.1);near(projectionZoomMultiplier(36,27,1.1),27.0/(36*1.1));near(focalFromFov(36,fovFromFocal(36,40)),40);
 near(fovFromFocal(36,expandedFocal(40,p)),expandHorizontalFov(fovFromFocal(36,40),p));
 i.mode=RenderMode::Percent;i.value=100;p=calculate(i);check(p.render==Size{4224,2376},"100% includes full overscan");
 i.value=50;p=calculate(i);check(p.render==Size{2112,1188},"50% compensates expanded output");
 // Regression: UHD, 20% total overscan, 50% render (reported Nuke screenshot).
 i={{3840,2160},fromPercent({3840,2160},20),RenderMode::Percent,50,1};p=calculate(i);
 check(p.expanded==Size{4608,2592}&&p.render==Size{2304,1296},"UHD overscan example");
 near(p.inverse,2);near(p.shiftX,-384);near(p.shiftY,-216);
 near(p.bbox.x0,-384);near(p.bbox.y0,-216);near(p.bbox.x1,4224);near(p.bbox.y1,2376);
 near(p.bbox.x1-p.bbox.x0,4608);near(p.bbox.y1-p.bbox.y0,2592);
 check(nukePrefix("CAM A-01")=="CAM_A_01_","nuke prefix");check(nukePrefix("01 shot")=="Cam_01_shot_","nuke digit prefix");check(nukePrefix("")=="","nuke empty prefix");
 check(nukeNodes(p,"CAM_A").find("name CAM_A_CG_To_Plate")!=std::string::npos,"nuke camera names");
 const auto nk=nukeNodes(p);
 check(nk.find("scale 2\n translate {-384 -216}")!=std::string::npos,"Nuke inverse transform");
 check(nk.find("box_width 3840\n box_height 2160")!=std::string::npos,"Nuke plate format");
 check(nk.find("resize none\n center false\n pbb true")!=std::string::npos,"Preserve overscan pixels");
 check(nk.find("box {-384 -216 4224 2376}\n reformat false\n intersect false\n crop false\n softness 0")!=std::string::npos,"Exact Nuke bbox without black border");
 check(nk.find("name CG_To_Plate\n xpos 0\n ypos 0")!=std::string::npos&&nk.find("name Plate_Format\n xpos 0\n ypos 90")!=std::string::npos&&nk.find("name Overscan_BBox\n xpos 0\n ypos 180")!=std::string::npos,"Separated Nuke node positions");
 i.mode=RenderMode::Exact;i.value=2000;i.exactHeight=1300;p=calculate(i);check(p.render==Size{2000,1300},"exact external size");near(p.plateInRender.x0*p.inverse+p.shiftX,0);near(p.plateInRender.y0*p.inverse+p.shiftY,0);
 // Lens shift: a point keeps its plate position. 25% shift, 50% overscan (reported viewport screenshot).
 i={{1920,1080},fromPercent({1920,1080},50),RenderMode::Percent,100,1};p=calculate(i);
 {const double g=p.horizontalGateMultiplier(),shift=.25,ndc=.5; // ndc: position across the frame without shift, -1..1
  auto platePx=[&](double s){return (p.render.w*(.5+ndc/g/2+s))*p.inverse+p.shiftX;};
  near(platePx(shift*shiftMultiplier(g)),1920*(.5+ndc/2+shift));near(platePx(shift)-platePx(shift*shiftMultiplier(g)),240);}
 // Vertical shift in frame widths, overscan with another aspect: the same pixels from the plate.
 i={{1920,1080},{240,240,240,240},RenderMode::Percent,100,1};p=calculate(i);
 {const double g=p.horizontalGateMultiplier(),v=p.verticalGateMultiplier(),shift=.1,ndc=.3;
  near((p.render.h*(.5+ndc/v/2)+p.render.w*shift*shiftMultiplier(g))*p.inverse+p.shiftY,1080*(.5+ndc/2)+1920*shift);}
 // Percent with one value per axis.
 {const Size q{1920,1080};check(fromPercents(q,50,50)==Margins{480,480,270,270},"percents: even");check(fromPercents(q,50,0)==Margins{480,480,0,0},"percents: width only");
  check(isEvenPercent(q,{2880,1620},50)&&isEvenPercent(q,{2112,1188},10)&&!isEvenPercent(q,{2400,1560},25),"percents: padlock");
  const double hp=100.0*(1560.0/1080-1);check(fromPercents(q,25,hp)==Margins{240,240,240,240},"percents: pixels round trip");
  for(int w=100;w<5000;w+=37)for(int m=0;m<300;m+=7){const Size z{w,w*9/16+1};const Margins e{m,m,m,m};check(fromPercents(z,100.0*(double(z.w+2*m)/z.w-1),100.0*(double(z.h+2*m)/z.h-1))==e,"percents: any size round trip");}}
 // The wanted render size survives a smaller overscan.
 {Input r{{1920,1080},fromPercent({1920,1080},50),RenderMode::Width,2880,1};check(calculate(fitRender(r)).render==Size{2880,1620},"fit: full");
  r.margin=fromPercent(r.plate,10);check(calculate(fitRender(r)).render==Size{2112,1188},"fit: smaller overscan");check(r.value==2880,"fit: wanted size kept");
  r.mode=RenderMode::Exact;r.exactHeight=1620;check(calculate(fitRender(r)).render==Size{2112,1188},"fit: exact");
  r.mode=RenderMode::Height;r.value=1620;check(calculate(fitRender(r)).render==Size{2112,1188},"fit: height");
  r.mode=RenderMode::Percent;r.value=100;check(calculate(fitRender(r)).render==Size{2112,1188},"fit: percent");}
 // Size mode: equal margins, both spinner directions move, never below the plate.
 {const Size q{1920,1080};check(centeredFull(q,{2881,1620},{2880,1620})==Size{2882,1620},"size: up");check(centeredFull(q,{2879,1620},{2880,1620})==Size{2878,1620},"size: down");
  check(centeredFull(q,{1921,1079},{1922,1080})==Size{1920,1080},"size: plate is the minimum");check(centeredFull(q,{2880,1620},{1920,1080})==Size{2880,1620},"size: even kept");}
 check(sameShape({2880,1620},{2112,1188})&&sameShape({2880,1620},{2208,1242})&&!sameShape({2880,1620},{2400,1560})&&!sameShape({2880,1620},{2880,1080}),"same shape");
 std::mt19937 gen(2027);for(int n=0;n<10000;n++){i.plate={int(gen()%4000+100),int(gen()%3000+100)};i.margin={int(gen()%150),int(gen()%150),int(gen()%150),int(gen()%150)};i.mode=n%3==0?RenderMode::Exact:n%3==1?RenderMode::Width:RenderMode::Height;i.value=1+gen()%(i.mode==RenderMode::Height?i.plate.h:i.plate.w);i.exactHeight=1+gen()%i.plate.h;p=calculate(i);auto b=p.plateInRender;near(b.x0*p.inverse+p.shiftX,0);near(b.y0*p.inverse+p.shiftY,0);near(b.x1*p.inverse+p.shiftX,i.plate.w);near(b.y1*p.inverse+p.shiftY,i.plate.h);check(p.shiftX<=p.bbox.x0+1e-8&&p.shiftY<=p.bbox.y0+1e-8,"coverage min");check(p.render.w*p.inverse+p.shiftX>=p.bbox.x1-1e-8&&p.render.h*p.inverse+p.shiftY>=p.bbox.y1-1e-8,"coverage max");double srcFilm=18+gen()%36,dstFilm=18+gen()%36,g=p.horizontalGateMultiplier(),zoom=projectionZoomMultiplier(srcFilm,dstFilm,g);near((dstFilm/(40*zoom))/(srcFilm/40),g);double a=.8,bf=expandHorizontalFov(a,p);near(std::tan(bf/2)/std::tan(a/2),p.horizontalGateMultiplier());near(fovFromFocal(36,expandedFocal(focalFromFov(36,a),p)),bf);}
 try{i.mode=RenderMode::Percent;i.value=101;calculate(i);throw 0;}catch(const std::invalid_argument&){}
 try{i.value=0;calculate(i);throw 0;}catch(const std::invalid_argument&){}std::cout<<"10000 randomized projection/round-trip cases + deterministic checks passed\n";}
