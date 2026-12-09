// Native 3ds Max 2027 SDK integration. SDK build/runtime verification pending.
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
#include "overscan.hpp"
#include "resource.h"
#include "updater.hpp"
using namespace overscan;
namespace {
HINSTANCE instance{};
const Class_ID kClass(0x6b4f2a17,0x19c00371);
constexpr USHORT kChunk=0x6f01, kAutoChunk=0x6f02, kOpticsChunk=0x6f03;
constexpr wchar_t name[]=L"Overscan Modifier";
struct Data {
 int version=1, pw=3840,ph=2160, left=70,right=70,top=50,bottom=50;
 int omode=0,rmode=0,fullW=3980,fullH=2260,show=1;
 double percent=10,renderValue=1990,par=1;
 int applied=0,oldW=0,oldH=0,appliedW=0,appliedH=0;
 float oldFov=0,appliedFov=0,oldPar=1,appliedPar=1;
 double gx0=0,gy0=0,gx1=0,gy1=0;
};
struct Optics {
 int version=1, exactHeight=0, outputApplied=0, labelFlags=3;
 double film=0, cropLens=0, oldFilm=0, appliedFilm=0, appliedGate=1;
};
struct Preset {const wchar_t* name;int w,h;double film;};
constexpr Preset presets[]={
 {L"Custom",0,0,0},{L"HD 1080p",1920,1080,0},{L"UHD 4K",3840,2160,0},{L"DCI 4K",4096,2160,0},
 {L"ARRI ALEXA 35 OG",4608,3164,27.99},{L"ARRI Mini LF OG",4448,3096,36.70},
 {L"ARRI ALEXA Mini OG",3424,2202,28.25},{L"ARRI Mini 3.2K",3200,1800,26.40},
 {L"Sony VENICE 6K FF",6048,4032,36.0},{L"Sony VENICE S35 4K",4096,2160,24.3},
 {L"RED V-RAPTOR 8K VV",8192,4320,40.96}
};
void redrawGuide();
class OverscanMod;
OverscanMod* findModifier(INode* node, const OverscanMod* wanted=nullptr);
CameraObject* baseCamera(INode* n){if(!n||!n->GetObjectRef())return nullptr;auto* b=n->GetObjectRef()->FindBaseObject();return b&&b->SuperClassID()==CAMERA_CLASS_ID?dynamic_cast<CameraObject*>(b):nullptr;}
int uses(INode* root,CameraObject* cam,const OverscanMod* mod,bool countMod){if(!root)return 0;int res=countMod?(findModifier(root,mod)?1:0):(baseCamera(root)==cam?1:0);for(int j=0;j<root->NumberOfChildren();++j)res+=uses(root->GetChildNode(j),cam,mod,countMod);return res;}
std::wstring wide(const std::string& s){return {s.begin(),s.end()};}
void clipboard(HWND h,const std::string& s){std::wstring ws=wide(s);auto mem=GlobalAlloc(GMEM_MOVEABLE,(ws.size()+1)*sizeof(wchar_t));if(!mem)throw std::runtime_error("Clipboard allocation failed");auto p=GlobalLock(mem);if(!p){GlobalFree(mem);throw std::runtime_error("Clipboard lock failed");}std::memcpy(p,ws.c_str(),(ws.size()+1)*sizeof(wchar_t));GlobalUnlock(mem);if(!OpenClipboard(h)){GlobalFree(mem);throw std::runtime_error("Clipboard unavailable");}EmptyClipboard();if(!SetClipboardData(CF_UNICODETEXT,mem)){GlobalFree(mem);CloseClipboard();throw std::runtime_error("Clipboard write failed");}CloseClipboard();}
class OverscanMod final:public Modifier {
public:
 Data d; Optics optics; IObjParam* ip=nullptr; HWND panel=nullptr;
 bool fresh=true, automatic=true, writing=false, accelOwned=false, dirty=false, syncing=false;
 int lastEdit=0, seenW=0, seenH=0; double seenPar=0, seenFilm=0, seenFov=0;
 struct Child { HWND h; RECT rect; };
 std::vector<Child> children; int baseWidth=0;
 static constexpr UINT_PTR kUpdateTimer=1,kPollTimer=2;
 void releaseKeys(){if(accelOwned){EnableAccelerators();accelOwned=false;}}
 void initDefaults(){
  if(!ip)return;
  if(fresh){fresh=false;d.pw=d.fullW=std::max(1,ip->GetRendWidth());d.ph=d.fullH=std::max(1,ip->GetRendHeight());d.par=ip->GetRendPixelAspect();d.left=d.right=d.top=d.bottom=0;d.omode=2;d.percent=0;d.rmode=0;d.renderValue=d.fullW;}
  if(optics.film<=0||optics.cropLens<=0){
   optics.film=std::max(0.1f,ip->GetRendApertureWidth());
   try{auto* c=ip->GetSelNodeCount()==1?baseCamera(ip->GetSelNode(0)):nullptr;if(!c)throw std::runtime_error("No camera");optics.cropLens=focalFromFov(optics.film,d.applied?d.oldFov:c->GetFOV(ip->GetTime()));}catch(...){optics.cropLens=50;}
   if(d.applied){optics.oldFilm=optics.appliedFilm=optics.film;optics.outputApplied=1;try{optics.appliedGate=plan().horizontalGateMultiplier();}catch(...){}}
  }
  snapshot();
 }
 void snapshot(){if(!ip)return;seenW=ip->GetRendWidth();seenH=ip->GetRendHeight();seenPar=ip->GetRendPixelAspect();seenFilm=ip->GetRendApertureWidth();try{if(auto* c=baseCamera(selected()))seenFov=c->GetFOV(ip->GetTime());}catch(...){} }
 void commitRenderDialog(){if(auto* i7=GetCOREInterface7();i7&&i7->RenderDialogOpen())i7->CommitRenderDialogParameters();}
 void captureLayout(HWND h){
  children.clear(); RECT r{};GetClientRect(h,&r);baseWidth=r.right;
  for(HWND ch=GetWindow(h,GW_CHILD);ch;ch=GetWindow(ch,GW_HWNDNEXT)){RECT b{};GetWindowRect(ch,&b);MapWindowPoints(HWND_DESKTOP,h,reinterpret_cast<POINT*>(&b),2);children.push_back({ch,b});}
 }
 void layout(HWND h){RECT r{};GetClientRect(h,&r);if(baseWidth<=0||r.right<=0)return;for(auto& c:children){auto b=c.rect;int l=MulDiv(b.left,r.right,baseWidth),rr=MulDiv(b.right,r.right,baseWidth);SetWindowPos(c.h,nullptr,l,b.top,std::max(1,rr-l),b.bottom-b.top,SWP_NOZORDER|SWP_NOACTIVATE);}}
 void status(HWND h,const wchar_t* s){SetDlgItemTextW(h,IDC_STATUS,s);}
 void syncRenderDialog(){if(auto* i7=GetCOREInterface7())i7->UpdateRenderDialogParameters();}
 void safeFrame(INode* n){auto& v=ip->GetViewExp(nullptr);if(v.GetViewCamera()==n&&!v.getSFDisplay())v.setSFDisplay(TRUE);}

