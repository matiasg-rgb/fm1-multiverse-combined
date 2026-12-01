/* SPDX-License-Identifier: GPL-3.0-only
 * Subtle scene accent. The four DMA strips share one sampled audio level.
 */
static unsigned detail_frame_signal;

static void detail_dots(uint16_t *buf,int y0,int height,int scene)
{
    if(y0==0) detail_frame_signal=detail_signal;
    const unsigned level=detail_frame_signal;
    static const uint16_t ink[2][4]={
        {RGB565(81,174,198),RGB565(151,119,178),RGB565(190,139,85),RGB565(100,162,136)},
        {RGB565(52,113,126),RGB565(114,84,129),RGB565(145,85,41),RGB565(53,109,94)}
    };
    for(int i=0;i<7;i++){
        const int x=DETAIL_X+i*7;
        const int offset=DETAIL_VOICE==TX_INK ? (i==3?2:0) :
            DETAIL_VOICE==TX_SERVO ? (i&1)*3 : (i*(6-i))/3;
        const int y=DETAIL_Y+offset+(scene%3);
        if(y<y0 || y>=y0+height) continue;
        uint16_t *pixel=buf+(y-y0)*240+x;
        const unsigned light=((*pixel>>5)&63u)>30u;
        const unsigned accent=((unsigned)scene+(unsigned)i/2u)&3u;
        const unsigned strength=(i==3?105u:58u)+level;
        pixel[0]=mix565(pixel[0],ink[light][accent],strength);
        if(level>23u && ((unsigned)i+accent)%3u==0){
            pixel[1]=mix565(pixel[1],ink[light][accent],75u+level);
        }
    }
}
