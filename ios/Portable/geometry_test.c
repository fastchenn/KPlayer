#include "Geometry.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    for (int w=320; w<=1366; w++) {
        for (int l=0; l<2; l++) for (int f=0; f<2; f++) {
            KPGeometry g=playerGeometry(w,l,f);
            double inner=w-2*g.padding;
            double top=kpSeekBarTop(g,f);
            assert(top>=0 && top+44<=g.transportCenter-24 && top+44<=g.optionsTop);
            assert(kpSeekTime(-5,inner,120)==0 && kpSeekTime(inner+6,inner,120)==120);
            for (int i=0;i<=10;i++) {
                double x=2+(inner-4)*i/10.0;
                assert(fabs(kpSeekTime(x,inner,7200)-720*i)<1e-7);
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
