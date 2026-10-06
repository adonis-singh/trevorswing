// WAM graph node classes and handlers (port/wam/nodes.cpp): the runtime node classes' sizes and binds (vf1), and the
// (node type, plug field) handler registry (0x2bc6560 registrations, data/scratch/claude-wam/regs.txt).
#pragma once
#include <cstdint>
#include <vector>

#include "msm2/wam_graph.h"

namespace msm2::wam {

struct HandlerInfo {
  uint32_t cls, field;
  uint32_t rva;  // the original handler
  void (*f0)(Instance&, const GraphNode& node, uint64_t plug);  // fn0(graph, instance, data): nodes without a runtime object
  void (*f1)(Instance&, uint8_t* node);                         // fn1(runtime node, data)
};

struct NodeClass {
  uint32_t cls;
  uint32_t size;  // the runtime object (its destructor's size); 0: no runtime object
  void (*bind)(Instance&, uint8_t* node, int32_t index, const std::vector<int32_t>& plugEntry);
};

const HandlerInfo* FindHandler(uint32_t cls, uint32_t field);
const NodeClass* FindClass(uint32_t cls);
// The value object an output signal starts with (0x2bc2290 for the plug's value type): the output plug object's value
// (+0x18, valueSize bytes).
void InitOutputValue(uint8_t* value, const uint8_t* plug, uint32_t valueSize);
// 0xfdec50: a WAMSelectorTagList's tags (+0x20 elements, +0x28 count) as a 64-bit mask.
uint64_t SelectorTagMask(const uint8_t* list);
// 0x435eb30 WAMAnimVarietyPlug::operator=: AnimName (+0x08) / ReactAnimName (+0x18) when the source has one (the
// string's 0x10 bytes: its characters stay in the graph), Category +0x28, RandomWeight +0x2c, RequireReactAnimExists
// +0x30, the exclusion flags +0x40..+0x48, RequiredSpace +0x4c, +0x50; nothing else.
void AnimVarietyCopy(uint8_t* value, const uint8_t* plug);
// 0xfd6b00: the named insert's name (its pulled string's crc32).
uint32_t InsertName(Instance& in, uint8_t* insert);

}  // namespace msm2::wam
