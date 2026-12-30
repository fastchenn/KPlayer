#pragma once
#include <math.h>
#include <stdbool.h>

// Distances in points, inside the horizontal safe area. Player controls are
// centered independently of the left/right option rows, like PlayerScreen.
typedef struct {
    double padding, panelHeight, progress, transportCenter, diameter;
    double jumpOffset, optionsTop, optionsWidth;
    bool wide;
} KPGeometry;
static KPGeometry playerGeometry(double width, bool landscape, bool full) {
    KPGeometry g={0};
    g.padding=full?20:(width<360?12:24);
    double usable=width-2*g.padding;
    g.wide=usable>=640;
    g.panelHeight=full?(g.wide?116:164):landscape?174:322;
    g.progress=full?8:landscape?3:86;
    g.transportCenter=full?g.panelHeight-32:landscape?94:207;
    g.diameter=(full||landscape)?44:58;
    g.jumpOffset=g.diameter/2+24+((full||landscape)?12:26);
    g.optionsTop=full?(g.wide?g.panelHeight-56:g.panelHeight-104):landscape?118:248;
    g.optionsWidth=full?fmin(usable-144,g.wide?fmin(228,usable/2-88):228):usable-96;
    return g;
}
