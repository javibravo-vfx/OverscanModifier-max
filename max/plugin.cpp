// Native 3ds Max SDK integration (2025, 2026, 2027; see OVERSCAN_MAX_YEAR).
#include <max.h>
#include <gencam.h>
#include <modstack.h>
#include <windows.h>
#include <cmath>
#include <algorithm>
#include <cwchar>
#include <custcont.h>
#include <sstream>
#include <stdexcept>
#include <cstring>
#include <vector>
#include <iomanip>
#include <locale>
#include <maxapi.h>
#include <utilapi.h>
#include <notify.h>
#include <log.h>
#if !defined(OVERSCAN_MAX_YEAR) || OVERSCAN_MAX_YEAR>=2027
#include <notifyParams.h> // typed notification parameters (SDK 2027+)
#endif
#include "live_fov.hpp"
#include "camera_adapter.hpp"
#include <shellapi.h>
#include "overscan.hpp"
#include "resource.h"
#ifndef OVERSCAN_MAX_YEAR
#define OVERSCAN_MAX_YEAR 2027
#endif
#include "updater.hpp"
using namespace overscan;
namespace {
HINSTANCE instance{};
const Class_ID kClass(0x6b4f2a17,0x19c00371), kVRayClass(0x6b4f2a19,0x19c00371);
bool isOverscanClass(Class_ID id){return id==kClass||id==kVRayClass;}
constexpr USHORT kChunk=0x6f01, kAutoChunk=0x6f02, kOpticsChunk=0x6f03, kCameraChunk=0x6f04, kPercentChunk=0x6f05;
constexpr wchar_t name[]=L"Overscan Modifier";
struct Data {
 int version=1, pw=3840,ph=2160, left=70,right=70,top=50,bottom=50;
 int omode=0,rmode=2,fullW=3980,fullH=2260,show=1;
 double percent=10,renderValue=100,par=1;
 int applied=0,oldW=0,oldH=0,appliedW=0,appliedH=0;
 float oldFov=0,appliedFov=0,oldPar=1,appliedPar=1;
 double gx0=0,gy0=0,gx1=0,gy1=0;
};
struct Optics {
 int version=1, exactHeight=0, outputApplied=0, labelFlags=31; // 1 render, 2 overscan, 4 plate, 8 warnings, 16 render scale %
 double film=0, cropLens=0, oldFilm=0, appliedFilm=0, appliedGate=1;
};
struct CameraSettings {int version=1,overrideFilm=0,filmApplied=0,baked=0;};
// Percent mode: height percentage (Data::percent is the width's). Locked: the height follows the width.
struct PercentHeight {int version=1,locked=1;double height=0;};
struct Preset {const wchar_t* name;int w,h;double film;};
constexpr Preset presets[]={
 {L"Custom",0,0,0},{L"HD 1080p",1920,1080,0},{L"HD 720",1280,720,0},
 {L"UHD 4K",3840,2160,0},{L"DCI 2K",2048,1080,0},{L"DCI 4K",4096,2160,0},
 {L"2K Scope 2.39",2048,858,0},{L"Square 1:1",1080,1080,0},
 {L"Vertical 9:16",1080,1920,0},{L"Social 4:5",1080,1350,0},
 {L"ARRI ALEXA 35 OG",4608,3164,27.99},{L"ARRI Mini LF OG",4448,3096,36.70},
 {L"ARRI ALEXA Mini OG",3424,2202,28.25},{L"ARRI Mini 3.2K",3200,1800,26.40},
 {L"Sony VENICE 6K FF",6048,4032,36.0},{L"Sony VENICE S35 4K",4096,2160,24.3},
 {L"RED V-RAPTOR 8K VV",8192,4320,40.96}
};
void redrawGuide();
class OverscanMod;
INode* ownerNode(INode*,const OverscanMod*);
// Every Overscan modifier in the scene (one per camera node).
void collectMods(INode* root,std::vector<OverscanMod*>& out);
std::vector<OverscanMod*> sceneMods(){std::vector<OverscanMod*> v;if(auto* i=GetCOREInterface())collectMods(i->GetRootNode(),v);return v;}
// Last Render Setup output written by any Overscan modifier: incoming sync never
// treats the plugin's own writes as a manual edit.
struct LastWrite{int w=0,h=0;float par=0;bool valid=false;} lastWrite;
void noteWrite(){auto* i=GetCOREInterface();if(!i)return;lastWrite={i->GetRendWidth(),i->GetRendHeight(),i->GetRendPixelAspect(),true};}
bool isPluginWrite(int w,int h,double par){return lastWrite.valid&&w==lastWrite.w&&h==lastWrite.h&&std::abs(par-lastWrite.par)<1e-6;}
OverscanMod* findModifier(INode* node, const OverscanMod* wanted=nullptr);
CameraObject* baseCamera(INode* n){if(!n||!n->GetObjectRef())return nullptr;auto* b=n->GetObjectRef()->FindBaseObject();return b&&b->SuperClassID()==CAMERA_CLASS_ID?dynamic_cast<CameraObject*>(b):nullptr;}
int uses(INode* root,CameraObject* cam,const OverscanMod* mod,bool countMod){if(!root)return 0;int res=countMod?(findModifier(root,mod)?1:0):(baseCamera(root)==cam?1:0);for(int j=0;j<root->NumberOfChildren();++j)res+=uses(root->GetChildNode(j),cam,mod,countMod);return res;}
std::wstring wide(const std::string& s){return {s.begin(),s.end()};}
void clipboard(HWND h,const std::string& s){std::wstring ws=wide(s);auto mem=GlobalAlloc(GMEM_MOVEABLE,(ws.size()+1)*sizeof(wchar_t));if(!mem)throw std::runtime_error("Clipboard allocation failed");auto p=GlobalLock(mem);if(!p){GlobalFree(mem);throw std::runtime_error("Clipboard lock failed");}std::memcpy(p,ws.c_str(),(ws.size()+1)*sizeof(wchar_t));GlobalUnlock(mem);if(!OpenClipboard(h)){GlobalFree(mem);throw std::runtime_error("Clipboard unavailable");}EmptyClipboard();if(!SetClipboardData(CF_UNICODETEXT,mem)){GlobalFree(mem);CloseClipboard();throw std::runtime_error("Clipboard write failed");}CloseClipboard();}
class OverscanMod final:public Modifier {
public:
 explicit OverscanMod(bool vray=false):vrayVariant(vray){}
 const bool vrayVariant;
 Data d; Optics optics; CameraSettings cameraSettings; PercentHeight pct; IObjParam* ip=nullptr; HWND panel=nullptr,about=nullptr;
 bool fresh=true, syncFromRenderSetup=true, writing=false, accelOwned=false, dirty=false, syncing=false;
 int lastEdit=0, seenW=0, seenH=0; double seenPar=0, seenFilm=0, seenFov=0, seenLens=0, seenZoom=0, seenOriginalZoom=0;
 int pendingW=0,pendingH=0;double pendingPar=0;
 bool pendingOutput=false;
 static bool interactiveGuiBusy(){
  GUITHREADINFO gui{};gui.cbSize=sizeof(gui);
  if(GetGUIThreadInfo(GetCurrentThreadId(),&gui)&&(gui.flags&(GUI_INMOVESIZE|GUI_INMENUMODE|GUI_SYSTEMMENUMODE|GUI_POPUPMENUMODE)))return true;
  return GetCapture()!=nullptr||(GetAsyncKeyState(VK_LBUTTON)&0x8000)||(GetAsyncKeyState(VK_RBUTTON)&0x8000)||(GetAsyncKeyState(VK_MBUTTON)&0x8000);
 }
 bool editingNumber(HWND h){
  HWND focus=GetFocus();if(!focus)return false;
  for(int id:editIds){HWND edit=GetDlgItem(h,id);if(focus==edit||IsChild(edit,focus))return true;}
  return false;
 }
 struct Child { HWND h; RECT rect; };
 std::vector<Child> children; int baseWidth=0;
 static constexpr UINT_PTR kUpdateTimer=1,kPollTimer=2;
 void releaseKeys(){if(accelOwned){EnableAccelerators();accelOwned=false;}}
 void initDefaults(){
  auto* ip=GetCOREInterface();if(!ip)return;
  if(fresh){
   fresh=false;d.pw=d.fullW=std::max(1,ip->GetRendWidth());d.ph=d.fullH=std::max(1,ip->GetRendHeight());d.par=ip->GetRendPixelAspect();d.left=d.right=d.top=d.bottom=0;d.omode=2;d.percent=0;pct={};d.rmode=2;d.renderValue=100;
   // Scene plate: a new modifier inherits the plate and base output of the other
   // cameras instead of reading another camera's expanded Render Setup output.
   if(auto* donor=plateDonor()){d.pw=d.fullW=donor->d.pw;d.ph=d.fullH=donor->d.ph;d.par=donor->d.par;d.oldW=donor->d.oldW;d.oldH=donor->d.oldH;d.oldPar=donor->d.oldPar;}
  }
  if(optics.film<=0){
   try{optics.film=filmWidth(baseCamera(selected()),ip->GetTime());}catch(...){optics.film=std::max(0.1f,ip->GetRendApertureWidth());}
   try{auto* c=ip->GetSelNodeCount()==1?baseCamera(ip->GetSelNode(0)):nullptr;if(!c)throw std::runtime_error("No camera");optics.cropLens=focalFromFov(optics.film,d.applied?d.oldFov:c->GetFOV(ip->GetTime()));}catch(...){optics.cropLens=50;}
   if(d.applied){optics.oldFilm=optics.appliedFilm=optics.film;optics.outputApplied=1;try{optics.appliedGate=plan().horizontalGateMultiplier();}catch(...){}}
  }
  snapshot();
 }
 void snapshot(){pendingOutput=false;auto* ip=GetCOREInterface();if(!ip)return;seenW=ip->GetRendWidth();seenH=ip->GetRendHeight();seenPar=ip->GetRendPixelAspect();try{if(auto* c=baseCamera(selected())){seenFilm=filmWidth(c,ip->GetTime());auto t=ip->GetTime();LocalCamera local(c);seenFov=kind(c)==CameraKind::Standard?c->GetFOV(t):local.projectionFov(t);seenLens=local.nominalLensMM(t);seenZoom=local.currentZoom(t);seenOriginalZoom=local.originalZoom(t);}}catch(...){} }
 // ---- Scene-level plate and base output, shared by all Overscan modifiers ----
 OverscanMod* plateDonor(){
  OverscanMod* best=nullptr;
  for(auto* m:sceneMods()){if(m==this||m->fresh)continue;if(!best||(m->IsEnabled()&&!m->cameraSettings.baked&&!(best->IsEnabled()&&!best->cameraSettings.baked)))best=m;}
  return best;
 }
 OverscanMod* otherOutput(){for(auto* m:sceneMods())if(m!=this&&m->optics.outputApplied)return m;return nullptr;}
 void shareBase(int w,int h,float par){for(auto* m:sceneMods()){m->d.oldW=w;m->d.oldH=h;m->d.oldPar=par;}d.oldW=w;d.oldH=h;d.oldPar=par;}
 // Plate is common to the scene; overscan and render stay per camera. Other cameras
 // update their lens compensation but only rewrite Render Setup if they own it.
 void sharePlate(){
  for(auto* m:sceneMods()){
   if(m==this||(m->d.pw==d.pw&&m->d.ph==d.ph&&std::abs(m->d.par-d.par)<1e-9))continue;
   const Size before=m->fullSize();
   m->d.pw=d.pw;m->d.ph=d.ph;m->d.par=d.par;
   if(m->d.omode==0){m->d.fullW=d.pw+m->d.left+m->d.right;m->d.fullH=d.ph+m->d.top+m->d.bottom;}
   m->followShape(before);
   if(m->IsEnabled()&&!m->cameraSettings.baked&&m->d.applied){try{m->apply(false,false);}catch(...){}}
   SetSaveRequiredFlag(TRUE);
  }
 }
 // Render Setup already shows exactly this camera's render (it is active, or another
 // camera uses identical values).
 std::string cameraName(){try{auto* n=selected();std::string out;for(const MCHAR* c=n->GetName();c&&*c;++c)out+=*c<128?char(*c):'_';return out;}catch(...){return {};}}
 bool outputMatches(){try{auto p=plan();auto* i=GetCOREInterface();return i->GetRendWidth()==p.render.w&&i->GetRendHeight()==p.render.h&&std::abs(i->GetRendPixelAspect()-p.pixelAspect)<1e-6;}catch(...){return true;}}
 void updateSceneControls(HWND h){
  if(!h)return;
  const bool canActivate=IsEnabled()&&!cameraSettings.baked&&!outputMatches();
  HWND b=GetDlgItem(h,IDC_MAKE_ACTIVE);if(b&&(IsWindowEnabled(b)!=FALSE)!=canActivate)EnableWindow(b,canActivate);
  const bool shared=sceneMods().size()>1;
  if(shared!=plateShared||!plateCaptionSet){plateShared=shared;plateCaptionSet=true;SetDlgItemTextW(h,IDC_PLATE_GROUP,shared?L"Plate (all cameras)":L"Plate");}
 }
 bool plateShared=false,plateCaptionSet=false;
 void makeActive(HWND h){
  if(!IsEnabled()||cameraSettings.baked)throw std::runtime_error("Turn the modifier on first");
  apply(true,true);refresh(h);status(h,L"Active output");
 }
 void commitRenderDialog(){if(auto* i7=GetCOREInterface7();i7&&i7->RenderDialogOpen())i7->CommitRenderDialogParameters();}
 void captureLayout(HWND h){
  children.clear(); RECT r{};GetClientRect(h,&r);baseWidth=r.right;
  for(HWND ch=GetWindow(h,GW_CHILD);ch;ch=GetWindow(ch,GW_HWNDNEXT)){RECT b{};GetWindowRect(ch,&b);MapWindowPoints(HWND_DESKTOP,h,reinterpret_cast<POINT*>(&b),2);children.push_back({ch,b});}
 }
 void layout(HWND h){RECT r{};GetClientRect(h,&r);if(baseWidth<=0||r.right<=0)return;for(auto& c:children){auto b=c.rect;int l=MulDiv(b.left,r.right,baseWidth),rr=MulDiv(b.right,r.right,baseWidth);SetWindowPos(c.h,nullptr,l,b.top,std::max(1,rr-l),b.bottom-b.top,SWP_NOZORDER|SWP_NOACTIVATE);}}
 void status(HWND h,const wchar_t* s){SetDlgItemTextW(h,IDC_STATUS,s);}
 void syncRenderDialog(){if(auto* i7=GetCOREInterface7())i7->UpdateRenderDialogParameters();}
 void safeFrame(INode* n){auto* ip=GetCOREInterface();auto& v=ip->GetViewExp(nullptr);if(v.GetViewCamera()==n&&!v.getSFDisplay())v.setSFDisplay(TRUE);}

