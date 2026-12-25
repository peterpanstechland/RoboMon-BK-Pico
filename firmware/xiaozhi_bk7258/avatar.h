/* RoboMon's terminal helmet. Geometry is drawn in two-pixel cells.
 * Only the eyes, jaw and signal meters move during normal playback. */
#pragma once
enum { SHELL=RGB16(237,243,255), SHEEN=RGB16(255,255,255),
       SHADOW=RGB16(139,155,194), LIP=RGB16(181,201,228),
       IRON=RGB16(55,66,101), NIGHT=RGB16(7,9,19), GLASS=RGB16(14,19,40),
       PINK=RGB16(255,105,162), GOLD=RGB16(255,208,87),
       LILAC=RGB16(183,147,255), ICE=RGB16(80,221,255) };

static uint16_t shade(uint16_t c,unsigned q)
{
    return ((((c>>11)*q)>>5)<<11)|(((((c>>5)&63)*q)>>5)<<5)|(((c&31)*q)>>5);
}

static unsigned face_color(unsigned face,int m)
{
    switch (face) {
    case FACE_ANGRY: case FACE_SHOCKED: return CORAL;
    case FACE_LOVING: case FACE_KISSY: case FACE_EMBARRASSED: return PINK;
    case FACE_HAPPY: case FACE_LAUGHING: case FACE_DELICIOUS:
    case FACE_WINKING: case FACE_SURPRISED: return GOLD;
    case FACE_CRYING: case FACE_SAD: case FACE_COOL: return ICE;
    case FACE_CONFUSED: case FACE_THINKING: case FACE_SLEEPY: case FACE_SILLY: return LILAC;
    case FACE_CONFIDENT: case FACE_FUNNY: return LIME;
    case FACE_RELAXED: return MINT;
    default: break;
    }
    if (m==UI_ERROR) return CORAL;
    if (m==UI_LISTEN || m==UI_REC) return MINT;
    if (m==UI_WAIT || m==UI_JOIN || m==UI_WS || m==UI_WIFI) return LILAC;
    if (m==UI_SPEAK || m==UI_PLAY || m==UI_TONE) return ICE;
    return m==UI_OFF?LIP:LIME;
}

static void cell(int x,int y,int w,int h,unsigned c)
{
    box(160+2*x,39+2*y,2*w,2*h,c);
}
static void twin(int l,int y,int r,int h,unsigned c)
{
    cell(l,y,r-l,h,c);
    cell(-r,y,r-l,h,c);
}
static void slope(int y,int h,int l,int r,int dl,int dr,unsigned c)
{
    for (int i=0;i<h;i++)
        twin(l+i*dl,y+i,r+i*dr,1,c);
}

static void star(int x,int y,int radius,unsigned ink)
{
    for(int i=-radius;i<=radius;i++) {
        int a=i<0?-i:i;
        int w=!a?radius:a==1 && radius>=3?1:0;
        cell(x-w,y+i,w*2+1,1,ink);
    }
}

static void atmosphere(unsigned accent,unsigned face)
{
    /* Thin, broken horizontal bands behind the armor. */
    for (int y=-34;y<=34;y++) {
        int r=40;
        while (r*r+y*y>40*40) --r;
        unsigned q=(unsigned)(y+34);
        uint16_t tint=shade(accent,3+q/14);
        if (y>7 && y%3==0) continue;
        cell(-r,y+36,2*r,1,tint);
    }
    int magic=face==FACE_HAPPY || face==FACE_LAUGHING || face==FACE_WINKING ||
              face==FACE_LOVING || face==FACE_KISSY || face==FACE_CONFIDENT;
    star(-53,16,magic?3:2,accent);
    star(51,55,2,magic?accent:STEEL);
    star(60,20,1,STEEL);
    star(-46,58,1,IRON);
    cell(-63,24,1,1,STEEL);
    cell(-59,50,1,1,accent);
    cell(45,10,1,1,LIP);
    cell(66,45,1,1,STEEL);
    cell(42,60,1,1,accent);
    if (magic) {
        star(-62,11,1,SHELL);
        if (face!=FACE_KISSY) star(49,18,3,SHELL);
        star(-54,53,2,SHELL);
    }
}

