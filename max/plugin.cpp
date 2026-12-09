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
#include "overscan.hpp"
#include "resource.h"
using namespace overscan;
namespace {
HINSTANCE instance{};
const Class_ID kClass(0x6b4f2a17,0x19c00371);
constexpr USHORT kChunk=0x6f01;
constexpr wchar_t name[]=L"Overscan Modifier";
struct Data {
 int version=1, pw=3840,ph=2160, left=70,right=70,top=50,bottom=50;
 int omode=0,rmode=0,fullW=3980,fullH=2260,show=1;
 double percent=10,renderValue=1990,par=1;
 int applied=0,oldW=0,oldH=0,appliedW=0,appliedH=0;
 float oldFov=0,appliedFov=0,oldPar=1,appliedPar=1;
 double gx0=0,gy0=0,gx1=0,gy1=0;
};
class OverscanMod;
OverscanMod* findModifier(INode* node, const OverscanMod* wanted=nullptr);
CameraObject* baseCamera(INode* n){if(!n||!n->GetObjectRef())return nullptr;auto* b=n->GetObjectRef()->FindBaseObject();return b&&b->SuperClassID()==CAMERA_CLASS_ID?dynamic_cast<CameraObject*>(b):nullptr;}
int uses(INode* root,CameraObject* cam,const OverscanMod* mod,bool countMod){if(!root)return 0;int res=countMod?(findModifier(root,mod)?1:0):(baseCamera(root)==cam?1:0);for(int j=0;j<root->NumberOfChildren();++j)res+=uses(root->GetChildNode(j),cam,mod,countMod);return res;}
std::wstring wide(const std::string& s){return {s.begin(),s.end()};}
void clipboard(HWND h,const std::string& s){std::wstring ws=wide(s);auto mem=GlobalAlloc(GMEM_MOVEABLE,(ws.size()+1)*sizeof(wchar_t));if(!mem)throw std::runtime_error("Clipboard allocation failed");auto p=GlobalLock(mem);if(!p){GlobalFree(mem);throw std::runtime_error("Clipboard lock failed");}std::memcpy(p,ws.c_str(),(ws.size()+1)*sizeof(wchar_t));GlobalUnlock(mem);if(!OpenClipboard(h)){GlobalFree(mem);throw std::runtime_error("Clipboard unavailable");}EmptyClipboard();if(!SetClipboardData(CF_UNICODETEXT,mem)){GlobalFree(mem);CloseClipboard();throw std::runtime_error("Clipboard write failed");}CloseClipboard();}
class OverscanMod final:public Modifier {
public:
 Data d; IObjParam* ip=nullptr; HWND panel=nullptr;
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
 RefTargetHandle Clone(RemapDir& remap) override{auto* m=new OverscanMod;m->d=d;BaseClone(this,m,remap);return m;}
 IOResult Save(ISave* s) override{if(Modifier::Save(s)!=IO_OK)return IO_ERROR;s->BeginChunk(kChunk);ULONG n=0;auto r=s->WriteVoid(&d,sizeof(d),&n);s->EndChunk();return r==IO_OK&&n==sizeof(d)?IO_OK:IO_ERROR;}
 IOResult Load(ILoad* s) override{if(Modifier::Load(s)!=IO_OK)return IO_ERROR;IOResult r;while((r=s->OpenChunk())==IO_OK){if(s->CurChunkID()==kChunk){Data tmp{};ULONG n=0;auto rr=s->ReadVoid(&tmp,sizeof(tmp),&n);if(rr!=IO_OK||n!=sizeof(tmp)||tmp.version!=1){s->CloseChunk();return IO_ERROR;}d=tmp;}s->CloseChunk();}return r==IO_END?IO_OK:r;}
 Plan plan() const{Input i{{d.pw,d.ph},{d.left,d.right,d.top,d.bottom},static_cast<RenderMode>(d.rmode),d.renderValue,d.par};if(d.omode==0)i.margin=fromSize(i.plate,{d.fullW,d.fullH});else if(d.omode==2)i.margin=fromPercent(i.plate,d.percent);return calculate(i);}
 static double number(HWND h,int id){wchar_t b[128]{};GetDlgItemTextW(h,id,b,128);wchar_t* e=nullptr;double v=wcstod(b,&e);if(e==b||*e||!std::isfinite(v))throw std::runtime_error("Invalid numeric field");return v;}
 static int integer(HWND h,int id){double v=number(h,id);if(v<0||v>100000||v!=std::floor(v))throw std::runtime_error("Expected integer, 0-100000");return int(v);}
 static void put(HWND h,int id,double value){std::wostringstream s;s.precision(12);s<<value;SetDlgItemTextW(h,id,s.str().c_str());}
 void updateFields(HWND h){put(h,IDC_PW,d.pw);put(h,IDC_PH,d.ph);put(h,IDC_PAR,d.par);put(h,IDC_OW,d.omode==2?d.percent:d.fullW);put(h,IDC_OH,d.fullH);put(h,IDC_L,d.left);put(h,IDC_R,d.right);put(h,IDC_T,d.top);put(h,IDC_B,d.bottom);put(h,IDC_RVALUE,d.renderValue);SendDlgItemMessageW(h,IDC_OMODE,CB_SETCURSEL,d.omode,0);SendDlgItemMessageW(h,IDC_RMODE,CB_SETCURSEL,d.rmode,0);CheckDlgButton(h,IDC_GUIDE,d.show?BST_CHECKED:BST_UNCHECKED);}
 void readFields(HWND h){Data old=d;try{d.pw=integer(h,IDC_PW);d.ph=integer(h,IDC_PH);d.par=number(h,IDC_PAR);d.omode=int(SendDlgItemMessageW(h,IDC_OMODE,CB_GETCURSEL,0,0));d.rmode=int(SendDlgItemMessageW(h,IDC_RMODE,CB_GETCURSEL,0,0));d.renderValue=number(h,IDC_RVALUE);d.show=IsDlgButtonChecked(h,IDC_GUIDE)==BST_CHECKED;if(d.omode==0){d.fullW=integer(h,IDC_OW);d.fullH=integer(h,IDC_OH);}else if(d.omode==1){d.left=integer(h,IDC_L);d.right=integer(h,IDC_R);d.top=integer(h,IDC_T);d.bottom=integer(h,IDC_B);}else if(d.omode==2)d.percent=number(h,IDC_OW);else throw std::runtime_error("Invalid mode");auto p=plan();d.fullW=p.expanded.w;d.fullH=p.expanded.h;d.left=p.margin.left;d.right=p.margin.right;d.top=p.margin.top;d.bottom=p.margin.bottom;}catch(...){d=old;throw;}}
 void refresh(HWND h){auto p=plan();std::wostringstream s;s<<L"Overscan "<<p.expanded.w<<L" x "<<p.expanded.h<<L"\nRender "<<p.render.w<<L" x "<<p.render.h;SetDlgItemTextW(h,IDC_RESULT,s.str().c_str());}
 INode* selected(){if(!ip||ip->GetSelNodeCount()!=1)throw std::runtime_error("Select one camera");auto* n=ip->GetSelNode(0);if(findModifier(n,this)!=this)throw std::runtime_error("Select this modifier on its camera");return n;}
 GenCamera* standard(INode* n){auto* c=baseCamera(n);auto* obj=n->GetObjectRef();int count=0;while(obj&&obj->SuperClassID()==GEN_DERIVOB_CLASS_ID){auto* derived=static_cast<IDerivedObject*>(obj);count+=derived->NumModifiers();obj=derived->GetObjRef();}if(count!=1)throw std::runtime_error("First preview requires this modifier alone on camera");if(!c||!(c->ClassID()==Class_ID(SIMPLE_CAM_CLASS_ID,0)||c->ClassID()==Class_ID(LOOKAT_CAM_CLASS_ID,0)))throw std::runtime_error("Camera adapter pending: Standard cameras only");auto* g=dynamic_cast<GenCamera*>(c);if(!g||g->IsOrtho()||g->GetFOVType()!=0 /* horizontal FOV mode */||!g->GetFOVControl()||g->GetFOVControl()->IsAnimated())throw std::runtime_error("Requires static perspective horizontal FOV");if(uses(ip->GetRootNode(),c,this,false)!=1||uses(ip->GetRootNode(),c,this,true)!=1)throw std::runtime_error("Instanced camera/modifier unsupported");return g;}
 void apply(){auto p=plan();if(!p.centered())throw std::runtime_error("Asymmetric offset adapter pending");auto* n=selected();auto* c=standard(n);auto t=ip->GetTime();const float current=c->GetFOV(t);if(d.applied&&std::abs(current-d.appliedFov)>1e-5)throw std::runtime_error("FOV changed externally; refusing to overwrite");Data before=d;if(!d.applied){d.oldFov=current;d.oldW=ip->GetRendWidth();d.oldH=ip->GetRendHeight();d.oldPar=ip->GetRendPixelAspect();}float f=static_cast<float>(expandHorizontalFov(d.oldFov,p));SuspendAnimate();AnimateOff();c->SetFOV(t,f);ResumeAnimate();if(std::abs(c->GetFOV(t)-f)>1e-5){SuspendAnimate();AnimateOff();c->SetFOV(t,current);ResumeAnimate();d=before;throw std::runtime_error("Camera rejected FOV");}ip->SetRendWidth(p.render.w);ip->SetRendHeight(p.render.h);ip->SetRendPixelAspect(float(p.pixelAspect));d.applied=1;d.appliedFov=f;d.appliedW=p.render.w;d.appliedH=p.render.h;d.appliedPar=float(p.pixelAspect);auto b=p.plateInRender;d.gx0=b.x0/p.render.w;d.gy0=b.y0/p.render.h;d.gx1=b.x1/p.render.w;d.gy1=b.y1/p.render.h;ip->RedrawViews(t);}
 void restore(){if(!d.applied)return;auto* c=standard(selected());auto t=ip->GetTime();if(std::abs(c->GetFOV(t)-d.appliedFov)>1e-5)throw std::runtime_error("FOV changed externally; restore refused");SuspendAnimate();AnimateOff();c->SetFOV(t,d.oldFov);ResumeAnimate();if(ip->GetRendWidth()==d.appliedW&&ip->GetRendHeight()==d.appliedH&&std::abs(ip->GetRendPixelAspect()-d.appliedPar)<1e-6){ip->SetRendWidth(d.oldW);ip->SetRendHeight(d.oldH);ip->SetRendPixelAspect(d.oldPar);}d.applied=0;ip->RedrawViews(t);}
 static INT_PTR CALLBACK dialog(HWND h,UINT msg,WPARAM wp,LPARAM lp){auto* m=reinterpret_cast<OverscanMod*>(GetWindowLongPtrW(h,GWLP_USERDATA));if(msg==WM_INITDIALOG){m=reinterpret_cast<OverscanMod*>(lp);SetWindowLongPtrW(h,GWLP_USERDATA,lp);for(const auto* s:{L"Target resolution",L"Four margins (px)",L"Percentage (total)"})SendDlgItemMessageW(h,IDC_OMODE,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(s));for(const auto* s:{L"Render width",L"Render height",L"Render scale %"})SendDlgItemMessageW(h,IDC_RMODE,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(s));m->updateFields(h);try{m->refresh(h);}catch(...){}return TRUE;}if(!m||msg!=WM_COMMAND)return FALSE;int id=LOWORD(wp);if(id==IDC_OMODE&&HIWORD(wp)==CBN_SELCHANGE){const int mode=int(SendDlgItemMessageW(h,IDC_OMODE,CB_GETCURSEL,0,0));put(h,IDC_OW,mode==2?m->d.percent:m->d.fullW);return TRUE;}if(id!=IDC_UPDATE&&id!=IDC_APPLY&&id!=IDC_RESTORE&&id!=IDC_COPY&&id!=IDC_GUIDE)return FALSE;try{if(id==IDC_RESTORE)m->restore();else if(id==IDC_GUIDE){m->d.show=IsDlgButtonChecked(h,IDC_GUIDE)==BST_CHECKED;m->ip->RedrawViews(m->ip->GetTime());}else{m->readFields(h);m->refresh(h);if(id==IDC_APPLY)m->apply();if(id==IDC_COPY)clipboard(h,nukeNodes(m->plan()));}SetSaveRequiredFlag(TRUE);SetDlgItemTextW(h,IDC_STATUS,id==IDC_APPLY?L"Camera applied":id==IDC_RESTORE?L"Native camera restored":id==IDC_COPY?L"Planned nodes copied":L"Plan updated; Apply to camera");}catch(const std::exception& e){MessageBoxW(h,wide(e.what()).c_str(),name,MB_OK|MB_ICONWARNING);}return TRUE;}
 void BeginEditParams(IObjParam* p,ULONG f,Animatable* prev) override{Modifier::BeginEditParams(p,f,prev);ip=p;panel=p->AddRollupPage(instance,MAKEINTRESOURCEW(IDD_OVERSCAN),dialog,name,reinterpret_cast<LPARAM>(this));}
 void EndEditParams(IObjParam* p,ULONG f,Animatable* next) override{if(panel)p->DeleteRollupPage(panel);panel=nullptr;ip=nullptr;Modifier::EndEditParams(p,f,next);}
};
OverscanMod* findModifier(INode* n,const OverscanMod* wanted){if(!n)return nullptr;Object* o=n->GetObjectRef();while(o&&o->SuperClassID()==GEN_DERIVOB_CLASS_ID){auto* d=static_cast<IDerivedObject*>(o);for(int k=0;k<d->NumModifiers();k++){auto* m=d->GetModifier(k);if(m&&m->ClassID()==kClass&&(!wanted||m==wanted))return static_cast<OverscanMod*>(m);}o=d->GetObjRef();}return nullptr;}
class Guide final:public ViewportDisplayCallback{public:BOOL Foreground() override{return TRUE;}void GetViewportRect(TimeValue,ViewExp* v,Rect* r) override{RECT q{};GetClientRect(v->GetHWnd(),&q);*r=q;}void Display(TimeValue t,ViewExp* v,int) override{if(!v||!v->getSFDisplay())return;auto* n=v->GetViewCamera();auto* m=findModifier(n);if(!m||!m->IsEnabled()||!m->d.show||!m->d.applied)return;auto* ip=GetCOREInterface();auto* c=baseCamera(n);const auto& d=m->d;if(!c||std::abs(c->GetFOV(t)-d.appliedFov)>1e-5||ip->GetRendWidth()!=d.appliedW||ip->GetRendHeight()!=d.appliedH||std::abs(ip->GetRendPixelAspect()-d.appliedPar)>1e-6)return;auto* gw=v->getGW();if(!gw)return;RECT q{};GetClientRect(v->GetHWnd(),&q);double a=double(d.appliedW)*d.appliedPar/d.appliedH;double w=std::min(double(q.right),q.bottom*a),h=w/a,x=(q.right-w)/2,y=(q.bottom-h)/2;auto pt=[&](double xx,double yy){return IPoint3(int(std::lround(x+w*xx)),int(std::lround(y+h*yy)),0);};IPoint3 points[4]={pt(d.gx0,d.gy0),pt(d.gx1,d.gy0),pt(d.gx1,d.gy1),pt(d.gx0,d.gy1)};gw->setColor(LINE_COLOR,0.25f,0.82f,0.93f);gw->hPolyline(4,points,nullptr,nullptr,TRUE,nullptr);}} guide;
class Desc final:public ClassDesc{public:int IsPublic() override{return 1;}void* Create(BOOL) override{return new OverscanMod;}const MCHAR* ClassName() override{return name;}const MCHAR* NonLocalizedClassName() override{return name;}SClass_ID SuperClassID() override{return OSM_CLASS_ID;}Class_ID ClassID() override{return kClass;}const MCHAR* Category() override{return L"VFX";}} desc;
}
BOOL WINAPI DllMain(HINSTANCE h,DWORD reason,LPVOID){if(reason==DLL_PROCESS_ATTACH){instance=h;DisableThreadLibraryCalls(h);}return TRUE;}
extern "C" __declspec(dllexport) const MCHAR* LibDescription(){return name;}
extern "C" __declspec(dllexport) int LibNumberClasses(){return 1;}
extern "C" __declspec(dllexport) ClassDesc* LibClassDesc(int i){return i==0?&desc:nullptr;}
extern "C" __declspec(dllexport) ULONG LibVersion(){return VERSION_3DSMAX;}
extern "C" __declspec(dllexport) int LibInitialize(){GetCOREInterface()->RegisterViewportDisplayCallback(FALSE,&guide);return TRUE;}
extern "C" __declspec(dllexport) int LibShutdown(){GetCOREInterface()->UnRegisterViewportDisplayCallback(FALSE,&guide);return TRUE;}
