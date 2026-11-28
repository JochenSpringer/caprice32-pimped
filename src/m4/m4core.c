/* M4 auf WinApe - Emulation der M4-Board-Befehle (Protokoll nach spinpoint.org/cpc/m4info.txt) */
#include "m4plat.h"
#define NULL ((void*)0)
extern void *memcpy(void*,const void*,unsigned long);
extern void *memset(void*,int,unsigned long);
extern int memcmp(const void*,const void*,unsigned long);
extern unsigned long strlen(const char*);

#define C_OPEN 0x4301
#define C_READ 0x4302
#define C_WRITE 0x4303
#define C_CLOSE 0x4304
#define C_SEEK 0x4305
#define C_READDIR 0x4306
#define C_EOF 0x4307
#define C_CD 0x4308
#define C_FREE 0x4309
#define C_FTELL 0x430A
#define C_ERASEFILE 0x430E
#define C_RENAME 0x430F
#define C_MAKEDIR 0x4310
#define C_FSIZE 0x4311
#define C_READ2 0x4312
#define C_GETPATH 0x4313
#define C_SDREAD 0x4314
#define C_SDWRITE 0x4315
#define C_FSTAT 0x4316
#define C_HTTPGET 0x4320
#define C_SETNETWORK 0x4321
#define C_M4OFF 0x4322
#define C_NETSTAT 0x4323
#define C_TIME 0x4324
#define C_DIRSETARGS 0x4325
#define C_VERSION 0x4326
#define C_UPGRADE 0x4327
#define C_HTTPGETMEM 0x4328
#define C_COPYBUF 0x4329
#define C_COPYFILE 0x432A
#define C_ROMSUPDATE 0x432B
#define C_NETSOCKET 0x4331
#define C_NETCONNECT 0x4332
#define C_NETCLOSE 0x4333
#define C_NETSEND 0x4334
#define C_NETRECV 0x4335
#define C_NETHOSTIP 0x4336
#define C_NETRSSI 0x4337
#define C_NETBIND 0x4338
#define C_NETLISTEN 0x4339
#define C_NETACCEPT 0x433A
#define C_GETNETWORK 0x433B
#define C_WIFIPOW 0x433C
#define C_ROMLOW 0x433D
#define C_NMI 0x431D
#define C_ROMCP 0x43FC
#define C_ROMWRITE 0x43FD
#define C_CONFIG 0x43FE

#define CMDMAX 0x1000
#define RBUF 0x4000
static u8 cmdbuf[CMDMAX]; static int cmdlen;
static u8 *g_rom; static volatile int g_lock; static int g_started;
static char curdir[256];           /* relativ zur Wurzel, ohne fuehrenden/endenden '/' */
static u8 membuf[RBUF]; static int memlen;
static int logon = 1;
int m4_enabled = 1;

#define LOCK() do{ while(__sync_lock_test_and_set(&g_lock,1)) P_sleep(0); }while(0)
#define UNLOCK() __sync_lock_release(&g_lock)

static u16 rd16(const u8*p){return p[0]|(p[1]<<8);}
static u32 rd32(const u8*p){return p[0]|(p[1]<<8)|(p[2]<<16)|((u32)p[3]<<24);}
static void wr16(u8*p,u16 v){p[0]=v;p[1]=v>>8;}
static void wr32(u8*p,u32 v){p[0]=v;p[1]=v>>8;p[2]=v>>16;p[3]=v>>24;}

static void logx(const char*tag,u32 v){
  if(!logon) return;
  char b[48]; int n=0; const char*h="0123456789ABCDEF";
  while(*tag&&n<30) b[n++]=*tag++;
  b[n++]=' '; for(int i=28;i>=0;i-=4) b[n++]=h[(v>>i)&15]; b[n++]='\r'; b[n++]='\n'; b[n]=0;
  P_log(b);
}

static void logs(const char*tag,const char*v){ char b[300]; int n=0; while(*tag&&n<20) b[n++]=*tag++; b[n++]=' '; b[n++]='"'; while(*v&&n<280) b[n++]=*v++; b[n++]='"'; b[n++]='\r'; b[n++]='\n'; b[n]=0; P_log(b); }
/* ---------- Zugriff auf ROM-Speicher des M4 ---------- */
static u8 *resp_buf(void){ return g_rom + (rd16(g_rom+0x3F02)-0xC000); }
static u8 *sockinfo(void){ return g_rom + (rd16(g_rom+0x3F06)-0xC000); }
static u8 *cfg_buf(void){ return g_rom + (rd16(g_rom+0x3F04)-0xC000); }

static void respond(u16 cmd,const u8*d,int n){
  u8 *r=resp_buf(); if(n>0x900) n=0x900;
  r[0]=(n+2>255)?255:(n+2); r[1]=cmd&255; r[2]=cmd>>8;
  if(n>0 && d) memcpy(r+3,d,n);
}
static void resp1(u16 cmd,u8 v){ respond(cmd,&v,1); }
static void resps(u16 cmd,const char*s){ respond(cmd,(const u8*)s,(int)strlen(s)+1); }

/* ---------- Pfade ---------- */
static int lc(int c){ return (c>='A'&&c<='Z')?c+32:c; }
static int wild(const char*p,const char*s){
  while(*p){
    if(*p=='*'){ p++; if(!*p) return 1; while(*s){ if(wild(p,s)) return 1; s++; } return 0; }
    if(!*s) return 0;
    if(*p!='?' && lc(*p)!=lc(*s)) return 0;
    p++; s++;
  }
  return *s==0;
}
/* normalisiert in out (relativ, '/'), 0 bei Ausbruch aus der Wurzel */
static int normpath(const char*in,char*out,int outsz){
  char tmp[512]; int n=0; const char*p=in;
  if(*p=='/'||*p=='\\'){ p++; } else { for(const char*c=curdir;*c&&n<250;) tmp[n++]=*c++; if(n) tmp[n++]='/'; }
  while(*p&&n<500){ tmp[n++]=(*p=='\\')?'/':*p; p++; }
  tmp[n]=0;
  int o=0, d=0; int mark[64]; out[0]=0; char*q=tmp;
  while(*q){
    while(*q=='/') q++;
    if(!*q) break;
    char*s=q; while(*q&&*q!='/') q++;
    int l=(int)(q-s);
    if(l==1&&s[0]=='.') continue;
    if(l==2&&s[0]=='.'&&s[1]=='.'){ if(d==0) return 0; d--; o=mark[d]; out[o]=0; continue; }
    if(d>=63||o+l+2>outsz) return 0;
    mark[d++]=o;
    if(o) out[o++]='/';
    memcpy(out+o,s,l); o+=l; out[o]=0;
  }
  return 1;
}
static int mkpath(const char*in,char*out){ return normpath(in,out,256); }

/* ---------- Dateien: Host-Ordner + DSK-Images (AMSDOS-konformes Verhalten) ---------- */
#define NFD 16
typedef struct {
  int kind;                 /* 0 frei, 1 Host-Datei, 2 DSK-Datei (Speicher), 3 Host-Datei im Schreibmodus (AMSDOS-Stil) */
  void *h; u8 *mem; u32 size, pos;
  char dir[256], tmp[270], base[270], given[270]; int noext, blankext;
} FD;
static FD fds[NFD];
static u8 dskmem[2][0x20000];
static int in_dsk; static char dskname[260];

