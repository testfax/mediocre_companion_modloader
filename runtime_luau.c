/* mediocre_companion_modloader: bounded calls into the ORIGINAL Keem 4.0.1.
   Freestanding Windows x64 C. No loader writes, VirtualProtect, or code patches.
   Binding provenance: upstream v4.0.1, commit
   e86a08bc97ba8fbb9ec2be38cedeef2c07ecf7e6; verified against the release DLL.
   The private functions are unsupported internals: other binaries are refused. */
#include "runtime_luau.h"

typedef unsigned char mcm_u8;
typedef unsigned short mcm_u16;
typedef unsigned int mcm_u32;
typedef int mcm_i32;
typedef unsigned long long mcm_u64;

enum {
    MCM_FILE_SIZE = 1253376,
    MCM_IMAGE_SIZE = 1413120,
    MCM_TEXT_RVA = 0x1000,
    MCM_TEXT_SIZE = 959500,
    MCM_PDATA_RVA = 0x14b000,
    MCM_PDATA_SIZE = 42372,
    MCM_API_RVA = 0x13dda0,
    MCM_API_SIZE = 216,
    MCM_API_GAME = 16,
    MCM_API_GAME_ID = 152,
    MCM_API_ENGINE = 176,
    MCM_API_LUA = 184,
    MCM_OPTIONS_RVA = 0x126448,
    MCM_GAME_PATH_RVA = 0x126050,
    MCM_SANDBOX_RVA = 0x13f008,
    MCM_READ_OPTIONS_RVA = 0x41620,
    MCM_START_SERVICES_RVA = 0x3b0d0,
    MCM_BRING_INIT_RVA = 0x29110,
    MCM_LOADER_LOG_RVA = 0xad00
};

static const mcm_u8 mcm_file_digest[32] = {
    0xb5,0xda,0x5a,0xbb,0x61,0x96,0x0d,0x9d,0xfe,0x9a,0x08,0x7b,0xc6,0xb2,0x25,0xb9,
    0x19,0x88,0x47,0xc0,0xbb,0x45,0xdf,0x24,0x9f,0xce,0xb2,0x85,0x43,0x5c,0x25,0x46
};
static const mcm_u8 mcm_text_digest[32] = {
    0xfa,0xc7,0x86,0xd5,0xd8,0x3d,0xfe,0xd1,0x64,0x43,0x75,0xf2,0x34,0x7e,0xb9,0xbd,
    0x3f,0x9b,0xc5,0x4d,0x75,0x3e,0x81,0xbf,0xf1,0x8d,0xd6,0x7b,0x57,0xe0,0x1b,0x01
};
static const mcm_u8 mcm_pdata_digest[32] = {
    0x47,0xdc,0x56,0x30,0x58,0xc1,0xaf,0xf6,0xfd,0x32,0xbb,0x82,0xbc,0x3a,0x96,0x8f,
    0x89,0xa5,0x64,0x82,0xb8,0xdf,0x71,0xb3,0x7d,0xd2,0x0e,0xc1,0xd9,0x14,0x1c,0x00
};

static mcm_u16 mcm_rd16(const mcm_u8 *p) {
    return (mcm_u16)((mcm_u16)p[0] | ((mcm_u16)p[1] << 8));
}
static mcm_u32 mcm_rd32(const mcm_u8 *p) {
    return (mcm_u32)p[0] | ((mcm_u32)p[1] << 8) |
           ((mcm_u32)p[2] << 16) | ((mcm_u32)p[3] << 24);
}
static mcm_u64 mcm_rd64(const mcm_u8 *p) {
    return (mcm_u64)mcm_rd32(p) | ((mcm_u64)mcm_rd32(p + 4) << 32);
}
static int mcm_equal(const mcm_u8 *a, const mcm_u8 *b, mcm_u64 n) {
    mcm_u8 different = 0;
    for (mcm_u64 i = 0; i < n; ++i) different |= a[i] ^ b[i];
    return different == 0;
}

