#pragma once
#include <math.h>
#include <stdbool.h>

// Android PlayerScreen uses the full viewport in fullscreen. Keep the top and
// bottom insets for the camera and home indicator, without adding the phone's
// landscape side inset to every control. In normal mode use the safe rect.
typedef struct {
    double origin,width;
    double actionsLeft,actionsRight;
    double contentLeft,contentRight;
    double trackLeft,trackWidth;
} KPPanelEdges;
static inline double kpPanelPadding(double width,bool full) {
    return full?4:(width<360?12:24);
}
static inline KPPanelEdges kpPanelEdges(double screen,double safeLeft,double safeRight,bool full) {
    KPPanelEdges e={0};
    e.origin=full?0:safeLeft;
    e.width=full?screen:screen-safeLeft-safeRight;
    double pad=kpPanelPadding(e.width,full);
    e.actionsLeft=e.origin+pad;
    e.actionsRight=e.origin+e.width-pad;
    // A 24 pt icon sits in a 48 pt target. Align its visible edge with
    // the text and the painted progress track (2 pt inset on each side).
    e.contentLeft=e.actionsLeft+(full?12:0);
    e.contentRight=e.actionsRight-(full?12:0);
    e.trackLeft=e.contentLeft-(full?2:0);
    e.trackWidth=e.contentRight-e.contentLeft+(full?4:0);
    return e;
}
typedef struct { double titleWidth,statusLeft,statusWidth; } KPHeader;
static inline KPHeader kpHeader(KPPanelEdges e,double naturalStatusWidth) {
    double room=fmax(0,e.contentRight-e.actionsLeft-48-12);
    double status=fmin(ceil(naturalStatusWidth)+2,room*.48);
    return (KPHeader){room-status,e.contentRight-status,status};
}
// Transport controls are centered independently of the left/right buttons.
typedef struct {
    double padding, panelHeight, progress, transportCenter, diameter;
    double jumpOffset, optionsTop, optionsWidth;
    bool wide;
} KPGeometry;
static inline KPGeometry playerGeometry(double width, bool landscape, bool full) {
    KPGeometry g={0};
    g.padding=kpPanelPadding(width,full);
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

// The MoltenVK VO observes drawableSize at reconfig only. Keep a single
// render target, scaling its centered, letterboxed content in Core Animation.
typedef struct { double width,height,scale; } KPFit;
static inline KPFit kpVideoFit(double cw,double ch,double aspect,double w,double h) {
    if (!isfinite(aspect) || aspect<=0) aspect=cw/ch;
    double fw=fmin(cw,ch*aspect),fh=fw/aspect;
    double s=fmin(w/fw,h/fh);
    return (KPFit){fw*s,fh*s,s};
}

// The track has two points of inset at each end. Match the paint coordinates,
// including for drags that finish outside the bar.
static inline double kpSeekTime(double x,double width,double duration) {
    if (width<=4 || duration<=0 || !isfinite(x) || !isfinite(duration)) return 0;
    return duration*fmin(1,fmax(0,(x-2)/(width-4)));
}
static inline double kpSeekBarTop(KPGeometry g,bool full) {
    return fmax(0,g.progress+(full?14:18)-22);
}