static void cpystr(char*d,const char*s,int max){ int i=0; while(s[i]&&i<max-1){ d[i]=s[i]; i++; } d[i]=0; }
static int lastdot(const char*s){ int r=-1; for(int i=0;s[i];i++) if(s[i]=='.') r=i; return r; }
static int eqci(const char*a,const char*b){ while(*a&&*b){ if(lc(*a)!=lc(*b)) return 0; a++; b++; } return *a==*b; }
static void upcase(char*s){ for(;*s;s++) if(*s>='a'&&*s<='z') *s-=32; }
static int haswild(const char*s){ for(;*s;s++) if(*s=='*'||*s=='?') return 1; return 0; }
/* "NAME    .EXT" (12 Zeichen) aus Hostnamen */
static void to83(const char*host,char o[13]){
  int dot=lastdot(host); int nl=dot>0?dot:(int)strlen(host); int i,k=0;
  for(i=0;i<8;i++){ char c=(i<nl)?host[i]:' '; if(c>='a'&&c<='z') c-=32; o[k++]=c; }
  o[k++]='.';
  for(i=0;i<3;i++){ char c=(dot>0&&host[dot+1+i]&&(int)strlen(host)>dot+1+i)?host[dot+1+i]:' '; if(c>='a'&&c<='z') c-=32; o[k++]=c; }
  o[k]=0;
}
/* "NAME.EXT" ohne Leerzeichen (fuer Mustervergleich) */
static void trim83(const char*host,char*o){
  char t[13]; to83(host,t); int k=0; for(int i=0;i<8;i++) if(t[i]!=' ') o[k++]=t[i];
  int e=0; for(int i=9;i<12;i++) if(t[i]!=' ') e=1;
  if(e){ o[k++]='.'; for(int i=9;i<12;i++) if(t[i]!=' ') o[k++]=t[i]; }
  o[k]=0;
}
static int match_name(const char*pat,const char*host){
  char t[16]; trim83(host,t);
  if(eqci(pat,"*.*")) return 1;
  return wild(pat,host)||wild(pat,t);
}
static void joinp(char*o,const char*dir,const char*f){ int n=0; for(const char*c=dir;*c&&n<250;) o[n++]=*c++; if(n&&*f) o[n++]='/'; for(const char*c=f;*c&&n<510;) o[n++]=*c++; o[n]=0; }
/* Datei oder Ordner im Host-Verzeichnis dir suchen (Gross/Klein egal, auch 8.3-Form). 1 = gefunden */
static int find_host(const char*dir,const char*name,char*out,int*isdir,u32*size){
  P_ent e; void*h=P_findfirst(dir,&e); if(!h) return 0;
  char n83[13],e83[13]; to83(name,n83); int wl=haswild(name); int ok=1, best=0; char bn[260]; int bd=0; u32 bs=0;
  while(ok){
    int sc=0;
    if(eqci(e.name,name)) sc=3;
    else if(wl&&match_name(name,e.name)) sc=1;
    else if(!wl){ to83(e.name,e83); if(!memcmp(n83,e83,12)) sc=2; }
    if(sc>best){ best=sc; cpystr(bn,e.name,260); bd=(e.attr&0x10)?1:0; bs=e.size; if(sc==3) break; }
    ok=P_findnext(h,&e);
  }
  P_findclose(h);
  if(!best) return 0; cpystr(out,bn,260); if(isdir) *isdir=bd; if(size) *size=bs; return 1;
}
/* Pfad des CPC (relativ zu curdir) in Ordner + Dateiname zerlegen */
static int splitp(const char*name,char*dir,char*file){
  char p[256]; if(!mkpath(name,p)) return 0;
  int sl=-1; for(int i=0;p[i];i++) if(p[i]=='/') sl=i;
  if(sl<0){ dir[0]=0; cpystr(file,p,260); } else { int i; for(i=0;i<sl;i++) dir[i]=p[i]; dir[i]=0; cpystr(file,p+sl+1,260); }
  return 1;
}

/* ----- DSK-Image-Unterstuetzung (nur Lesen) ----- */
static void *dskf; static int dsk_ext, dsk_sides, dsk_nt, dsk_rt, dsk_idb, dsk_nsec; static u32 dsk_toff[170]; static u8 dsk_dir[2048];
static int dsk_sector(int track,int id,u8*buf){
  if(track<0||track>=dsk_nt) return -1; u32 to=dsk_toff[track*dsk_sides]; if(!to) return -1;
  u8 ti[256]; if(P_seek(dskf,to)||P_read(dskf,ti,256)!=256||memcmp(ti,"Track-Info",10)) return -1;
  int ns=ti[0x15]; if(ns>29) ns=29; u32 doff=to+0x100;
  for(int i=0;i<ns;i++){ int R=ti[0x18+i*8+2], N=ti[0x18+i*8+3]; u32 len=dsk_ext?(ti[0x18+i*8+6]|(ti[0x18+i*8+7]<<8)):(128u<<N);
    if(R==id){ u32 rd=len<512?len:512; if(P_seek(dskf,doff)||P_read(dskf,buf,rd)!=(int)rd) return -1; memset(buf+rd,0,512-rd); return 0; }
    doff+=len; }
  return -1;
}
static int dsk_lsector(int L,u8*buf){ return dsk_sector(dsk_rt+L/dsk_nsec,dsk_idb+L%dsk_nsec,buf); }
static void dsk_unmount(void){ if(dskf){ P_close(dskf); dskf=NULL; } in_dsk=0; dskname[0]=0; }
static int dsk_mount(const char*path){
  void*h=P_open(path,FA_READ); if(!h) return -1; u8 hd[256];
  if(P_read(h,hd,256)!=256){ P_close(h); return -1; }
  int ext=!memcmp(hd,"EXTENDED",8); if(!ext&&memcmp(hd,"MV - CPC",8)){ P_close(h); return -1; }
  int nt=hd[0x30], sd=hd[0x31]; if(nt<1||nt>84||sd<1||sd>2){ P_close(h); return -1; }
  if(dskf) P_close(dskf);
  dskf=h; dsk_ext=ext; dsk_sides=sd; dsk_nt=nt; u32 off=0x100;
  for(int t=0;t<nt*sd;t++){ u32 sz=ext?(u32)hd[0x34+t]*256:(u32)(hd[0x32]|(hd[0x33]<<8)); dsk_toff[t]=sz?off:0; off+=sz; }
  /* Format erkennen (Sektor-IDs der Spur 0) */
  u8 ti[256]; if(P_seek(dskf,dsk_toff[0])||P_read(dskf,ti,256)!=256||memcmp(ti,"Track-Info",10)){ dsk_unmount(); return -1; }
  int ns=ti[0x15]; int mn=255; for(int i=0;i<ns&&i<29;i++){ int R=ti[0x18+i*8+2]; if(R<mn) mn=R; }
  dsk_nsec=ns; if(mn>=0xC1){ dsk_idb=0xC1; dsk_rt=0; } else if(mn>=0x41){ dsk_idb=0x41; dsk_rt=2; } else { dsk_idb=1; dsk_rt=1; }
  u8 sec[512]; for(int i=0;i<4;i++){ if(dsk_lsector(i,sec)){ dsk_unmount(); return -1; } memcpy(dsk_dir+i*512,sec,512); }
  return 0;
}
static int dsk_namecmp(const u8*e,const char*n8,const char*e3){ for(int i=0;i<8;i++) if((e[1+i]&0x7F)!=(u8)n8[i]) return 0; for(int i=0;i<3;i++) if((e[9+i]&0x7F)!=(u8)e3[i]) return 0; return 1; }
static void dsk_entname(const u8*e,char*o){ int k=0; for(int i=0;i<8;i++){ char c=e[1+i]&0x7F; if(c!=' ') o[k++]=c; } int x=0; for(int i=0;i<3;i++) if((e[9+i]&0x7F)!=' ') x=1; if(x){ o[k++]='.'; for(int i=0;i<3;i++){ char c=e[9+i]&0x7F; if(c!=' ') o[k++]=c; } } o[k]=0; }
static int dsk_valid(const u8*e){ return e[0]==0 && e[1]!=0xE5 && (e[1]&0x7F)>' '; }
static int dsk_total_records(const u8*e0){
  int tot=0; for(int i=0;i<64;i++){ const u8*e=dsk_dir+i*32; if(!dsk_valid(e)) continue; int same=1; for(int k=1;k<12;k++) if((e[k]&0x7F)!=(e0[k]&0x7F)) same=0; if(same) tot+=e[15]; }
  return tot;
}
/* Datei im DSK laden: Name mit Endungssuche. Ergebnis: Index (0/1) des Speicherpuffers oder -1 */
static int dsk_load(const char*pat,int bufi,u32*size){
  for(int i=0;i<64;i++){ const u8*e0=dsk_dir+i*32; if(!dsk_valid(e0)) continue; char nm[16]; dsk_entname(e0,nm);
    if(!match_name(pat,nm)) continue;
    int ex0=(e0[12]&0x1F)+(e0[14]<<5); if(ex0!=0) continue; /* erster Extent */
    u8*m=dskmem[bufi]; u32 pos=0, cap=sizeof dskmem[0]; int totrec=0;
    for(int ex=0;ex<64;ex++) for(int j=0;j<64;j++){ const u8*e=dsk_dir+j*32; if(!dsk_valid(e)) continue; int same=1; for(int k=1;k<12;k++) if((e[k]&0x7F)!=(e0[k]&0x7F)) same=0;
      if(!same) continue; if(((e[12]&0x1F)+(e[14]<<5))!=ex) continue;
      int rc=e[15]; totrec+=rc; int nb=(rc+7)/8;
      for(int b=0;b<nb&&b<16;b++){ int blk=e[16+b]; u8 sec[512];
        for(int s=0;s<2;s++){ if(dsk_lsector(blk*2+s,sec)) return -1; u32 n=512; if(pos+n>cap) n=cap-pos; memcpy(m+pos,sec,n); pos+=n; } } }
    u32 sz=(u32)totrec*128; if(sz>pos) sz=pos;
    if(sz>=128){ u32 sum=0; for(int k=0;k<66;k++) sum+=m[k]; if((sum&0xFFFF)==(u32)(m[67]|(m[68]<<8))){ u32 len=m[64]|(m[65]<<8)|(m[66]<<16); if(!len) len=m[24]|(m[25]<<8); if(128+len<sz) sz=128+len; } }
    *size=sz; return bufi;
  }
  return -1;
}
static u32 dsk_free_kb(void){
  u8 used[256]; memset(used,0,256); int total=(dsk_nt-dsk_rt)*dsk_nsec/2; if(total>255) total=255;
  for(int i=0;i<64;i++){ const u8*e=dsk_dir+i*32; if(e[0]==0xE5) continue; for(int b=0;b<16;b++) used[e[16+b]]=1; }
  int u=0; for(int b=2;b<total;b++) if(used[b]) u++; return (u32)(total-2-u);
}