/* SHA-256, FIPS 180-4. All arithmetic is explicitly 32-bit; no CRT or crypto
   DLL is needed. File hashing feeds this incrementally, using a read-only handle. */
typedef struct {
    mcm_u32 h[8];
    mcm_u64 bytes;
    mcm_u32 used;
    mcm_u8 block[64];
} mcm_sha256;

static mcm_u32 mcm_rotr(mcm_u32 x, unsigned n) { return (x >> n) | (x << (32 - n)); }
static const mcm_u32 mcm_sha_k[64] = {
    0x428a2f98U,0x71374491U,0xb5c0fbcfU,0xe9b5dba5U,0x3956c25bU,0x59f111f1U,0x923f82a4U,0xab1c5ed5U,
    0xd807aa98U,0x12835b01U,0x243185beU,0x550c7dc3U,0x72be5d74U,0x80deb1feU,0x9bdc06a7U,0xc19bf174U,
    0xe49b69c1U,0xefbe4786U,0x0fc19dc6U,0x240ca1ccU,0x2de92c6fU,0x4a7484aaU,0x5cb0a9dcU,0x76f988daU,
    0x983e5152U,0xa831c66dU,0xb00327c8U,0xbf597fc7U,0xc6e00bf3U,0xd5a79147U,0x06ca6351U,0x14292967U,
    0x27b70a85U,0x2e1b2138U,0x4d2c6dfcU,0x53380d13U,0x650a7354U,0x766a0abbU,0x81c2c92eU,0x92722c85U,
    0xa2bfe8a1U,0xa81a664bU,0xc24b8b70U,0xc76c51a3U,0xd192e819U,0xd6990624U,0xf40e3585U,0x106aa070U,
    0x19a4c116U,0x1e376c08U,0x2748774cU,0x34b0bcb5U,0x391c0cb3U,0x4ed8aa4aU,0x5b9cca4fU,0x682e6ff3U,
    0x748f82eeU,0x78a5636fU,0x84c87814U,0x8cc70208U,0x90befffaU,0xa4506cebU,0xbef9a3f7U,0xc67178f2U
};
static void mcm_sha_compress(mcm_sha256 *s) {
    mcm_u32 w[64], a=s->h[0], b=s->h[1], c=s->h[2], d=s->h[3];
    mcm_u32 e=s->h[4], f=s->h[5], g=s->h[6], h=s->h[7];
    for (unsigned i=0; i<16; ++i) {
        const mcm_u8 *p=s->block+4*i;
        w[i]=((mcm_u32)p[0]<<24)|((mcm_u32)p[1]<<16)|((mcm_u32)p[2]<<8)|p[3];
    }
    for (unsigned i=16; i<64; ++i) {
        mcm_u32 x=w[i-15], y=w[i-2];
        w[i]=w[i-16]+(mcm_rotr(x,7)^mcm_rotr(x,18)^(x>>3))+w[i-7]+
             (mcm_rotr(y,17)^mcm_rotr(y,19)^(y>>10));
    }
    for (unsigned i=0; i<64; ++i) {
        mcm_u32 t1=h+(mcm_rotr(e,6)^mcm_rotr(e,11)^mcm_rotr(e,25))+
                   ((e&f)^((~e)&g))+mcm_sha_k[i]+w[i];
        mcm_u32 t2=(mcm_rotr(a,2)^mcm_rotr(a,13)^mcm_rotr(a,22))+
                   ((a&b)^(a&c)^(b&c));
        h=g; g=f; f=e; e=d+t1; d=c; c=b; b=a; a=t1+t2;
    }
    s->h[0]+=a; s->h[1]+=b; s->h[2]+=c; s->h[3]+=d;
    s->h[4]+=e; s->h[5]+=f; s->h[6]+=g; s->h[7]+=h;
}
static void mcm_sha_init(mcm_sha256 *s) {
    s->h[0]=0x6a09e667U; s->h[1]=0xbb67ae85U; s->h[2]=0x3c6ef372U; s->h[3]=0xa54ff53aU;
    s->h[4]=0x510e527fU; s->h[5]=0x9b05688cU; s->h[6]=0x1f83d9abU; s->h[7]=0x5be0cd19U;
    s->bytes=0; s->used=0;
}
static void mcm_sha_update(mcm_sha256 *s, const mcm_u8 *p, mcm_u64 n) {
    s->bytes+=n;
    while (n) {
        mcm_u32 take=64-s->used;
        if (n<take) take=(mcm_u32)n;
        for (mcm_u32 i=0; i<take; ++i) s->block[s->used+i]=p[i];
        s->used+=take; p+=take; n-=take;
        if (s->used==64) { mcm_sha_compress(s); s->used=0; }
    }
}
static void mcm_sha_final(mcm_sha256 *s, mcm_u8 digest[32]) {
    mcm_u64 bits=s->bytes*8;
    s->block[s->used++]=0x80;
    if (s->used>56) {
        while (s->used<64) s->block[s->used++]=0;
        mcm_sha_compress(s); s->used=0;
    }
    while (s->used<56) s->block[s->used++]=0;
    for (unsigned i=0; i<8; ++i) s->block[63-i]=(mcm_u8)(bits>>(8*i));
    mcm_sha_compress(s);
    for (unsigned i=0; i<8; ++i) {
        digest[i*4]=(mcm_u8)(s->h[i]>>24); digest[i*4+1]=(mcm_u8)(s->h[i]>>16);
        digest[i*4+2]=(mcm_u8)(s->h[i]>>8); digest[i*4+3]=(mcm_u8)s->h[i];
    }
}
static int mcm_hash_matches(const mcm_u8 *p, mcm_u64 n, const mcm_u8 expected[32]) {
    mcm_sha256 s; mcm_u8 digest[32];
    mcm_sha_init(&s); mcm_sha_update(&s,p,n); mcm_sha_final(&s,digest);
    return mcm_equal(digest,expected,32);
}

