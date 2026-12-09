// Native float controller: retains the original track and evaluates at the requested time,
// rather than adding keys or changing the source track during modifier evaluation.
#pragma once
#include <control.h>
#include <cmath>
namespace {
const Class_ID kLiveFov(0x6b4f2a18,0x19c00371);
class LiveFov final : public Control {
 Control* source_=nullptr;
 double factor_=1;
 bool linear_=false;
public:
 float fallback=0.785398163f;
 ~LiveFov() override { DeleteAllRefsFromMe(); }
 void DeleteThis() override { delete this; }
 SClass_ID SuperClassID() override { return CTRL_FLOAT_CLASS_ID; }
 Class_ID ClassID() override { return kLiveFov; }
 void GetClassName(MSTR& s,bool) const override { s=L"Overscan FOV"; }
 int NumRefs() override { return 1; }
 RefTargetHandle GetReference(int i) override { return i==0?source_:nullptr; }
 void SetReference(int i,RefTargetHandle r) override { if(i==0)source_=static_cast<Control*>(r); }
 int NumSubs() override { return 1; }
 Animatable* SubAnim(int i) override { return i==0?source_:nullptr; }
 MSTR SubAnimName(int,bool) override { return L"Original camera FOV"; }
 BOOL IsLeaf() override { return FALSE; }
 int IsKeyable() override { return 0; }
 BOOL IsAnimated() override { return source_&&source_->IsAnimated(); }
 RefResult NotifyRefChanged(const Interval&,RefTargetHandle,PartID&,RefMessage,BOOL) override { return REF_SUCCEED; }
 Control* source() const { return source_; }
 double factor() const { return factor_; }
 bool linear() const {return linear_;}
 void attach(Control* c) { ReplaceReference(0,c); }
 void factor(double value) {configure(value,false);}
 void configure(double value,bool linear){
  if(std::abs(value-factor_)<1e-12&&linear==linear_)return;
  linear_=linear;factor_=value;NotifyDependents(FOREVER,PART_ALL,REFMSG_CHANGE);
 }
 float original(TimeValue t,Interval& valid) const {
  float v=fallback;if(source_)source_->GetValue(t,&v,valid,CTRL_ABSOLUTE);return v;
 }
 void GetValue(TimeValue t,void* val,Interval& valid,GetSetMethod method=CTRL_ABSOLUTE) override {
  float v=original(t,valid);
  if(factor_!=1)v=linear_?float(v*factor_):float(2*std::atan(std::tan(double(v)*0.5)*factor_));
  if(method==CTRL_RELATIVE)*static_cast<float*>(val)+=v;else *static_cast<float*>(val)=v;
 }
 // Edits on the displayed lens are mapped back to the original track; explicit
 // assignments during installation are ignored until the source has been attached.
 bool assigning=false;
 void SetValue(TimeValue t,void* val,int commit=1,GetSetMethod method=CTRL_ABSOLUTE) override {
  if(assigning||!source_)return;
  float v=*static_cast<float*>(val);
  if(method==CTRL_RELATIVE){Interval valid=FOREVER;float current=0;GetValue(t,&current,valid);v+=current;}
  v=linear_?float(v/factor_):float(2*std::atan(std::tan(double(v)*0.5)/factor_));
  source_->SetValue(t,&v,commit,CTRL_ABSOLUTE);
 }
 void Copy(Control* c) override { if(!source_&&c&&c!=this)attach(c); }
 RefTargetHandle Clone(RemapDir& remap) override {
  auto* c=new LiveFov;c->factor_=factor_;c->linear_=linear_;c->fallback=fallback;
  if(source_)c->ReplaceReference(0,remap.CloneRef(source_));
  BaseClone(this,c,remap);return c;
 }
 IOResult Save(ISave* s) override {
  if(Control::Save(s)!=IO_OK)return IO_ERROR;
  s->BeginChunk(0x6f10);ULONG n=0;auto r=s->WriteVoid(&factor_,sizeof(factor_),&n);
  if(r==IO_OK&&n==sizeof(factor_))r=s->WriteVoid(&fallback,sizeof(fallback),&n);else r=IO_ERROR;
  s->EndChunk();if(r!=IO_OK||n!=sizeof(fallback))return IO_ERROR;
  int mode=linear_?1:0;s->BeginChunk(0x6f11);r=s->WriteVoid(&mode,sizeof(mode),&n);s->EndChunk();return r==IO_OK&&n==sizeof(mode)?IO_OK:IO_ERROR;
 }
 IOResult Load(ILoad* s) override {
  if(Control::Load(s)!=IO_OK)return IO_ERROR;IOResult r;
  while((r=s->OpenChunk())==IO_OK){
   if(s->CurChunkID()==0x6f10){ULONG n=0;
    if(s->ReadVoid(&factor_,sizeof(factor_),&n)!=IO_OK||n!=sizeof(factor_)||!std::isfinite(factor_)||factor_<=0||
       s->ReadVoid(&fallback,sizeof(fallback),&n)!=IO_OK||n!=sizeof(fallback)){s->CloseChunk();return IO_ERROR;}}
   if(s->CurChunkID()==0x6f11){int mode=0;ULONG n=0;if(s->ReadVoid(&mode,sizeof(mode),&n)!=IO_OK||n!=sizeof(mode)){s->CloseChunk();return IO_ERROR;}linear_=mode!=0;}
   s->CloseChunk();
  }
  return r==IO_END?IO_OK:r;
 }
};
class LiveFovDesc final:public ClassDesc{
public:int IsPublic() override{return 0;}void* Create(BOOL) override{return new LiveFov;}
 const MCHAR* ClassName() override{return L"Overscan FOV";}
 const MCHAR* NonLocalizedClassName() override{return L"Overscan FOV";}
 SClass_ID SuperClassID() override{return CTRL_FLOAT_CLASS_ID;}
 Class_ID ClassID() override{return kLiveFov;}
 const MCHAR* Category() override{return L"";}
} liveFovDesc;
}