/* ----- Zugriffsfunktionen ----- */
static int fd_read(FD*f,u8*b,int n){ if(f->kind==2){ u32 r=f->size-f->pos; if((u32)n>r) n=(int)r; memcpy(b,f->mem+f->pos,n); f->pos+=n; return n; } return P_read(f->h,b,n); }
static int fd_seek(FD*f,u32 o){ if(f->kind==2){ f->pos=o>f->size?f->size:o; return 0; } return P_seek(f->h,o); }
static u32 fd_tell(FD*f){ return f->kind==2?f->pos:P_tell(f->h); }
static u32 fd_size(FD*f){ return f->kind==2?f->size:P_size(f->h); }
static FD *getfd(int n){ n&=15; return fds[n].kind?&fds[n]:NULL; }

static int has_amsdos_hdr(const u8*h){ u32 s=0; for(int i=0;i<66;i++) s+=h[i]; return (s&0xFFFF)==(u32)(h[67]|(h[68]<<8)); }

/* Schreib-Abschluss wie AMSDOS: Typ -> Endung, vorhandene Datei -> .BAK, .$$$ -> endgueltiger Name */
static void finish_write(FD*f){
  char fin[270]; cpystr(fin,f->base,270);
  if(f->blankext){ /* "NAME." = leere Endung */ }
  else if(f->noext){
    u8 hd[128]; const char*x=""; if(P_seek(f->h,0)==0&&P_read(f->h,hd,128)==128&&has_amsdos_hdr(hd)){ if(hd[18]==0||hd[18]==1) x=".BAS"; else if(hd[18]==2) x=".BIN"; }
    int n=(int)strlen(fin); for(int i=0;x[i]&&n<266;i++) fin[n++]=x[i]; fin[n]=0;
  } else cpystr(fin,f->given,270);
  P_close(f->h); f->h=NULL;
  char old[260]; int isd; char p1[512],p2[512];
  if(find_host(f->dir,fin,old,&isd,NULL)&&!isd){
    int dd=lastdot(old); int isbak=(dd>=0&&eqci(old+dd,".BAK"));
    joinp(p1,f->dir,old);
    if(isbak) P_delete(p1);
    else { char bak[270]; int b0=lastdot(old); int n=0; for(int i=0;i<(b0>0?b0:(int)strlen(old))&&n<262;i++) bak[n++]=old[i]; const char*bx=".BAK"; for(int i=0;bx[i];i++) bak[n++]=bx[i]; bak[n]=0;
      char ob[260]; if(find_host(f->dir,bak,ob,&isd,NULL)&&!isd){ joinp(p2,f->dir,ob); P_delete(p2); }
      joinp(p2,f->dir,bak); P_rename(p2,p1); }
  }
  joinp(p1,f->dir,f->tmp); joinp(p2,f->dir,fin);
  if(P_rename(p2,p1)!=0){ P_delete(p2); P_rename(p2,p1); }
}

