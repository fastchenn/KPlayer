#pragma once
#import <UIKit/UIKit.h>
#import "Geometry.h"

@interface WhiteBar : UIControl
@property(nonatomic) double duration,now;
@property(nonatomic,strong) NSArray<NSArray<NSNumber *> *> *ranges;
@property(nonatomic,strong) UIColor *trackColor;
@property(nonatomic) BOOL fullyCached;
@property(nonatomic) double beforeTracking;
@end
@implementation WhiteBar
- (void)drawRect:(CGRect)rect {
    CGFloat w=self.bounds.size.width-4,y=self.bounds.size.height/2;
    [self.trackColor setFill]; [[UIBezierPath bezierPathWithRoundedRect:CGRectMake(2,y-3,w,6) cornerRadius:3] fill];
    if (self.duration>0) {
        [[UIColor.whiteColor colorWithAlphaComponent:.65] setFill];
        if (self.fullyCached) UIRectFill(CGRectMake(2,y-3,w,6));
        else for (NSArray *r in self.ranges) {
            double start=[r[0] doubleValue]/self.duration,end=MIN(1,[r[1] doubleValue]/self.duration);
            if (end>start) UIRectFill(CGRectMake(2+start*w,y-3,(end-start)*w,6));
        }
    }
    [[self.tintColor colorWithAlphaComponent:self.enabled?1:.38] setFill];
    CGFloat x=self.duration>0?w*MIN(1,MAX(0,self.now/self.duration)):0;
    UIRectFill(CGRectMake(2,y-1,x,2));
    [[UIBezierPath bezierPathWithRoundedRect:CGRectMake(.5+x,y-10,3,20) cornerRadius:1.5] fill];
}

- (void)previewTouch:(UITouch *)touch {
    self.now=kpSeekTime([touch locationInView:self].x,self.bounds.size.width,self.duration);
    [self setNeedsDisplay];
    [self sendActionsForControlEvents:UIControlEventEditingChanged];
}
- (BOOL)beginTrackingWithTouch:(UITouch *)touch withEvent:(UIEvent *)event {
    if (!self.enabled || self.duration<=0 || self.bounds.size.width<=4) return NO;
    self.beforeTracking=self.now;
    [self previewTouch:touch];
    return YES;
}
- (BOOL)continueTrackingWithTouch:(UITouch *)touch withEvent:(UIEvent *)event {
    [self previewTouch:touch];
    return YES;
}
- (void)endTrackingWithTouch:(UITouch *)touch withEvent:(UIEvent *)event {
    if (touch && self.enabled && self.duration>0) {
        [self previewTouch:touch];
        [self sendActionsForControlEvents:UIControlEventValueChanged];
    } else {
        self.now=self.beforeTracking;
        [self setNeedsDisplay];
    }
}
- (void)cancelTrackingWithEvent:(UIEvent *)event {
    self.now=self.beforeTracking;
    [self setNeedsDisplay];
    [super cancelTrackingWithEvent:event];
}
@end
