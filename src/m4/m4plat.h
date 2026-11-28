/* M4 auf WinApe - Plattformschnittstelle (Datei, Netz, ROM-Zugriff) */
#ifndef M4PLAT_H
#define M4PLAT_H
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32;
#define FA_READ 0x01
#define FA_WRITE 0x02
#define FA_CREATE_NEW 0x04
#define FA_CREATE_ALWAYS 0x08
#define FA_OPEN_ALWAYS 0x10
typedef struct { char name[260]; u32 size; u16 date, time; u8 attr; } P_ent; /* attr 0x10 = Verzeichnis */
typedef struct { u16 year; u8 mon, day, hour, min, sec; } P_tm;
/* Dateien: Pfade sind relativ zum SD-Wurzelordner, getrennt durch '/' */
void *P_open(const char *path, int fa);
int  P_read(void *h, u8 *buf, int n);
int  P_write(void *h, const u8 *buf, int n);
int  P_seek(void *h, u32 off);
u32  P_tell(void *h);
u32  P_size(void *h);
void P_close(void *h);
int  P_delete(const char *path);
int  P_rename(const char *to, const char *from);
int  P_mkdir(const char *path);
int  P_rmdir(const char *path);
int  P_copy(const char *src, const char *dst);
void *P_findfirst(const char *dir, P_ent *e);  /* NULL = leer/Fehler */
int  P_findnext(void *h, P_ent *e);            /* 1 = Eintrag */
void P_findclose(void *h);
int  P_stat(const char *path, P_ent *e);       /* 0 = ok */
u32  P_freekb(void);
void P_time(P_tm *t);
/* Netzwerk (nicht blockierend) */
int  P_sock_new(void);
int  P_sock_connect(int s, const u8 ip[4], u16 port);
int  P_sock_cstate(int s);                     /* 1 verbunden, 0 offen, -1 Fehler */
int  P_sock_send(int s, const u8 *b, int n);   /* >=0 gesendet, -1 Fehler */
int  P_sock_recv(int s, u8 *b, int n);         /* >0 Daten, 0 nichts, -1 geschlossen/Fehler */
void P_sock_close(int s);
int  P_sock_listen(int s, const u8 ip[4], u16 port);
int  P_sock_accept(int s, u8 ip[4], u16 *port);/* neuer Socket oder -1 */
int  P_resolve(const char *host, u8 ip[4]);    /* blockierend, 0 = ok */
/* Sonstiges */
u8  *P_rom_base(void);                         /* Zeiger auf 16KB M4-ROM-Abbild oder NULL */
void P_start_worker(void (*fn)(void));
void P_sleep(int ms);
void P_log(const char *s);
void P_init(void);                             /* Einstellungen (M4.INI) laden */
extern int m4_enabled;                         /* 1 = M4 aktiv (Kontrollkaestchen in den WinAPE-Einstellungen) */
/* Kern */
void m4_port_write(u32 porthi, u32 data);
#endif