static void h_open(void){
  u8*d=cmdbuf+3; int dl=cmdlen-3; u8 mode=d[0]; char name[260]; int i;
  for(i=0;i<dl-1&&i<259&&d[1+i];i++) name[i]=d[1+i]; name[i]=0;
  logs("OPEN",name);
  int real=mode&0x80, fa=mode&0x7F, wr=(fa&2)!=0; u8 out[2]={0xFF,4};
  int fd=0;
  if(real){ for(i=3;i<NFD;i++) if(!fds[i].kind){ fd=i; break; } } else fd=wr?2:1;
  char dir[256],file[260];
  if(!fd||!splitp(name,dir,file)){ respond(C_OPEN,out,2); return; }
  FD*f=&fds[fd];
  if(f->kind){ if(f->kind==3){ finish_write(f); } else if(f->kind==1) P_close(f->h); f->kind=0; }
  memset(f,0,sizeof *f);
  if(in_dsk){
    if(wr){ out[1]=7; respond(C_OPEN,out,2); return; }
    char c0[270],c1[270],c2[270]; int blank=0; cpystr(c0,file,270); int n=(int)strlen(c0); if(n&&c0[n-1]=='.'){ c0[n-1]=0; blank=1; }
    int bi=(fd==1)?0:1; u32 sz; int r=dsk_load(c0,bi,&sz);
    if(r<0&&!real&&!blank&&lastdot(c0)<0){ cpystr(c1,c0,270); n=(int)strlen(c1); cpystr(c1+n,".BAS",8); r=dsk_load(c1,bi,&sz);
      if(r<0){ cpystr(c2,c0,270); cpystr(c2+n,".BIN",8); r=dsk_load(c2,bi,&sz); } }
    if(r<0){ respond(C_OPEN,out,2); return; }
    f->kind=2; f->mem=dskmem[bi]; f->size=sz; f->pos=0; out[0]=fd; out[1]=0; respond(C_OPEN,out,2); return;
  }
  if(!wr){ /* Lesen: Name, dann (nur AMSDOS-Modus) .BAS und .BIN probieren */
    char c[3][270]; int nc=1; cpystr(c[0],file,270); int blank=0; int n=(int)strlen(c[0]); if(n&&c[0][n-1]=='.'){ c[0][n-1]=0; blank=1; }
    if(!real&&!blank&&lastdot(c[0])<0&&!haswild(c[0])){ cpystr(c[1],c[0],270); cpystr(c[1]+n,".BAS",8); cpystr(c[2],c[0],270); cpystr(c[2]+n,".BIN",8); nc=3; }
    for(i=0;i<nc;i++){ char real_n[260]; int isd; if(find_host(dir,c[i],real_n,&isd,NULL)&&!isd){ char p[512]; joinp(p,dir,real_n); void*h=P_open(p,FA_READ); if(h){ f->kind=1; f->h=h; out[0]=fd; out[1]=0; break; } } }
    respond(C_OPEN,out,2); return;
  }
  /* Schreiben */
  if(real){ char p[512],rn[260]; int isd; char pf[260]; cpystr(pf,file,260); if(find_host(dir,file,rn,&isd,NULL)&&!isd) cpystr(pf,rn,260); joinp(p,dir,pf);
    void*h=P_open(p,fa); if(h){ f->kind=1; f->h=h; out[0]=fd; out[1]=0; } else out[1]=7; respond(C_OPEN,out,2); return; }
  { /* AMSDOS-Stil: Namen in Grossbuchstaben, 8.3, Temp-Datei NAME.$$$ */
    char nm[270]; cpystr(nm,file,270); upcase(nm); int dot=lastdot(nm); int blank=0,noext=0; char b8[16],e3[8]; int k;
    if(dot<0) noext=1; else if((int)strlen(nm)==dot+1) blank=1;
    int bl=(dot<0)?(int)strlen(nm):dot; for(k=0;k<8&&k<bl;k++) b8[k]=nm[k]; b8[k]=0;
    e3[0]=0; if(dot>=0&&!blank){ for(k=0;k<3&&nm[dot+1+k];k++) e3[k]=nm[dot+1+k]; e3[k]=0; }
    cpystr(f->dir,dir,256); cpystr(f->base,b8,270); f->noext=noext; f->blankext=blank;
    if(!noext&&!blank){ int n=(int)strlen(b8); f->given[0]=0; cpystr(f->given,b8,270); f->given[n]='.'; cpystr(f->given+n+1,e3,8); }
    cpystr(f->tmp,b8,270); { int n=(int)strlen(f->tmp); cpystr(f->tmp+n,".$$$",8); }
    char p[512]; joinp(p,dir,f->tmp); void*h=P_open(p,FA_READ|FA_WRITE|FA_CREATE_ALWAYS);
    if(h){ f->kind=3; f->h=h; out[0]=fd; out[1]=0; } else out[1]=7;
    respond(C_OPEN,out,2); }
}
static void h_read(u16 cmd){
  u8*d=cmdbuf+3; FD*f=getfd(d[0]); int n=rd16(d+1); static u8 tmp[0x810];
  if(n>0x800) n=0x800;
  if(cmd==C_READ2){ /* [3]=Status (20 = Dateiende), [4..5]=Anzahl, [8..]=Daten */
    memset(tmp,0,8);
    if(!f){ tmp[0]=20; respond(cmd,tmp,5); return; }
    int got=fd_read(f,tmp+5,n); if(got<0) got=0; tmp[0]=(got<n)?20:0; wr16(tmp+1,got); respond(cmd,tmp,5+got); return; }
  /* C_READ: [3]=Status, danach genau n Datenbytes (Rest mit 0 aufgefuellt) */
  if(!f){ tmp[0]=0xFF; respond(cmd,tmp,1); return; }
  memset(tmp,0,n+1); int got=fd_read(f,tmp+1,n); (void)got; tmp[0]=0; respond(cmd,tmp,n+1);
}
static void h_write(void){
  u8*d=cmdbuf+3; FD*f=getfd(d[0]); u8 r=0xFF;
  if(f&&(f->kind==1||f->kind==3)&&P_write(f->h,d+1,cmdlen-4)>=0) r=0;
  resp1(C_WRITE,r);
}
static void h_close(void){
  /* Wie die echte Firmware: Schliessen eines nicht geoeffneten Kanals meldet 0xFF. Das M4-ROM zaehlt diese beiden
     Fehlschlaege beim Systemstart (CAS-Initialisierung) mit, gibt dann das Banner aus und aktiviert AUTOEXEC.BAS. */
  int n=cmdbuf[3]&15; FD*f=&fds[n]; u8 r=0xFF;
  if(f->kind){ r=0; if(f->kind==3) finish_write(f); else if(f->kind==1) P_close(f->h); f->kind=0; }
  resp1(C_CLOSE,r);
}
static void h_seek(void){ u8*d=cmdbuf+3; FD*f=getfd(d[0]); u8 r=0xFF; if(f&&fd_seek(f,rd32(d+1))==0) r=0; resp1(C_SEEK,r); }
static void h_eof(void){ FD*f=getfd(cmdbuf[3]); u8 r=1; if(f) r=(fd_tell(f)>=fd_size(f))?1:0; resp1(C_EOF,r); }
static void h_ftell(u16 cmd){ FD*f=getfd(cmdbuf[3]); u8 o[4]={0,0,0,0}; if(f) wr32(o,cmd==C_FTELL?fd_tell(f):fd_size(f)); respond(cmd,o,4); }

static void respmsg(u16 cmd,int ok,const char*msg){ static u8 b[100]; int n=0; b[n++]=ok?0:1; if(!ok) for(;*msg&&n<90;) b[n++]=*msg++; if(!ok) b[n++]=0; respond(cmd,b,n); }

