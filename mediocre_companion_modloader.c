/* mediocre_companion_modloader 0.1.4 - Windows x64, freestanding Win32. */
#include "ini_enable.h"
#include "runtime_luau.h"
typedef unsigned long D; typedef int B; typedef unsigned short W; typedef void* H; typedef unsigned long long U;
#define I __declspec(dllimport)
#define BAD ((H)(long long)-1)
#define DIR 16
#define RP 1024
#define INVALID 0xffffffffUL
#define N 1024
typedef W P[N];
typedef struct {D lo,hi;} FT;
typedef struct {D a; FT c,at,w; D hi,lo,r0,r1; W name[260],alt[14];} FD;
I D GetModuleFileNameW(H,W*,D); I D GetEnvironmentVariableW(const W*,W*,D); I D GetFileAttributesW(const W*); I B CreateDirectoryW(const W*,void*); I H FindFirstFileW(const W*,FD*); I B FindNextFileW(H,FD*); I B FindClose(H); I D GetLastError(void); I H CreateFileW(const W*,D,D,void*,D,D,H); I B ReadFile(H,void*,D,D*,void*); I B WriteFile(H,const void*,D,D*,void*); I B CloseHandle(H); I B CopyFileW(const W*,const W*,B); I B MoveFileExW(const W*,const W*,D); I D GetCurrentProcessId(void); I U GetTickCount64(void); I H CreateThread(void*,U,D(*)(void*),void*,D,D*); I B DisableThreadLibraryCalls(H); I int WideCharToMultiByte(D,D,const W*,int,char*,int,const char*,B*); I H CreateMutexW(void*,B,const W*); I D WaitForSingleObject(H,D); I B ReleaseMutex(H);
/* Seven-argument menu renderer, resolved by checked signatures. */
I H GetModuleHandleW(const W*); I void* GetProcAddress(H,const char*);
I H CreateEventW(void*,B,B,const W*); I B SetEvent(H);
typedef struct {int version; const char* loader_version; unsigned char* game;
 void (*Log)(const char*,const char*,...); int (*Subscribe)(const char*,int,void*); void* unused[13];
 int (*HookCall)(const char*,unsigned int,unsigned int,void*,void**);
 const char* game_id; const char* game_version; const char* steam_branch; int engine;
 const void* luau;
} API;
static const API* ml;
static const char modname[]="mediocre_companion_modloader";
static unsigned reload_candidates;
static unsigned staging_failures;
static volatile int pending;
static volatile int startup_pending;
static H startup_event;
static H loader_module;
static W game_root[N], loader_path[N];
static int hooks_ready, activation_prepared = -1;
static volatile int menu_installed;
static int reload_layout_ready;
static void run_startup(B on_menu_thread);
static void logline(const char*s,const W*p);
typedef void* (*MenuFn)(void*,void*,void*,void*,void*,void*,void*);
static MenuFn original_menu;
static B sameascii(const char*a,const char*b){if(!a||!b)return 0;while(*a&&*a==*b){a++;b++;}return *a==*b;}
/* The validated native return object is 64 bytes and owns an empty SSO string.
   Its pointer must refer to its own inline buffer; all-zero is not a valid object. */