typedef struct { mcm_u32 rva, size; mcm_u8 bytes[32]; } mcm_signature;
static const mcm_signature mcm_signatures[] = {
    {0x41620,32,{0x40,0x55,0x53,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x8d,0x6c,0x24,0xe1,0x48,0x81,0xec,0xf8,0,0,0,0x48,0x8b,0x05,0,0x54,0x0e,0}},
    {0x3b0d0,25,{0x48,0x83,0xec,0x28,0x48,0x8b,0x15,0xdd,0xb1,0x0e,0,0x4c,0x8d,0x05,0xbe,0x2c,0x10,0,0x48,0x8b,0x0d,0x87,0xfe,0x0f,0}},
    {0x29110,26,{0x48,0x89,0x5c,0x24,0x20,0x55,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x40,0x4d,0x8b,0xf0,0x48,0x8b,0xea,0x4c,0x8b,0xf9,0x48,0x85,0xd2}},
    {0xad00,32,{0x48,0x89,0x4c,0x24,0x08,0x48,0x89,0x54,0x24,0x10,0x4c,0x89,0x44,0x24,0x18,0x4c,0x89,0x4c,0x24,0x20,0x53,0x48,0x83,0xec,0x40,0x48,0x83,0x3d,0xe7,0xd2,0x11,0}},
    {0xaebc,7,{0x48,0x8d,0x1d,0x8d,0xb1,0x11,0}},
    {0xb023,3,{0x48,0x8b,0xcb}},
    {0x3b912,7,{0x48,0x8d,0x15,0x87,0x24,0x10,0}},
    {0x3b0db,7,{0x4c,0x8d,0x05,0xbe,0x2c,0x10,0}},
    {0x3b11c,7,{0x48,0x89,0x05,0x35,0x2d,0x10,0}},
    {0x3d690,7,{0x48,0x8d,0x05,0xb1,0x8d,0x0e,0}},
    {0x608cf,7,{0x4c,0x8d,0x0d,0x1a,0x36,0,0}},
    {0x608f6,7,{0x48,0x89,0x05,0x0b,0xe7,0x0d,0}}
};
typedef struct { mcm_u32 site, target; } mcm_call;
static const mcm_call mcm_calls[] = {
    {0xb026,0x41620}, {0x2647a,0x3b0d0}, {0x26a2b,0x29110}, {0xb01e,0xad00},
    {0x3b0e9,0x60b00}, {0x3b10e,0x5fb70}, {0x3b117,0x5bb00}
};
typedef struct { mcm_u32 begin, end, unwind; } mcm_unwind;
static const mcm_unwind mcm_unwinds[] = {
    {0x41620,0x41ced,0x1188ec}, {0x3b0d0,0x3b148,0x112b68},
    {0x29110,0x29130,0x1167a8}, {0xad00,0xad26,0x113430}
};
#define MCM_COUNT(x) (sizeof(x)/sizeof((x)[0]))