static void h_cd(void){
  u8*d=cmdbuf+3; int dl=cmdlen-3; char name[260]; int i; for(i=0;i<dl&&i<259&&d[i];i++) name[i]=d[i]; name[i]=0;
  logs("CD",name);
  /* im DSK: nur zurueck ins Host-Verzeichnis */
  if(in_dsk){ if(name[0]==0||eqci(name,"..")||eqci(name,"/")||eqci(name,"\\")){ dsk_unmount(); if(eqci(name,"/")||eqci(name,"\\")) curdir[0]=0; resp1(C_CD,0); } else resp1(C_CD,0xFF); return; }
  char p[256]; if(!mkpath(name,p)){ resp1(C_CD,0xFF); return; }
  if(p[0]==0){ curdir[0]=0; resp1(C_CD,0); return; }
  char dir[256],file[260],rn[260]; int isd; u32 sz;
  { int sl=-1; for(i=0;p[i];i++) if(p[i]=='/') sl=i; if(sl<0){ dir[0]=0; cpystr(file,p,260); } else { for(i=0;i<sl;i++) dir[i]=p[i]; dir[i]=0; cpystr(file,p+sl+1,260); } }
  if(!find_host(dir,file,rn,&isd,&sz)){ resp1(C_CD,0xFF); return; }
  char full[512]; joinp(full,dir,rn);
  if(isd){ cpystr(curdir,full,256); resp1(C_CD,0); return; }
  int dd=lastdot(rn);
  if(dd>=0&&eqci(rn+dd,".DSK")&&dsk_mount(full)==0){ cpystr(curdir,dir,256); cpystr(dskname,rn,260); in_dsk=1; resp1(C_CD,0); return; }
  resp1(C_CD,0xFF);
}
static void h_getpath(void){ char b[560]; int k=0; b[k++]='/'; for(const char*c=curdir;*c;) b[k++]=*c++; if(in_dsk){ if(k>1) b[k++]='/'; for(const char*c=dskname;*c;) b[k++]=*c++; } b[k]=0; resps(C_GETPATH,b); }
static void h_free(void){ char b[64]; u32 kb=in_dsk?dsk_free_kb():P_freekb(); int n=0; b[n++]='\r';b[n++]='\n'; char t[12]; int tl=0; if(!kb) t[tl++]='0'; while(kb){t[tl++]='0'+kb%10;kb/=10;} while(tl) b[n++]=t[--tl]; const char*s="K free\r\n\r\n"; while(*s) b[n++]=*s++; b[n]=0; respond(C_FREE,(u8*)b,n+1); }

/* ----- Verzeichnis: DIRSETARGS / READDIR ----- */
static char dirpat[260]; static char m4_dirfolder[256]; static int dir_set, rd_run, rd_first, rd_idx; static void *rdh;
static void h_dirsetargs(void){
  u8*d=cmdbuf+3; int dl=cmdlen-3; char a[260]; int i; for(i=0;i<dl&&i<259&&d[i];i++) a[i]=d[i]; a[i]=0;
  if(rdh){ P_findclose(rdh); rdh=NULL; } rd_run=0; rd_idx=0;
  int sl=-1; for(i=0;a[i];i++) if(a[i]=='/'||a[i]=='\\') sl=i;
  char folder[260]; int k=0; for(i=0;i<=sl&&k<259;i++) folder[k++]=a[i]; folder[k]=0;
  const char*pat=a+sl+1; if(!*pat) pat="*"; cpystr(dirpat,pat,260);
  char p[256]; p[0]=0; if(!folder[0]) cpystr(p,curdir,256); else if(!mkpath(folder,p)) p[0]=0;
  cpystr(m4_dirfolder,p,256); dir_set=1; resp1(C_DIRSETARGS,0);
}
static void fmt_entry(char*b,int*np,const char*host,u32 size,int isdir){
  int n=0;
  if(isdir){ b[n++]='>'; int i=0; for(;host[i]&&i<15;i++) b[n++]=host[i]; while(n<17) b[n++]=' '; }
  else { char t[13]; to83(host,t); for(int i=0;i<12;i++) b[n++]=t[i]; u32 kb=(size+1023)/1024; if(kb>999) kb=999; b[n++]=' ';
    b[n++]=kb>=100?'0'+kb/100:' '; b[n++]=kb>=10?'0'+(kb/10)%10:' '; b[n++]='0'+kb%10; b[n++]='K'; }
  b[n++]=0; *np=n;
}
static void h_readdir(void){
  char b[40]; int n;
  if(!dir_set){ cpystr(m4_dirfolder,curdir,256); cpystr(dirpat,"*",260); }
  if(in_dsk){
    while(rd_idx<64){ const u8*e=dsk_dir+rd_idx*32; rd_idx++; if(!dsk_valid(e)) continue; if(((e[12]&0x1F)+(e[14]<<5))!=0) continue;
      char nm[16]; dsk_entname(e,nm); if(!match_name(dirpat,nm)) continue;
      char host[16]; cpystr(host,nm,16); u32 sz=(u32)dsk_total_records(e)*128; fmt_entry(b,&n,host,sz,0); respond(C_READDIR,(u8*)b,n); return; }
    rd_idx=0; dir_set=0; respond(C_READDIR,NULL,0); return;
  }
  P_ent e; int ok=0;
  if(!rd_run){ if(rdh){ P_findclose(rdh); rdh=NULL; } rdh=P_findfirst(m4_dirfolder,&e); rd_run=1; rd_first=1; if(!rdh) { rd_run=0; dir_set=0; respond(C_READDIR,NULL,0); return; } }
  for(;;){ if(rd_first){ rd_first=0; ok=1; } else ok=P_findnext(rdh,&e); if(!ok) break; if(e.name[0]=='.') continue; if(match_name(dirpat,e.name)) break; }
  if(!ok){ if(rdh){ P_findclose(rdh); rdh=NULL; } rd_run=0; dir_set=0; respond(C_READDIR,NULL,0); return; }
  fmt_entry(b,&n,e.name,e.size,(e.attr&0x10)?1:0); respond(C_READDIR,(u8*)b,n);
}

static void strs(const u8*d,int dl,char out[][260],int max){ /* zerlegt NUL-getrennte Strings */
  int k=0,j=0; for(int i=0;i<dl&&k<max;i++){ if(j<259) out[k][j++]=d[i]; if(d[i]==0){ k++; j=0; } else if(j>0&&i==dl-1){ out[k][j]=0; k++; } }
  for(;k<max;k++) out[k][0]=0;
}
static void h_erase(void){
  u8*d=cmdbuf+3; int dl=cmdlen-3; char a[260]; int i; for(i=0;i<dl&&i<259&&d[i];i++) a[i]=d[i]; a[i]=0; logs("ERA",a);
  if(in_dsk){ respmsg(C_ERASEFILE,0,"Disc image is read only.\n\r"); return; }
  char dir[256],file[260]; if(!splitp(a,dir,file)){ respmsg(C_ERASEFILE,0,"Invalid name.\n\r"); return; }
  P_ent e; void*h=P_findfirst(dir,&e); int ok=(h!=NULL), cnt=0;
  while(ok){ if(match_name(file,e.name)||eqci(file,e.name)){ char full[512]; joinp(full,dir,e.name); if((e.attr&0x10)?P_rmdir(full)==0:P_delete(full)==0) cnt++; } ok=P_findnext(h,&e); }
  if(h) P_findclose(h);
  if(cnt) respmsg(C_ERASEFILE,1,""); else respmsg(C_ERASEFILE,0,"File not found.\n\r");
}
static void h_rename(void){
  char s[2][260]; strs(cmdbuf+3,cmdlen-3,s,2); logs("REN",s[0]);
  if(in_dsk){ respmsg(C_RENAME,0,"Disc image is read only.\n\r"); return; }
  char d1[256],f1[260],d2[256],f2[260],rn[260]; int isd;
  /* AMSDOS-Reihenfolge: REN,"NEU","ALT" -> das ROM schickt Neu zuerst */
  if(!splitp(s[0],d1,f1)||!splitp(s[1],d2,f2)){ respmsg(C_RENAME,0,"Invalid name.\n\r"); return; }
  if(!find_host(d2,f2,rn,&isd,NULL)){ respmsg(C_RENAME,0,"File not found.\n\r"); return; }
  char from[512],to[512]; joinp(from,d2,rn); joinp(to,d1,f1);
  if(P_rename(to,from)==0) respmsg(C_RENAME,1,""); else respmsg(C_RENAME,0,"Rename failed.\n\r");
}
static void h_mkdir(void){
  char s[1][260]; strs(cmdbuf+3,cmdlen-3,s,1); char a[256];
  if(in_dsk){ respmsg(C_MAKEDIR,0,"Disc image is read only.\n\r"); return; }
  if(mkpath(s[0],a)&&P_mkdir(a)==0) respmsg(C_MAKEDIR,1,""); else respmsg(C_MAKEDIR,0,"Cannot create directory.\n\r");
}
static void h_copyfile(void){
  char s[2][260]; strs(cmdbuf+3,cmdlen-3,s,2); char d1[256],f1[260],d2[256],f2[260],rn[260]; int isd;
  if(in_dsk||!splitp(s[0],d1,f1)||!splitp(s[1],d2,f2)||!find_host(d1,f1,rn,&isd,NULL)||isd){ respmsg(C_COPYFILE,0,"File not found.\n\r"); return; }
  char a[512],b[512]; joinp(a,d1,rn); joinp(b,d2,f2);
  if(P_copy(a,b)==0) respmsg(C_COPYFILE,1,""); else respmsg(C_COPYFILE,0,"Copy failed.\n\r");
}
static void h_fstat(void){
  char s[1][260]; strs(cmdbuf+3+1,cmdlen-4,s,1); static u8 o[290]; memset(o,0,sizeof o);
  char dir[256],file[260],rn[260]; int isd; u32 sz=0;
  if(!in_dsk&&splitp(s[0],dir,file)&&find_host(dir,file,rn,&isd,&sz)){ o[0]=0; wr32(o+1,sz); o[9]=isd?0x10:0x20; int i; for(i=0;i<12&&rn[i];i++) o[10+i]=rn[i]; for(i=0;i<255&&rn[i];i++) o[23+i]=rn[i]; }
  else o[0]=1;
  respond(C_FSTAT,o,281);
}