static void signal_bars(const PanelView *v,unsigned color)
{
    int m=v->mode;
    int sound=m==UI_SPEAK || m==UI_PLAY || m==UI_TONE;
    int mic=m==UI_LISTEN || m==UI_REC || m==UI_MIC;
    unsigned tm=v->elapsed/110;
    for (int side=0;side<2;side++) {
        unsigned level=mic?(side?panel_r:panel_l):(unsigned)v->level;
        unsigned amp=level/(mic?76u:1550u);
        if (amp>10) amp=10;
        for (int i=0;i<7;i++) {
            unsigned k=(i*3+tm)%10;
            int h=(k<5?k:10-k);
            int x=side?47+i*4:-49-i*4;
            if (mic || sound) h=1+(h+1)*(int)(amp+1)/6;
            else if (m==UI_WAIT || m==UI_WS || m==UI_JOIN) h=h/2+1;
            else h=(i==2 || i==3)?2:1;
            cell(x,36-h,2,2*h-1,i>=5?shade(color,12):i>=3?shade(color,20):color);
        }
    }
}

static void helmet(unsigned accent,int jaw)
{
    unsigned rim=shade(accent,14);
    /* Antenna blades and isolated metal ferrules. */
    slope(1,14,39,40,-1,0,NIGHT);
    slope(15,15,25,40,-1,-1,NIGHT);
    slope(2,12,38,39,-1,0,SHELL);
    slope(14,11,27,39,-1,-1,SHELL);
    slope(9,10,38,39,-1,0,LIP);
    slope(14,11,33,39,-1,-1,SHADOW);
    slope(18,7,24,35,-1,-1,IRON);
    slope(19,2,29,35,-1,-1,accent);

    /* Hinge, ear cups, swept cheek fins. */
    twin(27,25,38,25,NIGHT);
    twin(35,28,39,19,IRON);
    twin(36,30,39,14,SHADOW);
    twin(37,31,39,9,accent);
    twin(35,39,36,6,rim);
    slope(46,15,39,40,-1,0,NIGHT);
    slope(54,14,31,40,-1,-1,NIGHT);
    slope(47,8,38,39,-1,0,SHELL);
    slope(55,11,30,38,-1,-1,LIP);
    slope(56,10,35,37,-1,-1,SHADOW);
    slope(63,4,22,25,-1,-1,accent);

    /* Bevelled face plate with a raised center crest. */
    slope(3,17,0,18,0,1,NIGHT);
    twin(0,20,35,27,NIGHT);
    slope(47,17,0,35,0,-1,NIGHT);
    slope(63,10,0,19,0,-1,NIGHT);
    slope(5,16,0,17,0,1,SHELL);
    twin(0,21,33,26,LIP);
    slope(47,14,0,33,0,-1,LIP);
    slope(60,11,0,20,0,-1,SHADOW);
    slope(6,14,16,18,1,1,SHEEN);
    slope(10,11,16,22,1,1,LIP);
    slope(11,10,21,23,1,1,SHADOW);
    twin(0,5,16,2,SHEEN);
    twin(0,18,26,4,SHELL);
    slope(20,7,24,32,1,0,SHELL);
    slope(19,6,24,26,1,1,SHADOW);
    slope(13,6,20,22,1,1,IRON);
    slope(13,4,21,22,1,1,accent);
    /* Terminal emblem and status LEDs. */
    for (int i=0;i<9;i++) cell(-8+(i<5?i:8-i),9+i,4,1,NIGHT);
    cell(1,15,8,3,NIGHT);
    twin(12,14,14,2,SHADOW);

    /* Tinted visor with a bright two-pixel top edge. */
    slope(20,10,0,23,0,1,NIGHT);
    twin(0,30,33,13,NIGHT);
    slope(43,11,0,33,0,-1,NIGHT);
    slope(22,8,0,23,0,1,GLASS);
    twin(0,30,31,11,GLASS);
    slope(41,8,0,31,0,-1,GLASS);
    twin(0,22,22,1,IRON);
    slope(23,6,22,24,1,1,IRON);
    twin(27,30,30,1,rim);
    twin(0,49,22,1,rim);
    slope(43,6,29,30,-1,-1,rim);

    /* Slotted respirator, reflecting the actual speech envelope. */
    slope(47,6,0,4,0,1,LIP);
    twin(0,53,20,6,SHELL);
    slope(53,7,20,25,-1,-1,SHELL);
    slope(55,6,23,26,-1,-1,SHADOW);
    slope(59,10,0,18,0,-1,LIP);
    slope(50,5,0,1,0,1,NIGHT);
    twin(1,55,5,1,NIGHT);
    twin(0,58,14,8,NIGHT);
    slope(66,5,0,14,0,-1,NIGHT);
    for(int i=0;i<3;i++) {
        int h=9-2*i;
        int pulse=jaw-i;
        twin(1+5*i,59,4+5*i,h,LIP);
        if (pulse>0) twin(1+5*i,59,4+5*i,pulse,accent);
    }
    slope(53,4,25,28,-1,-1,accent);
}
static void eye_stamp(int x,int y,const uint16_t *rows,int count,unsigned c)
{
    for (int j=0;j<count;j++) {
        for (int k=0;k<16;k++)
            if (rows[j] & (0x8000u>>k)) cell(x+k-8,y+j,1,1,c);
    }
}

