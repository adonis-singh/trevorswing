// Pad state -> Input_Axis values (docs/re/input.md).
#include "msm2/input.h"

#include <cmath>

#include "msm2/math.h"
#include "msm2/stick.h"

namespace msm2::input {

namespace {

float signed_by(float r, float v) { return 0.0f <= v ? r : -r; }

float ring_value(const History& h, int32_t i) {
  const Ring* r = h.ring;
  if (r == nullptr || r->count <= 0) return h.prevValue;
  int32_t k = i < r->count ? i : r->count;
  if (k < 0) k = 0;
  int32_t j = r->head - k;
  if (j < 0) j += r->capacity;
  return r->values[2 * j];
}

// 0x29e1bb0: the state word of entry i, the (value, state) pair's second half.
uint32_t ring_state(const History& h, int32_t i) {
  const Ring* r = h.ring;
  if (r == nullptr || r->count <= 0) return h.prevState;
  int32_t k = i < r->count ? i : r->count;
  if (k < 0) k = 0;
  int32_t j = r->head - k;
  if (j < 0) j += r->capacity;
  return __builtin_bit_cast(uint32_t, r->values[2 * j + 1]);
}

int32_t ring_count(const History& h) { return h.ring != nullptr ? h.ring->count : 1; }

}  // namespace

bool XInputStick(Stick s, int16_t x, int16_t y, bool deadzone, bool rescale, int32_t radius, float* ox,
                 float* oy) {
  const float k = 3.0518509447574615e-05f;
  const float K = s == Stick::Left ? 4.0131631976692006e-05f : 4.153169e-05f;
  int32_t ix = x, iy = y;
  float fx, fy;
  if (!deadzone) {
    fx = float(ix) * k;
    fy = float(iy) * k;
  } else {
    int32_t len2 = int32_t(uint32_t(iy * iy) + uint32_t(ix * ix));
    if (len2 <= radius * radius) {
      fx = 0.0f;
      fy = 0.0f;
    } else if (!rescale) {
      fx = float(ix) * k;
      fy = float(iy) * k;
    } else {
      float inv = 1.0f / std::sqrt(float(int64_t(uint32_t(len2))));
      float r = float(radius);
      float vx = float(ix);
      fx = fmin_sse(fmax_sse((vx - inv * vx * r) * K, -1.0f), 1.0f);
      float vy = float(iy);
      fy = fmin_sse(fmax_sse((vy - inv * vy * r) * K, -1.0f), 1.0f);
    }
  }
  *ox = fx;
  *oy = fy;
  return fabs_bits(fx) > 1e-05f || fabs_bits(fy) > 1e-05f;
}

bool XInputTrigger(int16_t raw, bool deadzone, bool rescale, int32_t threshold, float* v) {
  const float k = 0.007874015718698502f, K = 0.010309278033673763f;
  int32_t r = raw;
  float f;
  if (!deadzone)
    f = float(r) * k;
  else if (r <= threshold)
    f = 0.0f;
  else if (!rescale)
    f = float(r) * k;
  else
    f = fmin_sse(fmax_sse((float(r) - float(threshold)) * K, 0.0f), 1.0f);
  *v = f;
  return fabs_bits(f) > 1e-05f;
}

void ShapeStick(float* px, float* py) {
  float x = *px, y = *py;
  if (fabs_bits(x) >= 0.99f)
    x = signed_by(std::sqrt(fmax_sse(1.0f - y * y, 0.0f)), x);
  else if (fabs_bits(y) >= 0.99f)
    y = signed_by(std::sqrt(fmax_sse(1.0f - x * x, 0.0f)), y);
  float len = fmin_sse(std::sqrt(fmax_sse(y * y + x * x, 0.0f)), 1.0f);
  if (!(len >= 0.0001f)) {
    *px = 0.0f;
    *py = 0.0f;
    return;
  }
  float X = signed_by(Sat(fabs_bits(x)), x);
  float Y = signed_by(Sat(fabs_bits(y)), y);
  float m = fmax_sse(fmax_sse(fabs_bits(Y), 0.0f), fabs_bits(X));
  float inv = 1.0f / m;
  float sy = Y * inv, sx = X * inv;
  float r = 0.0f < m ? std::sqrt(sy * sy + sx * sx) * m : 0.0f;
  float L = Ramp(r, 0.0f, 1.0f);
  float d2 = Y * Y + X * X;
  float f = L / std::sqrt(d2);
  bool tiny = d2 < 1.0000000036274937e-15f;
  *px = tiny ? L : f * X;
  *py = tiny ? 0.0f : f * Y;
}

float SourceValue(const History& h, const DtRing& dt, float window, double frameDt) {
  if (!(0.0001f <= window)) return h.value;
  const int32_t count = ring_count(h);
  const float end = window + 0.0f;
  int32_t index = -1;
  float time = 0.0f, step = 0.0f, value = h.value;
  float sum = 0.0f, wsum = 0.0f;
  for (int n = 0;; ++n) {
    if (time >= end || index >= count) break;
    float w = n == 0 ? float(frameDt) : step;
    sum = sum + w * value;
    wsum = wsum + w;
    // 0x29e02e0 with start 0: time < end holds here.
    if (index < count) {
      ++index;
      if (index < count) {
        time = time + step;
        step = dt.dts[(dt.head + dt.size * 2 - index) % dt.size];
        value = ring_value(h, index);
      }
    }
  }
  return (wsum > 0.0001f ? 1.0f / wsum : 1.0f) * sum;
}

float SelectAxis(float acc, float v) { return fabs_bits(acc) < fabs_bits(v) ? v : acc; }

namespace {

// The window cursor 0x29e1c30 / 0x29e02e0 over a source's history, newest entry first: start p[2], end
// (p[1], or 10 when 0) + p[2].
struct Cursor {
  const History& h;
  const DtRing& dt;
  const int32_t count;
  const float start, end;
  int32_t index = -1;
  float time = 0.0f, step = 0.0f, value;
  uint32_t state;