/* ---------- Netzwerk ---------- */
#define NSOCK 5
#define SBUF 0x4000
typedef struct { int h; int len; u8 closed; u8 listening; u8 buf[SBUF]; u8 bip[4]; u16 bport; } Sock;
static Sock socks[NSOCK];
static volatile int dns_req; static char dns_name[260];

static void si_set(int s,int off,u8 v){ if(g_rom) sockinfo()[s*16+off]=v; }
static void si_status(int s,u8 st,u8 last){ if(g_rom){ u8*p=sockinfo()+s*16; p[0]=st; p[1]=last; } }
static void si_recv(int s){ if(g_rom) wr16(sockinfo()+s*16+2,socks[s].len>0xFFFF?0xFFFF:socks[s].len); }

static void worker(void){
  for(;;){
    P_sleep(2);
    char name[260]; int req=0;
    LOCK(); if(dns_req){ memcpy(name,dns_name,260); req=1; } UNLOCK();
    if(req){ u8 ip[4]={0,0,0,0}; int r=P_resolve(name,ip);
      LOCK(); if(g_rom){ u8*p=sockinfo(); if(r==0){ memcpy(p+4,ip,4); p[0]=0; } else p[0]=0xF2; p[1]=2; } dns_req=0; UNLOCK(); }
    LOCK();
    if(g_rom) for(int s=1;s<NSOCK;s++){
      Sock*k=&socks[s]; if(k->h<0) continue;
      u8*si=sockinfo()+s*16;
      if(si[0]==1){ int c=P_sock_cstate(k->h); if(c==1){ si[0]=0; si[1]=3; } else if(c<0){ si[0]=0xF1; si[1]=3; } }
      else if(si[0]==4){ u8 ip[4]; u16 port; int n=P_sock_accept(k->h,ip,&port); if(n>=0){ P_sock_close(k->h); k->h=n; k->len=0; k->closed=0; memcpy(si+4,ip,4); si[8]=port>>8; si[9]=port; si[0]=0; si[1]=4; } }
      else if(!k->closed && !k->listening){
        if(k->len<SBUF-0x1000){ int n=P_sock_recv(k->h,k->buf+k->len,SBUF-k->len);
          if(n>0){ k->len+=n; si[1]=5; si_recv(s); }
          else if(n<0){ k->closed=1; si[0]=3; si[1]=5; } }
      }
    }
    UNLOCK();
  }
}
static void start_once(void){ if(!g_started){ g_started=1; for(int i=0;i<NSOCK;i++) socks[i].h=-1; P_start_worker(worker); } }

static void h_netsocket(void){
  int s; for(s=1;s<NSOCK;s++) if(socks[s].h<0) break; u8 r=0xFF;
  if(s<NSOCK){ int h=P_sock_new(); if(h>=0){ socks[s].h=h; socks[s].len=0; socks[s].closed=0; socks[s].listening=0; si_status(s,0,0); si_recv(s); r=s; } }
  resp1(C_NETSOCKET,r);
}
static void h_netconnect(void){
  u8*d=cmdbuf+3; int s=d[0]; u8 r=0xFF;
  if(s>=1&&s<NSOCK&&socks[s].h>=0){ u16 port=(d[5]<<8)|d[6]; /* Port in Netzwerkreihenfolge wie von der M4-Hardware gelesen */
    /* Die M4-Beispiele senden den Port als Little-Endian-Wort (lo, hi). */
    port=rd16(d+5);
    if(P_sock_connect(socks[s].h,d+1,port)==0){ r=0; si_status(s,1,3); } else si_status(s,0xF1,3); }
  resp1(C_NETCONNECT,r);
}
static void h_netclose(void){ int s=cmdbuf[3]; if(s>=1&&s<NSOCK&&socks[s].h>=0){ P_sock_close(socks[s].h); socks[s].h=-1; socks[s].len=0; si_status(s,0,0); si_recv(s);} resp1(C_NETCLOSE,0); }
static void h_netsend(void){
  u8*d=cmdbuf+3; int s=d[0]; int n=rd16(d+1); u8 r=0xFF; int avail=cmdlen-6; if(n>avail) n=avail;
  if(s>=1&&s<NSOCK&&socks[s].h>=0){ int off=0,idle=0; r=0;
    while(off<n){ int w=P_sock_send(socks[s].h,d+3+off,n-off); if(w<0){ r=0xFF; break; } if(w==0){ if(++idle>1000){ r=0xFF; break; } P_sleep(2);} else { off+=w; idle=0; } }
    si_status(s,r?0xF0:0,1); }
  resp1(C_NETSEND,r);
}
static void h_netrecv(void){
  u8*d=cmdbuf+3; int s=d[0]; int want=rd16(d+1); static u8 o[0x808]; o[0]=0xFF;
  if(want>0x800) want=0x800;
  if(s>=1&&s<NSOCK&&socks[s].h>=0){ Sock*k=&socks[s]; int n=k->len<want?k->len:want;
    o[0]=0; wr16(o+1,n); memcpy(o+3,k->buf,n); k->len-=n; if(k->len) memcpy(k->buf,k->buf+n,k->len); si_recv(s); respond(C_NETRECV,o,3+n); return; }
  respond(C_NETRECV,o,3);
}
static void h_nethostip(void){
  u8*d=cmdbuf+3; int dl=cmdlen-3; int i; for(i=0;i<dl&&i<259&&d[i];i++) dns_name[i]=d[i]; dns_name[i]=0;
  si_status(0,5,2); dns_req=1; resp1(C_NETHOSTIP,1);
}
static void h_netbind(void){ u8*d=cmdbuf+3; int s=d[0]; u8 r=0xFF; if(s>=1&&s<NSOCK&&socks[s].h>=0){ memcpy(socks[s].bip,d+1,4); socks[s].bport=rd16(d+5); r=0; } resp1(C_NETBIND,r); }
static void h_netlisten(void){ int s=cmdbuf[3]; u8 r=0xFF; if(s>=1&&s<NSOCK&&socks[s].h>=0&&P_sock_listen(socks[s].h,socks[s].bip,socks[s].bport)==0){ socks[s].listening=1; r=0; } resp1(C_NETLISTEN,r); }
static void h_netaccept(void){ int s=cmdbuf[3]; u8 r=0xFF; if(s>=1&&s<NSOCK&&socks[s].listening){ si_status(s,4,4); r=0; } resp1(C_NETACCEPT,r); }