 Class_ID ClassID() override{return vrayVariant?kVRayClass:kClass;}
 const MCHAR* GetObjectName(bool) const override{return name;}
 void GetClassName(MSTR& s,bool) const override{s=name;}
 void DeleteThis() override{delete this;}
 ChannelMask ChannelsUsed() override{return static_cast<ChannelMask>(0);}
 ChannelMask ChannelsChanged() override{return static_cast<ChannelMask>(0);}
 // Stable deformable-object input matches the native camera-compatible SimpleMod route.
 Class_ID InputType() override{return vrayVariant?defObjectClassID:anyObjectClassID;}
 bool AnyObjectFilter(Object* o) const override{auto* c=o?dynamic_cast<CameraObject*>(o->FindBaseObject()):nullptr;return c&&kind(c)!=CameraKind::Unknown;}
 void ModifyObject(TimeValue,ModContext&,ObjectState*,INode*) override{} // deliberate pass-through: portable, no per-evaluation mutation
 Interval LocalValidity(TimeValue) override{return FOREVER;}
 CreateMouseCallBack* GetCreateMouseCallBack() override{return nullptr;}
 int NumRefs() override{return 0;}
 RefTargetHandle GetReference(int) override{return nullptr;}
 void SetReference(int,RefTargetHandle) override{}
 RefResult NotifyRefChanged(const Interval&,RefTargetHandle,PartID&,RefMessage,BOOL) override{return REF_SUCCEED;}
 RefTargetHandle Clone(RemapDir& remap) override{auto* m=new OverscanMod(vrayVariant);m->d=d;m->optics=optics;m->optics.outputApplied=0;m->cameraSettings=cameraSettings;m->pct=pct;m->fresh=fresh;m->syncFromRenderSetup=syncFromRenderSetup;BaseClone(this,m,remap);return m;}
 IOResult Save(ISave* s) override{if(Modifier::Save(s)!=IO_OK)return IO_ERROR;s->BeginChunk(kChunk);ULONG n=0;auto r=s->WriteVoid(&d,sizeof(d),&n);s->EndChunk();if(r!=IO_OK||n!=sizeof(d))return IO_ERROR;int a=syncFromRenderSetup?1:0;s->BeginChunk(kAutoChunk);n=0;r=s->WriteVoid(&a,sizeof(a),&n);s->EndChunk();if(r!=IO_OK||n!=sizeof(a))return IO_ERROR;s->BeginChunk(kOpticsChunk);n=0;r=s->WriteVoid(&optics,sizeof(optics),&n);s->EndChunk();if(r!=IO_OK||n!=sizeof(optics))return IO_ERROR;s->BeginChunk(kCameraChunk);r=s->WriteVoid(&cameraSettings,sizeof(cameraSettings),&n);s->EndChunk();if(r!=IO_OK||n!=sizeof(cameraSettings))return IO_ERROR;s->BeginChunk(kPercentChunk);n=0;r=s->WriteVoid(&pct,sizeof(pct),&n);s->EndChunk();return r==IO_OK&&n==sizeof(pct)?IO_OK:IO_ERROR;}
 IOResult Load(ILoad* s) override{if(Modifier::Load(s)!=IO_OK)return IO_ERROR;IOResult r;bool hasCamera=false,hasPercent=false;while((r=s->OpenChunk())==IO_OK){if(s->CurChunkID()==kChunk){Data tmp{};ULONG n=0;auto rr=s->ReadVoid(&tmp,sizeof(tmp),&n);if(rr!=IO_OK||n!=sizeof(tmp)||tmp.version!=1){s->CloseChunk();return IO_ERROR;}d=tmp;fresh=false;}else if(s->CurChunkID()==kAutoChunk){int a=1;ULONG n=0;if(s->ReadVoid(&a,sizeof(a),&n)!=IO_OK||n!=sizeof(a)){s->CloseChunk();return IO_ERROR;}syncFromRenderSetup=a!=0;}else if(s->CurChunkID()==kOpticsChunk){ULONG n=0;Optics o{};if(s->ReadVoid(&o,sizeof(o),&n)!=IO_OK||n!=sizeof(o)||o.version!=1){s->CloseChunk();return IO_ERROR;}optics=o;}else if(s->CurChunkID()==kCameraChunk){ULONG n=0;CameraSettings cs{};if(s->ReadVoid(&cs,sizeof(cs),&n)!=IO_OK||n!=sizeof(cs)||cs.version!=1){s->CloseChunk();return IO_ERROR;}cameraSettings=cs;hasCamera=true;}else if(s->CurChunkID()==kPercentChunk){ULONG n=0;PercentHeight q{};if(s->ReadVoid(&q,sizeof(q),&n)!=IO_OK||n!=sizeof(q)||q.version!=1){s->CloseChunk();return IO_ERROR;}pct=q;hasPercent=true;}s->CloseChunk();}if(!hasPercent){pct={};pct.height=d.percent;}if(!hasCamera&&d.applied&&optics.oldFilm>0&&std::abs(optics.oldFilm-optics.appliedFilm)>1e-4){cameraSettings.overrideFilm=1;cameraSettings.filmApplied=1;}return r==IO_END?IO_OK:r;}
 Plan plan() const{Input i{{d.pw,d.ph},{d.left,d.right,d.top,d.bottom},static_cast<RenderMode>(d.rmode),d.renderValue,d.par,optics.exactHeight};if(d.omode==0)i.margin=fromSize(i.plate,{d.fullW,d.fullH});else if(d.omode==2)i.margin=fromPercents(i.plate,d.percent,pct.locked?d.percent:pct.height);return calculate(fitRender(i));}
 Size fullSize()const{try{return plan().expanded;}catch(...){return {0,0};}}
 // An exact output size (taken from Render Setup) keeps its own proportions. When the plate or the overscan
 // take another shape it would no longer fit: keep its width and let the height follow.
 void followShape(Size before){
  if(d.rmode!=3||before.w<1)return;const Size now=fullSize();
  if(now.w>0&&!sameShape(before,now))d.rmode=0;
 }
 // A render size the user has just asked for is limited to the full image. Plate and overscan edits
 // don't go through here: plan() fits the output without forgetting the wanted size.
 void clampRender(){
  Size f{d.pw+d.left+d.right,d.ph+d.top+d.bottom};
  if(d.omode==0)f={d.fullW,d.fullH};
  else if(d.omode==2){const auto m=fromPercents({d.pw,d.ph},d.percent,pct.locked?d.percent:pct.height);f={d.pw+m.left+m.right,d.ph+m.top+m.bottom};}
  if(d.rmode==0)d.renderValue=std::min(d.renderValue,double(f.w));
  if(d.rmode==1)d.renderValue=std::min(d.renderValue,double(f.h));
  if(d.rmode==2)d.renderValue=std::min(d.renderValue,100.0);
  if(d.rmode==3){d.renderValue=std::min(d.renderValue,double(f.w));optics.exactHeight=std::min(optics.exactHeight,f.h);}
 }
 static constexpr int editIds[]={IDC_PW,IDC_PH,IDC_PAR,IDC_OW,IDC_OH,IDC_RVALUE,IDC_RHEIGHT,IDC_RSCALE,IDC_FILM};
 static int spinFor(int id){for(int j=0;j<9;++j)if(editIds[j]==id)return IDC_SPIN_PW+j;return 0;}
 static bool isNumeric(int id){return spinFor(id)!=0;}
 static void selectNumber(HWND h,int id){HWND edit=GetDlgItem(h,id),f=GetFocus();if(f&&(f==edit||IsChild(edit,f)))SendMessageW(f,EM_SETSEL,0,-1);}
 void configureSpinner(HWND h,int id,bool floating,float min,float max,float step){
  auto* spin=GetISpinner(GetDlgItem(h,spinFor(id)));if(!spin)return;
  spin->LinkToEdit(GetDlgItem(h,id),floating?EDITTYPE_FLOAT:EDITTYPE_INT);
  if(floating)spin->SetLimits(min,max,FALSE);else spin->SetLimits(int(min),int(max),FALSE);
  spin->SetAutoScale(FALSE);spin->SetScale(step);ReleaseISpinner(spin);
  if(auto* edit=GetICustEdit(GetDlgItem(h,id))){edit->WantReturn(TRUE);edit->SetNotifyOnKillFocus(TRUE);ReleaseICustEdit(edit);}
 }
 void configureOverscanSpinners(HWND h){configureSpinner(h,IDC_OW,d.omode==2,d.omode==0?1.0f:0.0f,100000.0f,d.omode==2?0.1f:1.0f);configureSpinner(h,IDC_OH,d.omode==2,d.omode==0?1.0f:0.0f,100000.0f,d.omode==2?0.1f:1.0f);}
 void configureSpinners(HWND h){
  for(int id:{IDC_PW,IDC_PH,IDC_RVALUE,IDC_RHEIGHT})configureSpinner(h,id,false,1,100000,1);
  configureSpinner(h,IDC_PAR,true,0.001f,100,0.01f);configureSpinner(h,IDC_RSCALE,true,0.001f,100,0.1f);
  configureSpinner(h,IDC_FILM,true,0.1f,1000,0.1f);configureOverscanSpinners(h);
 }
 static double number(HWND h,int id){wchar_t b[128]{};auto* edit=GetICustEdit(GetDlgItem(h,id));if(!edit)throw std::runtime_error("Numeric control unavailable");edit->GetText(b,128);ReleaseICustEdit(edit);for(auto* c=b;*c;++c)if(*c==L',')*c=L'.';std::wistringstream in(b);in.imbue(std::locale::classic());double v=0;if(!(in>>v)||!std::isfinite(v))throw std::runtime_error("Invalid numeric field");in>>std::ws;if(!in.eof())throw std::runtime_error("Invalid numeric field");return v;}
 static int integer(HWND h,int id){double v=number(h,id);if(v<0||v>100000||v!=std::floor(v))throw std::runtime_error("Expected integer, 0-100000");return int(v);}
 void put(HWND h,int id,double value){
  // Sync the spinner's internal value as well as its linked native edit.
  if(auto* spin=GetISpinner(GetDlgItem(h,spinFor(id)))){bool floating=id==IDC_PAR||id==IDC_RSCALE||id==IDC_FILM||((id==IDC_OW||id==IDC_OH)&&d.omode==2);
   if(floating)spin->SetValue(float(value),FALSE);else spin->SetValue(int(value),FALSE);ReleaseISpinner(spin);}
  if(auto* edit=GetICustEdit(GetDlgItem(h,id))){std::wostringstream s;s.imbue(std::locale::classic());s.precision(10);s<<value;edit->SetText(s.str().c_str());ReleaseICustEdit(edit);}
 }
 void enableFilm(HWND h){EnableWindow(GetDlgItem(h,IDC_FILM),cameraSettings.overrideFilm!=0);EnableWindow(GetDlgItem(h,IDC_SPIN_FILM),cameraSettings.overrideFilm!=0);}
 int matchingPreset()const{
  for(int j=1;j<int(sizeof(presets)/sizeof(presets[0]));++j)if(d.pw==presets[j].w&&d.ph==presets[j].h&&std::abs(d.par-1)<1e-6)return j;
  return 0;
 }
 void visibleModes(HWND h){
  auto show=[&](int id,bool on){ShowWindow(GetDlgItem(h,id),on?SW_SHOW:SW_HIDE);};
  show(IDC_PERCENT_LOCK,d.omode==2);InvalidateRect(GetDlgItem(h,IDC_PERCENT_LOCK),nullptr,TRUE);
  SetDlgItemTextW(h,IDC_OLABEL,d.omode==2?L"Width %:":d.omode==1?L"Each side:":L"Width:");
  SetDlgItemTextW(h,IDC_HLABEL,d.omode==2?L"Height %:":d.omode==1?L"Top/bottom:":L"Height:");
  SetDlgItemTextW(h,IDC_MODE_CAPTION,d.omode==0?L"Full image size":d.omode==1?L"Pixels per edge":L"Extra total size (%)");
  for(int id:{IDC_MODE_FULL,IDC_MODE_MARGIN,IDC_MODE_PERCENT})InvalidateRect(GetDlgItem(h,id),nullptr,TRUE);
 }
 void drawMode(const DRAWITEMSTRUCT& b){
  RECT r=b.rcItem;HDC dc=b.hDC;int mode=b.CtlID-IDC_MODE_FULL;bool on=mode==d.omode;
  auto bg=RGB(82,82,82),text=RGB(222,222,222),cyan=RGB(103,204,212);
  auto fill=CreateSolidBrush(bg);FillRect(dc,&r,fill);DeleteObject(fill);
  auto border=CreateSolidBrush(on?cyan:RGB(62,62,62));FrameRect(dc,&r,border);DeleteObject(border);
  auto font=SendMessageW(b.hwndItem,WM_GETFONT,0,0);auto oldFont=font?SelectObject(dc,(HFONT)font):nullptr;
  const wchar_t* title=mode==0?L"Size":mode==1?L"Pixels":L"Percent";SIZE extent{};GetTextExtentPoint32W(dc,title,int(wcslen(title)),&extent);
  int width=r.right-r.left,cy=(r.top+r.bottom)/2,icon=std::min(16,std::max(10,int(r.bottom-r.top)-5));
  int left=r.left+std::max(2,(width-icon-3-int(extent.cx))/2),cx=left+icon/2;
  auto p=CreatePen(PS_SOLID,1,cyan);auto gray=CreatePen(PS_SOLID,1,text);auto dash=CreatePen(PS_DOT,1,cyan);
  auto old=SelectObject(dc,p);auto oldBrush=SelectObject(dc,GetStockObject(NULL_BRUSH));SetBkMode(dc,TRANSPARENT);
  if(mode==0){SelectObject(dc,dash);Rectangle(dc,left,cy-icon/3,cx+icon/2,cy+icon/3+1);SelectObject(dc,gray);Rectangle(dc,cx-icon/4,cy-icon/5,cx+icon/4+1,cy+icon/5+1);}
  else if(mode==1){SelectObject(dc,gray);Rectangle(dc,cx-icon/4,cy-icon/4,cx+icon/4+1,cy+icon/4+1);SelectObject(dc,p);for(int sign:{-1,1}){int edge=cx+sign*(icon/2-1);MoveToEx(dc,cx+sign*(icon/4+1),cy,nullptr);LineTo(dc,edge,cy);MoveToEx(dc,edge-sign*2,cy-2,nullptr);LineTo(dc,edge,cy);LineTo(dc,edge-sign*2,cy+2);}}
  else if(width>=icon+3+int(extent.cx)+4){SetTextColor(dc,cyan);RECT q{left,r.top,left+icon,r.bottom};DrawTextW(dc,L"%",1,&q,DT_CENTER|DT_VCENTER|DT_SINGLELINE);}
  SetTextColor(dc,text);RECT tr{left+icon+3,r.top,r.right-1,r.bottom};
  if(mode==2&&width<icon+3+int(extent.cx)+4){tr=r;DrawTextW(dc,title,-1,&tr,DT_CENTER|DT_VCENTER|DT_SINGLELINE);}else DrawTextW(dc,title,-1,&tr,DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
  SelectObject(dc,oldBrush);SelectObject(dc,old);DeleteObject(p);DeleteObject(gray);DeleteObject(dash);if(oldFont)SelectObject(dc,oldFont);
  if(b.itemState&ODS_FOCUS){InflateRect(&r,-2,-2);DrawFocusRect(dc,&r);}
 }
 // Padlock beside the caption: closed (cyan) = the height follows the width, open (gray) = one value each.
 void drawLock(const DRAWITEMSTRUCT& b){
  RECT r=b.rcItem;HDC dc=b.hDC;const bool on=pct.locked!=0;const auto color=on?RGB(103,204,212):RGB(170,170,170);
  auto bg=CreateSolidBrush(RGB(82,82,82));FillRect(dc,&r,bg);DeleteObject(bg);
  auto border=CreateSolidBrush(on?color:RGB(62,62,62));FrameRect(dc,&r,border);
  const int side=std::min(int(r.right-r.left),int(r.bottom-r.top)),u=std::max(2,side/6),cx=(r.left+r.right)/2,cy=(r.top+r.bottom)/2;
  RECT body{cx-u*3/2,cy,cx+u*3/2+1,cy+u*2};auto fill=CreateSolidBrush(color);FillRect(dc,&body,fill);DeleteObject(fill);DeleteObject(border);
  auto pen=CreatePen(PS_SOLID,std::max(1,side/14),color);auto old=SelectObject(dc,pen);
  const int left=cx-u,right=cx+u,top=cy-u*2+(on?0:-1);
  MoveToEx(dc,left,cy,nullptr);LineTo(dc,left,top);LineTo(dc,right,top);LineTo(dc,right,on?cy:top+u);
  SelectObject(dc,old);DeleteObject(pen);
  if(b.itemState&ODS_FOCUS){InflateRect(&r,-2,-2);DrawFocusRect(dc,&r);}
 }
 void toggleLock(HWND h){
  KillTimer(h,kUpdateTimer);dirty=false;
  const Size before=fullSize();
  if(!pct.locked)pct.height=d.percent; // closing it: the height takes the width's value
  pct.locked=pct.locked?0:1;followShape(before);lastEdit=0;updateFields(h);commitFields(h);
 }
 void renderFields(HWND h,int except=0){
  auto p=plan();bool old=writing;writing=true;
  if(except!=IDC_RVALUE)put(h,IDC_RVALUE,p.render.w);
  if(except!=IDC_RHEIGHT)put(h,IDC_RHEIGHT,p.render.h);
  if(except!=IDC_RSCALE)put(h,IDC_RSCALE,p.scale*100);
  writing=old;
 }
 void updateFields(HWND h){
  writing=true;
  put(h,IDC_PW,d.pw);put(h,IDC_PH,d.ph);put(h,IDC_PAR,d.par);put(h,IDC_FILM,optics.film);CheckDlgButton(h,IDC_OVERRIDE_FILM,cameraSettings.overrideFilm?BST_CHECKED:BST_UNCHECKED);enableFilm(h);
  put(h,IDC_OW,d.omode==2?d.percent:d.omode==1?d.left:d.fullW);put(h,IDC_OH,d.omode==2?(pct.locked?d.percent:pct.height):d.omode==1?d.top:d.fullH);
  SendDlgItemMessageW(h,IDC_PRESET,CB_SETCURSEL,matchingPreset(),0);
  CheckDlgButton(h,IDC_GUIDE,d.show?BST_CHECKED:BST_UNCHECKED);CheckDlgButton(h,IDC_AUTO,syncFromRenderSetup?BST_CHECKED:BST_UNCHECKED);
  CheckDlgButton(h,IDC_LABEL_RENDER,optics.labelFlags&1?BST_CHECKED:BST_UNCHECKED);CheckDlgButton(h,IDC_LABEL_OVER,optics.labelFlags&2?BST_CHECKED:BST_UNCHECKED);CheckDlgButton(h,IDC_LABEL_PLATE,optics.labelFlags&4?BST_CHECKED:BST_UNCHECKED);CheckDlgButton(h,IDC_LABEL_WARN,optics.labelFlags&8?BST_CHECKED:BST_UNCHECKED);CheckDlgButton(h,IDC_LABEL_SCALE,optics.labelFlags&16?BST_CHECKED:BST_UNCHECKED);
  visibleModes(h);renderFields(h);writing=false;
 }
 void readFields(HWND h){
  Data old=d;Optics previous=optics;const PercentHeight oldPct=pct;
  // Leaving a render field without changing it also gets here: it must not fix the output size.
  Size shownRender{0,0};double shownScale=0;const Size fullBefore=fullSize();
  try{auto p=plan();shownRender=p.render;shownScale=p.scale*100;}catch(...){}
  bool renderEdited=false;
  try{
   d.pw=integer(h,IDC_PW);d.ph=integer(h,IDC_PH);d.par=number(h,IDC_PAR);if(cameraSettings.overrideFilm)optics.film=number(h,IDC_FILM);
   if(cameraSettings.overrideFilm&&(optics.film<=0||optics.film>1000))throw std::runtime_error("Invalid film width");
   if(lastEdit==IDC_RVALUE){int v=integer(h,IDC_RVALUE);if(v!=shownRender.w){d.rmode=0;d.renderValue=v;renderEdited=true;}}
   else if(lastEdit==IDC_RHEIGHT){int v=integer(h,IDC_RHEIGHT);if(v!=shownRender.h){d.rmode=1;d.renderValue=v;renderEdited=true;}}
   else if(lastEdit==IDC_RSCALE){double v=number(h,IDC_RSCALE);if(std::abs(v-shownScale)>1e-3){d.rmode=2;d.renderValue=v;renderEdited=true;}}
   if(d.omode==0){
    if(lastEdit==IDC_PW||lastEdit==IDC_PH){d.fullW=d.pw+old.left+old.right;d.fullH=d.ph+old.top+old.bottom;}
    else{const Size f=centeredFull({d.pw,d.ph},{integer(h,IDC_OW),integer(h,IDC_OH)},{old.fullW,old.fullH});d.fullW=f.w;d.fullH=f.h;}
   }else if(d.omode==1){d.left=d.right=integer(h,IDC_OW);d.top=d.bottom=integer(h,IDC_OH);}
   else if(d.omode==2){
    const double w=number(h,IDC_OW),v=number(h,IDC_OH);
    // A height of its own opens the padlock; a width moves both while it is closed.
    if(pct.locked&&lastEdit==IDC_OH&&std::abs(v-old.percent)>1e-4)pct.locked=0;
    d.percent=w;pct.height=pct.locked?w:v;
   }
   if(renderEdited)clampRender();followShape(fullBefore);auto p=plan();d.fullW=p.expanded.w;d.fullH=p.expanded.h;d.left=p.margin.left;d.right=p.margin.right;d.top=p.margin.top;d.bottom=p.margin.bottom;
  }catch(...){d=old;optics=previous;pct=oldPct;throw;}
 }
 static std::wstring mm(double v){std::wostringstream o;o.imbue(std::locale::classic());o<<std::fixed<<std::setprecision(2)<<v<<L" mm";return o.str();}
 static std::wstring zoomText(double v){if(!std::isfinite(v)||v<=0)return L"-";std::wostringstream o;o.imbue(std::locale::classic());o<<std::fixed<<std::setprecision(4)<<v<<L"x";return o.str();}
 double filmWidth(CameraObject* c,TimeValue t){auto k=kind(c);if(k==CameraKind::Standard)return GetCOREInterface()->GetRendApertureWidth();if(k==CameraKind::Unknown)throw std::runtime_error("Unsupported camera");return LocalCamera(c).filmMM(t);}
 double originalFilm(CameraObject* c,TimeValue t){if(kind(c)==CameraKind::Standard){if(cameraSettings.filmApplied&&optics.oldFilm>0)return optics.oldFilm;return filmWidth(c,t);}return LocalCamera(c).originalFilmMM(t);}
 void refresh(HWND h){
  if(!h)return;updateSceneControls(h);auto p=plan();std::wostringstream s;s<<L"Full: "<<p.expanded.w<<L" x "<<p.expanded.h;SetDlgItemTextW(h,IDC_RESULT,s.str().c_str());
  try{
   auto* i=GetCOREInterface();auto* c=baseCamera(selected());auto t=i->GetTime();auto k=kind(c);
   SetDlgItemTextW(h,IDC_CAMERA_TYPE,kindName(k));double film=filmWidth(c,t),origFilm=originalFilm(c,t);
   SetDlgItemTextW(h,IDC_CURRENT_FILM,mm(film).c_str());
   if(!cameraSettings.overrideFilm){bool old=writing;writing=true;put(h,IDC_FILM,film);writing=old;}
   LocalCamera local(c);double f=k==CameraKind::Standard?c->GetFOV(t):local.projectionFov(t);
   if(k==CameraKind::Standard){if(auto* g=dynamic_cast<GenCamera*>(c))if(auto* l=dynamic_cast<LiveFov*>(g->GetFOVControl())){Interval v=FOREVER;f=l->original(t,v);}}
   else if(d.applied&&optics.appliedGate>0)f=2*std::atan(std::tan(f/2)/optics.appliedGate);
   double nominal=local.nominalLensMM(t);
   SetDlgItemTextW(h,IDC_ORIG_LENS_LABEL,k!=CameraKind::Standard&&nominal<=0?L"Original equiv.":L"Original lens:");
   SetDlgItemTextW(h,IDC_ORIGINAL_LENS,mm(nominal>0?nominal:focalFromFov(origFilm,f)).c_str());
   SetDlgItemTextW(h,IDC_ORIGINAL_ZOOM,zoomText(local.originalZoom(t)).c_str());
   SetDlgItemTextW(h,IDC_EXTENDED_ZOOM,IsEnabled()&&!cameraSettings.baked&&d.applied?zoomText(local.currentZoom(t)).c_str():L"-");
   double targetFilm=cameraSettings.overrideFilm?optics.film:origFilm;
   SetDlgItemTextW(h,IDC_EXTENDED_LENS,IsEnabled()&&!cameraSettings.baked?mm(expandedFocal(focalFromFov(targetFilm,f),p)).c_str():L"-");
  }catch(...){SetDlgItemTextW(h,IDC_CURRENT_FILM,L"-");SetDlgItemTextW(h,IDC_ORIGINAL_LENS,L"-");SetDlgItemTextW(h,IDC_EXTENDED_LENS,L"-");SetDlgItemTextW(h,IDC_ORIGINAL_ZOOM,L"-");SetDlgItemTextW(h,IDC_EXTENDED_ZOOM,L"-");}
 }
 void commitFields(HWND h,bool copy=false){
  KillTimer(h,kUpdateTimer);dirty=false;
  try{
   const int beforeW=d.pw,beforeH=d.ph;const double beforePar=d.par;
   readFields(h);SetSaveRequiredFlag(TRUE);
   const bool plateChanged=d.pw!=beforeW||d.ph!=beforeH||std::abs(d.par-beforePar)>1e-9;
   if(d.omode==2){writing=true;if(lastEdit!=IDC_OH)put(h,IDC_OH,pct.height);writing=false;InvalidateRect(GetDlgItem(h,IDC_PERCENT_LOCK),nullptr,TRUE);}
   if(d.omode==0){writing=true;put(h,IDC_OW,d.fullW);put(h,IDC_OH,d.fullH);writing=false;}
   auto p=plan();renderFields(h);SendDlgItemMessageW(h,IDC_PRESET,CB_SETCURSEL,matchingPreset(),0);lastEdit=0;
   if(copy){clipboard(h,nukeNodes(plan(),cameraName()));refresh(h);status(h,L"Nuke nodes copied");return;}
   if(IsEnabled()&&!cameraSettings.baked){apply();status(h,L"Camera + render synced");}else{status(h,cameraSettings.baked?L"Baked":L"Modifier off");redrawGuide();}
   if(plateChanged){sharePlate();redrawGuide();}
   refresh(h);
  }catch(const std::exception& e){status(h,wide(e.what()).c_str());try{refresh(h);}catch(...){}redrawGuide();}
 }
 void changeMode(HWND h,int mode){
  if(mode==d.omode)return;KillTimer(h,kUpdateTimer);dirty=false;
  try{readFields(h);auto p=plan();d.omode=mode;if(mode==1){d.left=d.right=(p.margin.left+p.margin.right+1)/2;d.top=d.bottom=(p.margin.top+p.margin.bottom+1)/2;}if(mode==2){
   // Nothing is lost coming from Size or Pixels: an uneven overscan opens the padlock.
   d.percent=100.0*(double(p.expanded.w)/p.plate.w-1);pct.locked=isEvenPercent(p.plate,p.expanded,d.percent)?1:0;
   pct.height=pct.locked?d.percent:100.0*(double(p.expanded.h)/p.plate.h-1);}followShape(p.expanded);lastEdit=0;writing=true;configureOverscanSpinners(h);updateFields(h);commitFields(h);}catch(const std::exception& e){status(h,wide(e.what()).c_str());}
 }
 void preset(HWND h){
  int j=int(SendDlgItemMessageW(h,IDC_PRESET,CB_GETCURSEL,0,0));if(j<=0||j>=int(sizeof(presets)/sizeof(presets[0])))return;
  KillTimer(h,kUpdateTimer);dirty=false;
  const Size before=fullSize();auto q=presets[j];d.pw=q.w;d.ph=q.h;d.par=1;
  if(d.omode==0){d.fullW=d.pw+d.left+d.right;d.fullH=d.ph+d.top+d.bottom;}
  if(q.film>0)optics.film=q.film;
  followShape(before);lastEdit=0;try{updateFields(h);commitFields(h);sharePlate();redrawGuide();}catch(const std::exception& e){status(h,wide(e.what()).c_str());}
 }
 INode* selected(){auto* i=GetCOREInterface();if(i->GetSelNodeCount()==1){auto* n=i->GetSelNode(0);if(findModifier(n,this)==this)return n;}auto* n=ownerNode(i->GetRootNode(),this);if(!n)throw std::runtime_error("Camera not found");return n;}
 static bool isStandard(CameraObject* c){return kind(c)==CameraKind::Standard;}
 CameraObject* checkedCamera(INode* n){
  auto* c=baseCamera(n);if(kind(c)==CameraKind::Unknown)throw std::runtime_error("Unsupported camera type");
  if(c->IsOrtho())throw std::runtime_error("Perspective camera required");
  auto* ip=GetCOREInterface();
  if(uses(ip->GetRootNode(),c,this,false)!=1||uses(ip->GetRootNode(),c,this,true)!=1)throw std::runtime_error("Instanced camera unsupported");
  return c;
 }
 void setBaseOutput(HWND h){
  if(auto* i7=GetCOREInterface7();i7&&i7->IsRenderActive())throw std::runtime_error("Render in progress");
  auto p=plan();auto* ip=GetCOREInterface();commitRenderDialog();
  // While any camera's overscan output is active, only record the scene base.
  const bool active=optics.outputApplied||otherOutput();
  if(!active){
   ip->SetRendPixelAspect(float(p.pixelAspect));ip->SetRendWidth(p.plate.w);ip->SetRendHeight(p.plate.h);
   if(ip->GetRendWidth()!=p.plate.w||ip->GetRendHeight()!=p.plate.h){ip->SetRendHeight(p.plate.h);ip->SetRendWidth(p.plate.w);}
   if(ip->GetRendWidth()!=p.plate.w||ip->GetRendHeight()!=p.plate.h||std::abs(ip->GetRendPixelAspect()-p.pixelAspect)>1e-5)throw std::runtime_error("Max output lock: check Render Setup");
   noteWrite();
  }
  shareBase(p.plate.w,p.plate.h,float(p.pixelAspect));
  syncRenderDialog();snapshot();SetSaveRequiredFlag(TRUE);status(h,active?L"Plate saved as scene base output":L"Plate set in Render Setup");
 }
 void setOutput(const Plan& p){
  auto* ip=GetCOREInterface();
  if(!optics.outputApplied){
   // One scene base: take it over from the camera that currently drives Render Setup,
   // or capture Render Setup when no overscan output is active (first camera on).
   OverscanMod* previous=nullptr;
   for(auto* m:sceneMods())if(m!=this&&m->optics.outputApplied){if(!previous)previous=m;m->optics.outputApplied=0;}
   if(previous&&previous->d.oldW>0)shareBase(previous->d.oldW,previous->d.oldH,previous->d.oldPar);
   else shareBase(ip->GetRendWidth(),ip->GetRendHeight(),ip->GetRendPixelAspect());
   optics.outputApplied=1;
  }
  if(ip->GetRendWidth()!=p.render.w)ip->SetRendWidth(p.render.w);if(ip->GetRendHeight()!=p.render.h)ip->SetRendHeight(p.render.h);if(std::abs(ip->GetRendPixelAspect()-p.pixelAspect)>1e-6)ip->SetRendPixelAspect(float(p.pixelAspect));
  // Verify after both axes are set; Max may enforce an output aspect lock.
  if(ip->GetRendWidth()!=p.render.w||ip->GetRendHeight()!=p.render.h){ip->SetRendHeight(p.render.h);ip->SetRendWidth(p.render.w);}
  d.appliedW=ip->GetRendWidth();d.appliedH=ip->GetRendHeight();d.appliedPar=ip->GetRendPixelAspect();noteWrite();
 }
 // takeOutput=false: update this camera's lens only, unless it already drives Render Setup.
 void apply(bool commitDialog=true,bool takeOutput=true){
  if(syncing||!IsEnabled()||cameraSettings.baked)return;
  if(auto* i7=GetCOREInterface7();i7&&i7->IsRenderActive())throw std::runtime_error("Render in progress");
  struct Guard{bool& b;Guard(bool& x):b(x){b=true;}~Guard(){b=false;}} guard(syncing);
  auto* ip=GetCOREInterface();auto p=plan();auto* n=selected();auto* c=checkedCamera(n);auto t=ip->GetTime();auto k=kind(c);
  if(!p.centered())throw std::runtime_error("Use equal margins on opposite edges");
  if(commitDialog)commitRenderDialog();
  const int beforeW=ip->GetRendWidth(),beforeH=ip->GetRendHeight();
  const float beforePar=ip->GetRendPixelAspect(),beforeFilm=ip->GetRendApertureWidth();
  double gate=p.horizontalGateMultiplier();
  if(!d.applied){d.oldFov=c->GetFOV(t);optics.oldFilm=filmWidth(c,t);}
  if(k==CameraKind::Standard){
   auto* g=dynamic_cast<GenCamera*>(c);if(!g)throw std::runtime_error("Camera FOV controller unavailable");
   auto* live=dynamic_cast<LiveFov*>(g->GetFOVControl());
   if(!live&&d.applied&&std::abs(c->GetFOV(t)-d.appliedFov)<1e-5&&d.oldFov>0){SuspendAnimate();AnimateOff();c->SetFOV(t,d.oldFov);ResumeAnimate();}
   if(!live){auto* original=g->GetFOVControl();live=new LiveFov;live->fallback=c->GetFOV(t);
    if(!original){original=NewDefaultFloatController();if(!original){live->DeleteThis();throw std::runtime_error("Cannot create original FOV controller");}float f=live->fallback;SuspendAnimate();AnimateOff();original->SetValue(0,&f);ResumeAnimate();}
    live->attach(original);live->assigning=true;
    if(!g->SetFOVControl(live)){live->DeleteThis();throw std::runtime_error("Camera rejected FOV controller");}live->assigning=false;
   }
   live->factor(gate);
   if(cameraSettings.overrideFilm){
    if(!cameraSettings.filmApplied)optics.oldFilm=ip->GetRendApertureWidth();
    ip->SetRendApertureWidth(float(optics.film));cameraSettings.filmApplied=1;
   }else if(cameraSettings.filmApplied){if(std::abs(ip->GetRendApertureWidth()-optics.appliedFilm)<1e-4)ip->SetRendApertureWidth(float(optics.oldFilm));cameraSettings.filmApplied=0;}
   optics.appliedFilm=ip->GetRendApertureWidth();
  }else{
   LocalCamera local(c);bool specify=local.explicitFov(t);
   // Specify FOV was switched while the overscan was on: give the unused track back and drive the other one.
   if(local.wrongTrack(t)){detachLive(local.fov);detachLive(local.zoom);detachLive(local.film);cameraSettings.filmApplied=0;c->NotifyDependents(FOREVER,PART_ALL,REFMSG_CHANGE);}
   Slot projection=specify?local.fov:local.zoom;
   if(!projection||!projection.animatable())throw std::runtime_error("Camera projection track unavailable");
   if(cameraSettings.overrideFilm&&!local.film)throw std::runtime_error("Film width override unavailable");
   if(cameraSettings.overrideFilm&&local.film.controller()&&local.film.controller()->IsAnimated())throw std::runtime_error("Animated sensor override unsupported");
   if(cameraSettings.overrideFilm&&!local.film.animatable())throw std::runtime_error("Film width track unavailable");
   // Zoom is a projection crop; inverse gate changes projection without changing DOF/lens animation.
   double originalFov=local.projectionFov(t);if(projection.live()&&d.applied)originalFov=2*std::atan(std::tan(originalFov/2)/optics.appliedGate);
   double original=local.originalFilmMM(t),target=cameraSettings.overrideFilm?optics.film:original;
   try{
    if(cameraSettings.overrideFilm){assignLive(local.film,t,target/original,true);cameraSettings.filmApplied=1;}
    else if(local.film.live()){detachLive(local.film);cameraSettings.filmApplied=0;}
    assignLive(projection,t,specify?gate:projectionZoomMultiplier(original,target,gate),!specify);
    assignShift(local,t,gate);
    c->NotifyDependents(FOREVER,PART_ALL,REFMSG_CHANGE);
    double actual=local.filmMM(t);if(std::abs(actual-target)>0.01)throw std::runtime_error("Camera rejected film width");
    // Verify the actual perspective after the parameter change whenever the camera reports a valid FOV.
    double expected=2*std::atan(std::tan(originalFov/2)*gate);
    double actualFov=local.projectionFov(t);
    if(originalFov>0.001&&originalFov<3.13&&std::abs(actualFov-expected)>0.002)throw std::runtime_error("Camera FOV did not match overscan");
    optics.appliedFilm=actual;
   }catch(...){try{detachLive(local.fov);detachLive(local.zoom);detachLive(local.film);detachShift(local);}catch(...){}cameraSettings.filmApplied=0;d.applied=0;if(optics.outputApplied)try{restore(n,true,false);}catch(...){}throw;}
  }
  d.applied=1;optics.appliedGate=gate;
  const bool writeOutput=takeOutput||optics.outputApplied;
  if(writeOutput)setOutput(p);c->NotifyDependents(FOREVER,PART_ALL,REFMSG_CHANGE);d.appliedFov=c->GetFOV(t);
  auto b=p.plateInRender;d.gx0=b.x0/p.render.w;d.gy0=b.y0/p.render.h;d.gx1=b.x1/p.render.w;d.gy1=b.y1/p.render.h;
  // Only ask Max to repaint Render Setup when we actually changed a global setting.
  if(beforeW!=ip->GetRendWidth()||beforeH!=ip->GetRendHeight()||
     std::abs(beforePar-ip->GetRendPixelAspect())>1e-6||std::abs(beforeFilm-ip->GetRendApertureWidth())>1e-5)syncRenderDialog();
  snapshot();safeFrame(n);redrawGuide();
  if(writeOutput&&(d.appliedW!=p.render.w||d.appliedH!=p.render.h||std::abs(d.appliedPar-p.pixelAspect)>1e-5))throw std::runtime_error("Max output lock: check Render Setup");
 }
 void restore(INode* n=nullptr,bool detach=true,bool handOver=true){
  if(!d.applied&&!optics.outputApplied)return;
  auto* ip=GetCOREInterface();if(!n)n=selected();auto* c=baseCamera(n);if(!c)return;
  if(isStandard(c)){
   auto* g=dynamic_cast<GenCamera*>(c);auto* live=g?dynamic_cast<LiveFov*>(g->GetFOVControl()):nullptr;
   if(live){live->factor(1);if(detach&&live->source()){auto* original=live->source();bool locked=original->TestAFlag(A_LOCK_TARGET);original->SetAFlag(A_LOCK_TARGET);bool ok=g->SetFOVControl(original)!=FALSE;if(!locked)original->ClearAFlag(A_LOCK_TARGET);if(!ok)throw std::runtime_error("Original FOV controller restore failed");}}
   else if(d.applied&&std::abs(c->GetFOV(ip->GetTime())-d.appliedFov)<1e-5){SuspendAnimate();AnimateOff();c->SetFOV(ip->GetTime(),d.oldFov);ResumeAnimate();}
   if(cameraSettings.filmApplied&&optics.oldFilm>0&&std::abs(ip->GetRendApertureWidth()-optics.appliedFilm)<1e-4)ip->SetRendApertureWidth(float(optics.oldFilm));
  }else{LocalCamera local(c);detachLive(local.fov);detachLive(local.zoom);detachLive(local.film);detachShift(local);}
  // If this camera drove Render Setup and another camera's overscan is still on,
  // hand the output to it; the scene base is only restored when the last one turns off.
  if(optics.outputApplied&&handOver){
   for(auto* m:sceneMods()){
    if(m==this||!m->IsEnabled()||m->cameraSettings.baked||!m->d.applied)continue;
    try{m->apply(false,true);}catch(...){}
    if(!optics.outputApplied)break;
   }
  }
  if(optics.outputApplied&&ip->GetRendWidth()==d.appliedW&&ip->GetRendHeight()==d.appliedH&&d.oldW>0&&d.oldH>0){ip->SetRendPixelAspect(d.oldPar);ip->SetRendWidth(d.oldW);ip->SetRendHeight(d.oldH);if(ip->GetRendWidth()!=d.oldW||ip->GetRendHeight()!=d.oldH){ip->SetRendHeight(d.oldH);ip->SetRendWidth(d.oldW);}noteWrite();}
  cameraSettings.filmApplied=0;d.applied=0;optics.outputApplied=0;c->NotifyDependents(FOREVER,PART_ALL,REFMSG_CHANGE);syncRenderDialog();snapshot();redrawGuide();
 }
 void EnableMod() override{
  if(cameraSettings.baked){if(panel)status(panel,L"Baked - remove modifier");return;}
  Modifier::EnableMod();try{initDefaults();apply();if(panel){refresh(panel);status(panel,L"Camera + render synced");}}catch(const std::exception& e){if(panel)status(panel,wide(e.what()).c_str());}
 }
 void DisableMod() override{
  Modifier::DisableMod();try{restore();if(panel){refresh(panel);status(panel,L"Modifier off - original restored");}}catch(const std::exception& e){if(panel)status(panel,wide(e.what()).c_str());}
 }
 Control* sampleTrack(LiveFov* live){
  auto* i=GetCOREInterface();auto* baked=NewDefaultFloatController();if(!baked)throw std::runtime_error("Cannot create native controller");
  auto range=i->GetAnimRange();auto step=GetTicksPerFrame();auto start=range.Start(),end=range.End();
  SuspendAnimate();
  if(live->IsAnimated()){AnimateOn();for(TimeValue t=start;;){float v=0;Interval valid=FOREVER;live->GetValue(t,&v,valid);baked->SetValue(t,&v,TRUE,CTRL_ABSOLUTE);if(t==end)break;t=std::min(end,t+step);}}
  else{AnimateOff();float v=0;Interval valid=FOREVER;live->GetValue(i->GetTime(),&v,valid);baked->SetValue(0,&v,TRUE,CTRL_ABSOLUTE);}
  ResumeAnimate();return baked;
 }
 void bake(HWND h){
  if(!IsEnabled()||cameraSettings.baked)throw std::runtime_error("Enable modifier before baking");
  if(MessageBoxW(h,L"Bake camera keys, render output and film override (if enabled)? The modifier will turn off.",L"Bake All",MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)!=IDYES)return;
  apply();auto* c=checkedCamera(selected());
  if(isStandard(c)){auto* g=dynamic_cast<GenCamera*>(c);auto* live=g?dynamic_cast<LiveFov*>(g->GetFOVControl()):nullptr;if(!live)throw std::runtime_error("Live FOV not installed");auto* baked=sampleTrack(live);if(!g->SetFOVControl(baked)){baked->DeleteThis();throw std::runtime_error("Camera rejected baked controller");}}
  else{LocalCamera local(c);for(auto slot:{local.fov,local.zoom,local.film,local.shiftX,local.shiftY})if(auto* live=slot.live()){auto* baked=sampleTrack(live);if(!slot.assign(baked)){baked->DeleteThis();throw std::runtime_error("Camera rejected baked track");}}}
  d.applied=0;optics.outputApplied=0;cameraSettings.filmApplied=0;cameraSettings.baked=1;Modifier::DisableMod();c->NotifyDependents(FOREVER,PART_ALL,REFMSG_CHANGE);snapshot();redrawGuide();refresh(h);SetSaveRequiredFlag(TRUE);status(h,L"Baked. Remove modifier to share.");
 }
 void poll(HWND h){
  if(!ip||dirty||syncing||writing)return;
  // No forced CommitRenderDialogParameters in the timer: it flushes renderer UI
  // and interrupts the native move/resize loop even when nothing has changed.
  if(interactiveGuiBusy()||editingNumber(h)){pendingOutput=false;return;}
  if(auto* i7=GetCOREInterface7();i7&&i7->IsRenderActive())return;
  updateSceneControls(h);
  try{
   // Only the camera that currently drives Render Setup listens to it. Others keep
   // their own render settings, and changes written by any Overscan modifier
   // (another camera turning on/off, base restore) are never adopted as manual edits.
   const bool live=syncFromRenderSetup&&IsEnabled()&&!cameraSettings.baked&&optics.outputApplied;
   const int w=ip->GetRendWidth(),height=ip->GetRendHeight();const double par=ip->GetRendPixelAspect();
   bool changed=w!=seenW||height!=seenH||std::abs(par-seenPar)>1e-6;
   if(changed&&(!live||isPluginWrite(w,height,par))){seenW=w;seenH=height;seenPar=par;pendingOutput=false;changed=false;}
   if(changed){
    // Wait for two consecutive identical reads: don't rewrite a partially edited
    // output size or an intermediate value when both dimensions are changing.
    if(!pendingOutput||w!=pendingW||height!=pendingH||std::abs(par-pendingPar)>1e-6){
     pendingW=w;pendingH=height;pendingPar=par;pendingOutput=true;return;
    }
    pendingOutput=false;
    const bool parChanged=std::abs(d.par-par)>1e-9;
    d.rmode=3;d.renderValue=w;optics.exactHeight=height;d.par=par;clampRender();
    lastEdit=0;updateFields(h);
    try{apply(false);status(h,L"Synced from Render Setup");}catch(const std::exception& e){snapshot();status(h,wide(e.what()).c_str());}
    if(parChanged)sharePlate();
    refresh(h);SetSaveRequiredFlag(TRUE);return;
   }
   pendingOutput=false;
   // The original camera animation is evaluated by its own live controller,
   // independent of the UI. Update labels only when optics actually change.
   auto* c=baseCamera(selected());if(!c)return;
   auto t=ip->GetTime();double film=filmWidth(c,t);
   LocalCamera local(c);
   if(IsEnabled()&&!cameraSettings.baked&&d.applied&&local.wrongTrack(t)){
    try{apply(false,false);status(h,L"Camera + render synced");}catch(const std::exception& e){snapshot();status(h,wide(e.what()).c_str());}
    refresh(h);return;
   }
   double fov=kind(c)==CameraKind::Standard?c->GetFOV(t):local.projectionFov(t);
   double lens=local.nominalLensMM(t),zoom=local.currentZoom(t),originalZoom=local.originalZoom(t);
   if(std::abs(film-seenFilm)>1e-4||std::abs(fov-seenFov)>1e-7||std::abs(lens-seenLens)>1e-5||std::abs(zoom-seenZoom)>1e-6||std::abs(originalZoom-seenOriginalZoom)>1e-6){seenFilm=film;seenFov=fov;seenLens=lens;seenZoom=zoom;seenOriginalZoom=originalZoom;refresh(h);}
  }catch(...){snapshot();}
 }
 static INT_PTR CALLBACK dialog(HWND h,UINT msg,WPARAM wp,LPARAM lp){
  auto* m=reinterpret_cast<OverscanMod*>(GetWindowLongPtrW(h,GWLP_USERDATA));
  if(msg==WM_INITDIALOG){
   m=reinterpret_cast<OverscanMod*>(lp);SetWindowLongPtrW(h,GWLP_USERDATA,lp);
   m->writing=true;
   for(const auto& p:presets)SendDlgItemMessageW(h,IDC_PRESET,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(p.name));
   m->configureSpinners(h);m->captureLayout(h);m->updateFields(h);try{m->refresh(h);}catch(...){}SetTimer(h,kPollTimer,500,nullptr);return TRUE;
  }
  if(!m)return FALSE;
  if(msg==WM_SIZE){m->layout(h);return FALSE;}
  if(msg==WM_CTLCOLORSTATIC&&reinterpret_cast<HWND>(lp)==GetDlgItem(h,IDC_EXTENDED_LENS)){SetTextColor(reinterpret_cast<HDC>(wp),RGB(103,204,212));SetBkMode(reinterpret_cast<HDC>(wp),TRANSPARENT);return reinterpret_cast<INT_PTR>(GetStockObject(NULL_BRUSH));}
  if(msg==WM_DRAWITEM&&wp>=IDC_MODE_FULL&&wp<=IDC_MODE_PERCENT){m->drawMode(*reinterpret_cast<DRAWITEMSTRUCT*>(lp));return TRUE;}
  if(msg==WM_DRAWITEM&&wp==IDC_PERCENT_LOCK){m->drawLock(*reinterpret_cast<DRAWITEMSTRUCT*>(lp));return TRUE;}
  if(msg==WM_DESTROY){KillTimer(h,kPollTimer);KillTimer(h,kUpdateTimer);m->releaseKeys();return FALSE;}
  if(msg==WM_TIMER&&wp==kPollTimer){m->poll(h);return TRUE;}
  if(msg==WM_TIMER&&wp==kUpdateTimer){if(m->dirty)m->commitFields(h);else KillTimer(h,kUpdateTimer);return TRUE;}
  if(m->writing)return FALSE;
  if(msg==WM_CUSTEDIT_ENTER&&isNumeric(LOWORD(wp))){
   int id=LOWORD(wp);m->lastEdit=id;m->commitFields(h);selectNumber(h,id);return TRUE;
  }
  if(msg==CC_SPINNER_CHANGE||msg==CC_SPINNER_BUTTONUP){
   int index=LOWORD(wp)-IDC_SPIN_PW;if(index<0||index>=9)return FALSE;
   if(msg==CC_SPINNER_CHANGE){m->lastEdit=editIds[index];m->commitFields(h);}
   return TRUE;
  }
  if(msg!=WM_COMMAND)return FALSE;
  const int id=LOWORD(wp),code=HIWORD(wp);
  if(isNumeric(id))return FALSE; // Max's CustEdit owns keyboard accelerators and Enter.
  if(id==IDC_PRESET&&code==CBN_SELCHANGE){m->preset(h);return TRUE;}
  if(code!=BN_CLICKED)return FALSE;
  if(id>=IDC_MODE_FULL&&id<=IDC_MODE_PERCENT){m->changeMode(h,id-IDC_MODE_FULL);return TRUE;}
  if(id==IDC_PERCENT_LOCK){m->toggleLock(h);return TRUE;}
  if(id==IDC_PLUGIN_UPDATE){try{updater::launch(h,instance);}catch(const std::exception& e){m->status(h,wide(e.what()).c_str());}return TRUE;}
  if(id>=IDC_LABEL_RENDER&&id<=IDC_LABEL_PLATE){int bit=1<<(id-IDC_LABEL_RENDER);if(IsDlgButtonChecked(h,id)==BST_CHECKED)m->optics.labelFlags|=bit;else m->optics.labelFlags&=~bit;SetSaveRequiredFlag(TRUE);redrawGuide();return TRUE;}
  if(id==IDC_LABEL_SCALE){if(IsDlgButtonChecked(h,id)==BST_CHECKED)m->optics.labelFlags|=16;else m->optics.labelFlags&=~16;SetSaveRequiredFlag(TRUE);redrawGuide();return TRUE;}
  if(id==IDC_LABEL_WARN){if(IsDlgButtonChecked(h,id)==BST_CHECKED)m->optics.labelFlags|=8;else m->optics.labelFlags&=~8;SetSaveRequiredFlag(TRUE);redrawGuide();return TRUE;}
  if(id==IDC_GUIDE){m->d.show=IsDlgButtonChecked(h,id)==BST_CHECKED;SetSaveRequiredFlag(TRUE);redrawGuide();return TRUE;}
  if(id==IDC_OVERRIDE_FILM){
   m->cameraSettings.overrideFilm=IsDlgButtonChecked(h,id)==BST_CHECKED;
   if(m->cameraSettings.overrideFilm){try{auto* c=baseCamera(m->selected());int j=m->matchingPreset();m->optics.film=presets[j].film>0?presets[j].film:m->filmWidth(c,GetCOREInterface()->GetTime());}catch(...){}m->writing=true;m->put(h,IDC_FILM,m->optics.film);m->writing=false;}
   m->enableFilm(h);m->commitFields(h);return TRUE;
  }
  if(id==IDC_AUTO){m->syncFromRenderSetup=IsDlgButtonChecked(h,id)==BST_CHECKED;SetSaveRequiredFlag(TRUE);m->pendingOutput=false;m->status(h,m->syncFromRenderSetup?L"Render Setup sync on":L"Render Setup sync off");return TRUE;}
  if(id==IDC_MAKE_ACTIVE){try{m->makeActive(h);}catch(const std::exception& e){m->status(h,wide(e.what()).c_str());}m->updateSceneControls(h);return TRUE;}
  if(id==IDC_SET_BASE){try{m->setBaseOutput(h);}catch(const std::exception& e){m->status(h,wide(e.what()).c_str());}return TRUE;}
  if(id==IDC_COPY){m->commitFields(h,true);return TRUE;}
  if(id==IDC_APPLY){try{m->bake(h);}catch(const std::exception& e){m->status(h,wide(e.what()).c_str());}return TRUE;}
  return FALSE;
 }
 static INT_PTR CALLBACK aboutDialog(HWND h,UINT msg,WPARAM wp,LPARAM lp){
  if(msg==WM_INITDIALOG){SetWindowLongPtrW(h,GWLP_USERDATA,lp);return TRUE;}
  if(msg!=WM_COMMAND||HIWORD(wp)!=BN_CLICKED)return FALSE;
  auto* m=reinterpret_cast<OverscanMod*>(GetWindowLongPtrW(h,GWLP_USERDATA));
  if(LOWORD(wp)==IDC_GITHUB){ShellExecuteW(h,L"open",L"https://github.com/javibravo-vfx/OverscanModifier-max",nullptr,nullptr,SW_SHOWNORMAL);return TRUE;}
  if(LOWORD(wp)==IDC_PLUGIN_UPDATE){try{updater::launch(h,instance);}catch(const std::exception& e){if(m&&m->panel)m->status(m->panel,wide(e.what()).c_str());}return TRUE;}
  return FALSE;
 }
 void BeginEditParams(IObjParam* p,ULONG f,Animatable* prev) override{Modifier::BeginEditParams(p,f,prev);ip=p;initDefaults();int dialogId=IDD_OVERSCAN;try{auto k=kind(baseCamera(selected()));if(k==CameraKind::Physical||k==CameraKind::VRay)dialogId=IDD_OVERSCAN_LOCAL;}catch(...){}panel=p->AddRollupPage(instance,MAKEINTRESOURCEW(dialogId),dialog,name,reinterpret_cast<LPARAM>(this));about=p->AddRollupPage(instance,MAKEINTRESOURCEW(IDD_ABOUT),aboutDialog,L"About",reinterpret_cast<LPARAM>(this),APPENDROLL_CLOSED);if(IsEnabled()&&!cameraSettings.baked){try{
    // Opening a camera's panel never takes Render Setup away from another camera.
    // Scenes saved before 0.1.17 have no lens shift compensation yet: apply it now.
    LocalCamera local(baseCamera(selected()));const bool addShift=d.applied&&(shiftMissing(local)||local.wrongTrack(p->GetTime()));
    if(!d.applied||addShift||(!optics.outputApplied&&!otherOutput())){apply(true,!otherOutput());refresh(panel);status(panel,shiftUnsupported(LocalCamera(baseCamera(selected())))?L"Lens shift is not compensated":L"Camera + render synced");}
    else if(optics.outputApplied){seenW=d.appliedW;seenH=d.appliedH;seenPar=d.appliedPar;}
    else{snapshot();status(panel,L"Lens synced; another camera drives Render Setup");}}catch(const std::exception& e){status(panel,wide(e.what()).c_str());}}redrawGuide();}
 void EndEditParams(IObjParam* p,ULONG f,Animatable* next) override{if(about){p->DeleteRollupPage(about);about=nullptr;}if(panel){KillTimer(panel,kPollTimer);KillTimer(panel,kUpdateTimer);if(dirty){try{readFields(panel);SetSaveRequiredFlag(TRUE);}catch(...){}dirty=false;}p->DeleteRollupPage(panel);}releaseKeys();panel=nullptr;ip=nullptr;Modifier::EndEditParams(p,f,next);}

};
OverscanMod* findModifier(INode* n,const OverscanMod* wanted){if(!n)return nullptr;Object* o=n->GetObjectRef();while(o&&o->SuperClassID()==GEN_DERIVOB_CLASS_ID){auto* d=static_cast<IDerivedObject*>(o);for(int k=0;k<d->NumModifiers();k++){auto* m=d->GetModifier(k);if(m&&isOverscanClass(m->ClassID())&&(!wanted||m==wanted))return static_cast<OverscanMod*>(m);}o=d->GetObjRef();}return nullptr;}
INode* ownerNode(INode* root,const OverscanMod* mod){if(!root)return nullptr;if(findModifier(root,mod))return root;for(int j=0;j<root->NumberOfChildren();++j)if(auto* n=ownerNode(root->GetChildNode(j),mod))return n;return nullptr;}
void collectMods(INode* root,std::vector<OverscanMod*>& out){if(!root)return;if(auto* m=findModifier(root))out.push_back(m);for(int j=0;j<root->NumberOfChildren();++j)collectMods(root->GetChildNode(j),out);}
// Before a render: warn (without stopping it) when the camera in the active viewport
// has overscan applied but Render Setup holds another camera's output.
void preRender(void*,NotifyInfo*){
 try{
  auto* ip=GetCOREInterface();if(!ip)return;
  auto& v=ip->GetActiveViewExp();if(v.GetViewType()!=VIEW_CAMERA)return;
  auto* n=v.GetViewCamera();auto* m=findModifier(n);
  if(!m||!m->IsEnabled()||m->cameraSettings.baked||!m->d.applied||!(m->optics.labelFlags&8)||m->outputMatches())return;
  auto p=m->plan();
  std::wstring msg=L"Overscan: camera '"+std::wstring(n->GetName())+L"' is NOT the active output. Render Setup "+std::to_wstring(ip->GetRendWidth())+L" x "+std::to_wstring(ip->GetRendHeight())+L", camera needs "+std::to_wstring(p.render.w)+L" x "+std::to_wstring(p.render.h)+L". Use MAKE ACTIVE OUTPUT.";
  if(auto* log=ip->Log())log->LogEntry(SYSLOG_WARN,FALSE,const_cast<MCHAR*>(name),const_cast<MCHAR*>(L"%s"),msg.c_str());
  ip->DisplayTempPrompt(msg.c_str(),15000);
 }catch(...){}
}
void modNotification(void*,NotifyInfo* info){
 if(!info)return;
#if OVERSCAN_MAX_YEAR>=2027
 auto* p=info->intcode==NOTIFY_PRE_MODIFIER_DELETED?GetNotifyParam<NOTIFY_PRE_MODIFIER_DELETED>(info):GetNotifyParam<NOTIFY_POST_MODIFIER_ADDED>(info);
#else
 auto* p=static_cast<NotifyModAddDelParam*>(info->callParam);
#endif
 if(!p)return;
 if(!p->mod||!isOverscanClass(p->mod->ClassID()))return;auto* m=static_cast<OverscanMod*>(p->mod);
 try{if(info->intcode==NOTIFY_PRE_MODIFIER_DELETED)m->restore(p->node,true);
 else if(info->intcode==NOTIFY_POST_MODIFIER_ADDED&&m->fresh&&m->IsEnabled()){m->initDefaults();m->apply();}}catch(...){}
}
class Guide final:public ViewportDisplayCallback{
public:
 BOOL Foreground() override{return TRUE;}
 void GetViewportRect(TimeValue,ViewExp* v,Rect* r) override{RECT q{};GetClientRect(v->GetHWnd(),&q);*r=q;}
 void Display(TimeValue t,ViewExp* v,int) override{
  try{
   if(!v||v->GetViewType()!=VIEW_CAMERA)return;
   auto* n=v->GetViewCamera();auto* m=findModifier(n);if(!m||!m->IsEnabled()||!m->d.show)return;
   auto* ip=GetCOREInterface();auto* camera=baseCamera(n);if(!camera)return;
   auto p=m->plan();auto& d=m->d;
   const bool outputMatches=ip->GetRendWidth()==p.render.w&&ip->GetRendHeight()==p.render.h&&std::abs(ip->GetRendPixelAspect()-p.pixelAspect)<1e-6;
   // Lens is compensated but Render Setup holds another camera's output.
   const bool inactive=d.applied&&!m->cameraSettings.baked&&!outputMatches;
   bool applied=d.applied&&outputMatches&&d.appliedW==p.render.w&&d.appliedH==p.render.h;
   auto* gw=v->getGW();if(!gw)return;RECT q{};GetClientRect(v->GetHWnd(),&q);if(q.right<10||q.bottom<10)return;
   double a=double(p.render.w)*p.pixelAspect/p.render.h;
   double w=std::min(double(q.right),q.bottom*a),h=w/a,x=(q.right-w)/2,y=(q.bottom-h)/2;
   auto point=[&](double xx,double yy){return IPoint3(int(std::lround(x+w*xx)),int(std::lround(y+h*(1-yy))),0);};
   auto box=[&](double l,double b,double r,double top){IPoint3 pts[4]={point(l,b),point(r,b),point(r,top),point(l,top)};gw->wPolyline(4,pts,nullptr,TRUE,nullptr);};
   auto old=gw->getRndLimits();gw->setRndLimits(GW_WIREFRAME);
   gw->setColor(LINE_COLOR,0.9f,0.72f,0.25f);box(0.002,0.002,0.998,0.998);
   auto b=p.plateInRender;applied=applied&&std::abs(d.gx0-b.x0/p.render.w)<1e-6&&std::abs(d.gy0-b.y0/p.render.h)<1e-6&&std::abs(d.gx1-b.x1/p.render.w)<1e-6&&std::abs(d.gy1-b.y1/p.render.h)<1e-6;gw->setColor(LINE_COLOR,0.25f,0.82f,0.93f);box(b.x0/p.render.w,b.y0/p.render.h,b.x1/p.render.w,b.y1/p.render.h);
   std::wstring plate=L"Plate "+std::to_wstring(p.plate.w)+L" x "+std::to_wstring(p.plate.h);
   std::wstring full=L"Overscan "+std::to_wstring(p.expanded.w)+L" x "+std::to_wstring(p.expanded.h);
   std::wstring render=std::to_wstring(p.render.w)+L" x "+std::to_wstring(p.render.h);
   const int flags=m->optics.labelFlags;
   // Render scale relative to the full overscan size, only when it is not 100%.
   if((flags&16)&&std::abs(p.scale*100-100)>=0.005){
    std::wostringstream pct;pct.imbue(std::locale::classic());pct<<std::fixed<<std::setprecision(2)<<p.scale*100;
    std::wstring v=pct.str();while(!v.empty()&&v.back()==L'0')v.pop_back();if(!v.empty()&&v.back()==L'.')v.pop_back();
    render+=L" ("+v+L"%)";
   }
   if(!applied&&!inactive)render+=L" (preview)";
   const auto originalSize=gw->GetTextPointSize();const auto originalWeight=gw->GetTextWeight();
   auto label=[&](const std::wstring& text,double xx,double yy,int align,bool centerY){
    SIZE extent{};gw->getTextExtents(text.c_str(),&extent);
    int px=int(xx)-(align==1?int(extent.cx)/2:align==2?int(extent.cx):0);
    int py=int(yy)-(centerY?int(extent.cy)/2:0);
    IPoint3 tpos(std::max(2,px),std::max(2,py),0);gw->wText(&tpos,text.c_str());
   };
   if(flags&1){gw->SetTextPointSize(12);gw->SetTextWeight(400);gw->setColor(TEXT_COLOR,0.96f,0.96f,0.96f);SIZE extent{};gw->getTextExtents(render.c_str(),&extent);label(render,x+w/2.0,y+extent.cy+5,1,false);}
   gw->SetTextPointSize(11);gw->SetTextWeight(400);
   if(flags&2){gw->setColor(TEXT_COLOR,0.9f,0.72f,0.25f);const auto edge=point(0.998,0.002);constexpr int inset=6;label(full,edge.x-inset,edge.y-inset,2,false);}
   if(flags&4){gw->setColor(TEXT_COLOR,0.25f,0.82f,0.93f);auto inner=point(b.x0/p.render.w,b.y1/p.render.h);SIZE extent{};gw->getTextExtents(plate.c_str(),&extent);label(plate,inner.x+6,inner.y+extent.cy+6,0,false);}
   if((flags&8)&&LocalCamera(camera).breathing(t)){
    // Same size as the render label, bold orange, centered along the bottom.
    const std::wstring warn=L"LENS BREATHING ON";
    gw->SetTextPointSize(12);gw->SetTextWeight(700);gw->setColor(TEXT_COLOR,1.0f,0.55f,0.1f);
    label(warn,x+w/2.0,y+h-6,1,false);
   }
   if(inactive&&(flags&8)){
    // Twice the render label size, safe-frame yellow, centered in the frame.
    const std::wstring warn=L"NOT ACTIVE OUTPUT";
    gw->SetTextPointSize(24);gw->SetTextWeight(700);gw->setColor(TEXT_COLOR,0.9f,0.72f,0.25f);
    label(warn,x+w/2.0,y+h/2.0,1,true);
   }
   gw->SetTextPointSize(originalSize);gw->SetTextWeight(originalWeight);
   gw->setRndLimits(old);
  }catch(...){}
 }
} guide;
void redrawGuide(){auto* i=GetCOREInterface();if(i){i->NotifyViewportDisplayCallbackChanged(FALSE,&guide);i->RedrawViews(i->GetTime());}}
class Desc final:public ClassDesc{
 bool vray;
public:
 explicit Desc(bool v=false):vray(v){}
 int IsPublic() override{return vray?1:0;} // Keep legacy class ID registered for existing scenes.
 void* Create(BOOL) override{return new OverscanMod(vray);}
 const MCHAR* ClassName() override{return vray?name:L"Overscan Modifier (Legacy)";}
 const MCHAR* NonLocalizedClassName() override{return ClassName();}
 SClass_ID SuperClassID() override{return OSM_CLASS_ID;}
 Class_ID ClassID() override{return vray?kVRayClass:kClass;}
 const MCHAR* Category() override{return L"VFX";}
} desc,vrayDesc(true);
// Native fallback when a third-party camera is omitted by the Modifier List.
// Use Max's own applicability and stack API; never bypass an invalid input type.
class AddCameraUtility final:public UtilityObj{
 HWND panel=nullptr;
 static INT_PTR CALLBACK dialog(HWND h,UINT msg,WPARAM wp,LPARAM){
  if(msg!=WM_COMMAND||LOWORD(wp)!=IDC_ADD_CAMERA||HIWORD(wp)!=BN_CLICKED)return FALSE;
  auto status=[&](const wchar_t* s){SetDlgItemTextW(h,IDC_ADD_STATUS,s);};
  auto* ip=GetCOREInterface8();
  if(!ip||ip->GetSelNodeCount()!=1){status(L"Select one camera.");return TRUE;}
  auto* n=ip->GetSelNode(0);auto* c=baseCamera(n);auto k=kind(c);
  if(k==CameraKind::Unknown||c->IsOrtho()){status(L"Select a supported perspective camera.");return TRUE;}
  if(uses(ip->GetRootNode(),c,nullptr,false)!=1){status(L"Instanced cameras unsupported.");return TRUE;}
  if(findModifier(n)){status(L"Overscan already in stack.");return TRUE;}
  if(ip->IsRenderActive()){status(L"Render in progress.");return TRUE;}
  for(bool variant:{true,false}){
   auto* m=new OverscanMod(variant);
   if(!ip->IsValidModifier(*n,*m)){m->DeleteThis();continue;}
   m->SetAFlag(A_LOCK_TARGET);
   const auto result=ip->AddModifier(*n,*m);
   const bool attached=findModifier(n,m)==m;
   m->ClearAFlag(A_LOCK_TARGET);
   if(attached){status(m->d.applied?L"Added. Open Modify panel.":L"Added. Open Modify to check optics.");ip->RedrawViews(ip->GetTime());return TRUE;}
   m->DeleteThis();
   if(result!=Interface8::kRES_MOD_NOT_APPLICABLE)break;
  }
  status(L"Max rejected modifier input. No stack change.");return TRUE;
 }
public:
 void BeginEditParams(Interface* ip,IUtil*) override{panel=ip->AddRollupPage(instance,MAKEINTRESOURCEW(IDD_ADD_CAMERA),dialog,L"Overscan Camera");}
 void EndEditParams(Interface* ip,IUtil*) override{if(panel)ip->DeleteRollupPage(panel);panel=nullptr;}
 void DeleteThis() override{}
} addCameraUtility;
class AddCameraDesc final:public ClassDesc{
public:
 int IsPublic() override{return 1;}
 void* Create(BOOL) override{return &addCameraUtility;}
 const MCHAR* ClassName() override{return L"Overscan Camera";}
 const MCHAR* NonLocalizedClassName() override{return ClassName();}
 SClass_ID SuperClassID() override{return UTILITY_CLASS_ID;}
 Class_ID ClassID() override{return Class_ID(0x6b4f2a1a,0x19c00371);}
 const MCHAR* Category() override{return L"VFX";}
} addCameraDesc;

}
BOOL WINAPI DllMain(HINSTANCE h,DWORD reason,LPVOID){if(reason==DLL_PROCESS_ATTACH){instance=h;DisableThreadLibraryCalls(h);}return TRUE;}
extern "C" __declspec(dllexport) const MCHAR* LibDescription(){return name;}
extern "C" __declspec(dllexport) int LibNumberClasses(){return 4;}
extern "C" __declspec(dllexport) ClassDesc* LibClassDesc(int i){return i==0?static_cast<ClassDesc*>(&desc):i==1?static_cast<ClassDesc*>(&liveFovDesc):i==2?static_cast<ClassDesc*>(&vrayDesc):i==3?static_cast<ClassDesc*>(&addCameraDesc):nullptr;}
extern "C" __declspec(dllexport) ULONG LibVersion(){return VERSION_3DSMAX;}
extern "C" __declspec(dllexport) int LibInitialize(){RegisterNotification(preRender,nullptr,NOTIFY_PRE_RENDER);RegisterNotification(modNotification,nullptr,NOTIFY_PRE_MODIFIER_DELETED);RegisterNotification(modNotification,nullptr,NOTIFY_POST_MODIFIER_ADDED);GetCOREInterface()->RegisterViewportDisplayCallback(FALSE,&guide);return TRUE;}
extern "C" __declspec(dllexport) int LibShutdown(){UnRegisterNotification(preRender,nullptr,NOTIFY_PRE_RENDER);UnRegisterNotification(modNotification,nullptr,NOTIFY_PRE_MODIFIER_DELETED);UnRegisterNotification(modNotification,nullptr,NOTIFY_POST_MODIFIER_ADDED);GetCOREInterface()->UnRegisterViewportDisplayCallback(FALSE,&guide);return TRUE;}
