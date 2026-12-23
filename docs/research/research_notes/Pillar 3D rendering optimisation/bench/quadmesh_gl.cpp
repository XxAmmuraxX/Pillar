// Micro-benchmark: quad submission paths and mesh vertex formats. GL 4.5 core, hidden window, GPU timer queries.
#include <windows.h>
#include <GL/gl.h>
#include <GL/glext.h>
#include <GL/wglext.h>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cmath>
#include <cstring>
#include <vector>
#include <string>
#include <algorithm>
#include <random>
#include <functional>
#include <chrono>
#ifdef USE_NV
extern "C" { __declspec(dllexport) DWORD NvOptimusEnablement = 1; }
#else
extern "C" { __declspec(dllexport) DWORD NvOptimusEnablement = 0; }
#endif
#define FN(T,n) static T n;
#define ALL(X) X(PFNGLCREATESHADERPROC,glCreateShader) X(PFNGLSHADERSOURCEPROC,glShaderSource) X(PFNGLCOMPILESHADERPROC,glCompileShader) \
 X(PFNGLGETSHADERIVPROC,glGetShaderiv) X(PFNGLGETSHADERINFOLOGPROC,glGetShaderInfoLog) X(PFNGLCREATEPROGRAMPROC,glCreateProgram) \
 X(PFNGLATTACHSHADERPROC,glAttachShader) X(PFNGLLINKPROGRAMPROC,glLinkProgram) X(PFNGLGETPROGRAMIVPROC,glGetProgramiv) X(PFNGLGETPROGRAMINFOLOGPROC,glGetProgramInfoLog) \
 X(PFNGLUSEPROGRAMPROC,glUseProgram) X(PFNGLCREATEBUFFERSPROC,glCreateBuffers) X(PFNGLNAMEDBUFFERSTORAGEPROC,glNamedBufferStorage) X(PFNGLNAMEDBUFFERDATAPROC,glNamedBufferData) \
 X(PFNGLNAMEDBUFFERSUBDATAPROC,glNamedBufferSubData) X(PFNGLCREATEVERTEXARRAYSPROC,glCreateVertexArrays) X(PFNGLBINDVERTEXARRAYPROC,glBindVertexArray) \
 X(PFNGLVERTEXARRAYVERTEXBUFFERPROC,glVertexArrayVertexBuffer) X(PFNGLVERTEXARRAYELEMENTBUFFERPROC,glVertexArrayElementBuffer) X(PFNGLENABLEVERTEXARRAYATTRIBPROC,glEnableVertexArrayAttrib) \
 X(PFNGLVERTEXARRAYATTRIBFORMATPROC,glVertexArrayAttribFormat) X(PFNGLVERTEXARRAYATTRIBIFORMATPROC,glVertexArrayAttribIFormat) X(PFNGLVERTEXARRAYATTRIBBINDINGPROC,glVertexArrayAttribBinding) \
 X(PFNGLVERTEXARRAYBINDINGDIVISORPROC,glVertexArrayBindingDivisor) X(PFNGLBINDBUFFERBASEPROC,glBindBufferBase) X(PFNGLDRAWELEMENTSINSTANCEDPROC,glDrawElementsInstanced) \
 X(PFNGLDRAWARRAYSINSTANCEDPROC,glDrawArraysInstanced) X(PFNGLCREATEFRAMEBUFFERSPROC,glCreateFramebuffers) X(PFNGLNAMEDFRAMEBUFFERTEXTUREPROC,glNamedFramebufferTexture) \
 X(PFNGLCREATETEXTURESPROC,glCreateTextures) X(PFNGLTEXTURESTORAGE2DPROC,glTextureStorage2D) X(PFNGLBINDFRAMEBUFFERPROC,glBindFramebuffer) X(PFNGLGENQUERIESPROC,glGenQueries) \
 X(PFNGLQUERYCOUNTERPROC,glQueryCounter) X(PFNGLGETQUERYOBJECTUI64VPROC,glGetQueryObjectui64v)