/* ---------- HTTP (einfach, ohne TLS, blockierend) ---------- */
typedef int (*http_cb)(const u8*,int,void*);
static int http_get(const char*spec,u32 offset,http_cb cb,void*ctx,int*status){
  char host[260]; char path[400]; u16 port=80; int i=0,k=0; const char*p=spec;
  if(p[0]=='h'&&p[1]=='t'&&p[2]=='t'&&p[3]=='p'&&p[4]==':'&&p[5]=='/'&&p[6]=='/') p+=7;
  while(*p&&*p!=':'&&*p!='/'&&*p!=','&&k<259) host[k++]=*p++; host[k]=0;
  if(*p==':'){ p++; port=0; while(*p>='0'&&*p<='9') port=port*10+(*p++-'0'); }
  path[0]='/'; i=1; if(*p=='/'){ p++; } while(*p&&*p!=','&&i<390) path[i++]=*p++; path[i]=0;
  u8 ip[4]; if(P_resolve(host,ip)!=0) return -1;
  int s=P_sock_new(); if(s<0) return -2;
  if(P_sock_connect(s,ip,port)!=0){ P_sock_close(s); return -3; }
  int t=0; while(P_sock_cstate(s)==0 && t<5000){ P_sleep(5); t+=5; }
  if(P_sock_cstate(s)!=1){ P_sock_close(s); return -3; }
  char req[900]; int n=0; const char*a="GET ";
  #define ADD(x) do{ const char*q=(x); while(*q&&n<880) req[n++]=*q++; }while(0)
  ADD(a); ADD(path); ADD(" HTTP/1.0\r\nHost: "); ADD(host); ADD("\r\nUser-Agent: M4-WinAPE\r\nConnection: close\r\n\r\n");
  int off=0; while(off<n){ int w=P_sock_send(s,(u8*)req+off,n-off); if(w<0){ P_sock_close(s); return -4;} if(w==0){P_sleep(2);} off+=w; }
  static u8 rb[2048]; int hdr=1; char hb[512]; int hl=0; u32 skipped=0; int idle=0; *status=0; int stop=0;
  while(!stop){
    int r=P_sock_recv(s,rb,sizeof rb);
    if(r<0) break;
    if(r==0){ P_sleep(5); if(++idle>3000){ break; } continue; }
    idle=0; int pos=0;
    if(hdr){
      while(pos<r){ if(hl<511) hb[hl++]=rb[pos]; pos++;
        if(hl>=4&&hb[hl-4]=='\r'&&hb[hl-3]=='\n'&&hb[hl-2]=='\r'&&hb[hl-1]=='\n'){ hdr=0; break; } }
      if(!hdr){ hb[hl]=0; if(hb[0]=='H'){ int c=0; const char*q=hb; while(*q&&*q!=' ') q++; while(*q==' ') q++; while(*q>='0'&&*q<='9') c=c*10+(*q++-'0'); *status=c; } }
      else continue;
    }
    if(*status!=200 && *status!=206){ stop=1; break; }
    if(skipped<offset){ u32 sk=offset-skipped; if(sk>(u32)(r-pos)) sk=r-pos; skipped+=sk; pos+=sk; }
    if(pos<r){ if(cb(rb+pos,r-pos,ctx)) stop=1; }
  }
  P_sock_close(s); return 0;
}
typedef struct { u8*buf; int cap; int len; void*fh; u32 total; } Sink;
static int sink_mem(const u8*b,int n,void*c){ Sink*s=(Sink*)c; int room=s->cap-s->len; if(n>room) n=room; memcpy(s->buf+s->len,b,n); s->len+=n; return s->len>=s->cap; }
static int sink_file(const u8*b,int n,void*c){ Sink*s=(Sink*)c; P_write(s->fh,b,n); s->total+=n; return 0; }
static void h_httpgetmem(void){
  u8*d=cmdbuf+3; int size=rd16(d); char spec[400]; int i; for(i=0;i<cmdlen-5&&i<399&&d[2+i];i++) spec[i]=d[2+i]; spec[i]=0;
  /* offset= aus dem Text lesen */
  u32 off=0; for(i=0;spec[i];i++) if(spec[i]=='o'&&spec[i+1]=='f'&&spec[i+2]=='f'&&spec[i+3]=='s'&&spec[i+4]=='e'&&spec[i+5]=='t'&&spec[i+6]=='='){ const char*q=spec+i+7; if(q[0]=='0'&&(q[1]=='x'||q[1]=='X')){ q+=2; while((*q>='0'&&*q<='9')||(lc(*q)>='a'&&lc(*q)<='f')){ off=off*16+((*q<='9')?*q-'0':lc(*q)-'a'+10); q++; } } else while(*q>='0'&&*q<='9') off=off*10+(*q++-'0'); }
  if(size>RBUF||size==0) size=RBUF;
  Sink sk; sk.buf=membuf; sk.cap=size; sk.len=0; int st=0;
  UNLOCK(); int r=http_get(spec,off,sink_mem,&sk,&st); LOCK();
  memlen=sk.len; u8 o[2]; wr16(o,r==0?sk.len:0); respond(C_HTTPGETMEM,o,2);
}
static void h_copybuf(void){ u8*d=cmdbuf+3; int off=rd16(d), n=rd16(d+2); static u8 o[0x800]; if(n>0x800) n=0x800; if(off>=RBUF) n=0; else if(off+n>RBUF) n=RBUF-off; if(n>0) memcpy(o,membuf+off,n); respond(C_COPYBUF,o,n); }
static void h_httpget(void){
  u8*d=cmdbuf+3; char spec[400]; int i; for(i=0;i<cmdlen-3&&i<399&&d[i];i++) spec[i]=d[i]; spec[i]=0;
  char *s=spec; int silent=0; if(*s=='@'){ silent=1; s++; }
  char fname[260]; fname[0]=0; int gt=-1; for(i=0;s[i];i++) if(s[i]=='>') gt=i;
  if(gt>=0){ int k=0; for(i=gt+1;s[i]&&k<259;i++) fname[k++]=s[i]; fname[k]=0; s[gt]=0; }
  else { int last=-1; for(i=0;s[i];i++) if(s[i]=='/') last=i; int k=0; for(i=last+1;s[i]&&s[i]!=','&&k<259;i++) fname[k++]=s[i]; fname[k]=0; if(!fname[0]){ fname[0]='i'; fname[1]='n'; fname[2]='d'; fname[3]='e'; fname[4]='x'; fname[5]=0; } }
  char p[256]; (void)silent; char msg[300]; int m=0;
  if(!mkpath(fname,p)){ resps(C_HTTPGET,"Invalid filename"); return; }
  void*fh=P_open(p,FA_WRITE|FA_CREATE_ALWAYS); if(!fh){ resps(C_HTTPGET,"Cannot create file"); return; }
  Sink sk; sk.fh=fh; sk.total=0; int st=0;
  UNLOCK(); int r=http_get(s,0,sink_file,&sk,&st); LOCK();
  P_close(fh);
  if(r!=0||(st!=200&&st!=206)){ P_delete(p); const char*e=(r==-1)?"Host not found":(r!=0)?"Connection failed":"HTTP error"; resps(C_HTTPGET,e); return; }
  const char*pre="Downloaded "; while(*pre) msg[m++]=*pre++; char t[12]; int tl=0; u32 v=sk.total; if(!v) t[tl++]='0'; while(v){t[tl++]='0'+v%10;v/=10;} while(tl) msg[m++]=t[--tl]; const char*po=" bytes\r\n"; while(*po) msg[m++]=*po++; msg[m]=0;
  resps(C_HTTPGET,msg);
}

