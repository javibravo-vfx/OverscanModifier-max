#pragma once
#include <iparamb2.h>
#include <Scene/IPhysicalCamera.h>
#include "overscan.hpp"
#include <units.h>
#include <cwctype>
#include <initializer_list>
namespace {
enum class CameraKind { Unknown, Standard, Physical, VRay, Corona };
std::wstring normalized(const wchar_t* s){
 std::wstring out;if(s)for(;*s;++s)if(iswalnum(*s))out+=wchar_t(towlower(*s));return out;
}
CameraKind kind(CameraObject* c){
 if(!c)return CameraKind::Unknown;
 if(c->ClassID()==Class_ID(SIMPLE_CAM_CLASS_ID,0)||c->ClassID()==Class_ID(LOOKAT_CAM_CLASS_ID,0))return CameraKind::Standard;
 if(c->ClassID()==MaxSDK::IPhysicalCamera::GetClassID())return CameraKind::Physical;
 MSTR s;c->GetClassName(s,false);auto n=normalized(s.data());
 if(n==L"vrayphysicalcamera"||n==L"vraycamera"||n==L"vrayphysicalcam"||n==L"vraycam")return CameraKind::VRay;
 // Corona Camera (experimental): own FOV / focal length / film width parameters.
 if(n==L"coronacam"||n==L"coronacamera")return CameraKind::Corona;
 return CameraKind::Unknown;
}
const wchar_t* kindName(CameraKind k){
 switch(k){case CameraKind::Standard:return L"Standard (global)";case CameraKind::Physical:return L"Physical (local)";case CameraKind::VRay:return L"V-Ray (local)";case CameraKind::Corona:return L"Corona (local)";default:return L"Unsupported";}
}
struct Slot{
 IParamBlock2* pb=nullptr;ParamID id=0;
 explicit operator bool()const{return pb!=nullptr;}
 float value(TimeValue t)const{Interval v=FOREVER;return pb->GetFloat(id,t,v);}
 int boolean(TimeValue t)const{Interval v=FOREVER;return pb->GetInt(id,t,v);}
 Control* controller()const{return pb->GetControllerByID(id);}
 bool assign(Control* c)const{pb->SetControllerByID(id,0,c,FALSE);return controller()==c;}
 LiveFov* live()const{return pb?dynamic_cast<LiveFov*>(controller()):nullptr;}
 float original(TimeValue t)const{if(auto* l=live()){Interval v=FOREVER;return l->original(t,v);}return value(t);}
 bool animatable()const{return pb&&(pb->GetParamDef(id).flags&P_ANIMATABLE)!=0;}
 bool angle()const{return pb&&pb->GetParamDef(id).type==TYPE_ANGLE;}
};
Slot findSlot(CameraObject* c,std::initializer_list<const wchar_t*> names,bool boolean=false){
 if(!c)return {};
 for(int i=0;i<c->NumParamBlocks();++i){auto* pb=c->GetParamBlock(i);if(!pb)continue;
  for(int j=0;j<pb->NumParams();++j){auto id=pb->IndextoID(j);auto& def=pb->GetParamDef(id);
   auto name=normalized(def.int_name);
   bool type=boolean?(def.type==TYPE_BOOL||def.type==TYPE_INT):(def.type==TYPE_FLOAT||def.type==TYPE_WORLD||def.type==TYPE_ANGLE||def.type==TYPE_PCNT_FRAC);
   if(!type)continue;
   for(auto* wanted:names)if(name==normalized(wanted))return {pb,id};
  }
 }
 return {};
}
struct LocalCamera{
 CameraObject* camera;CameraKind type;
 Slot film,fov,zoom,specify,focal,shiftX,shiftY;
 LocalCamera(CameraObject* c):camera(c),type(kind(c)){
  if(type!=CameraKind::Physical&&type!=CameraKind::VRay&&type!=CameraKind::Corona)return;
  film=findSlot(c,{L"film_width_mm",L"film_width",L"film_gate",L"film_gate_mm",L"sensor_width",L"sensor_width_mm"});
  // Physical and V-Ray expose their nominal lens directly in millimeters.
  focal=findSlot(c,{L"focal_length_mm",L"focal_length"});
  fov=findSlot(c,{L"fov",L"field_of_view"});
  zoom=findSlot(c,{L"zoom_factor",L"zoom"});
  specify=findSlot(c,{L"specify_fov",L"use_fov",L"specify_field_of_view"},true);
  // Lens shift, a fraction of the frame. V-Ray: its Shift spinners are the horizontal_shift / vertical_shift
  // parameters (the *_offset names are MAXScript aliases of them; Tilt is lens_tilt / lens_horizontal_tilt).
  // Should a V-Ray version have real *_offset parameters, those are the Shift ones.
  if(type==CameraKind::Physical){shiftX=findSlot(c,{L"horizontal_shift"});shiftY=findSlot(c,{L"vertical_shift"});}
  if(type==CameraKind::VRay){
   shiftX=findSlot(c,{L"horizontal_offset"});if(!shiftX)shiftX=findSlot(c,{L"horizontal_shift"});
   shiftY=findSlot(c,{L"vertical_offset"});if(!shiftY)shiftY=findSlot(c,{L"vertical_shift"});
  }
  if(type==CameraKind::Corona){
   // Corona has no Specify FOV switch. Compensate the FOV track when it is a true
   // angle parameter; otherwise scale the focal length (focal/gate is exact for a
   // pinhole projection). apply() verifies the resulting FOV and reverts if wrong.
   coronaFov=fov&&fov.angle()&&fov.animatable();
   if(!coronaFov){fov={};zoom=focal;}
  }
 }
 bool coronaFov=false;
 double filmMM(TimeValue t)const{
  if(type==CameraKind::Physical){if(auto* p=dynamic_cast<MaxSDK::IPhysicalCamera*>(camera)){Interval v=FOREVER;double mm=p->GetFilmWidth(t,v)*GetSystemUnitScale(UNITS_MILLIMETERS);if(mm>0&&std::isfinite(mm))return mm;}}
  if(film){double raw=film.value(t);if(raw>0&&std::isfinite(raw))return raw;}
  throw std::runtime_error("Camera film width unavailable");
 }
 double projectionFov(TimeValue t)const{
  if(type==CameraKind::Physical){if(auto* p=dynamic_cast<MaxSDK::IPhysicalCamera*>(camera)){
   Interval valid=FOREVER;double width=p->GetFilmWidth(t,valid),lens=p->GetEffectiveLensFocalLength(t,valid),zoom=p->GetCropZoomFactor(t,valid);
   if(width>0&&lens>0&&zoom>0&&std::isfinite(width*lens*zoom))return 2*std::atan(width/(2*lens*zoom));
  }}
  return camera->GetFOV(t);
 }
 double nominalLensMM(TimeValue t)const{
  if(!focal)return 0;double mm=focal.original(t);return std::isfinite(mm)&&mm>0?mm:0;
 }
 double originalZoom(TimeValue t)const{return zoom?zoom.original(t):0;}
 double currentZoom(TimeValue t)const{return zoom?zoom.value(t):0;}
 double originalFilmMM(TimeValue t)const{
  double current=filmMM(t);if(film&&film.live()){auto raw=film.value(t);if(raw>0)return current*film.original(t)/raw;}return current;
 }
 // Lens breathing narrows the view with focus distance, so the framing no longer
 // matches a pinhole camera with the same lens and film.
 bool breathing(TimeValue t)const{
  try{
   if(type!=CameraKind::Physical&&type!=CameraKind::VRay)return false;
   if(specify&&specify.boolean(t)!=0)return false; // explicit FOV: focus does not change the view
   if(type==CameraKind::Physical){
    auto amount=findSlot(camera,{L"lens_breathing_amount",L"lens_breathing"});
    return amount&&std::abs(amount.value(t))>1e-6;
   }
   // V-Ray: compare the camera's reported FOV with the pinhole FOV of its lens.
   double f=focal?focal.value(t):0,z=zoom?zoom.value(t):1,w=film?film.value(t):0;
   if(!(f>0&&z>0&&w>0))return false;
   double pinhole=std::atan(w/(2*f*z)),actual=camera->GetFOV(t)/2;
   return std::isfinite(actual)&&std::abs(std::tan(actual)/std::tan(pinhole)-1)>2e-4;
  }catch(...){return false;}
 }
 bool explicitFov(TimeValue t)const{
  if(type==CameraKind::Corona){if(!coronaFov&&!zoom)throw std::runtime_error("Corona camera FOV/focal track unavailable");return coronaFov;}
  if(!specify)throw std::runtime_error("Camera Specify FOV parameter unavailable");
  auto* ctrl=specify.controller();if(ctrl&&ctrl->IsAnimated())throw std::runtime_error("Animated Specify FOV switch unsupported");
  return specify.boolean(t)!=0;
 }
 // The compensated track is not the one that sets the view (Specify FOV was switched afterwards).
 bool wrongTrack(TimeValue t)const{
  if((type!=CameraKind::Physical&&type!=CameraKind::VRay)||!specify)return false;
  return specify.boolean(t)!=0?zoom.live()!=nullptr:fov.live()!=nullptr;
 }
};
void assignLive(const Slot& s,TimeValue t,double factor,bool linear){
 if(!s||!s.animatable())throw std::runtime_error("Camera parameter controller unavailable");
 if(auto* live=s.live()){live->configure(factor,linear);return;}
 auto* original=s.controller();auto* live=new LiveFov;live->fallback=s.value(t);
 if(!original){original=NewDefaultFloatController();if(!original){live->DeleteThis();throw std::runtime_error("Cannot create source controller");}float v=live->fallback;SuspendAnimate();AnimateOff();original->SetValue(0,&v);ResumeAnimate();}
 live->attach(original);live->assigning=true;live->configure(factor,linear);
 if(!s.assign(live)){live->DeleteThis();throw std::runtime_error("Camera rejected controller");}
 live->assigning=false;
}
void detachLive(const Slot& s);
// The shift is a fraction of the frame: with a wider frame the same value would move the picture
// further and the plate would leave its place. Dividing by the gate keeps the offset in plate pixels.
// Both axes are fractions of the frame width, in Physical and in V-Ray.
void assignShift(const LocalCamera& c,TimeValue t,double gate){
 if(c.shiftX&&c.shiftX.animatable())assignLive(c.shiftX,t,overscan::shiftMultiplier(gate),true);
 if(c.shiftY&&c.shiftY.animatable())assignLive(c.shiftY,t,overscan::shiftMultiplier(gate),true);
}
bool shiftMissing(const LocalCamera& c){
 for(const auto& s:{c.shiftX,c.shiftY})if(s&&s.animatable()&&!s.live())return true;
 return false;
}
// True when this camera has a lens shift the modifier could not take over: say it instead of failing silently.
bool shiftUnsupported(const LocalCamera& c){
 if(c.type!=CameraKind::Physical&&c.type!=CameraKind::VRay)return false;
 return !c.shiftX.live()||!c.shiftY.live();
}
void detachShift(const LocalCamera& c){detachLive(c.shiftX);detachLive(c.shiftY);}
void detachLive(const Slot& s){
 if(auto* l=s.live()){
  auto* original=l->source();l->configure(1,l->linear());
  if(!original)throw std::runtime_error("Original camera track unavailable");
  bool locked=original->TestAFlag(A_LOCK_TARGET);original->SetAFlag(A_LOCK_TARGET);
  bool ok=s.assign(original);if(!locked)original->ClearAFlag(A_LOCK_TARGET);
  if(!ok)throw std::runtime_error("Original camera controller restore failed");
 }
}
}