static void* native_reload_result(void*out){
 if(!out)return 0;
 unsigned char*p=(unsigned char*)out;
 for(unsigned i=0;i<64;i++)p[i]=0;
 *(void**)(p+0x18)=p+0x28;
 *(unsigned int*)p=0x14;
 return out;
}
static void* menu_hook(void*out,void*a,void*b,void*c,void*d,void*e,void*f){
 __atomic_store_n(&menu_installed,1,__ATOMIC_RELEASE);
 /* Complete configuration, activation and native synchronization on the menu
    thread before this frame's menu can start a world. No loader-lock work. */
 B starting=__atomic_exchange_n(&startup_pending,0,__ATOMIC_ACQ_REL);
 if(starting){
   run_startup(1);
   /* Use one startup invocation for native Reload before the menu can create
      a player action. The next invocation renders normally. */
   if(out && __atomic_load_n(&reload_layout_ready,__ATOMIC_ACQUIRE) &&
      __atomic_exchange_n(&pending,0,__ATOMIC_ACQ_REL)){
     void*result=native_reload_result(out);
     logline("Native Reload action 0x14 submitted before menu input; registration not yet verified",0);
     if(startup_event)SetEvent(startup_event);
     return result;
   }
   if(startup_event)SetEvent(startup_event);
 }
 void* result=original_menu(out,a,b,c,d,e,f);
 /* Native Reload returns action 0x14, with no payload. Do not overwrite real user actions. */
 if(result==out && out && *(unsigned int*)out==0 && __atomic_exchange_n(&pending,0,__ATOMIC_ACQ_REL)){
   *(unsigned int*)out=0x14;
   if(ml && ml->Log)ml->Log(modname,"native Reload action 0x14 submitted on idle menu; registration not yet verified");
 }
 return result;
}
static H logh=BAD; static W root[N]; static char buf1[65536],buf2[65536];
static unsigned len(const W*s){unsigned i=0;while(s[i])i++;return i;}
static B join(W*out,const W*a,const W*b){unsigned n=len(a),m=len(b);if(n+m+2>=N)return 0;for(unsigned i=0;i<n;i++)out[i]=a[i];out[n++]=L'\\';for(unsigned i=0;i<=m;i++)out[n+i]=b[i];return 1;}
static B eq(const W*a,const W*b){while(*a&&*b){W x=*a++,y=*b++;if(x>=65&&x<=90)x+=32;if(y>=65&&y<=90)y+=32;if(x!=y)return 0;}return *a==*b;}
static B dots(const W*s){return eq(s,L".")||eq(s,L"..");}
static B folder(const W*s){D a=GetFileAttributesW(s);return a!=INVALID&&(a&DIR)&&!(a&RP);}
static B exists(const W*s){return GetFileAttributesW(s)!=INVALID;}
static B plain(const W*s){D a=GetFileAttributesW(s);return a!=INVALID&&!(a&(DIR|RP));}
static void logline(const char*s,const W*p){
 char tmp[4096]; tmp[0]=0; int z=0;
 if(p){z=WideCharToMultiByte(65001,0,p,-1,tmp,sizeof(tmp),0,0);if(z<=0)tmp[0]=0;}
 if(ml&&ml->Log)ml->Log(modname,"%s%s",s,tmp);
 if(logh==BAD)return;D n=0,k=0;while(s[n])n++;WriteFile(logh,s,n,&k,0);if(z>1)WriteFile(logh,tmp,z-1,&k,0);WriteFile(logh,"\r\n",2,&k,0);
}
static void bind(const W*exe){if(!join(loader_path,exe,L"version.dll"))return;loader_module=GetModuleHandleW(loader_path);if(!loader_module)return;typedef const API*(*GetAPI)(int);GetAPI get=(GetAPI)GetProcAddress(loader_module,"ModLoaderApi");if(get){const API*a=get(5);if(a&&a->version>=3)ml=a;}}
static void simple_log(const char*text){logline(text,0);}
static void event_probe(U site){(void)site;}
/* Resolve only within the mapped PE executable section. Require unique signatures and
   an exact x64 unwind-function entry, with the action inside that function. */
static unsigned rd32(const unsigned char*p){return (unsigned)p[0]|((unsigned)p[1]<<8)|((unsigned)p[2]<<16)|((unsigned)p[3]<<24);}
static unsigned rd16(const unsigned char*p){return p[0]|((unsigned)p[1]<<8);}
static B match(const unsigned char*p,const short*s,unsigned n){for(unsigned i=0;i<n;i++)if(s[i]>=0&&p[i]!=s[i])return 0;return 1;}
static unsigned unique(const unsigned char*g,unsigned lo,unsigned hi,const short*s,unsigned n){unsigned hit=0;if(hi<lo||hi-lo<n)return 0;for(unsigned i=lo;i<=hi-n;i++)if(match(g+i,s,n)){if(hit)return 0;hit=i;}return hit;}
static const short caller[]={0x48,0x8b,0x53,0x08,0x48,0x89,0x44,0x24,0x30,0x48,0x8b,0x43,0x28,0x48,0x8d,0x4c,0x24,0x70,0x48,0x89,0x44,0x24,0x28,0x48,0x8b,0x43,0x20,0x48,0x89,0x44,0x24,0x20,0xe8,-1,-1,-1,-1,0x4c,0x8b,0x0b,0x8b,0x44,0x24,0x70,0x41,0x89,0x01,0x48,0x8b,0x44,0x24,0x78};
static const short entry[]={0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x55,0x57,0x56,0x53,0x48,0x81,0xec,0x98,0x04,0x00,0x00,0xc5,0xf8,0x11,0xb4,0x24,0x10,0x04,0x00,0x00};
static const short button[]={0x84,0xc0,0x74,0x0e,0x48,0x8b,0x84,0x24,-1,0x04,0x00,0x00,0xc7,0x00,0x03,0x00,0x00,0x00,0x48,0x8b,0x84,0x24,-1,0x04,0x00,0x00,0x80,0x38,0x00};
static const short action[]={0x41,0xc7,0x45,0x00,0x14,0x00,0x00,0x00,0xe8,-1,-1,-1,-1,0x84,0xc0};
/* Exact native empty-result construction and caller move/destruction contract.
   These are checked separately so an unknown layout keeps the idle-only path. */
