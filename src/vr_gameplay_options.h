#pragma once
#include "vr_settings.h"

namespace d2vr_gameplay {
// Native locomotion follows the level selected-camera basis. Rotate only XR
// movement by current head yaw relative to that same recenter reference.
inline bool HeadMovement(const XrPosef& reference,const XrPosef& head,float& x,float& y) {
    using namespace d2vr_menu::detail;
    double r[4],h[4];
    if(!Pose(reference,r)||!Pose(head,h)||!std::isfinite(x)||!std::isfinite(y))return false;
    const auto rf=Rotate(r,{0,0,-1}),hf=Rotate(h,{0,0,-1});
    const double rn=std::hypot(rf.x,rf.z),hn=std::hypot(hf.x,hf.z);
    if(rn<.1||hn<.1)return false; // Looking vertically has no reliable heading.
    const double c=(rf.x*hf.x+rf.z*hf.z)/(rn*hn);
    const double s=(rf.z*hf.x-rf.x*hf.z)/(rn*hn);
    const float ox=x,oy=y;
    x=float(c*ox-s*oy);y=float(s*ox+c*oy);return true;
}
// Direction preview, not a collision query or impact marker. The synthetic
// endpoint plane is perpendicular to the actual firearm aim, eight metres out.
inline bool WeaponBeam(const XrPosef& aim,const XrPosef& head,XrSpace space,
                       XrPosef& pose,XrExtent2Df& size,bool fromBarrel=false) {
    double q[4];if(!space||!d2vr_menu::detail::Pose(aim,q))return false;
    const auto f=d2vr_menu::detail::Rotate(q,{0,0,-8});
    d2vr_menu::Surface surface;surface.identity=surface.frame=1;surface.space=space;
    surface.pose=aim;surface.pose.position.x+=float(f.x);
    surface.pose.position.y+=float(f.y);surface.pose.position.z+=float(f.z);
    surface.width=surface.height=1;surface.cursor={0,0,1,1};
    d2vr_menu::Aim ray;ray.frame=1;ray.space=space;ray.tracked=ray.menu=true;ray.pose=aim;
    if(fromBarrel) {
        // The barrel is about 6 cm above the controller ray (measured in both
        // eyes on two pistols). Start there, but keep the same end point: the
        // shot still follows the controller ray.
        constexpr double up=.06,ahead=.08;
        const auto o=d2vr_menu::detail::Rotate(q,{0,up,-ahead});
        ray.pose.position.x+=float(o.x);ray.pose.position.y+=float(o.y);ray.pose.position.z+=float(o.z);
        const double half=-.5*std::atan2(up,8-ahead),s=std::sin(half),c=std::cos(half);
        const auto& a=aim.orientation; // aim * pitch down
        ray.pose.orientation={float(a.w*s+a.x*c),float(a.y*c+a.z*s),float(a.z*c-a.y*s),float(a.w*c-a.x*s)};
    }
    return d2vr_settings::Laser(surface,ray,head,pose,size);
}
// Finite direction marker, not a native collision/impact result. It shares
// the beam's eight-metre point and faces the current head in the same XR space.
inline bool WeaponDot(const XrPosef& aim,const XrPosef& head,XrSpace space,
                      XrPosef& pose,XrExtent2Df& size) {
    double aq[4],hq[4];
    if(!space || !d2vr_menu::detail::Pose(aim,aq) || !d2vr_menu::detail::Pose(head,hq))return false;
    const auto f=d2vr_menu::detail::Rotate(aq,{0,0,-8});
    XrPosef result=head;
    result.position={aim.position.x+float(f.x),aim.position.y+float(f.y),aim.position.z+float(f.z)};
    if(!d2vr_menu::detail::Pose(result,hq))return false;
    pose=result;size={.023f,.023f};return true;
}
}