 Class_ID ClassID() override{return kClass;}
 const MCHAR* GetObjectName(bool) const override{return name;}
 void GetClassName(MSTR& s,bool) const override{s=name;}
 void DeleteThis() override{delete this;}
 ChannelMask ChannelsUsed() override{return static_cast<ChannelMask>(0);}
 ChannelMask ChannelsChanged() override{return static_cast<ChannelMask>(0);}
 Class_ID InputType() override{return anyObjectClassID;}
 void ModifyObject(TimeValue,ModContext&,ObjectState*,INode*) override{} // deliberate pass-through: portable, no per-evaluation mutation
 Interval LocalValidity(TimeValue) override{return FOREVER;}
 CreateMouseCallBack* GetCreateMouseCallBack() override{return nullptr;}
 int NumRefs() override{return 0;}
 RefTargetHandle GetReference(int) override{return nullptr;}
 void SetReference(int,RefTargetHandle) override{}
 RefResult NotifyRefChanged(const Interval&,RefTargetHandle,PartID&,RefMessage,BOOL) override{return REF_SUCCEED;}
 RefTargetHandle Clone(RemapDir& remap) override{auto* m=new OverscanMod;m->d=d;m->optics=optics;m->fresh=fresh;m->automatic=automatic;BaseClone(this,m,remap);return m;}
 IOResult Save(ISave* s) override{if(Modifier::Save(s)!=IO_OK)return IO_ERROR;s->BeginChunk(kChunk);ULONG n=0;auto r=s->WriteVoid(&d,sizeof(d),&n);s->EndChunk();if(r!=IO_OK||n!=sizeof(d))return IO_ERROR;int a=automatic?1:0;s->BeginChunk(kAutoChunk);n=0;r=s->WriteVoid(&a,sizeof(a),&n);s->EndChunk();if(r!=IO_OK||n!=sizeof(a))return IO_ERROR;s->BeginChunk(kOpticsChunk);n=0;r=s->WriteVoid(&optics,sizeof(optics),&n);s->EndChunk();return r==IO_OK&&n==sizeof(optics)?IO_OK:IO_ERROR;}
 IOResult Load(ILoad* s) override{if(Modifier::Load(s)!=IO_OK)return IO_ERROR;IOResult r;while((r=s->OpenChunk())==IO_OK){if(s->CurChunkID()==kChunk){Data tmp{};ULONG n=0;auto rr=s->ReadVoid(&tmp,sizeof(tmp),&n);if(rr!=IO_OK||n!=sizeof(tmp)||tmp.version!=1){s->CloseChunk();return IO_ERROR;}d=tmp;fresh=false;}else if(s->CurChunkID()==kAutoChunk){int a=1;ULONG n=0;if(s->ReadVoid(&a,sizeof(a),&n)!=IO_OK||n!=sizeof(a)){s->CloseChunk();return IO_ERROR;}automatic=a!=0;}else if(s->CurChunkID()==kOpticsChunk){ULONG n=0;Optics o{};if(s->ReadVoid(&o,sizeof(o),&n)!=IO_OK||n!=sizeof(o)||o.version!=1){s->CloseChunk();return IO_ERROR;}optics=o;}s->CloseChunk();}return r==IO_END?IO_OK:r;}
 Plan plan() const{Input i{{d.pw,d.ph},{d.left,d.right,d.top,d.bottom},static_cast<RenderMode>(d.rmode),d.renderValue,d.par,optics.exactHeight};if(d.omode==0)i.margin=fromSize(i.plate,{d.fullW,d.fullH});else if(d.omode==2){auto margins=fromPercent(i.plate,d.percent);int x=(margins.left+margins.right+1)/2,y=(margins.top+margins.bottom+1)/2;i.margin={x,x,y,y};}return calculate(i);}
 static double number(HWND h,int id){wchar_t b[128]{};GetDlgItemTextW(h,id,b,128);for(auto* c=b;*c;++c)if(*c==L',')*c=L'.';std::wistringstream in(b);in.imbue(std::locale::classic());double v=0;if(!(in>>v)||!std::isfinite(v))throw std::runtime_error("Invalid numeric field");in>>std::ws;if(!in.eof())throw std::runtime_error("Invalid numeric field");return v;}
 static int integer(HWND h,int id){double v=number(h,id);if(v<0||v>100000||v!=std::floor(v))throw std::runtime_error("Expected integer, 0-100000");return int(v);}
 static void put(HWND h,int id,double value){std::wostringstream s;s.imbue(std::locale::classic());s.precision(12);s<<value;SetDlgItemTextW(h,id,s.str().c_str());}
 int matchingPreset()const{
  for(int pass=0;pass<2;++pass)for(int j=1;j<int(sizeof(presets)/sizeof(presets[0]));++j)if(d.pw==presets[j].w&&d.ph==presets[j].h&&std::abs(d.par-1)<1e-6&&(pass==0?presets[j].film>0&&std::abs(optics.film-presets[j].film)<.005:presets[j].film==0))return j;
  return 0;
 }
 void visibleModes(HWND h){
  auto show=[&](int id,bool on){ShowWindow(GetDlgItem(h,id),on?SW_SHOW:SW_HIDE);};bool margins=d.omode==1;
  for(int id:{IDC_L,IDC_R,IDC_T,IDC_B,IDC_LRLABEL,IDC_TBLABEL})show(id,margins);
  for(int id:{IDC_OW,IDC_OLABEL})show(id,!margins);
  for(int id:{IDC_OH,IDC_HLABEL})show(id,d.omode==0);
  SetDlgItemTextW(h,IDC_OLABEL,d.omode==2?L"Total %":L"Width");
  SetDlgItemTextW(h,IDC_MODE_CAPTION,d.omode==0?L"Full resolution":d.omode==1?L"Margins in pixels":L"Total overscan (%)");
  for(int id:{IDC_MODE_FULL,IDC_MODE_MARGIN,IDC_MODE_PERCENT})InvalidateRect(GetDlgItem(h,id),nullptr,TRUE);
 }
 void drawMode(const DRAWITEMSTRUCT& b){
  RECT r=b.rcItem; HDC dc=b.hDC; int mode=b.CtlID==IDC_MODE_FULL?0:b.CtlID==IDC_MODE_MARGIN?1:2; bool on=mode==d.omode;
  FillRect(dc,&r,GetSysColorBrush(COLOR_BTNFACE));HBRUSH brush=CreateSolidBrush(on?RGB(45,157,177):GetSysColor(COLOR_3DSHADOW));FrameRect(dc,&r,brush);DeleteObject(brush);
  int cx=(r.left+r.right)/2,cy=(r.top+r.bottom)/2;int k=std::max(3,int((r.bottom-r.top)/4));
  HPEN pen=CreatePen(PS_SOLID,on?2:1,on?RGB(45,157,177):GetSysColor(COLOR_BTNTEXT));auto old=SelectObject(dc,pen);auto oldBrush=SelectObject(dc,GetStockObject(NULL_BRUSH));SetBkMode(dc,TRANSPARENT);SetTextColor(dc,on?RGB(45,157,177):GetSysColor(COLOR_BTNTEXT));
  if(mode==2){DrawTextW(dc,L"%",1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE);}
  else if(mode==0){Rectangle(dc,cx-k*2,cy-k,cx+k*2+1,cy+k+1);Rectangle(dc,cx-k,cy-k/2,cx+k+1,cy+k/2+1);}
  else{Rectangle(dc,cx-k,cy-k,cx+k+1,cy+k+1);MoveToEx(dc,cx-k*2,cy,nullptr);LineTo(dc,cx-k,cy);MoveToEx(dc,cx+k,cy,nullptr);LineTo(dc,cx+k*2,cy);MoveToEx(dc,cx,cy-k*2,nullptr);LineTo(dc,cx,cy-k);MoveToEx(dc,cx,cy+k,nullptr);LineTo(dc,cx,cy+k*2);}
  SelectObject(dc,oldBrush);SelectObject(dc,old);DeleteObject(pen);if(b.itemState&ODS_FOCUS){InflateRect(&r,-2,-2);DrawFocusRect(dc,&r);}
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
  put(h,IDC_PW,d.pw);put(h,IDC_PH,d.ph);put(h,IDC_PAR,d.par);put(h,IDC_FILM,optics.film);put(h,IDC_CROP_LENS,optics.cropLens);
  put(h,IDC_OW,d.omode==2?d.percent:d.fullW);put(h,IDC_OH,d.fullH);put(h,IDC_L,d.left);put(h,IDC_R,d.right);put(h,IDC_T,d.top);put(h,IDC_B,d.bottom);
  SendDlgItemMessageW(h,IDC_PRESET,CB_SETCURSEL,matchingPreset(),0);
  CheckDlgButton(h,IDC_GUIDE,d.show?BST_CHECKED:BST_UNCHECKED);CheckDlgButton(h,IDC_AUTO,automatic?BST_CHECKED:BST_UNCHECKED);
  CheckDlgButton(h,IDC_LABEL_RENDER,optics.labelFlags&1?BST_CHECKED:BST_UNCHECKED);CheckDlgButton(h,IDC_LABEL_OVER,optics.labelFlags&2?BST_CHECKED:BST_UNCHECKED);CheckDlgButton(h,IDC_LABEL_PLATE,optics.labelFlags&4?BST_CHECKED:BST_UNCHECKED);
  visibleModes(h);renderFields(h);writing=false;
 }
 void readFields(HWND h){
  Data old=d;Optics previous=optics;
  try{
   d.pw=integer(h,IDC_PW);d.ph=integer(h,IDC_PH);d.par=number(h,IDC_PAR);optics.film=number(h,IDC_FILM);optics.cropLens=number(h,IDC_CROP_LENS);
   if(optics.film<=0||optics.film>1000||optics.cropLens<=0||optics.cropLens>100000)throw std::runtime_error("Invalid film or crop lens");
   if(lastEdit==IDC_RVALUE){d.rmode=0;d.renderValue=integer(h,IDC_RVALUE);}
   else if(lastEdit==IDC_RHEIGHT){d.rmode=1;d.renderValue=integer(h,IDC_RHEIGHT);}
   else if(lastEdit==IDC_RSCALE){d.rmode=2;d.renderValue=number(h,IDC_RSCALE);}
   if(d.omode==0){
    if(lastEdit==IDC_PW||lastEdit==IDC_PH){d.fullW=d.pw+old.left+old.right;d.fullH=d.ph+old.top+old.bottom;}
    else{d.fullW=integer(h,IDC_OW);d.fullH=integer(h,IDC_OH);}
   }else if(d.omode==1){d.left=integer(h,IDC_L);d.right=integer(h,IDC_R);d.top=integer(h,IDC_T);d.bottom=integer(h,IDC_B);}
   else if(d.omode==2)d.percent=number(h,IDC_OW);
   auto p=plan();d.fullW=p.expanded.w;d.fullH=p.expanded.h;d.left=p.margin.left;d.right=p.margin.right;d.top=p.margin.top;d.bottom=p.margin.bottom;
  }catch(...){d=old;optics=previous;throw;}
 }
 void refresh(HWND h){
  auto p=plan();std::wostringstream s;s<<L"Full: "<<p.expanded.w<<L" x "<<p.expanded.h;SetDlgItemTextW(h,IDC_RESULT,s.str().c_str());
  std::wostringstream o; o<<std::fixed<<std::setprecision(2)<<L"Crop: "<<optics.cropLens<<L" mm\nExtended: "<<expandedFocal(optics.cropLens,p)<<L" mm";
  try{auto* c=baseCamera(selected());if(c&&isStandard(c))o<<L"\nCamera: "<<focalFromFov(ip->GetRendApertureWidth(),c->GetFOV(ip->GetTime()))<<L" mm";}catch(...){}
  SetDlgItemTextW(h,IDC_OPTICS,o.str().c_str());
 }
 void commitFields(HWND h,bool force=false,bool copy=false){
  KillTimer(h,kUpdateTimer);dirty=false;
  try{
   readFields(h);SetSaveRequiredFlag(TRUE);
   if(d.omode==0&&(lastEdit==IDC_PW||lastEdit==IDC_PH)){writing=true;put(h,IDC_OW,d.fullW);put(h,IDC_OH,d.fullH);writing=false;}
   renderFields(h,lastEdit);SendDlgItemMessageW(h,IDC_PRESET,CB_SETCURSEL,matchingPreset(),0);lastEdit=0;
   if(copy){clipboard(h,nukeNodes(plan()));refresh(h);status(h,L"Nuke nodes copied");return;}
   if(force||automatic){apply();status(h,L"Camera + render synced");}else{status(h,L"Preview only - Apply");redrawGuide();}
   refresh(h);
  }catch(const std::exception& e){status(h,wide(e.what()).c_str());try{refresh(h);}catch(...){}redrawGuide();}
 }
 void changeMode(HWND h,int mode){
  if(mode==d.omode)return;KillTimer(h,kUpdateTimer);dirty=false;
  try{readFields(h);auto p=plan();d.omode=mode;if(mode==2)d.percent=100.0*(double(p.expanded.w)/p.plate.w-1);lastEdit=0;updateFields(h);commitFields(h);}catch(const std::exception& e){status(h,wide(e.what()).c_str());}
 }
 void preset(HWND h){
  int j=int(SendDlgItemMessageW(h,IDC_PRESET,CB_GETCURSEL,0,0));if(j<=0||j>=int(sizeof(presets)/sizeof(presets[0])))return;
  KillTimer(h,kUpdateTimer);dirty=false;
  auto q=presets[j];d.pw=q.w;d.ph=q.h;d.par=1;
  if(d.omode==0){d.fullW=d.pw+d.left+d.right;d.fullH=d.ph+d.top+d.bottom;}
  if(q.film>0)optics.film=q.film;
  lastEdit=0;try{updateFields(h);commitFields(h);}catch(const std::exception& e){status(h,wide(e.what()).c_str());}
 }
 INode* selected(){if(!ip||ip->GetSelNodeCount()!=1)throw std::runtime_error("Select one camera");auto* n=ip->GetSelNode(0);if(findModifier(n,this)!=this)throw std::runtime_error("Select this modifier on its camera");return n;}
 static bool isStandard(CameraObject* c){return c&&(c->ClassID()==Class_ID(SIMPLE_CAM_CLASS_ID,0)||c->ClassID()==Class_ID(LOOKAT_CAM_CLASS_ID,0));}
 CameraObject* standard(INode* n){
  auto* c=baseCamera(n);
  if(!isStandard(c))throw std::runtime_error("Standard camera required for lens");
  if(c->IsOrtho())throw std::runtime_error("Perspective camera required");
  if(auto* g=dynamic_cast<GenCamera*>(c)){auto* f=g->GetFOVControl();if(f&&f->IsAnimated()&&f->NumKeys()!=0)throw std::runtime_error("Animated lens not supported yet");}
  if(uses(ip->GetRootNode(),c,this,false)!=1||uses(ip->GetRootNode(),c,this,true)!=1)throw std::runtime_error("Instanced camera unsupported");
  return c;
 }
 void setOutput(const Plan& p){
  if(!optics.outputApplied){d.oldW=ip->GetRendWidth();d.oldH=ip->GetRendHeight();d.oldPar=ip->GetRendPixelAspect();optics.outputApplied=1;}
  if(ip->GetRendWidth()!=p.render.w)ip->SetRendWidth(p.render.w);if(ip->GetRendHeight()!=p.render.h)ip->SetRendHeight(p.render.h);if(std::abs(ip->GetRendPixelAspect()-p.pixelAspect)>1e-6)ip->SetRendPixelAspect(float(p.pixelAspect));
  // Verify after both axes are set; Max may enforce an output aspect lock.
  if(ip->GetRendWidth()!=p.render.w||ip->GetRendHeight()!=p.render.h){ip->SetRendHeight(p.render.h);ip->SetRendWidth(p.render.w);}
  d.appliedW=ip->GetRendWidth();d.appliedH=ip->GetRendHeight();d.appliedPar=ip->GetRendPixelAspect();
 }
 void apply(){
  if(syncing)return;if(!IsEnabled())throw std::runtime_error("Modifier disabled");
  if(auto* i7=GetCOREInterface7();i7&&i7->IsRenderActive())throw std::runtime_error("Render in progress");
  struct Guard{bool& b;Guard(bool& x):b(x){b=true;}~Guard(){b=false;}} guard(syncing);
  auto p=plan();auto* n=selected();commitRenderDialog();
  // Output synchronization is independent from the camera adapter.
  setOutput(p);syncRenderDialog();snapshot();
  if(d.appliedW!=p.render.w||d.appliedH!=p.render.h||std::abs(d.appliedPar-p.pixelAspect)>1e-5)throw std::runtime_error("Max output lock: check Render Setup");
  auto* c=standard(n);auto t=ip->GetTime();auto current=c->GetFOV(t);
  if(!p.centered())throw std::runtime_error("Render synced; asymmetric lens shift unsupported");
  if(!d.applied){d.oldFov=current;optics.oldFilm=ip->GetRendApertureWidth();}
  const auto target=float(fovFromFocal(optics.film,expandedFocal(optics.cropLens,p)));
  ip->SetRendApertureWidth(float(optics.film));optics.appliedFilm=ip->GetRendApertureWidth();
  SuspendAnimate();AnimateOff();c->SetFOV(t,target);ResumeAnimate();
  c->NotifyDependents(FOREVER,PART_ALL,REFMSG_CHANGE);
  const auto actual=c->GetFOV(t);
  if(std::abs(actual-target)>1e-5||std::abs(optics.appliedFilm-optics.film)>1e-4){
   SuspendAnimate();AnimateOff();c->SetFOV(t,current);ResumeAnimate();
   ip->SetRendApertureWidth(float(d.applied?seenFilm:optics.oldFilm));
   syncRenderDialog();snapshot();throw std::runtime_error("Render synced; camera rejected requested lens");
  }
  d.applied=1;d.appliedFov=actual;optics.appliedGate=p.horizontalGateMultiplier();
  auto b=p.plateInRender;d.gx0=b.x0/p.render.w;d.gy0=b.y0/p.render.h;d.gx1=b.x1/p.render.w;d.gy1=b.y1/p.render.h;
  syncRenderDialog();snapshot();safeFrame(n);redrawGuide();
 }
 void restore(){
  if(!d.applied&&!optics.outputApplied)return;commitRenderDialog();
  if(d.applied){
   auto* c=standard(selected());auto t=ip->GetTime();
   if(std::abs(c->GetFOV(t)-d.appliedFov)>1e-5)throw std::runtime_error("Lens changed externally; restore refused");
   if(optics.oldFilm>0)ip->SetRendApertureWidth(float(optics.oldFilm));
   SuspendAnimate();AnimateOff();c->SetFOV(t,d.oldFov);ResumeAnimate();c->NotifyDependents(FOREVER,PART_ALL,REFMSG_CHANGE);
  }
  if(optics.outputApplied&&ip->GetRendWidth()==d.appliedW&&ip->GetRendHeight()==d.appliedH){ip->SetRendWidth(d.oldW);ip->SetRendHeight(d.oldH);ip->SetRendPixelAspect(d.oldPar);}
  d.applied=0;optics.outputApplied=0;syncRenderDialog();snapshot();redrawGuide();
 }
 void poll(HWND h){
  if(!ip||!automatic||dirty||syncing||writing||!IsEnabled())return;
  if(auto* i7=GetCOREInterface7();i7&&i7->IsRenderActive())return;
  try{
   auto* n=selected();commitRenderDialog();
   int w=ip->GetRendWidth(),height=ip->GetRendHeight();double par=ip->GetRendPixelAspect(),film=ip->GetRendApertureWidth();
   const bool changed=w!=seenW||height!=seenH||std::abs(par-seenPar)>1e-6;
   const bool filmChanged=std::abs(film-seenFilm)>1e-4;
   auto* c=baseCamera(n);bool lensChanged=false;
   if(c&&isStandard(c)){double actual=c->GetFOV(ip->GetTime());lensChanged=std::abs(actual-seenFov)>1e-5&&!filmChanged;
    if(lensChanged)optics.cropLens=focalFromFov(film,actual)*(d.applied?optics.appliedGate:1);
   }
   if(changed){d.rmode=3;d.renderValue=w;optics.exactHeight=height;d.par=par;}
   if(filmChanged&&isStandard(c))optics.film=film;
   if(!changed&&!filmChanged&&!lensChanged)return;
   snapshot();lastEdit=0;updateFields(h);
   // Reapply optics for exact output size (extra space becomes centered padding).
   try{apply();status(h,L"Synced from Max");}catch(const std::exception& e){status(h,wide(e.what()).c_str());}
   refresh(h);SetSaveRequiredFlag(TRUE);redrawGuide();
  }catch(...){snapshot();}
 }
 static INT_PTR CALLBACK dialog(HWND h,UINT msg,WPARAM wp,LPARAM lp){
  auto* m=reinterpret_cast<OverscanMod*>(GetWindowLongPtrW(h,GWLP_USERDATA));
  if(msg==WM_INITDIALOG){
   m=reinterpret_cast<OverscanMod*>(lp);SetWindowLongPtrW(h,GWLP_USERDATA,lp);
   m->writing=true;
   for(const auto& p:presets)SendDlgItemMessageW(h,IDC_PRESET,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(p.name));
   m->captureLayout(h);m->updateFields(h);try{m->refresh(h);}catch(...){}SetTimer(h,kPollTimer,300,nullptr);return TRUE;
  }
  if(!m)return FALSE;
  if(msg==WM_SIZE){m->layout(h);return FALSE;}
  if(msg==WM_DRAWITEM&&wp>=IDC_MODE_FULL&&wp<=IDC_MODE_PERCENT){m->drawMode(*reinterpret_cast<DRAWITEMSTRUCT*>(lp));return TRUE;}
  if(msg==WM_DESTROY){KillTimer(h,kPollTimer);KillTimer(h,kUpdateTimer);m->releaseKeys();return FALSE;}
  if(msg==WM_TIMER&&wp==kPollTimer){m->poll(h);return TRUE;}
  if(msg==WM_TIMER&&wp==kUpdateTimer){if(m->dirty)m->commitFields(h);else KillTimer(h,kUpdateTimer);return TRUE;}
  if(msg!=WM_COMMAND||m->writing)return FALSE;
  const int id=LOWORD(wp),code=HIWORD(wp);
  const bool edit=id==IDC_PW||id==IDC_PH||id==IDC_PAR||id==IDC_OW||id==IDC_OH||id==IDC_L||id==IDC_R||id==IDC_T||id==IDC_B||id==IDC_RVALUE||id==IDC_RHEIGHT||id==IDC_RSCALE||id==IDC_FILM||id==IDC_CROP_LENS;
  if(edit){
   if(code==EN_SETFOCUS){if(AcceleratorsEnabled()){DisableAccelerators();m->accelOwned=true;}return TRUE;}
   if(code==EN_KILLFOCUS){m->releaseKeys();if(m->dirty)m->commitFields(h);return TRUE;}
   if(code==EN_CHANGE){m->lastEdit=id;m->dirty=true;SetTimer(h,kUpdateTimer,300,nullptr);return TRUE;}
   return FALSE;
  }
  if(id==IDC_PRESET&&code==CBN_SELCHANGE){m->preset(h);return TRUE;}
  if(code!=BN_CLICKED)return FALSE;
  if(id>=IDC_MODE_FULL&&id<=IDC_MODE_PERCENT){m->changeMode(h,id-IDC_MODE_FULL);return TRUE;}
  if(id==IDC_PLUGIN_UPDATE){try{updater::launch(h,instance);}catch(const std::exception& e){m->status(h,wide(e.what()).c_str());}return TRUE;}
  if(id>=IDC_LABEL_RENDER&&id<=IDC_LABEL_PLATE){int bit=1<<(id-IDC_LABEL_RENDER);if(IsDlgButtonChecked(h,id)==BST_CHECKED)m->optics.labelFlags|=bit;else m->optics.labelFlags&=~bit;SetSaveRequiredFlag(TRUE);redrawGuide();return TRUE;}
  if(id==IDC_GUIDE){m->d.show=IsDlgButtonChecked(h,id)==BST_CHECKED;SetSaveRequiredFlag(TRUE);redrawGuide();return TRUE;}
  if(id==IDC_AUTO){m->automatic=IsDlgButtonChecked(h,id)==BST_CHECKED;SetSaveRequiredFlag(TRUE);if(m->automatic)m->commitFields(h);else m->status(h,L"Manual update");return TRUE;}
  if(id==IDC_APPLY||id==IDC_COPY){m->commitFields(h,id==IDC_APPLY,id==IDC_COPY);return TRUE;}
  if(id==IDC_RESTORE){try{KillTimer(h,kUpdateTimer);m->dirty=false;m->restore();m->automatic=false;CheckDlgButton(h,IDC_AUTO,BST_UNCHECKED);m->refresh(h);m->status(h,L"Restored; auto update off");SetSaveRequiredFlag(TRUE);}catch(const std::exception& e){m->status(h,wide(e.what()).c_str());}return TRUE;}
  return FALSE;
 }
 void BeginEditParams(IObjParam* p,ULONG f,Animatable* prev) override{Modifier::BeginEditParams(p,f,prev);ip=p;initDefaults();panel=p->AddRollupPage(instance,MAKEINTRESOURCEW(IDD_OVERSCAN),dialog,name,reinterpret_cast<LPARAM>(this));redrawGuide();}
 void EndEditParams(IObjParam* p,ULONG f,Animatable* next) override{if(panel){KillTimer(panel,kPollTimer);KillTimer(panel,kUpdateTimer);if(dirty){try{readFields(panel);SetSaveRequiredFlag(TRUE);}catch(...){}dirty=false;}p->DeleteRollupPage(panel);}releaseKeys();panel=nullptr;ip=nullptr;Modifier::EndEditParams(p,f,next);}

};
OverscanMod* findModifier(INode* n,const OverscanMod* wanted){if(!n)return nullptr;Object* o=n->GetObjectRef();while(o&&o->SuperClassID()==GEN_DERIVOB_CLASS_ID){auto* d=static_cast<IDerivedObject*>(o);for(int k=0;k<d->NumModifiers();k++){auto* m=d->GetModifier(k);if(m&&m->ClassID()==kClass&&(!wanted||m==wanted))return static_cast<OverscanMod*>(m);}o=d->GetObjRef();}return nullptr;}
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
   bool applied=d.applied&&std::abs(camera->GetFOV(t)-d.appliedFov)<1e-5&&ip->GetRendWidth()==p.render.w&&ip->GetRendHeight()==p.render.h&&d.appliedW==p.render.w&&d.appliedH==p.render.h&&std::abs(ip->GetRendPixelAspect()-p.pixelAspect)<1e-6;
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
   if(!applied)render+=L" (preview)";
   const auto originalSize=gw->GetTextPointSize();const auto originalWeight=gw->GetTextWeight();
   auto label=[&](const std::wstring& text,double xx,double yy,int align,bool centerY){
    SIZE extent{};gw->getTextExtents(text.c_str(),&extent);
    int px=int(xx)-(align==1?int(extent.cx)/2:align==2?int(extent.cx):0);
    int py=int(yy)-(centerY?int(extent.cy)/2:0);
    IPoint3 tpos(std::max(2,px),std::max(2,py),0);gw->wText(&tpos,text.c_str());
   };
   int flags=m->optics.labelFlags;
   if(flags&1){gw->SetTextPointSize(16);gw->SetTextWeight(600);gw->setColor(TEXT_COLOR,0.96f,0.96f,0.96f);label(render,q.right/2.0,q.bottom/2.0,1,true);}
   gw->SetTextPointSize(11);gw->SetTextWeight(400);
   if(flags&2){gw->setColor(TEXT_COLOR,0.9f,0.72f,0.25f);SIZE extent{};gw->getTextExtents(full.c_str(),&extent);label(full,x+w-8,y+h-extent.cy-7,2,false);}
   if(flags&4){gw->setColor(TEXT_COLOR,0.25f,0.82f,0.93f);auto inner=point(b.x0/p.render.w,b.y1/p.render.h);label(plate,inner.x+7,inner.y+7,0,false);}
   gw->SetTextPointSize(originalSize);gw->SetTextWeight(originalWeight);
   gw->setRndLimits(old);
  }catch(...){}
 }
} guide;
void redrawGuide(){auto* i=GetCOREInterface();if(i){i->NotifyViewportDisplayCallbackChanged(FALSE,&guide);i->RedrawViews(i->GetTime());}}
class Desc final:public ClassDesc{public:int IsPublic() override{return 1;}void* Create(BOOL) override{return new OverscanMod;}const MCHAR* ClassName() override{return name;}const MCHAR* NonLocalizedClassName() override{return name;}SClass_ID SuperClassID() override{return OSM_CLASS_ID;}Class_ID ClassID() override{return kClass;}const MCHAR* Category() override{return L"VFX";}} desc;
}
BOOL WINAPI DllMain(HINSTANCE h,DWORD reason,LPVOID){if(reason==DLL_PROCESS_ATTACH){instance=h;DisableThreadLibraryCalls(h);}return TRUE;}
extern "C" __declspec(dllexport) const MCHAR* LibDescription(){return name;}
extern "C" __declspec(dllexport) int LibNumberClasses(){return 1;}
extern "C" __declspec(dllexport) ClassDesc* LibClassDesc(int i){return i==0?&desc:nullptr;}
extern "C" __declspec(dllexport) ULONG LibVersion(){return VERSION_3DSMAX;}
extern "C" __declspec(dllexport) int LibInitialize(){GetCOREInterface()->RegisterViewportDisplayCallback(FALSE,&guide);return TRUE;}
extern "C" __declspec(dllexport) int LibShutdown(){GetCOREInterface()->UnRegisterViewportDisplayCallback(FALSE,&guide);return TRUE;}