static const short result_init_new[]={0x41,0xc6,0x45,0x28,0x00,0x49,0x8d,0x45,0x28,0x4c,0x8b,0x03,0x48,0xb9,0xcd,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0x48,0x8b,0x53,0x08,0x49,0x89,0x45,0x18,0xc5,0xf9,0xef,0xc0,0x48,0xbe,0xc5,0x4e,0xec,0xc4,0x4e,0xec,0xc4,0x4e,0x49,0x8b,0x44,0x24,0x08,0x49,0x2b,0x04,0x24,0x41,0xc7,0x45,0x00,0x00,0x00,0x00,0x00,0x4c,0x29,0xc2,0x48,0xc1,0xf8,0x03,0x49,0xc7,0x45,0x20,0x00,0x00,0x00,0x00,0x48,0x0f,0xaf,0xc1,0x48,0x89,0xd1,0x49,0xc7,0x45,0x38,0x00,0x00,0x00,0x00,0x48,0xc1,0xf9,0x04,0xc4,0xc1,0x7a,0x7f,0x45,0x08};
static const short result_init_old[]={0x41,0xc6,0x45,0x28,0x00,0x49,0x8d,0x45,0x28,0x4c,0x8b,0x03,0x48,0xb9,0xcd,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0x48,0x8b,0x53,0x08,0x49,0x89,0x45,0x18,0xc5,0xf9,0xef,0xc0,0x48,0xbf,0xc5,0x4e,0xec,0xc4,0x4e,0xec,0xc4,0x4e,0x48,0x8b,0x45,0x08,0x48,0x2b,0x45,0x00,0x41,0xc7,0x45,0x00,0x00,0x00,0x00,0x00,0x4c,0x29,0xc2,0x48,0xc1,0xf8,0x03,0x49,0xc7,0x45,0x20,0x00,0x00,0x00,0x00,0x48,0x0f,0xaf,0xc1,0x48,0x89,0xd1,0x49,0xc7,0x45,0x38,0x00,0x00,0x00,0x00,0x48,0xc1,0xf9,0x04,0xc4,0xc1,0x7a,0x7f,0x45,0x08};
static const short result_caller[]={0x4c,0x8b,0x0b,0x8b,0x44,0x24,0x70,0x41,0x89,0x01,0x48,0x8b,0x44,0x24,0x78,0x49,0x8d,0x51,0x28,0x49,0x8b,0x49,0x18,0x49,0x89,0x41,0x08,0x48,0x8b,0x84,0x24,0x80,0x00,0x00,0x00,0x48,0x39,0xd1,0x48,0x8d,0x94,0x24,0x98,0x00,0x00,0x00,0x49,0x89,0x41,0x10,0x48,0x8b,0x84,0x24,0x88,0x00,0x00,0x00,0x4c,0x8b,0x84,0x24,0x90,0x00,0x00,0x00,0x0f,0x84,0x22,0x01,0x00,0x00,0x48,0x39,0xd0,0x0f,0x84,0x11,0x02,0x00,0x00,0x49,0x89,0x41,0x18,0x4d,0x8b,0x51,0x28,0x4d,0x89,0x41,0x20,0x48,0x8b,0x84,0x24,0x98,0x00,0x00,0x00,0x49,0x89,0x41,0x28,0x48,0x85,0xc9,0x0f,0x84,0x15,0x01,0x00,0x00,0x48,0x89,0x8c,0x24,0x88,0x00,0x00,0x00,0x4c,0x89,0x94,0x24,0x98,0x00,0x00,0x00,0xc6,0x01,0x00,0x48,0x8b,0x84,0x24,0xa8,0x00,0x00,0x00,0x48,0x8b,0x8c,0x24,0x88,0x00,0x00,0x00,0x49,0x89,0x41,0x38,0x48,0x39,0xd1,0x74,0x11,0x48,0x8b,0x84,0x24,0x98,0x00,0x00,0x00,0x48,0x8d,0x50,0x01,0xe8,-1,-1,-1,-1};
#define COUNT(x) (sizeof(x)/sizeof((x)[0]))
static B resolve(const unsigned char*g,unsigned*call,unsigned*target){
 if(!g||rd16(g)!=0x5a4d)return 0;unsigned pe=rd32(g+60);if(pe<64||pe>4096||rd32(g+pe)!=0x4550||rd16(g+pe+4)!=0x8664)return 0;
 unsigned opt=pe+24,os=rd16(g+pe+20),ns=rd16(g+pe+6);if(os<144||os>512||!ns||ns>96||rd16(g+opt)!=0x20b)return 0;
 unsigned image=rd32(g+opt+56),headers=rd32(g+opt+60),sec=opt+os;if(image<4096||headers>image||sec+ns*40>headers||rd32(g+opt+108)<4)return 0;
 unsigned lo=0,hi=0;for(unsigned i=0;i<ns;i++){const unsigned char*p=g+sec+i*40;if(p[0]=='.'&&p[1]=='t'&&p[2]=='e'&&p[3]=='x'&&p[4]=='t'&&p[5]==0&&(rd32(p+36)&0x20000000)){unsigned v=rd32(p+12),n=rd32(p+8);if(lo||v>=image||n>image-v)return 0;lo=v;hi=v+n;}}
 if(!lo)return 0;unsigned c=unique(g,lo,hi,caller,COUNT(caller));if(!c)return 0;c+=32;
 long long dst=(long long)c+5+(int)rd32(g+c+1);if(dst<lo||dst>(long long)hi-COUNT(entry))return 0;unsigned t=(unsigned)dst;
 if(unique(g,lo,hi,entry,COUNT(entry))!=t)return 0;
 unsigned pdata=rd32(g+opt+136),pn=rd32(g+opt+140);if(!pdata||pdata>=image||pn>image-pdata||pn%12)return 0;
 unsigned end=0;for(unsigned i=0;i<pn;i+=12)if(rd32(g+pdata+i)==t){if(end)return 0;end=rd32(g+pdata+i+4);}
 if(end<=t||end>hi||!unique(g,t,end,action,COUNT(action)))return 0;
 unsigned bt=unique(g,lo,hi,button,COUNT(button));if(!bt||g[bt+22]!=(unsigned char)(g[bt+8]+24))return 0;
 *call=c;*target=t;return 1;
}
/* Call only after resolve() validated the mapped PE and these two RVAs. */
static B reload_layout(const unsigned char*g,unsigned call,unsigned target){
 unsigned pe=rd32(g+60),opt=pe+24,image=rd32(g+opt+56);
 if(call>image || image-call<5 || COUNT(result_caller)>image-call-5 ||
    !match(g+call+5,result_caller,COUNT(result_caller)))return 0;
 unsigned pdata=rd32(g+opt+136),pn=rd32(g+opt+140),end=0;
 for(unsigned i=0;i<pn;i+=12)if(rd32(g+pdata+i)==target)end=rd32(g+pdata+i+4);
 if(end<=target || end-target<=0x2149)return 0;
 if(g[target+0x68]!=0x49 || g[target+0x69]!=0x89 || g[target+0x6a]!=0xcd ||
    g[target+0x20f4]!=0x4c || g[target+0x20f5]!=0x89 || g[target+0x20f6]!=0xe8 ||
    g[target+0x2149]!=0xc3)return 0;
 unsigned a=unique(g,target,end,result_init_new,COUNT(result_init_new));
 unsigned b=unique(g,target,end,result_init_old,COUNT(result_init_old));
 return (a==target+0x16d && !b) || (b==target+0x16d && !a);
}
static B install_menu_hook(void){
 int status=__atomic_load_n(&menu_installed,__ATOMIC_ACQUIRE);
 if(status)return status>0;
 __atomic_store_n(&menu_installed,-1,__ATOMIC_RELEASE);
 if(!ml||!ml->HookCall||!ml->game){logline("Main-menu startup unavailable: loader API missing",0);return 0;}
 unsigned call=0,target=0;
 if(!resolve(ml->game,&call,&target)){logline("Main-menu startup unavailable: runtime signatures not uniquely validated",0);return 0;}
 __atomic_store_n(&reload_layout_ready,reload_layout(ml->game,call,target),__ATOMIC_RELEASE);
 if(!__atomic_load_n(&reload_layout_ready,__ATOMIC_ACQUIRE))
   logline("Startup Reload barrier unavailable: result layout changed; Reload will wait for an idle menu",0);
 if(ml->Log)ml->Log(modname,"Resolved reload call RVA 0x%x, renderer RVA 0x%x",call,target);
 if(!ml->HookCall(modname,call,target,(void*)menu_hook,(void**)&original_menu)||!original_menu){logline("Loader refused main-menu startup hook",0);return 0;}
 __atomic_store_n(&menu_installed,1,__ATOMIC_RELEASE);
 return 1;
}
static void arm_reload(void){
 if(!reload_candidates){logline("No synchronized native mods; no reload needed",0);return;}
 if(!install_menu_hook())return;
 __atomic_store_n(&pending,1,__ATOMIC_RELEASE);
 logline("One native Reload action armed",0);
}
static void log_winerror(const char*what,const W*path,D error){
 char text[256],digits[20];unsigned n=0,k=0;
 while(*what&&n<200)text[n++]=*what++;
 const char*prefix=" (Win32 ";while(*prefix)text[n++]=*prefix++;
 do{digits[k++]=(char)('0'+error%10);error/=10;}while(error&&k<sizeof(digits));
 while(k)text[n++]=digits[--k];
 text[n++]=')';text[n++]=':';text[n++]=' ';text[n]=0;
 logline(text,path);
}
static void log_entry(const char*what,const W*base,const W*name){
 P p;logline(what,join(p,base,name)?p:base);
}
static B reserved(const W*s){return eq(s,L"workshop.toml")||eq(s,L".workshop.toml")||eq(s,L".modloader")||eq(s,L".dtpackmanager");}
static B protected(const W*p){P f; const W* names[]={L"workshop.toml",L".workshop.toml",L".modloader"};for(int i=0;i<3;i++){if(!join(f,p,names[i])||exists(f))return 1;}return 0;}
static int readtext(const W*p,char*b,D cap){if(!plain(p))return -1;H h=CreateFileW(p,0x80000000,7,0,3,0,0);if(h==BAD)return -1;D n=0;B ok=ReadFile(h,b,cap-1,&n,0);CloseHandle(h);if(!ok||n==cap-1)return -1;b[n]=0;return (int)n;}
static B ws(char c){return c==' '||c=='\t'||c=='\r';}
/* Simple top-level TOML scalar reader; rejects unsupported syntax rather than guessing. */
static B key(const char*b,const char*k,char*out,unsigned cap){unsigned i=0;if((unsigned char)b[0]==239&&(unsigned char)b[1]==187&&(unsigned char)b[2]==191)i=3;while(b[i]){while(ws(b[i]))i++;if(b[i]=='[')return 0;unsigned j=i,t=0;while(k[t]&&b[j]==k[t]){j++;t++;}if(!k[t]){while(ws(b[j]))j++;if(b[j]=='='){j++;while(ws(b[j]))j++;char q=0;if(b[j]=='"'||b[j]=='\'')q=b[j++];unsigned n=0;while(b[j]&&b[j]!='\n'&&(q?b[j]!=q:(!ws(b[j])&&b[j]!='#'))){if(n+1>=cap)return 0;out[n++]=b[j++];}out[n]=0;if(q&&b[j++]!=q)return 0;while(ws(b[j]))j++;return n&&(b[j]==0||b[j]=='\n'||b[j]=='#');}}while(b[i]&&b[i]!='\n')i++;if(b[i])i++;}return 0;}
static B native(const W*p,char*ver){P f;char v[64];ver[0]=0;if(!join(f,p,L"mod.toml")||readtext(f,buf1,sizeof(buf1))<0)return 0;if(!key(buf1,"format",v,sizeof(v))||v[0]!='2'||v[1])return 0;if(key(buf1,"enabled",v,sizeof(v))&&v[0]=='f')return 0;key(buf1,"version",ver,64);return 1;}
static B numeric(const char*s,D*v){for(int i=0;i<4;i++)v[i]=0;int i=0;if(!*s)return 0;while(*s){if(i==4||*s<'0'||*s>'9')return 0;while(*s>='0'&&*s<='9'){if(v[i]>1000000)return 0;v[i]=v[i]*10+*s++-'0';}i++;if(!*s)return 1;if(*s++!='.'||!*s)return 0;}return 1;}
static int comparever(const char*a,const char*b){D x[4],y[4];if(!numeric(a,x)||!numeric(b,y))return 2;for(int i=0;i<4;i++){if(x[i]>y[i])return 1;if(x[i]<y[i])return -1;}return 0;}
static B samefile(const W*a,const W*b){if(!plain(a)||!plain(b))return 0;H x=CreateFileW(a,0x80000000,7,0,3,0,0),y=CreateFileW(b,0x80000000,7,0,3,0,0);B ok=0;if(x!=BAD&&y!=BAD){for(;;){D n,m;if(!ReadFile(x,buf1,sizeof(buf1),&n,0)||!ReadFile(y,buf2,sizeof(buf2),&m,0)||n!=m)break;if(!n){ok=1;break;}D i=0;while(i<n&&buf1[i]==buf2[i])i++;if(i<n)break;}}if(x!=BAD)CloseHandle(x);if(y!=BAD)CloseHandle(y);return ok;}
/* Native format 2 is flat. Skip source subdirectories as Keem does.
   Our ordinary ownership file is local bookkeeping, never pack payload.
   Ignore it in either comparison direction and create a fresh marker only
   after staging succeeds. Reparse points and marker directories still fail. */
