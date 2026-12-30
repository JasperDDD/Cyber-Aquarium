#include "reef.h"
#include <string.h>

enum { WIDTH = 300, HEIGHT = 308, STRIDE = 480, PIXELS = WIDTH*HEIGHT,
       CLIPS = 18, DIRECTORY = 44, OFFSETS = DIRECTORY + CLIPS*4 };

static unsigned u16(const uint8_t *p) { return p[0] | ((unsigned)p[1]<<8); }
static uint32_t u32(const uint8_t *p) { return u16(p) | ((uint32_t)u16(p+2)<<16); }

bool reef_init(ReefPlayer *p, const uint8_t *data, size_t size) {
    if (!p || !data || size < OFFSETS || memcmp(data,"AQR1",4) ||
        u16(data+4)!=WIDTH || u16(data+6)!=HEIGHT || u16(data+8)!=CLIPS) return false;
    const unsigned frames=u16(data+10);
    if (size < OFFSETS+4*(frames+1)) return false;
    unsigned expected=1;
    for (unsigned i=0; i<CLIPS; ++i) {
        const uint8_t *entry=data+DIRECTORY+4*i;
        unsigned count=u16(entry+2);
        if (u16(entry)!=expected || !count || count>160) return false;
        expected+=count;
    }
    if (frames!=expected) return false;
    size_t offset=OFFSETS+4*(frames+1);
    if (u32(data+OFFSETS)!=offset) return false;
    for (unsigned i=1; i<=frames; ++i) {
        size_t next=u32(data+OFFSETS+4*i);
        if (next<=offset || next>size) return false;
        offset=next;
    }
    if (offset!=size) return false;
    *p=(ReefPlayer){.data=data,.size=size,.frames=frames,.action=12,.delay=48};
    for (unsigned i=0;i<16;i++) p->color[i]=u16(data+12+2*i);
    return true;
}

void reef_choose(ReefPlayer *p, uint32_t random) {
    // One focus per 16-second animation window. Keep the previous draw
    // from repeating, and give a two-character scene a 60% starting weight.
    unsigned next=(random%10 < 6) ? 12+(random>>8)%6 : 1+(random>>8)%11;
    if (next==p->action) next=next==17 ? 1 : next+1;
    p->action=next;
    p->delay=40+((random>>16)%41);
    p->mirror=(random>>31)!=0;
}

// Source runs span the whole picture including row ends. A short skip
// costs one byte, long skips three. Draw only lit runs from mapped Flash.
static bool layer(const ReefPlayer *p,uint16_t *dst,unsigned frame,int shift,bool mirror) {
    if (frame>=p->frames) return false;
    const uint8_t *table=p->data+OFFSETS+4*frame;
    size_t start=u32(table),end=u32(table+4);
    if (start>=end || end>p->size) return false;
    const uint8_t *src=p->data+start,*stop=p->data+end;
    unsigned pos=0;
    while (src<stop) {
        unsigned cmd=*src++;
        if (cmd<128) {
            if (!cmd) {
                if (stop-src<2) return false;
                cmd=u16(src);
                src+=2;
            }
            if (!cmd || cmd>PIXELS-pos) return false;
            pos+=cmd;
            continue;
        }
        unsigned n=1+(cmd&7);
        if (n>PIXELS-pos) return false;
        uint16_t color=p->color[(cmd>>3)&15];
        while (n) {
            unsigned y=pos/WIDTH, x=pos-y*WIDTH;
            unsigned count=n < WIDTH-x ? n : WIDTH-x;
            int first=(int)x+shift, last=first+(int)count;
            if (first<0) first=0;
            if (last>WIDTH) last=WIDTH;
            if (first<last) {
                unsigned x0=mirror ? p->width-p->x[last] : p->x[first];
                unsigned x1=mirror ? p->width-p->x[first] : p->x[last];
                for (unsigned j=p->y[y]; j<p->y[y+1]; ++j) {
                    uint16_t *row=dst+STRIDE*j;
                    for (unsigned i=x0;i<x1;i++) row[i]=color;
                }
            }
            n-=count;
            pos+=count;
        }
    }
    return pos==PIXELS;
}

// 3 x 5 glyphs for a LAN or AP address. No network names or credentials.
static void caption(uint16_t *dst,unsigned width,const char *s) {
    static const char glyphs[]="0123456789.:LANP ";
    static const uint16_t bits[]={
        075557,026227,071747,071717,055711,074717,074757,071111,075757,075717,
        000002,002020,044447,025755,057775,075744,0};
    size_t count=strlen(s);
    if (!count || count>25) return;
    unsigned k=width==WIDTH ? 2 : 3, left=(width-(4*count-1)*k)/2;
    for (unsigned n=0;n<count;n++) {
        const char *glyph=strchr(glyphs,s[n]);
        if (!glyph) continue;
        uint16_t mask=bits[glyph-glyphs];
        for (unsigned y=0;y<5*k;y++) {
            for (unsigned x=0;x<3*k;x++) {
                if ((mask>>(14-3*(y/k)-x/k))&1)
                    dst[(34+y)*STRIDE+left+4*k*n+x]=0xbfff;
            }
        }
    }
}

static void school(uint16_t *dst,unsigned width,unsigned tick) {
    for (unsigned i=0;i<5;i++) {
        int x=(int)((tick+32*i)%(width+28))-14;
        int y=41+12*(i%3)+(int)((tick/5+i)%5);
        uint16_t color=i%2 ? 0xdca9 : 0x4558;
        for (int a=-7;a<=6;++a) {
            if ((unsigned)(x+a)>=width) continue;
            int dy=a<-4 ? -a-4 : (a<1 ? (a+5)/2 : (6-a)/2);
            dst[(y-dy)*STRIDE+x+a]=dst[(y+dy)*STRIDE+x+a]=color;
        }
    }
}

bool reef_draw(ReefPlayer *p,uint16_t *frame,unsigned lens,uint32_t elapsed,
               const char *address) {
    if (!p || !p->data || !frame || (lens!=50 && lens!=60) || p->action>=CLIPS) return false;
    if (lens!=p->lens) {
        p->lens=lens;
        p->width=lens==50 ? 300 : 366;
        p->height=lens==50 ? 308 : 376;
        for (unsigned j=0;j<=WIDTH;j++) p->x[j]=(j*p->width+WIDTH/2)/WIDTH;
        for (unsigned j=0;j<=HEIGHT;j++) p->y[j]=(j*p->height+HEIGHT/2)/HEIGHT;
    }
    uint16_t *dst=frame+(STRIDE-p->height)/2*STRIDE+(STRIDE-p->width)/2;
    for (unsigned y=0;y<p->height;y++) memset(dst+y*STRIDE,0,p->width*2);
    if (!layer(p,dst,0,0,false)) return false;
    unsigned tick=elapsed/50;
    if (address) caption(dst,p->width,address);
    else school(dst,p->width,tick);
    const uint8_t *base=p->data+DIRECTORY;
    const uint8_t *clip=base+4*p->action;
    unsigned total=u16(clip+2), idle=u16(base+2), first=u16(base);
    int shift=0;
    unsigned index=first+tick%idle;
    if (tick>=p->delay) {
        unsigned n=tick-p->delay;
        // The movement sheets already carry a centred displacement.
        static const int travel[]={0,0,46,31,31};
        if (p->action>=2 && p->action<=4) {
            int dx=travel[p->action];
            shift=n<total ? dx/2 : dx;
        }
        index=n<total ? u16(clip)+n : first+(n-total)%idle;
    }
    return layer(p,dst,index,shift,p->mirror);
}