/* Pure, bounded validation of already readable bytes. Runtime code verifies
   each accessed memory range before calling this. The test harness uses a
   mapped copy of the actual original PE, with no code execution. */
static int mcm_validate_image(const mcm_u8 *b, mcm_u64 available) {
    if (!b || available<MCM_IMAGE_SIZE || mcm_rd16(b)!=0x5a4d) return 0;
    mcm_u32 pe=mcm_rd32(b+60);
    if (pe<64 || pe>0x1000-24 || mcm_rd32(b+pe)!=0x4550 || mcm_rd16(b+pe+4)!=0x8664) return 0;
    mcm_u32 ns=mcm_rd16(b+pe+6), os=mcm_rd16(b+pe+20), opt=pe+24;
    if (ns!=7 || os!=240 || opt+os+ns*40>0x1000 || mcm_rd16(b+opt)!=0x20b) return 0;
    if (mcm_rd32(b+opt+56)!=MCM_IMAGE_SIZE || mcm_rd32(b+opt+60)>0x1000 ||
        mcm_rd32(b+opt+60)<opt+os+ns*40 || mcm_rd32(b+opt+108)<6) return 0;
    if (mcm_rd32(b+opt+136)!=MCM_PDATA_RVA || mcm_rd32(b+opt+140)!=MCM_PDATA_SIZE) return 0;
    unsigned text=0, pdata=0, data=0;
    static const mcm_u8 text_name[8]={'.','t','e','x','t',0,0,0};
    static const mcm_u8 pdata_name[8]={'.','p','d','a','t','a',0,0};
    static const mcm_u8 data_name[8]={'.','d','a','t','a',0,0,0};
    for (mcm_u32 i=0; i<ns; ++i) {
        const mcm_u8 *s=b+opt+os+i*40;
        mcm_u32 start=mcm_rd32(s+12), n=mcm_rd32(s+8), flags=mcm_rd32(s+36);
        if (start>=MCM_IMAGE_SIZE || n>MCM_IMAGE_SIZE-start) return 0;
        if (mcm_equal(s,text_name,8)) {
            if (start!=MCM_TEXT_RVA || n!=MCM_TEXT_SIZE || flags!=0x60000020U) return 0;
            ++text;
        } else if (mcm_equal(s,pdata_name,8)) {
            if (start!=MCM_PDATA_RVA || n!=MCM_PDATA_SIZE || flags!=0x40000040U) return 0;
            ++pdata;
        } else if (mcm_equal(s,data_name,8)) {
            if (start!=0x126000 || n!=0x244f4 || flags!=0xc0000040U) return 0;
            ++data;
        }
    }
    if (text!=1 || pdata!=1 || data!=1) return 0;
    if (!mcm_hash_matches(b+MCM_TEXT_RVA,MCM_TEXT_SIZE,mcm_text_digest) ||
        !mcm_hash_matches(b+MCM_PDATA_RVA,MCM_PDATA_SIZE,mcm_pdata_digest)) return 0;
    for (unsigned i=0; i<MCM_COUNT(mcm_signatures); ++i)
        if (!mcm_equal(b+mcm_signatures[i].rva,mcm_signatures[i].bytes,mcm_signatures[i].size)) return 0;
    for (unsigned i=0; i<MCM_COUNT(mcm_calls); ++i) {
        mcm_u32 at=mcm_calls[i].site;
        if (b[at]!=0xe8 || (long long)at+5+(mcm_i32)mcm_rd32(b+at+1)!=mcm_calls[i].target) return 0;
    }
    for (unsigned i=0; i<MCM_COUNT(mcm_unwinds); ++i) {
        unsigned found=0;
        for (mcm_u32 j=0; j<MCM_PDATA_SIZE; j+=12) {
            const mcm_u8 *p=b+MCM_PDATA_RVA+j;
            if (mcm_rd32(p)!=mcm_unwinds[i].begin) continue;
            if (mcm_rd32(p+4)!=mcm_unwinds[i].end || mcm_rd32(p+8)!=mcm_unwinds[i].unwind) return 0;
            ++found;
        }
        if (found!=1) return 0;
    }
    return 1;
}

