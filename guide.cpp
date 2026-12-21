#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d9.h>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <algorithm>
#include <cstdarg>

using D=IDirect3DDevice9;
struct Vec {
 float x,y,z;
 Vec operator+(Vec b)const{return {x+b.x,y+b.y,z+b.z};}
 Vec operator-(Vec b)const{return {x-b.x,y-b.y,z-b.z};}
 Vec operator*(float s)const{return {x*s,y*s,z*s};}
 float dot(Vec b)const{return x*b.x+y*b.y+z*b.z;}
 float sq()const{return dot(*this);}
 Vec unit()const{return *this*(1.f/std::sqrt(std::max(.000001f,sq())));}
};
struct Row{Vec v;float t; float at(Vec p)const{return v.dot(p)+t;}};
struct Cam{Row x,y,z,w; Vec eye()const{return x.v*(-x.t/x.v.sq())+y.v*(-y.t/y.v.sq())+w.v*(-w.t/w.v.sq());}};
struct P{Vec p;float f,r;};
struct Route{
 char name[16];int n;P path[4096];
 const P& at(int i)const{return path[(i+n)%n];}
 Vec dir(int i)const{return (at(i+1).p-at(i-1).p).unit();}
};
static Route routes[24];
static bool ready,qa;
static int frame;
static void logmsg(const char* fmt,...){
 if(!qa)return;
 auto f=fopen("revo-line.log","a");if(!f)return;
 va_list v;va_start(v,fmt);vfprintf(f,fmt,v);va_end(v);fclose(f);
}
static bool load(){
 auto f=fopen("revo-line.bin","rb");if(!f)return false;
 char sig[4];bool ok=fread(sig,1,4,f)==4&&!memcmp(sig,"SRL1",4);
 for(auto& r:routes){
  if(!ok||fread(r.name,1,16,f)!=16||fread(&r.n,4,1,f)!=1||r.n<500||r.n>=4096||fread(r.path,sizeof(P),r.n,f)!=(unsigned)r.n){ok=false;break;}
  r.name[15]=0;
 }
 fclose(f);return ok;
}
struct Sample{Cam m;int hits,reg;};
static Sample samples[2];
static int ns;
// Vertex constants c8-c11 contain ViewProj. Reject mirror and model-local transforms.
static void consider(Cam m,int reg){
 float a=m.x.v.sq(),b=m.y.v.sq(),c=m.w.v.sq();
 if(!(c>.997f&&c<1.003f&&a>.15f&&a<7&&b>.5f&&b<18&&fabsf(m.z.v.dot(m.w.v)-1)<.015f&&fabsf(m.x.v.dot(m.y.v))<.002f&&fabsf(m.w.v.dot(m.x.v))<.002f&&fabsf(m.w.v.dot(m.y.v))<.002f))return;
 Vec e=m.eye();if(!(e.sq()>4&&e.sq()<5000000))return;
 for(int i=0;i<ns;i++)if(!memcmp(&samples[i].m,&m,sizeof m)){samples[i].hits++;return;}
 if(ns<2)samples[ns++]={m,1,reg};
}
using Constants=HRESULT(WINAPI*)(D*,UINT,const float*,UINT);
static Constants constants;
static HRESULT WINAPI setc(D*d,UINT reg,const float*p,UINT count){
 if(ns<2&&p&&count>=4&&ready&&reg<=8&&reg+count>=12){
  {UINT i=8-reg;
   Cam m;memcpy(&m,p+i*4,sizeof(m));consider(m,reg+i);
   float t[16];for(int x=0;x<4;x++)for(int y=0;y<4;y++)t[4*x+y]=p[4*(i+y)+x];
   memcpy(&m,t,sizeof m);consider(m,1000+reg+i);
  }
 }
 return constants(d,reg,p,count);
}
struct Vertex{float x,y,z,rhw;DWORD color;};
static Vertex vertices[960];
static int used;
static constexpr float bias=.004f;
static float height=0.f;
static bool calibrated=false;
static constexpr int zmode=D3DCMP_LESSEQUAL;
// Keep the full-resolution world depth across the post-processing passes.
static IDirect3DSurface9* sceneDepth;
static void paint(D*d){
 if(!used)return;
 IDirect3DStateBlock9* state=nullptr;
 if(FAILED(d->CreateStateBlock(D3DSBT_ALL,&state)))return;
 d->SetVertexShader(nullptr);d->SetPixelShader(nullptr);
 auto rs=[&](D3DRENDERSTATETYPE s,DWORD v){d->SetRenderState(s,v);};
 rs(D3DRS_ZENABLE,D3DZB_TRUE);rs(D3DRS_ZWRITEENABLE,0);rs(D3DRS_ZFUNC,zmode);
 rs(D3DRS_CULLMODE,D3DCULL_NONE);rs(D3DRS_ALPHATESTENABLE,0);rs(D3DRS_FOGENABLE,0);
 rs(D3DRS_LIGHTING,0);rs(D3DRS_STENCILENABLE,0);rs(D3DRS_ALPHABLENDENABLE,1);
 rs(D3DRS_SCISSORTESTENABLE,0);rs(D3DRS_CLIPPLANEENABLE,0);rs(D3DRS_COLORWRITEENABLE,15);
 rs(D3DRS_BLENDOP,D3DBLENDOP_ADD);rs(D3DRS_SRCBLEND,D3DBLEND_SRCALPHA);rs(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);
 rs(D3DRS_SEPARATEALPHABLENDENABLE,FALSE);rs(D3DRS_DEPTHBIAS,0);rs(D3DRS_SLOPESCALEDEPTHBIAS,0);
 d->SetTexture(0,nullptr);d->SetTextureStageState(0,D3DTSS_COLOROP,D3DTOP_SELECTARG1);
 d->SetTextureStageState(0,D3DTSS_ALPHAOP,D3DTOP_SELECTARG1);
 d->SetTextureStageState(0,D3DTSS_COLORARG1,D3DTA_DIFFUSE);d->SetTextureStageState(0,D3DTSS_ALPHAARG1,D3DTA_DIFFUSE);
 d->SetTextureStageState(1,D3DTSS_COLOROP,D3DTOP_DISABLE);
 d->SetTextureStageState(1,D3DTSS_ALPHAOP,D3DTOP_DISABLE);
 d->SetFVF(D3DFVF_XYZRHW|D3DFVF_DIFFUSE);
 auto hr=d->DrawPrimitiveUP(D3DPT_TRIANGLELIST,used/3,vertices,sizeof(Vertex));
 if(qa&&frame%120==0)logmsg("draw %x height=%.2f bias=%.6f zmode=%d\n",(unsigned)hr,height,bias,zmode);
 state->Apply();state->Release();
}
static Route *active,*selected;
static int cursor,sign;
static float speed,blend[4096];
static Vec prev;
static ULONGLONG last;
static int trackAge,against;
struct Motion {
 struct Point{ULONGLONG t;Vec eye;};
 Point ring[64]{};
 int head=0,n=0;
 float velocity(ULONGLONG time,Vec p,bool reset){
  if(reset)n=0;
  ring[head]={time,p};head=(head+1)%64;n=std::min(n+1,64);
  int count=0;float sum=0,sq=0;Vec total={},weighted={};
  for(int i=1;i<=n;i++){
   const auto& v=ring[(head+64-i)%64];
   float t=(time-v.t)*.001f;if(t>.18f)break;
   ++count;sum+=t;sq+=t*t;
   total=total+(v.eye-p);weighted=weighted+(v.eye-p)*t;
  }
  float den=sq*count-sum*sum;
  return den>1e-5f?std::min(80.f,std::sqrt((weighted*count-total*sum).sq())/den):0;
 }
} motion;
static void render(D*d){
 used=0;
 if(!ready||!ns)return;
 if(frame%30==0||(!active&&frame%5==0)){
  FILE* map=fopen("../logs/current-route.txt","r");
  if(map){
   char name[16]={};
   if(fscanf(map,"%15s",name)==1)for(auto& r:routes)if(!strcmp(name,r.name)&&selected!=&r){
     selected=&r;active=nullptr;calibrated=false;logmsg("track %s\n",name);
   }
   fclose(map);
  }
 }
 D3DVIEWPORT9 vp{};d->GetViewport(&vp);
 IDirect3DSurface9 *depth=nullptr;d->GetDepthStencilSurface(&depth);
 D3DSURFACE_DESC desc{};if(depth){depth->GetDesc(&desc);depth->Release();}
 auto biggest=std::max_element(samples,samples+ns,[](const Sample&a,const Sample&b){return a.hits<b.hits;});
 if(qa&&frame%120==0){
  logmsg("%d view=%ux%u Z=%ux%u candidates=%d\n",frame,vp.Width,vp.Height,desc.Width,desc.Height,ns);
  for(int i=0;i<ns;i++)if(i<2){
   auto& s=samples[i];auto e=s.m.eye();auto w=s.m.w.v;
   logmsg(" c%d*%d xyz %.2f %.2f %.2f fwd %.2f %.2f %.2f xy %.2f %.2f zn %.3f\n",s.reg,s.hits,e.x,e.y,e.z,w.x,w.y,w.z,s.m.x.v.sq(),s.m.y.v.sq(),s.m.z.at(e));
  }
 }
 if(vp.Width<800||vp.Height<440)return;
 Cam m=biggest->m;
 for(int i=0;i<ns;i++){
   auto& q=samples[i].m;
   if(q.z.at(q.eye())>-.4f&&q.z.at(q.eye())<-.1f){m=q;break;}
 }
 // The results and replay cameras zoom independently of the driver's view.
 if(fabsf(m.y.v.sq()-3.f)>.06f || fabsf(m.z.at(m.eye())+.2f)>.05f)return;
 // The route's vertical origin differs between environments. Acquire the
 // chase height on a straight, then keep that offset through jumps and bends.
 Vec world=m.eye();
 if(!selected){
  float best=100;
  for(auto& r:routes)for(int k=0;k<r.n;k++){
   auto q=world-r.path[k].p;
   float score=q.x*q.x+q.z*q.z+q.y*q.y*.04f+30*(1-fabsf(m.w.v.dot(r.dir(k))));
   if(score<best){best=score;selected=&r;}
  }
  if(!selected)return;
 }
 if(!calibrated || frame%15==0){
  int best=-1;float distance=225;
  for(int j=0;j<selected->n;j++){
   Vec delta=world-selected->path[j].p;
   float cost=delta.x*delta.x+delta.z*delta.z;
   if(cost<distance){best=j;distance=cost;}
  }
  if(best<0)return;
  Vec f=selected->dir(best);
  if(!calibrated&& (fabsf(m.w.v.dot(f))<.75f||fabsf(m.w.v.y)>.46f))return;
  Vec delta=world-selected->path[best].p;
  float along=(delta.x*f.x+delta.z*f.z)/std::max(.1f,f.x*f.x+f.z*f.z);
  float offset=delta.y-along*f.y-2.25f;
  if(!calibrated|| (fabsf(height-offset)>1.4f&&distance<60&&fabsf(m.w.v.dot(f))>.9f&&fabsf(f.y)<.06f&&m.w.v.y<-.04f&&m.w.v.y>-.23f)){
    height=offset;calibrated=true;
  }else if(distance<48&&fabsf(f.y)<.08f&&fabsf(height-offset)<.75f){
    height+=.08f*(offset-height);
  }
 }
 m.x.t+=m.x.v.y*height;m.y.t+=m.y.v.y*height;
 m.z.t+=m.z.v.y*height;m.w.t+=m.w.v.y*height;
 auto eye=m.eye();
 ULONGLONG now=GetTickCount64();
 float dt=float(now-last)*.001f;
 // The paused game still submits the 3D world behind the UI.
 static Vec previousEye;
 static unsigned still;
 still=(world-previousEye).sq()<.000001f ? still+1 : 0;
 previousEye=world;
 if(still>=5)return;
 auto dist=eye-prev;
 bool cut=dt>.35f||dist.sq()>100;
 if(cut||!active){active=nullptr;trackAge=0;}
 speed=motion.velocity(now,eye,cut||!active);
 prev=eye;last=now;
 Vec gaze=m.w.v,probe=eye+gaze*5;
 float score=400;int index=0;Route* hit=nullptr;
 auto test=[&](Route& r,int i){
  Vec off=probe-r.path[i].p;
  bool reverse=r.name[strlen(r.name)-1]>='6';
  float cost=off.sq()+((gaze.dot(r.dir(i))<0)!=reverse?1.f:0.f)+30*(1-fabsf(gaze.dot(r.dir(i))));
  if(cost<score){score=cost;hit=&r;index=i;}
 };
 if(active)for(int i=-15;i<=15;i++)test(*active,(cursor+i+active->n)%active->n);
 if(!active||score>225){
  if(selected)for(int i=0;i<selected->n;i++)test(*selected,i);
  if(!selected||!hit)for(auto& r:routes)for(int i=0;i<r.n;i++)test(r,i);
 }
 if(!hit){active=nullptr;return;}
 if(active!=hit){
  active=hit;trackAge=against=0;sign=gaze.dot(hit->dir(index))>0?1:-1;
  std::fill_n(blend,4096,-1.f);
 }
 cursor=index;++trackAge;
 const auto& r=*hit;
 if(trackAge<3||fabsf(gaze.y)>.58f||fabsf(eye.y-r.at(index).p.y)>7)return;
 if(sign*gaze.dot(hit->dir(index))<-.65f&&sign*dist.dot(hit->dir(index))<-.1f)++against;
 else against=0;
 if(against>18){sign=-sign;against=0;std::fill_n(blend,4096,-1.f);}
 if(trackAge<12)sign=gaze.dot(hit->dir(index))>0?1:-1;
 auto project=[&](Vec p,DWORD color){
  float w=m.w.at(p);
  float x=m.x.at(p)/w,y=m.y.at(p)/w;
  float z=m.z.at(p)/w-bias*std::min(1.f,38.f/w);
  return Vertex{vp.X+(1+x)*vp.Width*.5f,vp.Y+(1-y)*vp.Height*.5f,z,1/w,color};
 };
 int markers=(r.n+1)/2;
 for(int i=-3;i<=74;i++){
  int j=(index+sign*i+r.n)%r.n;
  if((j*markers)/r.n==((j+1)*markers)/r.n)continue;
  const auto& pt=r.at(j);
  float w=m.w.at(pt.p);if(w<6||w>144)continue;
  float sx=m.x.at(pt.p)/w,sy=m.y.at(pt.p)/w;
  if(sy<-.28f&&fabsf(sx)>.49f&&fabsf(sx)<.98f)continue;
  float target=sign>0?pt.f:pt.r;
  float excess=speed-target;
  float want=std::clamp((excess+7.f)/10.f,0.f,1.f);
  auto& state=blend[j];
  state=state<0||i>66?want:state+(want-state)*std::min(1.f,dt*7.f);
  float a=std::clamp((144-w)*.03f,0.f,1.f)*std::clamp((w-6)*.42f,0.f,1.f)*.86f;
  int red=std::min(255,int(40+state*450)),green=std::min(245,int(45+(1-state)*445));
  DWORD color=(DWORD(a*255)<<24)|(red<<16)|(green<<8)|36;
  Vec f=r.dir(j)*float(sign),side=Vec{-f.z,0,f.x}.unit();
  Vec center=pt.p+Vec{0,.11f,0};
  auto point=[&](float lateral,float along){return project(center+side*lateral+f*along,color);};
  if(used+12>960)break;
  for(float lr:{-1.f,1.f}){
   Vertex a=point(0,1),b=point(lr*.77f,.06f),c=point(lr*.77f,-.91f),e=point(0,.03f);
   for(auto v:{a,b,c,a,c,e})vertices[used++]=v;
  }
 }
 if(qa&&frame%60==0)logmsg(" line %s %d dir%d speed=%.1f target=%.1f cost=%.1f h=%.1f vertices=%d\n",r.name,index,sign,speed*3.6f,r.at(index).f*3.6f,score,eye.y-r.at(index).p.y,used);
 paint(d);
}
using Target=HRESULT(WINAPI*)(D*,DWORD,IDirect3DSurface9*);
static Target swapTarget;
static bool done;
static HRESULT WINAPI changeTarget(D*d,DWORD i,IDirect3DSurface9*t){
 if(!i&&ns&&!done){
  D3DVIEWPORT9 v{};d->GetViewport(&v);
  if(v.Width>=960&&v.Width*9==v.Height*16){
   IDirect3DSurface9 *ds=nullptr;d->GetDepthStencilSurface(&ds);
   if(ds){
    D3DSURFACE_DESC desc{};ds->GetDesc(&desc);ds->Release();
    if(desc.Width==v.Width&&desc.Height==v.Height){done=true;d->GetDepthStencilSurface(&sceneDepth);}
   }
  }
 }
 return swapTarget(d,i,t);
}
using End=HRESULT(WINAPI*)(D*);
static End finish;
static HRESULT WINAPI end(D*d){
 ++frame;
 if(qa&&frame%120==0)logmsg("end %d n=%d\n",frame,ns);
 if(sceneDepth){
  IDirect3DSurface9* old=nullptr;d->GetDepthStencilSurface(&old);
  HRESULT hr=d->SetDepthStencilSurface(sceneDepth);
  if(SUCCEEDED(hr))render(d);
  d->SetDepthStencilSurface(old);if(old)old->Release();
  sceneDepth->Release();sceneDepth=nullptr;
 }
 done=false;ns=0;return finish(d);
}
template<typename Fn> static void replace(void* obj,int slot,Fn next,Fn& prior){
 auto at=*(void***)obj+slot;
 if(*at==(void*)next)return;
 DWORD old;if(!VirtualProtect(at,sizeof(void*),PAGE_READWRITE,&old))return;
 prior=(Fn)*at;InterlockedExchangePointer(at,(void*)next);
 VirtualProtect(at,sizeof(void*),old,&old);
}
using Create=HRESULT(WINAPI*)(IDirect3D9*,UINT,D3DDEVTYPE,HWND,DWORD,D3DPRESENT_PARAMETERS*,D**);
static Create create;
static HRESULT WINAPI device(IDirect3D9*api,UINT adapt,D3DDEVTYPE type,HWND wnd,DWORD flags,D3DPRESENT_PARAMETERS*pp,D**out){
 auto hr=create(api,adapt,type,wnd,flags,pp,out);
 if(SUCCEEDED(hr)&&out&&*out){
  ready=GetFileAttributesA("revo-line.off")==INVALID_FILE_ATTRIBUTES && load();
  logmsg("device %d %d ready=%d\n",pp->BackBufferWidth,pp->BackBufferHeight,ready);
  if(ready){replace(*out,94,setc,constants);replace(*out,37,changeTarget,swapTarget);replace(*out,42,end,finish);}
 }
 return hr;
}
extern "C" IDirect3D9* WINAPI RevoCreate(UINT sdk){
 qa=GetFileAttributesA("revo-line.debug")!=INVALID_FILE_ATTRIBUTES;
 static HMODULE mod=LoadLibraryA("RevoDX.dll");
 if(!mod)return nullptr;
 auto original=(decltype(&Direct3DCreate9))GetProcAddress(mod,"Direct3DCreate9");
 auto d=original?original(sdk):nullptr;
 if(d)replace(d,16,device,create);
 return d;
}