static void face_eyes(unsigned mood, unsigned ink, unsigned tick, int mode)
{
    static const uint16_t happy[]={0x07e0,0x0ff0,0x1ff8,0x3ffc,0x7e7e,0x7c3e,0xf81f,0xf00f,0x6006};
    static const uint16_t heart[]={0x3c3c,0x7e7e,0xffff,0xffff,0xffff,0xffff,0x7ffe,0x7ffe,
                                   0x3ffc,0x1ff8,0x0ff0,0x07e0,0x03c0,0x0180};
    static const uint16_t closed[]={0x6006,0xf00f,0xf81f,0x7e7e,0x3ffc,0x1ff8,0x0ff0,0x07e0};
    static const uint16_t round[]={0x07e0,0x1ff8,0x3ffc,0x7ffe,0x781e,0xf00f,0xf00f,0xf00f,
                                   0xf00f,0x781e,0x7ffe,0x3ffc,0x1ff8,0x07e0};
    static const uint16_t cross[]={0x700e,0xf81f,0x7c3e,0x3e7c,0x1ff8,0x0ff0,0x07e0,
                                   0x0ff0,0x1ff8,0x3e7c,0x7c3e,0xf81f,0x700e};
    int blink=tick%4200>=4060;
    for (int i=0;i<2;i++) {
        int x=i?15:-15;
        if (blink && mood!=FACE_COOL && mood!=FACE_LOVING && mood!=FACE_SHOCKED) {
            cell(x-7,35,14,2,ink);
            continue;
        }
        switch(mood) {
        case FACE_HAPPY: case FACE_LAUGHING: case FACE_DELICIOUS: case FACE_KISSY:
            eye_stamp(x,mood==FACE_LAUGHING?28:31,happy,9,ink);
            break;
        case FACE_CRYING: case FACE_SLEEPY: case FACE_RELAXED:
            eye_stamp(x,mood==FACE_SLEEPY?35:32,closed,8,ink);
            break;
        case FACE_LOVING:
            eye_stamp(x,29,heart,14,ink);
            cell(x-5,31,3,2,SHEEN);
            break;
        case FACE_SURPRISED:
            eye_stamp(x,28,round,14,ink);
            break;
        case FACE_SHOCKED:
            eye_stamp(x,29,cross,13,ink);
            break;
        case FACE_COOL:
            cell(x-10,29,20,2,ink);
            for (int j=0;j<10;j++) cell(x-9+j/3,31+j,18-2*(j/3),1,ink);
            for (int j=0;j<7;j++) {
                cell(x+1-j,31+j,2,1,SHEEN);
                cell(x+5-j,31+j,1,1,SHEEN);
            }
            cell(-5,30,10,2,ink);
            break;
        case FACE_ANGRY:
            /* Mirror the low, inward corners of the visor about its center. */
            for(int j=0;j<11;j++) {
                int inset=j>6?j-6:0;
                int w=j<7?4+j*2:16-inset;
                cell(i?x+8-inset-w:x-8+inset,29+j,w,1,ink);
            }
            break;
        case FACE_CONFIDENT:
            for(int j=0;j<4;j++) {
                cell(x-8+4*j,i?28-j:27+j,4,2,ink);
            }
            cell(x-7,i?34:35,14,i?3:5,ink);
            cell(x-5,i?37:40,10,1,ink);
            break;
        case FACE_SAD:
            for (int j=0;j<8;j++) cell(x+(i?-8+2*j:6-2*j),30+j,4,5,ink);
            break;
        case FACE_SILLY: case FACE_FUNNY:
            if (i) eye_stamp(x,29,mood==FACE_SILLY?cross:happy,
                               mood==FACE_SILLY?13:9,ink);
            else eye_stamp(x,28,round,14,ink);
            break;
        case FACE_WINKING:
            if (i) {
                for (int j=0;j<9;j++) cell(x-6+2*(j<5?4-j:j-4),31+j,6,1,ink);
                break;
            }
            /* fall through */
        default: {
            int height=mode==UI_LISTEN?17:14;
            int offset=0;
            if(mood==FACE_EMBARRASSED) { height=9; offset=3; }
            if(mood==FACE_CONFUSED && i) height=7;
            if(mood==FACE_THINKING) offset=-3;
            if(mode==UI_OFF) height=5;
            x+=offset;
            int y=36-height/2+(mood==FACE_THINKING?-2:0);
            cell(x-6,y+2,12,height-4,shade(ink,14));
            cell(x-4,y,8,height,ink);
            cell(x-5,y+1,10,height-2,ink);
            if(height>7) cell(x-3,y+2,3,3,SHEEN);
            break;
        }
        }
    }
    if(mood==FACE_LOVING || mood==FACE_EMBARRASSED || mood==FACE_KISSY ||
       mood==FACE_HAPPY || mood==FACE_LAUGHING || mood==FACE_DELICIOUS)
        for(int i=0;i<3;i++) slope(42,3,16+4*i,18+4*i,-1,-1,PINK);
    if(mood==FACE_CRYING || mood==FACE_LAUGHING) {
        int h=mood==FACE_CRYING?14:4;
        twin(20,37,24,h,ICE);
        twin(21,38,22,h,SHEEN);
        twin(21,37+h,23,1,ICE);
    }
    if(mood==FACE_EMBARRASSED || mood==FACE_SAD) {
        cell(25,26,2,3,ICE); cell(24,29,4,3,ICE); cell(25,32,2,1,ICE);
    }
    if(mood==FACE_ANGRY) {
        static const uint16_t vein[]={0x0c30,0x0c30,0x0c30,0x1c38,0x781e,0x781e,
                                      0,0x781e,0x781e,0x1c38,0x0c30,0x0c30,0x0c30};
        eye_stamp(48,10,vein,13,ink);
    }
    if (mood==FACE_CONFUSED || mood==FACE_THINKING || mood==FACE_SURPRISED)
        pixel_text(248,59,mood==FACE_SURPRISED?"!":"?",3,ink);
    if (mood==FACE_SLEEPY) {
        pixel_text(247,71,"Z",2,ink);
        pixel_text(265,50,"Z",3,LIP);
    }
    if(mood==FACE_KISSY) eye_stamp(48,11,heart,14,ink);
    if(mood==FACE_SILLY || mood==FACE_DELICIOUS) {
        int dx=mood==FACE_SILLY?0:9;
        cell(dx-4,59,8,7,PINK);cell(dx-3,66,6,2,PINK);
        cell(dx,59,1,4,shade(PINK,15));
    }
}

static void avatar(const PanelView *v,unsigned mood,unsigned color)
{
    atmosphere(color,mood);
    signal_bars(v,color);
    unsigned level=v->level>0?(unsigned)v->level:0;
    int speaking=v->mode==UI_SPEAK || v->mode==UI_PLAY;
    int jaw=speaking?(int)(level/3800):0;
    helmet(color,jaw>7?7:jaw);
    face_eyes(mood,color,v->elapsed,v->mode);
    if (mood==FACE_THINKING) {
        for(int i=0;i<3;i++)
            cell(-5+4*i,42,2,2,(v->elapsed/240)%3==(unsigned)i?SHELL:shade(color,14));
    }
}