#ifdef MCM_RUNTIME_TEST
/* Test-only exports. These never execute private loader functions. */
void mcm_test_sha256(const void *data, mcm_u64 n, mcm_u32 chunk, mcm_u8 out[32]) {
    const mcm_u8 *p=(const mcm_u8*)data; mcm_sha256 s;
    mcm_sha_init(&s);
    while (n) {
        mcm_u64 k=chunk && chunk<n ? chunk : n;
        mcm_sha_update(&s,p,k); p+=k; n-=k;
    }
    mcm_sha_final(&s,out);
}
int mcm_test_validate_file(const void *data, mcm_u64 n) {
    return n==MCM_FILE_SIZE && mcm_hash_matches((const mcm_u8*)data,n,mcm_file_digest);
}
int mcm_test_validate_image(const void *data, mcm_u64 n) {
    return mcm_validate_image((const mcm_u8*)data,n);
}
#else

#define MCM_IMPORT __declspec(dllimport)
typedef struct {
    void *base, *allocation_base;
    mcm_u32 allocation_protect, alignment;
    mcm_u64 region_size;
    mcm_u32 state, protect, type, padding;
} mcm_memory_info;
MCM_IMPORT mcm_u64 VirtualQuery(const void*,mcm_memory_info*,mcm_u64);
MCM_IMPORT mcm_u32 GetModuleFileNameW(void*,mcm_u16*,mcm_u32);
MCM_IMPORT void *GetModuleHandleW(const mcm_u16*);
MCM_IMPORT void *CreateFileW(const mcm_u16*,mcm_u32,mcm_u32,void*,mcm_u32,mcm_u32,void*);
MCM_IMPORT int ReadFile(void*,void*,mcm_u32,mcm_u32*,void*);
MCM_IMPORT int GetFileSizeEx(void*,long long*);
MCM_IMPORT int CloseHandle(void*);

enum { MCM_UNPREPARED=0, MCM_PREPARING=1, MCM_PENDING=2, MCM_READY=3, MCM_ATTEMPTED=4, MCM_FAILED=-1 };
static int mcm_state;
static const mcm_u8 *mcm_loader;
static const mcm_u8 *mcm_api;
static const mcm_u8 *mcm_game;

static void mcm_note(mcm_runtime_log_fn log,const char *message) { if (log) log(message); }
static int mcm_fail(mcm_runtime_log_fn log,const char *message) {
    __atomic_store_n(&mcm_state,MCM_FAILED,__ATOMIC_RELEASE);
    mcm_note(log,message); return MCM_LUAU_UNAVAILABLE;
}
static const void *mcm_pointer(const mcm_u8 *p) { return (const void*)mcm_rd64(p); }

/* A module is never made writable. VirtualQuery is used solely for readable
   bounds and executable-pointer checks. Hook trampolines may be MEM_PRIVATE. */
