/* Desktop-only snapshots of the exact LCD drawing code. */
#include <assert.h>
#include "panel_draw.h"
static uint16_t fb[320*320];
int main(void)
{
    for(int m=0;m<UI_COUNT;m++){
        PanelView v={m,m<=UI_JOIN?0:2,42,0,25,645,950,0,NULL};
        if(m==UI_SPEAK)v.caption="你好，我是小智。今天想聊些什么？";
        const char *p=panel_titles[m];
        while(*p)assert(symbol(next_rune(&p),28));
        draw_panel(fb,&v);
        char file[32];
        snprintf(file,sizeof file,"screen-%02d.rgb565",m);
        FILE *f=fopen(file,"wb");
        assert(f && fwrite(fb,2,320*320,f)==320*320);fclose(f);
    }
    char fragment[]={0xe6,0};
    const char *p=fragment;
    assert(next_rune(&p)=='?' && !*p);
    printf("PASS %d display states\n",UI_COUNT);
}