static B inventory(const W*a,const W*b,B copying,B reverse){
 P pat,x,y;FD d;
 if(!folder(a)||!folder(b)||!join(pat,a,L"*")){
   if(copying){logline("staging inventory paths invalid; source: ",a);logline("staging destination: ",b);}
   return 0;
 }
 H h=FindFirstFileW(pat,&d);
 if(h==BAD){D error=GetLastError();if(copying)log_winerror("staging enumeration failed",a,error);return 0;}
 B ok=1;
 do{
   if(dots(d.name))continue;
   if(d.a&RP){
     if(copying)log_entry("staging rejected reparse entry: ",a,d.name);
     ok=0;break;
   }
   if(eq(d.name,L".dtpackmanager")){
     if(d.a&DIR){
       if(copying)log_entry("staging ownership marker is a directory: ",a,d.name);
       ok=0;break;
     }
     continue;
   }
   if(reserved(d.name)){
     if(copying)log_entry("staging rejected protected metadata: ",a,d.name);
     ok=0;break;
   }
   if(d.a&DIR){if(reverse){ok=0;break;}continue;}
   if(!join(x,a,d.name)||!join(y,b,d.name)){
     if(copying)log_entry("staging path is too long: ",a,d.name);
     ok=0;break;
   }
   if(copying&&!CopyFileW(x,y,1)){
     D error=GetLastError();
     log_winerror("staging copy failed",x,error);
     logline("staging destination: ",y);
     ok=0;break;
   }
   if(!samefile(x,y)){
     if(copying){logline("staging file verification failed; source: ",x);logline("staging destination: ",y);}
     ok=0;break;
   }
 }while(FindNextFileW(h,&d));
 D error=GetLastError();
 if(ok&&error!=18){if(copying)log_winerror("staging enumeration failed",a,error);ok=0;}
 FindClose(h);return ok;
}
static B current(const W*a,const W*b){return inventory(a,b,0,0)&&inventory(b,a,0,1);}
static const char stamp[]="DirtTownModPackManager v1\n";
static B managed(const W*p){P f;char v[64];if(!join(f,p,L".dtpackmanager")||readtext(f,v,sizeof(v))!=(int)(sizeof(stamp)-1))return 0;for(unsigned i=0;i<sizeof(stamp);i++)if(v[i]!=stamp[i])return 0;return 1;}
static B mark(const W*p){P f;if(!join(f,p,L".dtpackmanager"))return 0;H h=CreateFileW(f,0x40000000,0,0,1,0,0);if(h==BAD)return 0;D n=0;B ok=WriteFile(h,stamp,sizeof(stamp)-1,&n,0);CloseHandle(h);return ok&&n==sizeof(stamp)-1&&managed(p);}
static void suffix(W*p,U v){unsigned n=len(p);W rev[24];int i=0;do{rev[i++]=(W)(48+v%10);v/=10;}while(v);if(n+i+2>=N)return;p[n++]=L'.';while(i)p[n++]=rev[--i];p[n]=0;}
static void sync(const W*src,const W*mods,const W*work,const W*name){
 P dst,stage,old;char sv[64],dv[64];
 if(!native(src,sv)||protected(src))return;
 if(!join(dst,mods,name)||!join(stage,work,name)||!join(old,work,name))return;
 unsigned n=len(old);if(n+10>=N)return;
 const W*s=L".previous";for(unsigned i=0;i<=len(s);i++)old[n+i]=s[i];
 suffix(stage,GetCurrentProcessId());suffix(stage,GetTickCount64());
 if(!exists(dst)&&folder(old)&&managed(old)&&!protected(old)){
   if(!MoveFileExW(old,dst,8)){logline("recovery failed: ",dst);return;}
 }
 B replacing=exists(dst);
 if(replacing){
   if(!folder(dst)||protected(dst)){logline("protected, skipped: ",dst);return;}
   if(current(src,dst)){
     if(!managed(dst)&&!mark(dst))logline("identical but ownership marker not written: ",dst);
     else{logline("current: ",dst);reload_candidates++;}
     return;
   }
   if(!native(dst,dv)){logline("invalid installed manifest, skipped: ",dst);return;}
   if(!managed(dst)){logline("unmanaged conflict, skipped: ",dst);return;}
   if(comparever(dv,sv)==1){logline("newer installed version, skipped: ",dst);return;}
   if(exists(old)){
     P archived;if(!join(archived,work,name))return;
     suffix(archived,GetCurrentProcessId());suffix(archived,GetTickCount64());suffix(archived,1);
     if(!folder(old)||!managed(old)||protected(old)||!MoveFileExW(old,archived,8)){
       logline("backup conflict: ",old);return;
     }
   }
 }
 if(!CreateDirectoryW(stage,0)){
   D error=GetLastError();log_winerror("staging directory creation failed",stage,error);
   goto staging_failed;
 }
 if(!inventory(src,stage,1,0))goto staging_failed;
 if(!current(src,stage)){
   logline("staging final inventory verification failed: ",stage);goto staging_failed;
 }
 if(!mark(stage)){
   logline("staging ownership marker creation or verification failed: ",stage);goto staging_failed;
 }
 if(replacing&&!MoveFileExW(dst,old,8)){logline("backup failed: ",dst);return;}
 if(!MoveFileExW(stage,dst,8)){
   logline("install failed: ",dst);
   if(replacing&&!MoveFileExW(old,dst,8))logline("restore failed; backup: ",old);
   return;
 }
 logline(replacing?"updated: ":"installed: ",dst);reload_candidates++;return;
staging_failed:
 staging_failures++;
 logline("staging failed (retained outside mods): ",stage);
}
static B digits(const W*s){if(!*s)return 0;while(*s){if(*s<48||*s>57)return 0;s++;}return 1;}
static void profile(const W*p){P mods,work,pat,src;FD f;if(!join(mods,p,L"mods")||!join(work,p,L".dt-pack-manager")||!join(pat,root,L"*"))return;if(!exists(mods))CreateDirectoryW(mods,0);if(!exists(work))CreateDirectoryW(work,0);if(!folder(mods)||!folder(work)){logline("invalid profile paths: ",p);return;}H h=FindFirstFileW(pat,&f);if(h==BAD)return;do{if(f.name[0]==L'.'||f.name[0]==L'_'||!(f.a&DIR)||(f.a&RP))continue;if(join(src,root,f.name))sync(src,mods,work,f.name);}while(FindNextFileW(h,&f));FindClose(h);}
static void run_startup(B on_menu_thread){
 P app,base,pat,p;FD f;
 logline("Startup: checking extended luau before native pack synchronization",0);
 B configured=mcm_ensure_extended_luau(game_root,simple_log);
 if(configured && on_menu_thread && activation_prepared>=0)
   mcm_activate_luau(ml,hooks_ready,simple_log);
 else if(configured && ml && ml->version>=4 && ml->luau)
   logline("Extended Luau is already active in this launch",0);
 else if(configured)
   logline("INI enabled, but same-launch Luau activation is unavailable; runtime readiness was not verified",0);
 D n=GetEnvironmentVariableW(L"APPDATA",app,N);
 if(!n||n>=N||!join(base,app,L"Dirt Town")||!folder(base)||!join(pat,base,L"*")){
   logline("No existing Dirt Town profile root; synchronization unavailable",0);return;
 }
 H h=FindFirstFileW(pat,&f);unsigned profiles=0;
 if(h!=BAD){
   do{
     if((f.a&DIR)&&!(f.a&RP)&&digits(f.name)&&join(p,base,f.name)){
       profiles++;logline("profile: ",p);profile(p);
     }
   }while(FindNextFileW(h,&f));
   FindClose(h);
 }
 if(!profiles)logline("No numeric account profile found; synchronization unavailable",0);
 logline(staging_failures?"Synchronization finished with staging failures; see details above":"Synchronization finished",0);
 arm_reload();
}
static D worker(void*unused){
 (void)unused;P log;
 H mutex=CreateMutexW(0,0,L"Local\\DirtTownModPackManager.Sync");
 if(!mutex)return 0;
 D wait=WaitForSingleObject(mutex,0);
 if(wait!=0&&wait!=128){CloseHandle(mutex);return 0;}
 D n=GetModuleFileNameW(0,game_root,N);
 if(!n||n>=N)goto done;
 while(n&&game_root[n-1]!=L'\\')n--;
 if(!n)goto done;game_root[n-1]=0;bind(game_root);
 if(!join(root,game_root,L"mods")||!folder(root)||!join(log,root,L"mediocre_companion_modloader.log"))goto done;
 logh=CreateFileW(log,0x40000000,1,0,2,0,0);
 logline("mediocre_companion_modloader 0.1.4 starting",0);
 if(ml && ml->Subscribe){
   int tick=ml->Subscribe(modname,1,(void*)event_probe);
   int frame=ml->Subscribe(modname,2,(void*)event_probe);
   hooks_ready=tick&&frame;
   if(!hooks_ready)logline("Luau activation: required tick/frame hooks are unavailable",0);
 }
 activation_prepared=mcm_prepare_luau(loader_module,ml,loader_path,simple_log);
 startup_event=CreateEventW(0,1,0,0);
 if(startup_event){
   /* Publish all startup state before installing the live game-thread hook. */
   __atomic_store_n(&startup_pending,1,__ATOMIC_RELEASE);
   if(install_menu_hook()){
     logline("Startup queued on the main menu: Luau activation, then native pack synchronization",0);
     WaitForSingleObject(startup_event,0xffffffffUL);
   }else{
     __atomic_store_n(&startup_pending,0,__ATOMIC_RELEASE);
     run_startup(0);
   }
   CloseHandle(startup_event);startup_event=0;
 }else{
   logline("Main-menu startup event unavailable; retaining file synchronization",0);
   run_startup(0);
 }
 if(logh!=BAD){CloseHandle(logh);logh=BAD;}
 done:ReleaseMutex(mutex);CloseHandle(mutex);return 0;
}
B DllMain(H h,D reason,void*reserved_arg){if(reason==1){DisableThreadLibraryCalls(h);H t=CreateThread(0,0,worker,0,0,0);if(t)CloseHandle(t);}return 1;}