static int mcm_access(const void *pointer,mcm_u64 n,const void *allocation,int executable) {
    mcm_u64 at=(mcm_u64)pointer, end=at+n;
    if (!at || !n || end<at) return 0;
    while (at<end) {
        mcm_memory_info m;
        if (VirtualQuery((const void*)at,&m,sizeof m)!=sizeof m || m.state!=0x1000 ||
            (m.protect&0x100) || (allocation && (m.allocation_base!=allocation || m.type!=0x1000000))) return 0;
        mcm_u32 protection=m.protect&255;
        if (executable) {
            if (!(protection==0x10 || protection==0x20 || protection==0x40 || protection==0x80)) return 0;
        } else if (!(protection==2 || protection==4 || protection==8 || protection==0x20 || protection==0x40 || protection==0x80)) return 0;
        mcm_u64 next=(mcm_u64)m.base+m.region_size;
        if ((mcm_u64)m.base>at || next<=at) return 0;
        at=next<end ? next : end;
    }
    return 1;
}
static int mcm_loaded_identity(const mcm_u8 *b) {
    if (!mcm_access(b,0x1000,b,0) ||
        !mcm_access(b+MCM_TEXT_RVA,MCM_TEXT_SIZE,b,1) ||
        !mcm_access(b+MCM_PDATA_RVA,MCM_PDATA_SIZE,b,0) ||
        !mcm_access(b+MCM_API_RVA,MCM_API_SIZE,b,0) ||
        !mcm_access(b+MCM_GAME_PATH_RVA,32,b,0) ||
        !mcm_access(b+MCM_OPTIONS_RVA,3,b,0) ||
        !mcm_access(b+MCM_SANDBOX_RVA,8,b,0)) return 0;
    return mcm_validate_image(b,MCM_IMAGE_SIZE);
}
static int mcm_same_path(const mcm_u16 *a,const mcm_u16 *b) {
    if (!a || !b) return 0;
    for (unsigned i=0; i<1024; ++i) {
        mcm_u16 x=a[i], y=b[i];
        if (x>='A' && x<='Z') x+=32;
        if (y>='A' && y<='Z') y+=32;
        if (x=='/') x='\\'; if (y=='/') y='\\';
        if (x!=y) return 0;
        if (!x) return 1;
    }
    return 0;
}
static int mcm_file_identity(const mcm_u16 *path) {
    void *file=CreateFileW(path,0x80000000U,1,0,3,0x08000000U,0);
    if (file==(void*)(mcm_u64)-1) return 0;
    int ok=0; long long size=0; mcm_u32 total=0; mcm_u8 buffer[8192],digest[32]; mcm_sha256 s;
    mcm_sha_init(&s);
    if (GetFileSizeEx(file,&size) && size==MCM_FILE_SIZE) {
        for (;;) {
            mcm_u32 got=0;
            if (!ReadFile(file,buffer,sizeof buffer,&got,0) || got>sizeof buffer || got>MCM_FILE_SIZE-total) break;
            if (!got) { ok=total==MCM_FILE_SIZE; break; }
            mcm_sha_update(&s,buffer,got); total+=got;
        }
    }
    if (!CloseHandle(file)) ok=0;
    if (!ok) return 0;
    mcm_sha_final(&s,digest); return mcm_equal(digest,mcm_file_digest,32);
}
static int mcm_game_identity(const mcm_u8 *game) {
    if (!game || game!=(const mcm_u8*)GetModuleHandleW(0) || !mcm_access(game,0x1000,game,0) || mcm_rd16(game)!=0x5a4d) return 0;
    mcm_u32 pe=mcm_rd32(game+60);
    if (pe<64 || pe>0x1000-264 || mcm_rd32(game+pe)!=0x4550 ||
        mcm_rd16(game+pe+4)!=0x8664 || mcm_rd16(game+pe+24)!=0x20b) return 0;
    return 1;
}
static int mcm_public_state(const mcm_u8 *b,const void *api) {
    if (api!=b+MCM_API_RVA || mcm_rd32((const mcm_u8*)api)!=5) return 0;
    const mcm_u8 *game=(const mcm_u8*)mcm_pointer((const mcm_u8*)api+MCM_API_GAME);
    const mcm_u8 *id=(const mcm_u8*)mcm_pointer((const mcm_u8*)api+MCM_API_GAME_ID);
    if (!mcm_game_identity(game) || !mcm_access(id,13,0,0) || id[12]!=0) return 0;
    for (unsigned i=0; i<12; ++i) if (!((id[i]>='0' && id[i]<='9') || (id[i]>='a' && id[i]<='f'))) return 0;
    for (unsigned i=0; i<3; ++i) if (b[MCM_OPTIONS_RVA+i]>1) return 0;
    return 1;
}
static int mcm_complete_bridge(const mcm_u8 *b,const mcm_u8 *api) {
    const mcm_u8 *lua=(const mcm_u8*)mcm_pointer(api+MCM_API_LUA);
    const void *sandbox=mcm_pointer(b+MCM_SANDBOX_RVA);
    if (!lua || !sandbox || !mcm_access(lua,26*8,0,0)) return 0;
    /* The original sandbox may be a legitimate prior plugin's hook trampoline.
       Do not require it, or every Lua API pointer, to live in game .text. */
    return mcm_access(mcm_pointer(lua),1,0,1) && mcm_access(sandbox,1,0,1);
}