ALL(FN)
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32;
static u16 half(float f){ u32 x; memcpy(&x,&f,4); u32 s=(x>>16)&0x8000; int e=(int)((x>>23)&255)-112; u32 m=(x>>13)&1023; if(e<=0) return (u16)s; if(e>=31) return (u16)(s|0x7c00); return (u16)(s|(e<<10)|m);}
static u16 un16(float f){return (u16)(std::min(1.f,std::max(0.f,f))*65535.f+.5f);} static short sn16(float f){return (short)lrintf(std::min(1.f,std::max(-1.f,f))*32767.f);}
static GLuint sh(GLenum t,const std::string&s){GLuint o=glCreateShader(t);const char*p=s.c_str();glShaderSource(o,1,&p,0);glCompileShader(o);GLint ok;glGetShaderiv(o,GL_COMPILE_STATUS,&ok);if(!ok){char b[4096];glGetShaderInfoLog(o,4096,0,b);printf("SH ERR %s\n%s\n",b,p);exit(1);}return o;}
static GLuint prog(const std::string&vs,const std::string&fs){GLuint p=glCreateProgram();glAttachShader(p,sh(GL_VERTEX_SHADER,vs));glAttachShader(p,sh(GL_FRAGMENT_SHADER,fs));glLinkProgram(p);GLint ok;glGetProgramiv(p,GL_LINK_STATUS,&ok);if(!ok){char b[4096];glGetProgramInfoLog(p,4096,0,b);printf("LINK %s\n",b);exit(1);}return p;}
static GLuint buf(const void*d,size_t n){GLuint b;glCreateBuffers(1,&b);glNamedBufferStorage(b,n,d,0);return b;}
struct Attr{int loc,n;GLenum t;bool norm;int off;bool integer;int binding;};
static GLuint vao(std::vector<std::pair<GLuint,int>> vbs,std::vector<Attr> as,GLuint ib,int div){GLuint v;glCreateVertexArrays(1,&v);for(size_t i=0;i<vbs.size();i++){glVertexArrayVertexBuffer(v,(GLuint)i,vbs[i].first,0,vbs[i].second);glVertexArrayBindingDivisor(v,(GLuint)i,div);}for(auto&a:as){glEnableVertexArrayAttrib(v,a.loc);if(a.integer)glVertexArrayAttribIFormat(v,a.loc,a.n,a.t,a.off);else glVertexArrayAttribFormat(v,a.loc,a.n,a.t,a.norm,a.off);glVertexArrayAttribBinding(v,a.loc,a.binding);}if(ib)glVertexArrayElementBuffer(v,ib);return v;}
#pragma pack(push,1)
struct V40{float p[3],c[4],uv[2],t;}; struct V24{float p[3];u8 c[4];u16 uv[2];u16 t,pad;};
struct S32{float p[3];u16 size[2];u8 c[4];u16 uv[4];short rot;u16 t;}; struct S80{float m[12];float c[4];float uv[4];};
#pragma pack(pop)
static_assert(sizeof(V40)==40&&sizeof(V24)==24&&sizeof(S32)==32&&sizeof(S80)==80,"sizes");
struct Mode{std::string name;std::function<void()> draw;std::vector<double> ms;};
static GLuint q[2];
static void run(std::vector<Mode>&ms,int rounds){
  for(int r=0;r<rounds;r++)for(size_t k=0;k<ms.size();k++){Mode&mm=ms[(k+r)%ms.size()];
    for(int i=0;i<4;i++){glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);glFinish();glQueryCounter(q[0],GL_TIMESTAMP);mm.draw();glQueryCounter(q[1],GL_TIMESTAMP);glFinish();GLuint64 a,b;glGetQueryObjectui64v(q[0],GL_QUERY_RESULT,&a);glGetQueryObjectui64v(q[1],GL_QUERY_RESULT,&b);if(i>0)mm.ms.push_back((b-a)*1e-6);}}
  std::vector<u32> px(1024*1024);double base=0;
  for(auto&m:ms){glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);m.draw();glFinish();glReadPixels(0,0,1024,1024,GL_RGBA,GL_UNSIGNED_BYTE,px.data());size_t nz=0;for(u32 v:px)nz+=(v&0xffffff)!=0;std::sort(m.ms.begin(),m.ms.end());double med=m.ms[m.ms.size()/2];if(base==0)base=med;printf("  %-58s med %7.3f  p10 %7.3f  p90 %7.3f ms  x%.2f  lit=%zu\n",m.name.c_str(),med,m.ms[m.ms.size()/10],m.ms[m.ms.size()*9/10],med/base,nz);m.ms.clear();}
  GLenum e=glGetError();if(e)printf("GL ERR %x\n",e);fflush(stdout);}