/* ---------- Verschiedenes ---------- */
static void h_time(void){ P_tm t; P_time(&t); char b[32]; int n=0;
  #define D2(v) do{ b[n++]='0'+((v)/10)%10; b[n++]='0'+(v)%10; }while(0)
  D2(t.hour); b[n++]=':'; D2(t.min); b[n++]=':'; D2(t.sec); b[n++]=' '; D2(t.year/100); D2(t.year%100); b[n++]='-'; D2(t.mon); b[n++]='-'; D2(t.day); b[n]=0; resps(C_TIME,b); }
static void h_netstat(void){ static const char s[]="WinAPE host network (M4 emulation)\0"; u8 o[64]; int n=sizeof(s); memcpy(o,s,n); o[n++]=5; respond(C_NETSTAT,o,n); }
static void h_getnetwork(void){ u8 o[196]; memset(o,0,sizeof o); const char*nm="WINAPE"; for(int i=0;nm[i];i++) o[i]=nm[i]; const char*ss="HOST"; for(int i=0;ss[i];i++) o[16+i]=ss[i]; wr32(o+132,1); o[190]=0x02; o[191]=0x4D; o[192]=0x34; o[193]=0x00; o[194]=0x00; o[195]=0x01; respond(C_GETNETWORK,o,196); }
static void logcfg(const u8*c,int off,int n){ char b[200]; int k=0; const char*h="0123456789ABCDEF"; const char*t="CONFIG ab "; while(*t) b[k++]=*t++; b[k++]=h[(off>>4)&15]; b[k++]=h[off&15]; b[k++]=':'; for(int i=0;i<n&&i<40&&k<190;i++){ b[k++]=' '; b[k++]=h[c[off+i]>>4]; b[k++]=h[c[off+i]&15]; } b[k++]='\r'; b[k++]='\n'; b[k]=0; P_log(b); }
static void h_config(void){ u8*d=cmdbuf+3; int dl=cmdlen-3; if(dl<2) { resp1(C_CONFIG,0); return; } u8*c=cfg_buf(); int off=d[0]; int n=dl-1; if(off+n>0x400) n=0x400-off; if(n>0) memcpy(c+off,d+1,n); logcfg(c,off,n); { u8 s[3]={c[0x10],c[0x11],c[0x12]}; logx("AMSDOS-Version F410",s[0]); logx("AMSDOS-ROM    F411",s[1]); logx("BASIC-Version  F412",s[2]); } }
static void h_romwrite(void){ u8*d=cmdbuf+3; int dl=cmdlen-3; if(dl<5) return; int off=rd16(d), size=rd16(d+2), rom=d[4]; if(rom!=0) return; int avail=dl-5; if(size>avail) size=avail; if(off+size>0x4000) size=0x4000-off; if(size>0) memcpy(g_rom+off,d+5,size); }
static void h_romcp(void){ u8*d=cmdbuf+3; int dl=cmdlen-3; if(dl<8) return; int dst=rd16(d), src=rd16(d+3), n=rd16(d+6); if(dst+n>0x4000||src+n>0x4000) return; memcpy(g_rom+dst,g_rom+src,n); /* ueberlappungssicher genuegt hier memmove-Verhalten nicht noetig */ }

static void dispatch(void){
  u16 cmd=cmdbuf[1]|(cmdbuf[2]<<8);
  switch(cmd){
    case C_OPEN: h_open(); break;
    case C_READ: case C_READ2: h_read(cmd); break;
    case C_WRITE: h_write(); break;
    case C_CLOSE: h_close(); break;
    case C_SEEK: h_seek(); break;
    case C_READDIR: h_readdir(); break;
    case C_EOF: h_eof(); break;
    case C_CD: h_cd(); break;
    case C_FREE: h_free(); break;
    case C_FTELL: case C_FSIZE: h_ftell(cmd); break;
    case C_ERASEFILE: h_erase(); break;
    case C_RENAME: h_rename(); break;
    case C_MAKEDIR: h_mkdir(); break;
    case C_GETPATH: h_getpath(); break;
    case C_SDREAD: case C_SDWRITE: resp1(cmd,3); break;
    case C_FSTAT: h_fstat(); break;
    case C_HTTPGET: h_httpget(); break;
    case C_SETNETWORK: resp1(cmd,0); break;
    case C_M4OFF: case C_NMI: case C_ROMLOW: case C_ROMSUPDATE: case C_WIFIPOW: resp1(cmd,0); break;
    case C_NETSTAT: h_netstat(); break;
    case C_TIME: h_time(); break;
    case C_DIRSETARGS: h_dirsetargs(); break;
    case C_VERSION: { static const char v[]="M4 emulation for WinApe v1.0\0ESP emulated"; respond(C_VERSION,(const u8*)v,sizeof(v)); } break;
    case C_UPGRADE: resps(cmd,"No upgrade available (emulated)"); break;
    case C_HTTPGETMEM: h_httpgetmem(); break;
    case C_COPYBUF: h_copybuf(); break;
    case C_COPYFILE: h_copyfile(); break;
    case C_NETSOCKET: h_netsocket(); break;
    case C_NETCONNECT: h_netconnect(); break;
    case C_NETCLOSE: h_netclose(); break;
    case C_NETSEND: h_netsend(); break;
    case C_NETRECV: h_netrecv(); break;
    case C_NETHOSTIP: h_nethostip(); break;
    case C_NETRSSI: resp1(cmd,20); break;
    case C_NETBIND: h_netbind(); break;
    case C_NETLISTEN: h_netlisten(); break;
    case C_NETACCEPT: h_netaccept(); break;
    case C_GETNETWORK: h_getnetwork(); break;
    case C_ROMCP: h_romcp(); break;
    case C_ROMWRITE: h_romwrite(); break;
    case C_CONFIG: h_config(); break;
    default: logx("UNBEKANNT",cmd); { u8 z[1]={0}; respond(cmd,z,1); } break;
  }
}

void m4_port_write(u32 hi,u32 data){
  if(hi==0xFE){ if(cmdlen<CMDMAX) cmdbuf[cmdlen++]=(u8)data; return; }
  if(hi!=0xFC) return;
  P_init();
  if(!m4_enabled){ cmdlen=0; return; } /* M4 per Kontrollkaestchen abgeschaltet: Karte "nicht gesteckt" */
  u8*rom=P_rom_base();               /* ACK: gesammelten Befehl verarbeiten */
  if(!rom||cmdlen<3){ cmdlen=0; return; }
  start_once();
  LOCK(); g_rom=rom;
  logx("CMD",(cmdbuf[2]<<8)|cmdbuf[1]);
  dispatch();
  UNLOCK();
  cmdlen=0;
}