int mcm_prepare_luau(void *loader,const void *api,const unsigned short *loader_path,mcm_runtime_log_fn log) {
    int expected=MCM_UNPREPARED;
    if (!__atomic_compare_exchange_n(&mcm_state,&expected,MCM_PREPARING,0,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE)) {
        if (mcm_loader==loader && mcm_api==api && expected==MCM_PENDING) return MCM_LUAU_PREPARED;
        if (mcm_loader==loader && mcm_api==api && expected==MCM_READY) return MCM_LUAU_ALREADY_ACTIVE;
        mcm_note(log,"Extended Luau: preparation already failed or is in progress; no retry.");
        return MCM_LUAU_UNAVAILABLE;
    }
    const mcm_u8 *b=(const mcm_u8*)loader;
    mcm_u16 actual_path[1024];
    if (!b || !api || !loader_path) return mcm_fail(log,"Extended Luau: loader identity unavailable.");
    mcm_u32 n=GetModuleFileNameW(loader,actual_path,1024);
    if (!n || n>=1024 || !mcm_same_path(actual_path,loader_path))
        return mcm_fail(log,"Extended Luau: supplied loader path does not match the loaded module.");
    if (!mcm_file_identity(actual_path))
        return mcm_fail(log,"Extended Luau: loader file is not the verified original 4.0.1; private calls disabled.");
    int valid=0;
    __try { valid=mcm_loaded_identity(b) && mcm_public_state(b,api); }
    __except(1) { valid=0; }
    if (!valid) return mcm_fail(log,"Extended Luau: loaded code, unwind bindings, or API identity did not validate.");
    mcm_loader=b; mcm_api=(const mcm_u8*)api;
    mcm_game=(const mcm_u8*)mcm_pointer(mcm_api+MCM_API_GAME);
    if (mcm_pointer(mcm_api+MCM_API_LUA)) {
        if (!mcm_complete_bridge(b,mcm_api)) return mcm_fail(log,"Extended Luau: existing initialization is incomplete; no retry.");
        __atomic_store_n(&mcm_state,MCM_READY,__ATOMIC_RELEASE);
        mcm_note(log,"Extended Luau: already active; no initializer calls needed.");
        return MCM_LUAU_ALREADY_ACTIVE;
    }
    if (b[MCM_OPTIONS_RVA+1])
        return mcm_fail(log,"Extended Luau: loader already attempted the enabled service and failed; no retry.");
    __atomic_store_n(&mcm_state,MCM_PENDING,__ATOMIC_RELEASE);
    mcm_note(log,"Extended Luau: original 4.0.1 bindings verified; activation prepared for the main menu.");
    return MCM_LUAU_PREPARED;
}