  Cursor(const History& h, const DtRing& dt, const float p[3])
      : h(h), dt(dt), count(ring_count(h)), start(p[2]), end((p[1] == 0.0f ? 10.0f : p[1]) + p[2]),
        value(h.value), state(h.state) {}
  void next() {
    if (index >= count) return;
    ++index;
    if (index >= count) return;
    time = time + step;
    step = dt.dts[(dt.head + dt.size * 2 - index) % dt.size];
    value = ring_value(h, index);
    state = ring_state(h, index);
  }
  // 0x29e02e0: up to the start, else one entry while before the end.
  void advance() {
    if (!(time >= start)) {
      do next();
      while (!(time >= start) && index < count);
      return;
    }
    if (time >= end) return;
    next();
  }
  bool done() const { return time >= end || index >= count; }
};

}  // namespace

bool HeldAbove(const History& h, const DtRing& dt, const float p[3]) {
  const float thr = fabs_bits(p[0]);
  Cursor c(h, dt, p);
  if (c.start > 0.0f) c.advance();
  if (c.done()) return false;
  bool all = fabs_bits(c.value) > thr;
  for (;;) {
    c.advance();
    if (c.done()) return all;
    all = fabs_bits(c.value) > thr && all;
  }
}

bool PressedIn(const History& h, const DtRing& dt, const float p[3]) {
  const float thr = fabs_bits(p[0]);
  Cursor c(h, dt, p);
  if (c.start > 0.0f) c.advance();
  if (c.done()) return false;
  float newer = fabs_bits(c.value);
  bool found = false;
  for (;;) {
    c.advance();
    if (c.done()) return found;
    const float v = fabs_bits(c.value);
    if (!(c.state & 1) && !(v > thr) && newer > thr) found = true;
    newer = v;
  }
}

bool ReleasedIn(const History& h, const DtRing& dt, const float p[3]) {
  const float thr = fabs_bits(p[0]);
  Cursor c(h, dt, p);
  if (c.start > 0.0f) c.advance();
  if (c.done()) return false;
  float newer = fabs_bits(c.value);
  bool found = false;
  for (;;) {
    const bool clear = !(c.state & 1);
    c.advance();
    if (c.done()) return found;
    const float v = fabs_bits(c.value);
    if (clear && v > thr && !(newer > thr)) found = true;
    newer = v;
  }
}

void MoveStick(int16_t lx, int16_t ly, float* x, float* y) {
  float sx, sy;
  XInputStick(Stick::Left, lx, ly, true, true, 7849, &sx, &sy);
  *x = -sx;
  *y = sy;
  ShapeStick(x, y);
}

void CameraStick(int16_t rx, int16_t ry, bool radial, float* x, float* y) {
  float sx, sy;
  XInputStick(Stick::Right, rx, ry, true, true, 8689, &sx, &sy);
  *x = -sx;
  *y = sy;
  stick::DeadZone(x, y, 0.24f, 0.88f, 0.16f, radial);
}

bool Trigger(uint8_t raw, float* v) { return XInputTrigger(raw, true, true, 30, v); }

void Track::frame(float value, double dt) {
  if (started_) {
    ring_.head = (ring_.head + 1) % ring_.capacity;
    values_[2 * ring_.head] = value_;
    if (ring_.count < ring_.capacity) ring_.count++;
  }
  started_ = true;
  prev_ = value_;
  value_ = value;
  dt_.head = (dt_.head + 1) % dt_.size;
  dts_[dt_.head] = float(dt);
  frameDt_ = dt;
}

float Track::read(float window) const {
  History h{value_, prev_, &ring_};
  return SourceValue(h, dt_, window, frameDt_);
}

bool Track::heldAbove(const float p[3]) const {
  History h{value_, prev_, &ring_};
  return HeldAbove(h, dt_, p);
}

bool Track::pressedIn(const float p[3]) const {
  History h{value_, prev_, &ring_};
  return PressedIn(h, dt_, p);
}

bool Track::releasedIn(const float p[3]) const {
  History h{value_, prev_, &ring_};
  return ReleasedIn(h, dt_, p);
}

}  // namespace msm2::input
