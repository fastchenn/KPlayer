#include "Geometry.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    for (int w=320; w<=1366; w++) {
        for (int l=0; l<2; l++) for (int f=0; f<2; f++) {
            KPGeometry g=playerGeometry(w,l,f);
            double inner=w-2*g.padding;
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
    puts("PASS: 4188 player layouts from 320 to 1366 pt");
}
