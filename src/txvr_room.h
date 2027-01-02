#pragma once
#include <cmath>

namespace txvr::room {
// Metres in a common OpenXR reference space. Re-anchor after focus loss,
// teleport, recenter or any host transition that changes that space.
struct Point {float x{},y{},z{};};
class RoomScale {
    Point origin_{};
    bool valid_{};
public:
    void reset(){valid_=false;}
    Point update(Point head,bool tracked,float yaw,float radius,float verticalLimit){
        if(!tracked || !std::isfinite(head.x) || !std::isfinite(head.y) || !std::isfinite(head.z) ||
           !std::isfinite(yaw) || !std::isfinite(radius) || !std::isfinite(verticalLimit) ||
           !(radius>0 && verticalLimit>=0)){reset();return {};}
        if(!valid_){origin_=head;valid_=true;return {};}
        float x=head.x-origin_.x,z=head.z-origin_.z,y=head.y-origin_.y;
        const float d=std::hypot(x,z);
        if(!std::isfinite(d) || !std::isfinite(y)){reset();return {};}
        if(d>radius){x*=radius/d;z*=radius/d;}
        const float c=std::cos(yaw),s=std::sin(yaw);
        return {c*x+s*z,y>verticalLimit?verticalLimit:y<-verticalLimit?-verticalLimit:y,c*z-s*x};
    }
};
}



// [Comfort] RoomScale: the pawn follows the player's steps in the room (pure, host-tested).
//
// The 6DoF view adds the head offset since the last recenter to the eye while the capsule stays behind, so
// collision, cover and the 1.5 m limit of that offset stay at the old spot until the player recenters. Here the
// capsule is moved (swept, so walls stop it) by the part of the offset it has not followed yet; that part is
// "consumed" and no longer added to the eye. Moving the capsule by d and consuming d leaves the eye where it was.
//
// Offsets are metres in the recenter-yaw-aligned OpenXR axes of the host head pose (X right, Z back).
// Ignore small sway at rest. During a walk, stay engaged between steps until the head settles.

#include <cstdint>

namespace txvr::room {

struct RoomFollowOptions {
  float start_m = 0.06f;       // offset that starts a follow
  float stop_m = 0.01f;        // leave this much head motion unswept
  float settle_s = 0.15f;      // stay engaged through short pauses
  float max_speed_m_s = 3.0f;  // catch-up speed (a quick step is ~2 m/s)
  float jump_m = 0.60f;        // a larger change between two updates is a runtime recenter / tracking jump
  float max_dt_s = 0.05f;
  float blocked_share = 0.2f;  // capsule moved less than this share of the request: blocked
  int blocked_wait = 30;       // updates to wait after a blocked move before trying again
};

class RoomFollow {
 public:
  explicit RoomFollow(RoomFollowOptions o = {}) : opt_(o) {}

  // Head offset still to be shown by the eye.
  // A pose from after a recenter this object has not seen yet starts at 0 again.
  float ResidualX(float head_dx, uint32_t recenter_id) const { return recenter_id == recenter_id_ ? head_dx - used_x_ : head_dx; }
  float ResidualZ(float head_dz, uint32_t recenter_id) const { return recenter_id == recenter_id_ ? head_dz - used_z_ : head_dz; }
  bool active() const { return active_; }
  uint64_t jumps() const { return jumps_; }

  // One update. `recenter_id` changes with every recenter (the head offset restarts at 0). Returns true with the
  // step the capsule should make now; the caller moves it and reports the distance done to Moved().
  bool Update(float head_dx, float head_dz, uint32_t recenter_id, bool allowed, float dt_s, float* step_x, float* step_z) {
    *step_x = *step_z = 0.0f;
    if (!std::isfinite(head_dx) || !std::isfinite(head_dz)) return false;
    if (!have_ || recenter_id != recenter_id_) {
      have_ = true;
      recenter_id_ = recenter_id;
      used_x_ = used_z_ = 0.0f;
      active_ = false;
      wait_ = 0;
    } else if (std::hypot(head_dx - last_x_, head_dz - last_z_) > opt_.jump_m) {
      used_x_ += head_dx - last_x_;  // not a step: the eye stays where it was
      used_z_ += head_dz - last_z_;
      active_ = false;
      ++jumps_;
    }
    last_x_ = head_dx;
    last_z_ = head_dz;
    if (!allowed) {
      active_ = false;
      return false;
    }
    const float rx = head_dx - used_x_, rz = head_dz - used_z_;
    const float d = std::hypot(rx, rz);
    if (wait_ > 0) {
      --wait_;
      // Keep throttling into the wall. A new full step at least 60 degrees
      // away from the blocked request can try its own collision sweep now.
      if (d < opt_.start_m || rx * blocked_x_ + rz * blocked_z_ > 0.5f * d)
        return false;
      wait_ = 0;
    }
    if (!active_ && d >= opt_.start_m) active_ = true;
    if (!active_ || !(dt_s > 0.0f)) return false;
    const float dt = dt_s < opt_.max_dt_s ? dt_s : opt_.max_dt_s;
    if (d <= opt_.stop_m) {
      settled_s_ += dt;
      if (settled_s_ >= opt_.settle_s) active_ = false;
      return false;
    }
    settled_s_ = 0.0f;
    const float step = std::fmin(d, opt_.max_speed_m_s * dt);
    *step_x = rx / d * step;
    *step_z = rz / d * step;
    return true;
  }

  // Distance the capsule really moved for the last step (same axes). All of it is consumed, so the
  // eye stays put whatever the sweep did; too little of it along the request means a wall.
  void Moved(float step_x, float step_z, float done_x, float done_z) {
    const float want = std::hypot(step_x, step_z);
    if (!(want > 0.0f) || !std::isfinite(done_x) || !std::isfinite(done_z)) return;
    used_x_ += done_x;
    used_z_ += done_z;
    if ((done_x * step_x + done_z * step_z) / want < opt_.blocked_share * want) {
      active_ = false;
      blocked_x_ = step_x / want;
      blocked_z_ = step_z / want;
      wait_ = opt_.blocked_wait;
    }
  }

 private:
  RoomFollowOptions opt_{};
  bool have_ = false, active_ = false;
  uint32_t recenter_id_ = 0;
  float used_x_ = 0.0f, used_z_ = 0.0f;
  float last_x_ = 0.0f, last_z_ = 0.0f;
  float settled_s_ = 0.0f;
  float blocked_x_ = 0.0f, blocked_z_ = 0.0f;
  int wait_ = 0;
  uint64_t jumps_ = 0;
};

}  // namespace txvr::room
