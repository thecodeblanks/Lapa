#pragma once
#include <algorithm>
#include <cmath>

// First contact of a moving point with a circle at the origin.
inline bool SegmentCircleHit(float x0,float y0,float x1,float y1,float radius,float& t) {
    const float c=x0*x0+y0*y0-radius*radius;
    if(c<=0) {t=0;return true;}
    const float dx=x1-x0,dy=y1-y0,a=dx*dx+dy*dy;
    if(a<0.000001f) return false;
    const float b=x0*dx+y0*dy,disc=b*b-a*c;
    if(disc<0) return false;
    t=(-b-std::sqrt(disc))/a;
    return t>=0 && t<=1;
}

// Slab intersection preserves contact when a fast cursor skips over a whole visitor.
inline bool SegmentHitsBox(float x0,float y0,float x1,float y1,float left,float top,float right,float bottom) {
    float enter=0,leave=1;
    auto slab=[&](float p,float delta,float lo,float hi) {
        if(std::fabs(delta)<0.000001f) return p>=lo && p<=hi;
        float a=(lo-p)/delta,b=(hi-p)/delta;
        if(a>b) std::swap(a,b);
        enter=std::max(enter,a);leave=std::min(leave,b);
        return enter<=leave;
    };
    return slab(x0,x1-x0,left,right) && slab(y0,y1-y0,top,bottom);
}

// Like SegmentHitsBox, and gives the fraction of the way along the segment where it first touches the box.
inline bool SegmentBoxEnter(float x0,float y0,float x1,float y1,float left,float top,float right,float bottom,float& t) {
    float enter=0,leave=1;
    auto slab=[&](float p,float delta,float lo,float hi) {
        if(std::fabs(delta)<0.000001f) return p>=lo && p<=hi;
        float a=(lo-p)/delta,b=(hi-p)/delta;
        if(a>b) std::swap(a,b);
        enter=std::max(enter,a);leave=std::min(leave,b);
        return enter<=leave;
    };
    if(!(slab(x0,x1-x0,left,right) && slab(y0,y1-y0,top,bottom))) return false;
    t=enter;
    return true;
}

// The Windows arrow, relative to its hot spot (the tip), in points: it reaches about 12 right and 19 down.
// Snowballs hit anywhere on it, not just the tip.
struct CursorShape { float left=-1, top=-1, right=12, bottom=19; };