int mcm_activate_luau(const void *api,int hooks_ready,mcm_runtime_log_fn log) {
    int state=__atomic_load_n(&mcm_state,__ATOMIC_ACQUIRE);
    if ((state!=MCM_PENDING && state!=MCM_READY) || api!=mcm_api) {
        mcm_note(log,"Extended Luau: activation unavailable or already attempted; no private calls.");
        return MCM_LUAU_UNAVAILABLE;
    }
    const mcm_u8 *b=mcm_loader;
    int valid=0, ready=0;
    __try {
        valid=mcm_loaded_identity(b) && mcm_public_state(b,api) &&
              mcm_pointer(mcm_api+MCM_API_GAME)==mcm_game;
        if (valid && mcm_pointer(mcm_api+MCM_API_LUA)) ready=mcm_complete_bridge(b,mcm_api);
    } __except(1) { valid=0; }
    if (!valid) return mcm_fail(log,"Extended Luau: activation-time identity recheck failed; no private calls.");
    if (ready) {
        __atomic_store_n(&mcm_state,MCM_READY,__ATOMIC_RELEASE);
        return MCM_LUAU_ALREADY_ACTIVE;
    }
    if (state==MCM_READY || mcm_pointer(mcm_api+MCM_API_LUA) || b[MCM_OPTIONS_RVA+1])
        return mcm_fail(log,"Extended Luau: existing initialization is partial or failed; no retry.");
    if (!hooks_ready || mcm_rd32(mcm_api+MCM_API_ENGINE)!=1)
        return mcm_fail(log,"Extended Luau: tick/frame integration is unavailable; initialization skipped.");
    int expected=MCM_PENDING;
    if (!__atomic_compare_exchange_n(&mcm_state,&expected,MCM_ATTEMPTED,0,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE))
        return MCM_LUAU_UNAVAILABLE;

    /* Record the attempt before any private call. The loader retains ownership
       of the path, options, Lua table, and every initializer's allocation. */
    typedef void (*read_options_fn)(const void*);
    typedef void (*start_services_fn)(void);
    typedef void (*loader_log_fn)(const char*,...);
    typedef _Bool (*bring_init_fn)(unsigned char*,const char*,loader_log_fn);
    unsigned spawner=b[MCM_OPTIONS_RVA], developer=b[MCM_OPTIONS_RVA+2];
    int succeeded=0;
    const char *failure="Extended Luau: initialization did not complete; no retry this process.";
    __try {
        ((read_options_fn)(b+MCM_READ_OPTIONS_RVA))(b+MCM_GAME_PATH_RVA);
        if (!b[MCM_OPTIONS_RVA+1]) {
            failure="Extended Luau: loader did not read the enabled INI value; no further initializer calls.";
        } else if (b[MCM_OPTIONS_RVA]!=spawner || b[MCM_OPTIONS_RVA+2]!=developer) {
            failure="Extended Luau: another feature changed while refreshing options; activation stopped.";
        } else if (!spawner && !developer &&
                   !((bring_init_fn)(b+MCM_BRING_INIT_RVA))((unsigned char*)mcm_game,
                     (const char*)mcm_pointer(mcm_api+MCM_API_GAME_ID),(loader_log_fn)(b+MCM_LOADER_LOG_RVA))) {
            failure="Extended Luau: the loader could not initialize delivery support; activation stopped.";
        } else {
            ((start_services_fn)(b+MCM_START_SERVICES_RVA))();
            if (mcm_complete_bridge(b,mcm_api)) succeeded=1;
            else failure="Extended Luau: Lua API or sandbox hook was not initialized; no retry this process.";
        }
    } __except(1) {
        failure="Extended Luau: an unexpected runtime fault interrupted initialization; no retry this process.";
    }
    if (!succeeded) return mcm_fail(log,failure);
    __atomic_store_n(&mcm_state,MCM_READY,__ATOMIC_RELEASE);
    mcm_note(log,"Extended Luau: loader initialized its Lua API and sandbox hook on this launch.");
    return MCM_LUAU_ACTIVATED;
}
#endif
