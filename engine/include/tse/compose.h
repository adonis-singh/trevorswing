// GTA's motion-tree compose commands, ported from GTA5_Enhanced (machine translations, src/core/lifted/compose.cpp).
// The compose job 0x22ddad0 writes 0xa0-byte command records (0x22dab30) and runs them (0x22d9f50). A frame is a flat
// buffer of 16-byte DOFs (translations, rotations, scales) followed by 4-byte float DOFs; a lane of 0xffffffff is
// an invalid (unanimated) value. Each function runs one command on its record in GTA's layout.
#pragma once
#include <cstdint>

namespace tse::compose {

// 0x22d5b70: +0 frame, +0x70 u32 bytes: every byte 0xff.
void invalidate(const uint8_t* cmd);
// 0x22d56b0: +0 destination, +8 source, +0x18 u8 same layout: copy +0x70 bytes. Otherwise invalidate the destination
// and copy through the map +0x10 (u16 vector counts at +0 and +2, u16 float count at +4; from +0x10 {u16 source
// offset, u16 destination offset} pairs, the vectors in groups of four, then the floats).
void copy(const uint8_t* cmd);
// 0x22d5800: +0 destination (invalidated over +0x70 bytes), +8 map (u16 rotation, translation and scale counts at
// +0, +2, +4; from +0x10 {u16 destination offset, u16 bone} pairs in groups of four), +0x10 bones (0x50 bytes each:
// translation +0, rotation +0x10, scale +0x20).
void fromSkeleton(const uint8_t* cmd);
// 0x22d6a10: +0 destination, +8 source; every destination lane equal to 0xffffffff takes the source's. Counts: u32
// +0x20 and +0x28 vectors, +0x30 floats.
void fillInvalid(const uint8_t* cmd);

// The weighted commands: +0 destination, +8 source, +0x10 per-DOF weights (one float per DOF, or null: the weight
// +0x18 f32 for all), u32 counts +0x20 and +0x28 vectors (translations, then rotations), +0x30 floats, +0x38 u8 flag.
// 0x22d4780: destination = destination + (source - destination) * w, w clamped to [0, 1]; below 0.001 the destination
// is kept, above 0.999 (flag clear) the source taken; invalid lanes on either side keep the valid one.
void blend(const uint8_t* cmd);
// 0x22d34a0: destination translations += w * source, rotations = destination * source^w (angle from an acos
// polynomial, as rage's quaternion scale).
void add(const uint8_t* cmd);
// 0x22d5000: +0 destination, +8 a, +0x10 b, u32 counts +0x18 and +0x20 vectors, +0x28 floats, +0x30 f32 w, +0x38 u32:
// destination lanes that are invalid while a's are valid become a + w * b (rotations a * b^w), written to destination
// and a; b becomes the delta used (destination - a where the destination was valid).
void addFill(const uint8_t* cmd);
// 0x22d4580: +0 destination, +8 a sequence of the animation (32-byte header + data, as clips.tsc holds it), +0x10 map
// (u16 destination offset per track, indexed by the sequence's track words >> 2, from entry u32 +0x48; when +0x48 is 0
// the destination is invalidated over +0x70 bytes first), +0x18 f32 frame time (frame and weight within the
// sequence). Mover: +0x28 u8 on, +0x20 f32, +0x38/+0x40 f32 times, +0x30/+0x32 u16 destination offsets of its
// translation and rotation (0xffff: none), invalid when the delta fails.
void sample(const uint8_t* cmd);

// The skeleton commands. Matrices are 0x40 bytes (three rotation rows, translation at +0x30); a skeleton holds its
// local matrices followed by its object matrices.
// 0x22d6c00: +0 frame, +8 map (u16 translation, rotation and scale counts at +0, +2, +4; from +0x10 {u16 frame offset,
// u16 bone} pairs in groups of four), +0x10 hierarchy ({u16 bone, u16 parent} pairs, four per 16 bytes, u32 +0x30
// entries), +0x18 default locals, +0x20 matrices, u32 +0x28 bones. Unless u8 +0x40, the locals start from the
// defaults; the frame's valid lanes are written into them; unless u8 +0x38, object = local * parent object in
// hierarchy order.
void toSkeleton(const uint8_t* cmd);
// 0x22d5b90: +0 frame, +8 map (as toSkeleton's), +0x10 u16 parent per bone, +0x18 matrices, u32 +0x20 bones. Unless
// u8 +0x28, every local below the root is recomputed from its object and its parent's object; unless u8 +0x30 the
// frame is invalidated over +0x70 bytes; then the map's DOFs are read out of the locals.
void fromMatrices(const uint8_t* cmd);

// Expression command 0x22d4f60 (emitter 0x22dcbc0, one per expression of an Expression node): runs the crExpressions
// bytecode at +0x18 (sizes at +4/+8/+0xc, opcodes in interpreter 0x1c6c680) on frame +0; +8 the layout's DOFs,
// +0x10 the skeleton's, +0x20/+0x28 two more frames (+0x30 of a frame object, or null), +0x30/+0x38/+0x40 the node's
// parameters.
void expressions(const uint8_t* cmd);

// Filter mask 0x22d5580: every lane of frame +0 whose weight in +8 (one float per DOF) is 0 becomes invalid; +0x10 and
// +0x18 the two vector DOF counts, +0x20 the float DOF count.
void filterMask(const uint8_t* cmd);

// Solvers 0x22d5a10: +8 a list of 0x130-byte solvers (type u32 +8: 5, 6, 7 run 0x1d3e080, 0x1d3f270, 0x1d403b0), u32
// +0x30 entries, +0x10 and +0x18 two objects, +0x20 matrices (0x40 bytes, the bone index at +0x28 of a solver).
void solvers(const uint8_t* cmd);
// Float outputs 0x22d9e10: +0 frame, +8 its layout's DOFs (6 bytes: u16 offset, u16 id, track type u8 +5), +0x10
// outputs (16 bytes: u8 +0 set when the next output takes the same DOF, u16 +2 id, f32 +4 value; sorted by id), u32
// +0x18 DOFs, u32 +0x20 outputs. Every valid float DOF (type 0x17) is written to the outputs of its id; the outputs
// passed over and those after the last become 0.
void floatOutputs(const uint8_t* cmd);
// 0x22d7b90 (after the skeleton write): +0 0x150-byte elements (bone u16 +0x140), +8 the skeleton's matrices, +0x10
// the same from a bone on, +0x18 a matrix, f32 +0x20 dt (at most 1/30; below 1e-6 nothing), u32 +0x28 elements.
void spring(const uint8_t* cmd);

// Compose job 0x22ddad0 on a job record in GTA's layout: +8 the tree's frame state, +0x10 the frame layout, +0x18 the
// block allocator, +0x20 the root node, +0x50 the record that runs after it, u8 +0x92 the priority. Emits the tree's
// commands (0x22dab30), lays them out in a block and runs them and every record after them (0x22d9f50).
void runJob(uint8_t* job);

}  // namespace tse::compose
