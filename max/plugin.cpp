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
constexpr USHORT kChunk=0x6f01, kAutoChunk=0x6f02;
constexpr wchar_t name[]=L"Overscan Modifier";
struct Data {
 int version=1, pw=3840,ph=2160, left=70,right=70,top=50,bottom=50;
 int omode=0,rmode=0,fullW=3980,fullH=2260,show=1;
 double percent=10,renderValue=1990,par=1;
 int applied=0,oldW=0,oldH=0,appliedW=0,appliedH=0;
 float oldFov=0,appliedFov=0,oldPar=1,appliedPar=1;
 double gx0=0,gy0=0,gx1=0,gy1=0;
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
 Data d; IObjParam* ip=nullptr; HWND panel=nullptr;
 bool fresh=true, automatic=true, writing=false, accelOwned=false, dirty=false;
 struct Child { HWND h; RECT rect; };
 std::vector<Child> children; int baseWidth=0;
 static constexpr UINT_PTR kUpdateTimer=1;
 void releaseKeys(){if(accelOwned){EnableAccelerators();accelOwned=false;}}
 void initDefaults(){if(!fresh||!ip)return;fresh=false;d.pw=d.fullW=std::max(1,ip->GetRendWidth());d.ph=d.fullH=std::max(1,ip->GetRendHeight());d.par=ip->GetRendPixelAspect();d.left=d.right=d.top=d.bottom=0;d.omode=2;d.percent=0;d.rmode=0;d.renderValue=d.fullW;}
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
 RefTargetHandle Clone(RemapDir& remap) override{auto* m=new OverscanMod;m->d=d;m->fresh=fresh;m->automatic=automatic;BaseClone(this,m,remap);return m;}
 IOResult Save(ISave* s) override{if(Modifier::Save(s)!=IO_OK)return IO_ERROR;s->BeginChunk(kChunk);ULONG n=0;auto r=s->WriteVoid(&d,sizeof(d),&n);s->EndChunk();if(r!=IO_OK||n!=sizeof(d))return IO_ERROR;int a=automatic?1:0;s->BeginChunk(kAutoChunk);n=0;r=s->WriteVoid(&a,sizeof(a),&n);s->EndChunk();return r==IO_OK&&n==sizeof(a)?IO_OK:IO_ERROR;}
 IOResult Load(ILoad* s) override{if(Modifier::Load(s)!=IO_OK)return IO_ERROR;IOResult r;while((r=s->OpenChunk())==IO_OK){if(s->CurChunkID()==kChunk){Data tmp{};ULONG n=0;auto rr=s->ReadVoid(&tmp,sizeof(tmp),&n);if(rr!=IO_OK||n!=sizeof(tmp)||tmp.version!=1){s->CloseChunk();return IO_ERROR;}d=tmp;fresh=false;}else if(s->CurChunkID()==kAutoChunk){int a=1;ULONG n=0;if(s->ReadVoid(&a,sizeof(a),&n)!=IO_OK||n!=sizeof(a)){s->CloseChunk();return IO_ERROR;}automatic=a!=0;}s->CloseChunk();}return r==IO_END?IO_OK:r;}
 Plan plan() const{Input i{{d.pw,d.ph},{d.left,d.right,d.top,d.bottom},static_cast<RenderMode>(d.rmode),d.renderValue,d.par};if(d.omode==0)i.margin=fromSize(i.plate,{d.fullW,d.fullH});else if(d.omode==2){auto margins=fromPercent(i.plate,d.percent);int x=(margins.left+margins.right+1)/2,y=(margins.top+margins.bottom+1)/2;i.margin={x,x,y,y};}return calculate(i);}
 static double number(HWND h,int id){wchar_t b[128]{};GetDlgItemTextW(h,id,b,128);for(auto* c=b;*c;++c)if(*c==L',')*c=L'.';std::wistringstream in(b);in.imbue(std::locale::classic());double v=0;if(!(in>>v)||!std::isfinite(v))throw std::runtime_error("Invalid numeric field");in>>std::ws;if(!in.eof())throw std::runtime_error("Invalid numeric field");return v;}
 static int integer(HWND h,int id){double v=number(h,id);if(v<0||v>100000||v!=std::floor(v))throw std::runtime_error("Expected integer, 0-100000");return int(v);}
 static void put(HWND h,int id,double value){std::wostringstream s;s.imbue(std::locale::classic());s.precision(12);s<<value;SetDlgItemTextW(h,id,s.str().c_str());}
 void visibleModes(HWND h){
  auto show=[&](int id,bool on){ShowWindow(GetDlgItem(h,id),on?SW_SHOW:SW_HIDE);};
  bool margins=d.omode==1;
  for(int id:{IDC_L,IDC_R,IDC_T,IDC_B,IDC_LRLABEL,IDC_TBLABEL})show(id,margins);
  for(int id:{IDC_OW,IDC_OLABEL})show(id,!margins);
  for(int id:{IDC_OH,IDC_HLABEL})show(id,d.omode==0);
  SetDlgItemTextW(h,IDC_OLABEL,d.omode==2?L"Total %":L"Width");
  SetDlgItemTextW(h,IDC_RLABEL,d.rmode==2?L"Scale %":d.rmode==1?L"Height":L"Width");
 }
 void updateFields(HWND h){
  writing=true;
  put(h,IDC_PW,d.pw);put(h,IDC_PH,d.ph);put(h,IDC_PAR,d.par);put(h,IDC_OW,d.omode==2?d.percent:d.fullW);put(h,IDC_OH,d.fullH);put(h,IDC_L,d.left);put(h,IDC_R,d.right);put(h,IDC_T,d.top);put(h,IDC_B,d.bottom);put(h,IDC_RVALUE,d.renderValue);
  SendDlgItemMessageW(h,IDC_OMODE,CB_SETCURSEL,d.omode,0);SendDlgItemMessageW(h,IDC_RMODE,CB_SETCURSEL,d.rmode,0);
  CheckDlgButton(h,IDC_GUIDE,d.show?BST_CHECKED:BST_UNCHECKED);CheckDlgButton(h,IDC_AUTO,automatic?BST_CHECKED:BST_UNCHECKED);
  visibleModes(h);writing=false;
 }
 void readFields(HWND h){Data old=d;try{
  d.pw=integer(h,IDC_PW);d.ph=integer(h,IDC_PH);d.par=number(h,IDC_PAR);d.renderValue=number(h,IDC_RVALUE);
  if(d.omode==0){d.fullW=integer(h,IDC_OW);d.fullH=integer(h,IDC_OH);}else if(d.omode==1){d.left=integer(h,IDC_L);d.right=integer(h,IDC_R);d.top=integer(h,IDC_T);d.bottom=integer(h,IDC_B);}else if(d.omode==2)d.percent=number(h,IDC_OW);
  auto p=plan();d.fullW=p.expanded.w;d.fullH=p.expanded.h;d.left=p.margin.left;d.right=p.margin.right;d.top=p.margin.top;d.bottom=p.margin.bottom;
 }catch(...){d=old;throw;}}
 void refresh(HWND h){
  auto p=plan();std::wostringstream s;s<<L"Full: "<<p.expanded.w<<L" x "<<p.expanded.h<<L"\nRender: "<<p.render.w<<L" x "<<p.render.h<<L"\nScale: "<<std::fixed<<std::setprecision(2)<<p.scale*100<<L"%";SetDlgItemTextW(h,IDC_RESULT,s.str().c_str());
  std::wostringstream o;try{auto* c=baseCamera(selected());if(!c)throw std::runtime_error("No camera");if(!(c->ClassID()==Class_ID(SIMPLE_CAM_CLASS_ID,0)||c->ClassID()==Class_ID(LOOKAT_CAM_CLASS_ID,0)))throw std::runtime_error("Not standard");double film=ip->GetRendApertureWidth(),fov=c->GetFOV(ip->GetTime());o<<std::fixed<<std::setprecision(2)<<L"Film width: "<<film<<L" mm\nLens: "<<film/(2*std::tan(fov/2))<<L" mm";if(d.applied)o<<L"\nOriginal: "<<film/(2*std::tan(d.oldFov/2))<<L" mm";}catch(...){o<<L"Standard camera optics only";}SetDlgItemTextW(h,IDC_OPTICS,o.str().c_str());
 }
 void commitFields(HWND h,bool force=false,bool copy=false){
  KillTimer(h,kUpdateTimer);dirty=false;
  try{readFields(h);refresh(h);SetSaveRequiredFlag(TRUE);
   if(force||automatic){apply();refresh(h);status(h,L"Render and camera updated");}else{status(h,L"Preview only - Apply to render");redrawGuide();}
   if(copy){clipboard(h,nukeNodes(plan()));status(h,L"Nuke nodes copied");}
  }catch(const std::exception& e){status(h,wide(e.what()).c_str());redrawGuide();}
 }
 void changeMode(HWND h,int id){
  KillTimer(h,kUpdateTimer);dirty=false;
  int mode=int(SendDlgItemMessageW(h,id,CB_GETCURSEL,0,0));
  try{readFields(h);}catch(...){SendDlgItemMessageW(h,id,CB_SETCURSEL,id==IDC_OMODE?d.omode:d.rmode,0);status(h,L"Complete numeric fields first");return;}
  auto p=plan();
  if(id==IDC_OMODE){d.omode=mode;if(mode==2)d.percent=100.0*(double(p.expanded.w)/p.plate.w-1);}
  else{d.rmode=mode;d.renderValue=mode==0?p.render.w:mode==1?p.render.h:p.scale*100;}
  updateFields(h);commitFields(h);
 }
 INode* selected(){if(!ip||ip->GetSelNodeCount()!=1)throw std::runtime_error("Select one camera");auto* n=ip->GetSelNode(0);if(findModifier(n,this)!=this)throw std::runtime_error("Select this modifier on its camera");return n;}
 GenCamera* standard(INode* n){auto* c=baseCamera(n);auto* obj=n->GetObjectRef();int count=0;while(obj&&obj->SuperClassID()==GEN_DERIVOB_CLASS_ID){auto* derived=static_cast<IDerivedObject*>(obj);count+=derived->NumModifiers();obj=derived->GetObjRef();}if(count!=1)throw std::runtime_error("First preview requires this modifier alone on camera");if(!c||!(c->ClassID()==Class_ID(SIMPLE_CAM_CLASS_ID,0)||c->ClassID()==Class_ID(LOOKAT_CAM_CLASS_ID,0)))throw std::runtime_error("Camera adapter pending: Standard cameras only");auto* g=dynamic_cast<GenCamera*>(c);if(!g||g->IsOrtho()||!g->GetFOVControl()||g->GetFOVControl()->IsAnimated())throw std::runtime_error("Requires static perspective FOV");if(uses(ip->GetRootNode(),c,this,false)!=1||uses(ip->GetRootNode(),c,this,true)!=1)throw std::runtime_error("Instanced camera/modifier unsupported");return g;}
 void apply(){auto p=plan();if(!p.centered())throw std::runtime_error("Asymmetric margins need lens shift; use even, centered margins");auto* n=selected();auto* c=standard(n);auto t=ip->GetTime();const float current=c->GetFOV(t);if(d.applied&&std::abs(current-d.appliedFov)>1e-5)throw std::runtime_error("FOV changed externally; refusing to overwrite");Data before=d;if(!d.applied){d.oldFov=current;d.oldW=ip->GetRendWidth();d.oldH=ip->GetRendHeight();d.oldPar=ip->GetRendPixelAspect();}float f=static_cast<float>(expandHorizontalFov(d.oldFov,p));if(std::abs(current-f)>1e-6){SuspendAnimate();AnimateOff();c->SetFOV(t,f);ResumeAnimate();}if(std::abs(c->GetFOV(t)-f)>1e-5){SuspendAnimate();AnimateOff();c->SetFOV(t,current);ResumeAnimate();d=before;throw std::runtime_error("Camera rejected FOV");}if(ip->GetRendWidth()!=p.render.w)ip->SetRendWidth(p.render.w);if(ip->GetRendHeight()!=p.render.h)ip->SetRendHeight(p.render.h);if(std::abs(ip->GetRendPixelAspect()-p.pixelAspect)>1e-6)ip->SetRendPixelAspect(float(p.pixelAspect));d.applied=1;d.appliedFov=f;d.appliedW=p.render.w;d.appliedH=p.render.h;d.appliedPar=float(p.pixelAspect);auto b=p.plateInRender;d.gx0=b.x0/p.render.w;d.gy0=b.y0/p.render.h;d.gx1=b.x1/p.render.w;d.gy1=b.y1/p.render.h;syncRenderDialog();safeFrame(n);redrawGuide();}
 void restore(){if(!d.applied)return;auto* c=standard(selected());auto t=ip->GetTime();if(std::abs(c->GetFOV(t)-d.appliedFov)>1e-5)throw std::runtime_error("FOV changed externally; restore refused");SuspendAnimate();AnimateOff();c->SetFOV(t,d.oldFov);ResumeAnimate();if(ip->GetRendWidth()==d.appliedW&&ip->GetRendHeight()==d.appliedH&&std::abs(ip->GetRendPixelAspect()-d.appliedPar)<1e-6){ip->SetRendWidth(d.oldW);ip->SetRendHeight(d.oldH);ip->SetRendPixelAspect(d.oldPar);}d.applied=0;syncRenderDialog();redrawGuide();}
 static INT_PTR CALLBACK dialog(HWND h,UINT msg,WPARAM wp,LPARAM lp){
  auto* m=reinterpret_cast<OverscanMod*>(GetWindowLongPtrW(h,GWLP_USERDATA));
  if(msg==WM_INITDIALOG){
   m=reinterpret_cast<OverscanMod*>(lp);SetWindowLongPtrW(h,GWLP_USERDATA,lp);
   m->writing=true;
   for(const auto* s:{L"Full resolution",L"Margins (pixels)",L"Overscan (%)"})SendDlgItemMessageW(h,IDC_OMODE,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(s));
   for(const auto* s:{L"Render width",L"Render height",L"Render scale (%)"})SendDlgItemMessageW(h,IDC_RMODE,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(s));
   m->captureLayout(h);m->updateFields(h);try{m->refresh(h);}catch(...){}return TRUE;
  }
  if(!m)return FALSE;
  if(msg==WM_SIZE){m->layout(h);return FALSE;}
  if(msg==WM_DESTROY){KillTimer(h,kUpdateTimer);m->releaseKeys();return FALSE;}
  if(msg==WM_TIMER&&wp==kUpdateTimer){if(m->dirty)m->commitFields(h);else KillTimer(h,kUpdateTimer);return TRUE;}
  if(msg!=WM_COMMAND||m->writing)return FALSE;
  const int id=LOWORD(wp),code=HIWORD(wp);
  const bool edit=id==IDC_PW||id==IDC_PH||id==IDC_PAR||id==IDC_OW||id==IDC_OH||id==IDC_L||id==IDC_R||id==IDC_T||id==IDC_B||id==IDC_RVALUE;
  if(edit){
   if(code==EN_SETFOCUS){if(AcceleratorsEnabled()){DisableAccelerators();m->accelOwned=true;}return TRUE;}
   if(code==EN_KILLFOCUS){m->releaseKeys();if(m->dirty)m->commitFields(h);return TRUE;}
   if(code==EN_CHANGE){m->dirty=true;SetTimer(h,kUpdateTimer,500,nullptr);return TRUE;}
   return FALSE;
  }
  if((id==IDC_OMODE||id==IDC_RMODE)&&code==CBN_SELCHANGE){m->changeMode(h,id);return TRUE;}
  if(code!=BN_CLICKED)return FALSE;
  if(id==IDC_PLUGIN_UPDATE){try{updater::launch(h,instance);}catch(const std::exception& e){m->status(h,wide(e.what()).c_str());}return TRUE;}
  if(id==IDC_GUIDE){m->d.show=IsDlgButtonChecked(h,id)==BST_CHECKED;SetSaveRequiredFlag(TRUE);redrawGuide();return TRUE;}
  if(id==IDC_AUTO){m->automatic=IsDlgButtonChecked(h,id)==BST_CHECKED;SetSaveRequiredFlag(TRUE);if(m->automatic)m->commitFields(h);else m->status(h,L"Manual update");return TRUE;}
  if(id==IDC_APPLY||id==IDC_COPY){m->commitFields(h,id==IDC_APPLY,id==IDC_COPY);return TRUE;}
  if(id==IDC_RESTORE){try{KillTimer(h,kUpdateTimer);m->dirty=false;m->restore();m->automatic=false;CheckDlgButton(h,IDC_AUTO,BST_UNCHECKED);m->refresh(h);m->status(h,L"Restored; auto update off");SetSaveRequiredFlag(TRUE);}catch(const std::exception& e){m->status(h,wide(e.what()).c_str());}return TRUE;}
  return FALSE;
 }
 void BeginEditParams(IObjParam* p,ULONG f,Animatable* prev) override{Modifier::BeginEditParams(p,f,prev);ip=p;initDefaults();panel=p->AddRollupPage(instance,MAKEINTRESOURCEW(IDD_OVERSCAN),dialog,name,reinterpret_cast<LPARAM>(this));redrawGuide();}
 void EndEditParams(IObjParam* p,ULONG f,Animatable* next) override{if(panel){KillTimer(panel,kUpdateTimer);if(dirty){try{readFields(panel);SetSaveRequiredFlag(TRUE);}catch(...){}dirty=false;}p->DeleteRollupPage(panel);}releaseKeys();panel=nullptr;ip=nullptr;Modifier::EndEditParams(p,f,next);}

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
   gw->setColor(TEXT_COLOR,0.25f,0.82f,0.93f);
   std::wstring plate=L"Plate "+std::to_wstring(p.plate.w)+L" x "+std::to_wstring(p.plate.h);
   std::wstring full=L"Overscan "+std::to_wstring(p.expanded.w)+L" x "+std::to_wstring(p.expanded.h);
   std::wstring render=L"Render "+std::to_wstring(p.render.w)+L" x "+std::to_wstring(p.render.h);
   if(!applied)render+=L" (preview)";
   IPoint3 p1(int(x)+8,int(y)+8,0),p2(int(x)+8,int(y)+30,0),p3(int(x)+8,int(y)+52,0);
   gw->wText(&p1,plate.c_str());gw->setColor(TEXT_COLOR,0.9f,0.72f,0.25f);gw->wText(&p2,full.c_str());gw->wText(&p3,render.c_str());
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