int main(int argc,char**argv){
  int N=argc>1?atoi(argv[1]):1000000; int rounds=argc>2?atoi(argv[2]):25; float px=argc>3?(float)atof(argv[3]):1.0f;
  WNDCLASSA wc={};wc.lpfnWndProc=DefWindowProcA;wc.hInstance=GetModuleHandle(0);wc.lpszClassName="b";RegisterClassA(&wc);
  HWND w=CreateWindowA("b","b",WS_OVERLAPPEDWINDOW,0,0,64,64,0,0,wc.hInstance,0);HDC dc=GetDC(w);
  PIXELFORMATDESCRIPTOR pfd={sizeof(pfd),1,PFD_DRAW_TO_WINDOW|PFD_SUPPORT_OPENGL|PFD_DOUBLEBUFFER,PFD_TYPE_RGBA,32};SetPixelFormat(dc,ChoosePixelFormat(dc,&pfd),&pfd);
  HGLRC c0=wglCreateContext(dc);wglMakeCurrent(dc,c0);
  auto cca=(PFNWGLCREATECONTEXTATTRIBSARBPROC)wglGetProcAddress("wglCreateContextAttribsARB");int at[]={0x2091,4,0x2092,5,0x9126,1,0};HGLRC c=cca(dc,0,at);wglMakeCurrent(dc,c);
#define LD(T,n) n=(T)wglGetProcAddress(#n);
  ALL(LD)
  printf("GPU: %s | %s | N=%d quads, %.2f px\n",glGetString(GL_RENDERER),glGetString(GL_VERSION),N,px);
  GLuint tx[2],fbo;glCreateTextures(GL_TEXTURE_2D,2,tx);glTextureStorage2D(tx[0],1,GL_RGBA8,1024,1024);glTextureStorage2D(tx[1],1,GL_DEPTH_COMPONENT32F,1024,1024);glCreateFramebuffers(1,&fbo);glNamedFramebufferTexture(fbo,GL_COLOR_ATTACHMENT0,tx[0],0);glNamedFramebufferTexture(fbo,GL_DEPTH_ATTACHMENT,tx[1],0);glBindFramebuffer(GL_FRAMEBUFFER,fbo);glViewport(0,0,1024,1024);
  glGenQueries(2,q);glClearColor(0,0,0,0);
  const std::string H="#version 450 core\n";
  const std::string FS=H+"layout(location=0) in vec4 c;layout(location=1) in vec2 uv;layout(location=2) flat in uint t;layout(location=0) out vec4 o;void main(){o=c+vec4(uv,float(t),0)*0.01;}";
  const std::string VSOUT="layout(location=0) out vec4 oc;layout(location=1) out vec2 ouv;layout(location=2) flat out uint ot;\n";
  const std::string QUAD="void emit(vec3 p,vec2 s,float r,vec4 c,vec4 uv,uint t,uint k){vec2 q=vec2(float(k&1u),float(k>>1u));vec2 l=(q-0.5)*s;float a=r*3.14159265;float sn=sin(a),cs=cos(a);gl_Position=vec4(p.xy+vec2(l.x*cs-l.y*sn,l.x*sn+l.y*cs),p.z,1);oc=c;ouv=mix(uv.xy,uv.zw,q);ot=t;}\n";
  const std::string SS="layout(std430,binding=0) readonly buffer B{uint d[];};\nvoid pull(uint i,uint k){uint b=i*8u;vec3 p=uintBitsToFloat(uvec3(d[b],d[b+1u],d[b+2u]));vec2 s=unpackHalf2x16(d[b+3u]);vec4 c=unpackUnorm4x8(d[b+4u]);vec4 uv=vec4(unpackUnorm2x16(d[b+5u]),unpackUnorm2x16(d[b+6u]));float r=unpackSnorm2x16(d[b+7u]).x;emit(p,s,r,c,uv,d[b+7u]>>16,k);}\n";
  GLuint pV=prog(H+VSOUT+"layout(location=0) in vec3 p;layout(location=1) in vec4 c;layout(location=2) in vec2 uv;layout(location=3) in float t;void main(){gl_Position=vec4(p,1);oc=c;ouv=uv;ot=uint(t+0.5);}",FS);
  GLuint pVu=prog(H+VSOUT+"layout(location=0) in vec3 p;layout(location=1) in vec4 c;layout(location=2) in vec2 uv;layout(location=3) in uint t;void main(){gl_Position=vec4(p,1);oc=c;ouv=uv;ot=t;}",FS);
  const std::string IA="layout(location=0) in vec3 p;layout(location=1) in vec2 s;layout(location=2) in vec4 c;layout(location=3) in vec4 uv;layout(location=4) in float r;layout(location=5) in uint t;\n";
  GLuint pI=prog(H+VSOUT+QUAD+IA+"void main(){emit(p,s,r,c,uv,t,uint(gl_VertexID));}",FS);
  GLuint pI80=prog(H+VSOUT+"layout(location=0) in vec4 m0;layout(location=1) in vec4 m1;layout(location=2) in vec4 m2;layout(location=3) in vec4 c;layout(location=4) in vec4 uv;void main(){uint k=uint(gl_VertexID);vec2 q=vec2(float(k&1u),float(k>>1u));vec4 l=vec4(q-0.5,0,1);gl_Position=vec4(dot(m0,l),dot(m1,l),dot(m2,l),1);oc=c;ouv=mix(uv.xy,uv.zw,q);ot=uint(gl_InstanceID&31);}",FS);
  GLuint pP=prog(H+VSOUT+QUAD+SS+"void main(){uint v=uint(gl_VertexID);pull(v>>2u,v&3u);}",FS);
  GLuint pPN=prog(H+VSOUT+QUAD+SS+"const uint K[6]=uint[6](0u,1u,2u,2u,1u,3u);void main(){uint v=uint(gl_VertexID);pull(v/6u,K[v%6u]);}",FS);
  GLuint pPI=prog(H+VSOUT+QUAD+SS+"void main(){pull(uint(gl_InstanceID),uint(gl_VertexID));}",FS);
  std::vector<V40> v40((size_t)N*4);std::vector<V24> v24((size_t)N*4);std::vector<S32> s32(N);std::vector<S80> s80(N);std::vector<u32> ix((size_t)N*6);std::mt19937 g(1);std::uniform_real_distribution<float> U(0,1);
  float sz=px*2.f/1024.f;
  struct Src{float x,y,z,s,r,c[4],uv[4];int t;};std::vector<Src> src(N);
  for(int i=0;i<N;i++){Src&s=src[i];s.x=U(g)*2-1;s.y=U(g)*2-1;s.z=0.5f;s.s=sz;s.r=U(g)*2-1;for(int k=0;k<4;k++){s.c[k]=0.2f+0.8f*U(g);}s.uv[0]=U(g)*.5f;s.uv[1]=U(g)*.5f;s.uv[2]=s.uv[0]+.1f;s.uv[3]=s.uv[1]+.1f;s.t=i&31;}
  auto f40=[&](V40*o){for(int i=0;i<N;i++){Src&s=src[i];float a=s.r*3.14159265f,sn=sinf(a),cs=cosf(a);for(int k=0;k<4;k++){float qx=(float)(k&1),qy=(float)(k>>1),lx=(qx-.5f)*s.s,ly=(qy-.5f)*s.s;V40 v={{s.x+lx*cs-ly*sn,s.y+lx*sn+ly*cs,s.z},{s.c[0],s.c[1],s.c[2],s.c[3]},{qx?s.uv[2]:s.uv[0],qy?s.uv[3]:s.uv[1]},(float)s.t};o[i*4+k]=v;}}};
  auto f32=[&](S32*o){for(int i=0;i<N;i++){Src&s=src[i];S32 v;v.p[0]=s.x;v.p[1]=s.y;v.p[2]=s.z;v.size[0]=v.size[1]=half(s.s);for(int k=0;k<4;k++){v.c[k]=(u8)(s.c[k]*255.f+.5f);v.uv[k]=un16(s.uv[k]);}v.rot=sn16(s.r);v.t=(u16)s.t;o[i]=v;}};
  f40(v40.data());f32(s32.data());
  for(size_t i=0;i<v40.size();i++){V40&a=v40[i];V24 b;memcpy(b.p,a.p,12);for(int k=0;k<4;k++)b.c[k]=(u8)(a.c[k]*255.f+.5f);b.uv[0]=un16(a.uv[0]);b.uv[1]=un16(a.uv[1]);b.t=(u16)a.t;b.pad=0;v24[i]=b;}
  for(int i=0;i<N;i++){Src&s=src[i];float a=s.r*3.14159265f,sn=sinf(a)*s.s,cs=cosf(a)*s.s;S80 m={{cs,-sn,0,s.x,sn,cs,0,s.y,0,0,1,s.z},{s.c[0],s.c[1],s.c[2],s.c[3]},{s.uv[0],s.uv[1],s.uv[2],s.uv[3]}};s80[i]=m;u32 b=(u32)i*4;u32 t[6]={b,b+1,b+2,b+2,b+1,b+3};memcpy(&ix[(size_t)i*6],t,24);}
  u16 qi[6]={0,1,2,2,1,3};
  GLuint b40=buf(v40.data(),v40.size()*40),b24=buf(v24.data(),v24.size()*24),bs=buf(s32.data(),s32.size()*32),b80=buf(s80.data(),s80.size()*80),bi=buf(ix.data(),ix.size()*4),bq=buf(qi,12);
  std::vector<Attr> a32={{0,3,GL_FLOAT,false,0,false,0},{1,2,GL_HALF_FLOAT,false,12,false,0},{2,4,GL_UNSIGNED_BYTE,true,16,false,0},{3,4,GL_UNSIGNED_SHORT,true,20,false,0},{4,1,GL_SHORT,true,28,false,0},{5,1,GL_UNSIGNED_SHORT,false,30,true,0}};
  GLuint va40=vao({{b40,40}},{{0,3,GL_FLOAT,false,0,false,0},{1,4,GL_FLOAT,false,12,false,0},{2,2,GL_FLOAT,false,28,false,0},{3,1,GL_FLOAT,false,36,false,0}},bi,0);
  GLuint va24=vao({{b24,24}},{{0,3,GL_FLOAT,false,0,false,0},{1,4,GL_UNSIGNED_BYTE,true,12,false,0},{2,2,GL_UNSIGNED_SHORT,true,16,false,0},{3,1,GL_UNSIGNED_SHORT,false,20,true,0}},bi,0);
  GLuint vaI=vao({{bs,32}},a32,bq,1),vaE=vao({},{},bi,0),vaQ=vao({},{},bq,0);
  GLuint va80=vao({{b80,80}},{{0,4,GL_FLOAT,false,0,false,0},{1,4,GL_FLOAT,false,16,false,0},{2,4,GL_FLOAT,false,32,false,0},{3,4,GL_FLOAT,false,48,false,0},{4,4,GL_FLOAT,false,64,false,0}},bq,1);
  glBindBufferBase(GL_SHADER_STORAGE_BUFFER,0,bs);
  std::vector<Mode> m;
  m.push_back({"A expanded verts 4x40B =160B/quad, indexed",[&]{glUseProgram(pV);glBindVertexArray(va40);glDrawElements(GL_TRIANGLES,N*6,GL_UNSIGNED_INT,0);},{}});
  m.push_back({"B expanded verts 4x24B = 96B/quad, indexed",[&]{glUseProgram(pVu);glBindVertexArray(va24);glDrawElements(GL_TRIANGLES,N*6,GL_UNSIGNED_INT,0);},{}});
  m.push_back({"C instanced attribs 32B, DrawElementsInstanced(6)",[&]{glUseProgram(pI);glBindVertexArray(vaI);glDrawElementsInstanced(GL_TRIANGLES,6,GL_UNSIGNED_SHORT,0,N);},{}});
  m.push_back({"D instanced attribs 32B, DrawArraysInstanced strip(4)",[&]{glUseProgram(pI);glBindVertexArray(vaI);glDrawArraysInstanced(GL_TRIANGLE_STRIP,0,4,N);},{}});
  m.push_back({"E instanced attribs 80B (3x4+vec4+vec4), indexed(6)",[&]{glUseProgram(pI80);glBindVertexArray(va80);glDrawElementsInstanced(GL_TRIANGLES,6,GL_UNSIGNED_SHORT,0,N);},{}});
  m.push_back({"F SSBO pull 32B by gl_InstanceID, indexed(6) instanced",[&]{glUseProgram(pPI);glBindVertexArray(vaQ);glDrawElementsInstanced(GL_TRIANGLES,6,GL_UNSIGNED_SHORT,0,N);},{}});
  m.push_back({"G SSBO pull 32B by gl_VertexID, one indexed draw",[&]{glUseProgram(pP);glBindVertexArray(vaE);glDrawElements(GL_TRIANGLES,N*6,GL_UNSIGNED_INT,0);},{}});
  m.push_back({"H SSBO pull 32B by gl_VertexID, non-indexed 6 verts",[&]{glUseProgram(pPN);glBindVertexArray(vaQ);glDrawArrays(GL_TRIANGLES,0,N*6);},{}});
  printf("[quads]\n");run(m,rounds);
  {GLuint d;glCreateBuffers(1,&d);glNamedBufferData(d,N*160ll,0,GL_DYNAMIC_DRAW);auto now=[]{return std::chrono::steady_clock::now();};std::vector<double> t[4];
   for(int r=0;r<15;r++){auto a=now();f40(v40.data());auto b=now();glNamedBufferSubData(d,0,N*160ll,v40.data());glFinish();auto c1=now();f32(s32.data());auto e=now();glNamedBufferSubData(d,0,N*32ll,s32.data());glFinish();auto f=now();auto ms=[](auto x,auto y){return std::chrono::duration<double,std::milli>(y-x).count();};if(r>2){t[0].push_back(ms(a,b));t[1].push_back(ms(b,c1));t[2].push_back(ms(c1,e));t[3].push_back(ms(e,f));}}
   for(auto&x:t)std::sort(x.begin(),x.end());printf("[CPU, single thread, median] 160B: build %.2f ms upload %.2f ms | 32B: build %.2f ms upload %.2f ms\n",t[0][6],t[1][6],t[2][6],t[3][6]);}
  const int W=1024;std::vector<float> f48,f32v,p12;std::vector<u8> k16;std::vector<short> p8;std::vector<u32> mi;k16.resize(W*W*16);
  std::vector<int> rem(W*W,-1);std::vector<int> ord;const int SW=14;
  auto use=[&](int x,int y)->u32{int id=y*W+x;if(rem[id]<0){rem[id]=(int)ord.size();ord.push_back(id);}return (u32)rem[id];};
  for(int x0=0;x0<W-1;x0+=SW)for(int y=0;y<W-1;y++)for(int x=x0;x<std::min(x0+SW,W-1);x++){u32 a=use(x,y),b=use(x+1,y),c2=use(x,y+1),d=use(x+1,y+1);u32 t[6]={a,b,c2,c2,b,d};mi.insert(mi.end(),t,t+6);}
  int VN=(int)ord.size();
  for(int i=0;i<VN;i++){int id=ord[i];float x=(id%W)/(float)(W-1)*1.9f-.95f,y=(id/W)/(float)(W-1)*1.9f-.95f,z=.5f+.1f*sinf(x*20)*cosf(y*20);float n[3]={-.3f*cosf(x*20),.3f*sinf(y*20),1};float l=1/sqrtf(n[0]*n[0]+n[1]*n[1]+1);for(float&v:n)v*=l;float u=(id%W)/(float)W,v=(id/W)/(float)W;
    float a[8]={x,y,z,n[0],n[1],n[2],u,v};f32v.insert(f32v.end(),a,a+8);f48.insert(f48.end(),a,a+8);float tg[4]={1,0,0,1};f48.insert(f48.end(),tg,tg+4);p12.insert(p12.end(),a,a+3);
    short ps[4]={sn16(x),sn16(y),sn16(z),0};p8.insert(p8.end(),ps,ps+4);float s=1/(fabsf(n[0])+fabsf(n[1])+fabsf(n[2]));short o2[2]={sn16(n[0]*s),sn16(n[1]*s)};u16 uvq[2]={un16(u),un16(v)};memcpy(&k16[i*16],ps,8);memcpy(&k16[i*16+8],o2,4);memcpy(&k16[i*16+12],uvq,4);}
  GLuint m48=buf(f48.data(),f48.size()*4),m32=buf(f32v.data(),f32v.size()*4),m16=buf(k16.data(),k16.size()),mp12=buf(p12.data(),p12.size()*4),mp8=buf(p8.data(),p8.size()*2),mib=buf(mi.data(),mi.size()*4);
  const std::string FM=H+"layout(location=0) in vec3 n;layout(location=1) in vec2 uv;layout(location=0) out vec4 o;void main(){o=vec4(n*0.5+0.5,uv.x+uv.y);}";
  const std::string FD=H+"void main(){}";
  const std::string MU="layout(std140,binding=0) uniform X{mat4 mvp;};\n";
  float id[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};GLuint ub=buf(id,64);glBindBufferBase(GL_UNIFORM_BUFFER,0,ub);
  GLuint gF=prog(H+MU+"layout(location=0) in vec3 p;layout(location=1) in vec3 n;layout(location=2) in vec2 uv;layout(location=0) out vec3 on;layout(location=1) out vec2 ouv;void main(){gl_Position=mvp*vec4(p,1);on=n;ouv=uv;}",FM);
  GLuint gT=prog(H+MU+"layout(location=0) in vec3 p;layout(location=1) in vec3 n;layout(location=2) in vec2 uv;layout(location=3) in vec4 t;layout(location=0) out vec3 on;layout(location=1) out vec2 ouv;void main(){gl_Position=mvp*vec4(p,1);on=n+t.xyz*1e-6*t.w;ouv=uv;}",FM);
  const std::string OCT="vec3 dec(vec2 f){vec3 n=vec3(f,1.0-abs(f.x)-abs(f.y));float t=max(-n.z,0.0);n.xy+=mix(vec2(t),vec2(-t),greaterThanEqual(n.xy,vec2(0)));return normalize(n);}\n";
  GLuint gK=prog(H+MU+OCT+"layout(location=0) in vec3 p;layout(location=1) in vec2 n;layout(location=2) in vec2 uv;layout(location=0) out vec3 on;layout(location=1) out vec2 ouv;void main(){gl_Position=mvp*vec4(p,1);on=dec(n);ouv=uv;}",FM);
  GLuint gP=prog(H+MU+OCT+"layout(std430,binding=0) readonly buffer B{uvec4 d[];};layout(location=0) out vec3 on;layout(location=1) out vec2 ouv;void main(){uvec4 v=d[gl_VertexID];gl_Position=mvp*vec4(unpackSnorm2x16(v.x),unpackSnorm2x16(v.y).x,1);on=dec(unpackSnorm2x16(v.z));ouv=unpackUnorm2x16(v.w);}",FM);
  GLuint gD=prog(H+MU+"layout(location=0) in vec3 p;void main(){gl_Position=mvp*vec4(p,1);}",FD);
  GLuint a48=vao({{m48,48}},{{0,3,GL_FLOAT,false,0,false,0},{1,3,GL_FLOAT,false,12,false,0},{2,2,GL_FLOAT,false,24,false,0},{3,4,GL_FLOAT,false,32,false,0}},mib,0);
  GLuint a32v=vao({{m32,32}},{{0,3,GL_FLOAT,false,0,false,0},{1,3,GL_FLOAT,false,12,false,0},{2,2,GL_FLOAT,false,24,false,0}},mib,0);
  GLuint a16=vao({{m16,16}},{{0,3,GL_SHORT,true,0,false,0},{1,2,GL_SHORT,true,8,false,0},{2,2,GL_UNSIGNED_SHORT,true,12,false,0}},mib,0);
  GLuint d48=vao({{m48,48}},{{0,3,GL_FLOAT,false,0,false,0}},mib,0),d32=vao({{m32,32}},{{0,3,GL_FLOAT,false,0,false,0}},mib,0),d12=vao({{mp12,12}},{{0,3,GL_FLOAT,false,0,false,0}},mib,0),d8=vao({{mp8,8}},{{0,3,GL_SHORT,true,0,false,0}},mib,0);
  glBindBufferBase(GL_SHADER_STORAGE_BUFFER,0,m16);glEnable(GL_DEPTH_TEST);
  int IC=(int)mi.size();auto dr=[&](GLuint p,GLuint v){return [=]{glUseProgram(p);glBindVertexArray(v);glDrawElements(GL_TRIANGLES,IC,GL_UNSIGNED_INT,0);};};
  std::vector<Mode> k;
  k.push_back({"M1 lit, 48B float interleaved (pos,n,uv,tan)",dr(gT,a48),{}});k.push_back({"M2 lit, 32B float interleaved (pos,n,uv)",dr(gF,a32v),{}});k.push_back({"M3 lit, 16B packed attribs (snorm16x4,oct16,unorm16x2)",dr(gK,a16),{}});k.push_back({"M4 lit, 16B packed, SSBO pull, indexed",dr(gP,vao({},{},mib,0)),{}});
  { // same 16 B, but normal as hardware-decoded 10:10:10:2 snorm instead of shader-decoded octahedral
    std::vector<u8> kA(k16);for(int i=0;i<VN;i++){auto s10=[](float f){return (u32)((int)lrintf(f*511.f))&1023u;};u32 v=s10(f32v[i*8ull+3])|(s10(f32v[i*8ull+4])<<10)|(s10(f32v[i*8ull+5])<<20);memcpy(&kA[i*16ull+8],&v,4);}
    GLuint mA=buf(kA.data(),kA.size());k.push_back({"M5 lit, 16B packed attribs (snorm16x4,10-10-10-2,unorm16x2)",dr(gF,vao({{mA,16}},{{0,3,GL_SHORT,true,0,false,0},{1,4,GL_INT_2_10_10_10_REV,true,8,false,0},{2,2,GL_UNSIGNED_SHORT,true,12,false,0}},mib,0)),{}});}
  printf("[mesh %d verts %d tris, colour+depth]\n",VN,IC/3);run(k,rounds);
  { // ordering: shuffle vertices (fetch locality) and triangles (vertex reuse)
    std::vector<u32> perm(VN);for(int i=0;i<VN;i++)perm[i]=i;std::shuffle(perm.begin(),perm.end(),g);
    std::vector<float> f32s(f32v.size());std::vector<u8> k16s(k16.size());for(int i=0;i<VN;i++){memcpy(&f32s[perm[i]*8ull],&f32v[i*8ull],32);memcpy(&k16s[perm[i]*16ull],&k16[i*16ull],16);}
    std::vector<u32> mis(mi.size());for(size_t i=0;i<mi.size();i++)mis[i]=perm[mi[i]];
    std::vector<u32> tp(mi.size()/3);for(size_t i=0;i<tp.size();i++)tp[i]=(u32)i;std::shuffle(tp.begin(),tp.end(),g);std::vector<u32> mt(mi.size());for(size_t i=0;i<tp.size();i++)for(int j=0;j<3;j++)mt[i*3+j]=mi[tp[i]*3ull+j];
    GLuint m32s=buf(f32s.data(),f32s.size()*4),m16s=buf(k16s.data(),k16s.size()),is=buf(mis.data(),mis.size()*4),it=buf(mt.data(),mt.size()*4);
    std::vector<Attr> A32={{0,3,GL_FLOAT,false,0,false,0},{1,3,GL_FLOAT,false,12,false,0},{2,2,GL_FLOAT,false,24,false,0}},A16={{0,3,GL_SHORT,true,0,false,0},{1,2,GL_SHORT,true,8,false,0},{2,2,GL_UNSIGNED_SHORT,true,12,false,0}};
    std::vector<Mode> o;
    o.push_back({"O1 32B, cache-friendly triangles + sequential vertices",dr(gF,a32v),{}});
    o.push_back({"O2 32B, cache-friendly triangles, vertices shuffled",dr(gF,vao({{m32s,32}},A32,is,0)),{}});
    o.push_back({"O3 16B, cache-friendly triangles, vertices shuffled",dr(gK,vao({{m16s,16}},A16,is,0)),{}});
    o.push_back({"O4 32B, triangles shuffled (little vertex reuse)",dr(gF,vao({{m32,32}},A32,it,0)),{}});
    o.push_back({"O5 16B, triangles shuffled (little vertex reuse)",dr(gK,vao({{m16,16}},A16,it,0)),{}});
    printf("[ordering, same mesh]\n");run(o,rounds);}
  std::vector<Mode> z;
  z.push_back({"Z1 depth-only from 48B interleaved",dr(gD,d48),{}});z.push_back({"Z2 depth-only from 32B interleaved",dr(gD,d32),{}});z.push_back({"Z3 depth-only from 16B packed interleaved",dr(gD,vao({{m16,16}},{{0,3,GL_SHORT,true,0,false,0}},mib,0)),{}});z.push_back({"Z4 depth-only, separate 12B float stream",dr(gD,d12),{}});z.push_back({"Z5 depth-only, separate 8B snorm16 stream",dr(gD,d8),{}});
  glColorMask(0,0,0,0);printf("[depth only; lit count not meaningful]\n");run(z,rounds);
  return 0;}
