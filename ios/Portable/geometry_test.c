#include "Geometry.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    int sides[][2]={{0,0},{44,44},{59,59},{62,62},{59,0},{0,59}};
    int tested=0;
    for (int w=320;w<=1366;w++) for (int i=0;i<6;i++) {
        int l=sides[i][0],r=sides[i][1];
        KPPanelEdges e=kpPanelEdges(w,l,r,true);
        assert(e.origin==0 && e.width==w && e.actionsLeft==w-e.actionsRight);
        assert(e.contentLeft==16 && e.contentRight==w-16);
        assert(e.trackLeft+2==e.actionsLeft+12);
        assert(e.trackLeft+e.trackWidth-2==e.actionsRight-12);
        for (int k=0;k<=1200;k+=60) {
            KPHeader h=kpHeader(e,k);
            assert(h.titleWidth>0 && h.statusWidth>0);
            assert(fabs(e.actionsLeft+48+h.titleWidth+12-h.statusLeft)<1e-7);
            assert(fabs(h.statusLeft+h.statusWidth-e.contentRight)<1e-7);
        }
        KPPanelEdges normal=kpPanelEdges(w,l,r,false);
        assert(normal.origin==l && normal.width==w-l-r);
        assert(normal.trackLeft==l+kpPanelPadding(normal.width,false));
        assert(normal.trackWidth==normal.width-2*kpPanelPadding(normal.width,false));
        tested++;
    }
    printf("PASS: %d edge alignments, with symmetric and asymmetric safe areas\n",tested);
    for (int w=320; w<=1366; w++) {
        for (int l=0; l<2; l++) for (int f=0; f<2; f++) {
            KPGeometry g=playerGeometry(w,l,f);
            double inner=w-2*g.padding;
            double track=kpPanelEdges(w,0,0,f).trackWidth;
            double top=kpSeekBarTop(g,f);
            assert(top>=0 && top+44<=g.transportCenter-24 && top+44<=g.optionsTop);
            assert(kpSeekTime(-5,track,120)==0 && kpSeekTime(track+6,track,120)==120);
            for (int i=0;i<=10;i++) {
                double x=2+(track-4)*i/10.0;
                assert(fabs(kpSeekTime(x,track,7200)-720*i)<1e-7);
            }
            double left=inner/2-g.jumpOffset-24;
            double right=inner-left;
            assert(g.optionsWidth>=3*40);
            assert(g.optionsWidth+(f?144:96)<=inner);
            assert(g.progress+(f?28:36)+16<=g.transportCenter-g.diameter/2);
            assert(g.transportCenter+g.diameter/2<=g.panelHeight);
            assert(g.optionsTop+48<=g.panelHeight);
            if (f && g.wide) {
                assert(left>=g.optionsWidth);
                assert(right<=inner-144);
            } else if (f) assert(g.optionsTop+48<=g.transportCenter-24);
            else assert(g.transportCenter+24<=g.optionsTop);
        }
    }
    assert(kpSeekTime(11,2,12)==0 && kpSeekTime(230,411,0)==0);
    puts("PASS: seek track endpoints, ten-percent intervals, out-of-bounds releases and control clearance");
    double aspects[]={16./9.,9./16.,2.39,4./3.,1.,.5};
    int dims[][2]={{390,320},{844,390},{390,844},{320,138},{1024,1366},{1366,1024}};
    for (int i=0;i<6;i++) for (int j=0;j<6;j++) {
        int w=dims[i][0],h=dims[i][1];
        KPFit fit=kpVideoFit(1920,1080,aspects[j],w,h);
        assert(fabs(fit.width/fit.height-aspects[j])<1e-8);
        assert(fit.width<=w+.001 && fit.height<=h+.001);
        assert(fabs(fit.width-w)<.001 || fabs(fit.height-h)<.001);
        assert(fit.scale>0 && fit.width<=1920*fit.scale+.001 && fit.height<=1080*fit.scale+.001);
    }
    puts("PASS: 36 video aspect-fit cases including rotation and portrait media");
    puts("PASS: 4188 player layouts from 320 to 1366 pt");
}
