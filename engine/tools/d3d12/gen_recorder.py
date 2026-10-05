#!/usr/bin/env python3
"""Generates tse::d3d12::Recorder's interface code from the D3D12/DXGI headers (engine/include/tse/d3d12.h) with libclang.

For every COM interface: one function per method that writes the call's arguments, forwards to the real object (the
recording objects among its inputs, also inside structs, replaced by the real ones) and writes results and returned
objects (wrapped); vtables of the recording objects per interface family for the native ABI (recorder_gen.cpp) and the
Microsoft x64 ABI (recorder_msabi.cpp: Spider-Man2.exe's code calls these in oracles); printers for every struct and enum
reached. A pointer argument the rules below cannot describe makes that method stop with its name when called;
recorder_report.txt lists them.

The same headers also give the passthrough (passthrough_gen.cpp, tse::d3d12::MsAbiPassthrough): Microsoft x64 objects that
forward every method by slot to the real object, unwrapping the objects among the inputs (also inside structs) and
wrapping returned objects, with nothing recorded. Methods whose inputs hold objects the generic rules cannot reach are
handwritten (PASS_SPECIAL, Pass_<I>_<M> in src/d3d12/passthrough.cpp); passthrough_report.txt lists them.

Usage: gen_recorder.py <out dir> <header> <clang args...>
"""
import re
import sys
from pathlib import Path

import clang.cindex as ci
from clang.cindex import CursorKind as K, TypeKind as T

# Interfaces whose objects reach the application through the API.
INTERFACE = re.compile(r'^(IUnknown|ID3D10Blob|ID3D12\w+|IDXGI\w+)$')

# Records and enums the handwritten runtime prints (exports, the pipeline state stream).
EXTRA_RECORDS = ['D3D12_ROOT_SIGNATURE_DESC', 'D3D12_VERSIONED_ROOT_SIGNATURE_DESC', 'D3D12_BLEND_DESC',
                 'D3D12_RASTERIZER_DESC', 'D3D12_DEPTH_STENCIL_DESC', 'D3D12_DEPTH_STENCIL_DESC1', 'D3D12_INPUT_LAYOUT_DESC',
                 'D3D12_STREAM_OUTPUT_DESC', 'D3D12_SHADER_BYTECODE', 'DXGI_SAMPLE_DESC',
                 'D3D12_CACHED_PIPELINE_STATE', 'D3D12_VIEW_INSTANCING_DESC', 'D3D12_RANGE']
EXTRA_ENUMS = ['D3D_FEATURE_LEVEL', 'D3D12_PIPELINE_STATE_SUBOBJECT_TYPE', 'D3D12_INDEX_BUFFER_STRIP_CUT_VALUE',
               'D3D12_PRIMITIVE_TOPOLOGY_TYPE', 'DXGI_FORMAT', 'D3D12_PIPELINE_STATE_FLAGS', 'D3D_ROOT_SIGNATURE_VERSION']

# Pointer members: "array:<count member>", "bytes:<size member>", "one", "cstr", "wstr", "unsupported".
FIELD_RULES = {
    'D3D12_SHADER_BYTECODE.pShaderBytecode': 'bytes:BytecodeLength',
    'D3D12_CACHED_PIPELINE_STATE.pCachedBlob': 'bytes:CachedBlobSizeInBytes',
    'D3D12_INPUT_LAYOUT_DESC.pInputElementDescs': 'array:NumElements',
    'D3D12_STREAM_OUTPUT_DESC.pSODeclaration': 'array:NumEntries',
    'D3D12_STREAM_OUTPUT_DESC.pBufferStrides': 'array:NumStrides',
    'D3D12_ROOT_DESCRIPTOR_TABLE.pDescriptorRanges': 'array:NumDescriptorRanges',
    'D3D12_ROOT_DESCRIPTOR_TABLE1.pDescriptorRanges': 'array:NumDescriptorRanges',
    'D3D12_ROOT_SIGNATURE_DESC.pParameters': 'array:NumParameters',
    'D3D12_ROOT_SIGNATURE_DESC.pStaticSamplers': 'array:NumStaticSamplers',
    'D3D12_ROOT_SIGNATURE_DESC1.pParameters': 'array:NumParameters',
    'D3D12_ROOT_SIGNATURE_DESC1.pStaticSamplers': 'array:NumStaticSamplers',
    'D3D12_ROOT_SIGNATURE_DESC2.pParameters': 'array:NumParameters',
    'D3D12_ROOT_SIGNATURE_DESC2.pStaticSamplers': 'array:NumStaticSamplers',
    'D3D12_COMMAND_SIGNATURE_DESC.pArgumentDescs': 'array:NumArgumentDescs',
    'D3D12_VIEW_INSTANCING_DESC.pViewInstanceLocations': 'array:ViewInstanceCount',
    'D3D12_RENDER_PASS_ENDING_ACCESS_RESOLVE_PARAMETERS.pSubresourceParameters': 'array:SubresourceCount',
    'D3D12_BARRIER_GROUP.pGlobalBarriers': 'array:NumBarriers',
    'D3D12_BARRIER_GROUP.pTextureBarriers': 'array:NumBarriers',
    'D3D12_BARRIER_GROUP.pBufferBarriers': 'array:NumBarriers',
    'D3D12_DISCARD_REGION.pRects': 'array:NumRects',
    'D3D12_PROTECTED_RESOURCE_SESSION_DESC1.pProtectionType': 'one',
    'DXGI_PRESENT_PARAMETERS.pDirtyRects': 'array:DirtyRectsCount',
    'DXGI_PRESENT_PARAMETERS.pScrollRect': 'one',
    'DXGI_PRESENT_PARAMETERS.pScrollOffset': 'one',
}

# Unions: which member a value holds, by a discriminant member (enumerator -> member, None for none). Enumerators that end
# with a member's name (case and underscores ignored) are matched without a rule. '@depth': D3D12_CLEAR_VALUE by Format.
UNION_RULES = {
    'D3D12_ROOT_PARAMETER': ('ParameterType', {
        'D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE': 'DescriptorTable', 'D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS': 'Constants',
        'D3D12_ROOT_PARAMETER_TYPE_CBV': 'Descriptor', 'D3D12_ROOT_PARAMETER_TYPE_SRV': 'Descriptor',
        'D3D12_ROOT_PARAMETER_TYPE_UAV': 'Descriptor'}),
    'D3D12_ROOT_PARAMETER1': ('ParameterType', {
        'D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE': 'DescriptorTable', 'D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS': 'Constants',
        'D3D12_ROOT_PARAMETER_TYPE_CBV': 'Descriptor', 'D3D12_ROOT_PARAMETER_TYPE_SRV': 'Descriptor',
        'D3D12_ROOT_PARAMETER_TYPE_UAV': 'Descriptor'}),
    'D3D12_VERSIONED_ROOT_SIGNATURE_DESC': ('Version', {
        'D3D_ROOT_SIGNATURE_VERSION_1_0': 'Desc_1_0', 'D3D_ROOT_SIGNATURE_VERSION_1_1': 'Desc_1_1',
        'D3D_ROOT_SIGNATURE_VERSION_1_2': 'Desc_1_2'}),
    'D3D12_INDIRECT_ARGUMENT_DESC': ('Type', {
        'D3D12_INDIRECT_ARGUMENT_TYPE_DRAW': None, 'D3D12_INDIRECT_ARGUMENT_TYPE_DRAW_INDEXED': None,
        'D3D12_INDIRECT_ARGUMENT_TYPE_DISPATCH': None, 'D3D12_INDIRECT_ARGUMENT_TYPE_DISPATCH_RAYS': None,
        'D3D12_INDIRECT_ARGUMENT_TYPE_DISPATCH_MESH': None,
        'D3D12_INDIRECT_ARGUMENT_TYPE_VERTEX_BUFFER_VIEW': 'VertexBuffer', 'D3D12_INDIRECT_ARGUMENT_TYPE_CONSTANT': 'Constant',
        'D3D12_INDIRECT_ARGUMENT_TYPE_CONSTANT_BUFFER_VIEW': 'ConstantBufferView',
        'D3D12_INDIRECT_ARGUMENT_TYPE_SHADER_RESOURCE_VIEW': 'ShaderResourceView',
        'D3D12_INDIRECT_ARGUMENT_TYPE_UNORDERED_ACCESS_VIEW': 'UnorderedAccessView'}),
    'D3D12_RENDER_PASS_BEGINNING_ACCESS': ('Type', {
        'D3D12_RENDER_PASS_BEGINNING_ACCESS_TYPE_CLEAR': 'Clear', 'D3D12_RENDER_PASS_BEGINNING_ACCESS_TYPE_DISCARD': None,
        'D3D12_RENDER_PASS_BEGINNING_ACCESS_TYPE_PRESERVE': None, 'D3D12_RENDER_PASS_BEGINNING_ACCESS_TYPE_NO_ACCESS': None}),
    'D3D12_RENDER_PASS_ENDING_ACCESS': ('Type', {
        'D3D12_RENDER_PASS_ENDING_ACCESS_TYPE_RESOLVE': 'Resolve', 'D3D12_RENDER_PASS_ENDING_ACCESS_TYPE_DISCARD': None,
        'D3D12_RENDER_PASS_ENDING_ACCESS_TYPE_PRESERVE': None, 'D3D12_RENDER_PASS_ENDING_ACCESS_TYPE_NO_ACCESS': None}),
    'D3D12_BARRIER_GROUP': ('Type', {
        'D3D12_BARRIER_TYPE_GLOBAL': 'pGlobalBarriers', 'D3D12_BARRIER_TYPE_TEXTURE': 'pTextureBarriers',
        'D3D12_BARRIER_TYPE_BUFFER': 'pBufferBarriers'}),
    'D3D12_CLEAR_VALUE': ('@depth', {}),
}

# Arguments the generic rules cannot read: "in", "out", "inout", "in_array:<count>", "out_array:<count>",
# "bytes_in:<size>", "bytes_out:<size>"; a whole method: "special" (handwritten Special_<I>_<M>) or "unsupported".
METHOD_RULES = {
    'ID3D12Device::GetCopyableFootprints': {'layouts': 'out_array:sub_resource_count', 'row_count': 'out_array:sub_resource_count',
                                            'row_size': 'out_array:sub_resource_count', 'total_bytes': 'out'},
    'ID3D12Device8::GetCopyableFootprints1': {'layouts': 'out_array:subresources_count', 'rows_count': 'out_array:subresources_count',
                                              'row_size_in_bytes': 'out_array:subresources_count', 'total_bytes': 'out'},
    'ID3D12Device::GetResourceAllocationInfo': {'resource_descs': 'in_array:reource_desc_count'},
    'ID3D12Device4::GetResourceAllocationInfo1': {'resource_descs': 'in_array:resource_descs_count',
                                                   'resource_allocation_info1': 'out_array:resource_descs_count'},
    'ID3D12Device8::GetResourceAllocationInfo2': {'resource_descs': 'in_array:resource_descs_count',
                                                   'resource_allocation_info1': 'out_array:resource_descs_count'},
    'ID3D12Device::CopyDescriptors': {'dst_descriptor_range_offsets': 'in_array:dst_descriptor_range_count',
                                      'dst_descriptor_range_sizes': 'in_array:dst_descriptor_range_count',
                                      'src_descriptor_range_offsets': 'in_array:src_descriptor_range_count',
                                      'src_descriptor_range_sizes': 'in_array:src_descriptor_range_count'},
    'ID3D12Device::GetResourceTiling': {'total_tile_count': 'out', 'packed_mip_info': 'out', 'standard_tile_shape': 'out',
                                        'sub_resource_tiling_count': 'inout',
                                        'sub_resource_tilings': 'out_array:(sub_resource_tiling_count ? *sub_resource_tiling_count : 0)'},
    'ID3D12Device::CheckFeatureSupport': {'feature_data': 'bytes_out:feature_data_size'},
    'IDXGIFactory5::CheckFeatureSupport': {'support_data': 'bytes_out:support_data_size'},
    'ID3D12Device::CreateRootSignature': {'bytecode': 'bytes_in:bytecode_length'},
    'ID3D12Device1::CreatePipelineLibrary': {'blob': 'bytes_in:blob_size'},
    'ID3D12Device2::CreatePipelineState': 'special',
    'ID3D12Device1::SetEventOnMultipleFenceCompletion': {'fences': 'in_array:fence_count', 'values': 'in_array:fence_count'},
    'ID3D12Device1::SetResidencyPriority': {'objects': 'in_array:object_count', 'priorities': 'in_array:object_count'},
    'ID3D12Object::SetPrivateData': {'data': 'bytes_in:data_size'},
    'ID3D12Object::GetPrivateData': {'data_size': 'inout', 'data': 'bytes_out:(data && data_size ? *data_size : 0)'},
    'IDXGIObject::SetPrivateData': {'data': 'bytes_in:data_size'},
    'IDXGIObject::GetPrivateData': {'data_size': 'inout', 'data': 'bytes_out:(data && data_size ? *data_size : 0)'},
    'ID3D12Object::SetPrivateDataInterface': 'unsupported',
    'IDXGIObject::SetPrivateDataInterface': 'unsupported',
    'ID3D12Resource::Map': 'special',
    'ID3D12Resource::Unmap': 'special',
    'ID3D12Resource::WriteToSubresource': 'unsupported',
    'ID3D12Resource::ReadFromSubresource': 'unsupported',
    'ID3D12GraphicsCommandList::ClearRenderTargetView': {'color': 'in_array:4', 'rects': 'in_array:rect_count'},
    'ID3D12GraphicsCommandList::ClearUnorderedAccessViewUint': {'values': 'in_array:4', 'rects': 'in_array:rect_count'},
    'ID3D12GraphicsCommandList::ClearUnorderedAccessViewFloat': {'values': 'in_array:4', 'rects': 'in_array:rect_count'},
    'ID3D12GraphicsCommandList::OMSetBlendFactor': {'blend_factor': 'in_array:4'},
    'ID3D12GraphicsCommandList::SetComputeRoot32BitConstants': {'data': 'bytes_in:4 * (size_t)constant_count'},
    'ID3D12GraphicsCommandList::SetGraphicsRoot32BitConstants': {'data': 'bytes_in:4 * (size_t)constant_count'},
    'ID3D12GraphicsCommandList::SetMarker': {'data': 'bytes_in:size'},
    'ID3D12GraphicsCommandList::BeginEvent': {'data': 'bytes_in:size'},
    'ID3D12CommandQueue::SetMarker': {'data': 'bytes_in:size'},
    'ID3D12CommandQueue::BeginEvent': {'data': 'bytes_in:size'},
    'ID3D12GraphicsCommandList::OMSetRenderTargets': {
        'render_target_descriptors': 'in_array:(single_descriptor_handle ? (render_target_descriptor_count ? 1u : 0u) : render_target_descriptor_count)',
        'depth_stencil_descriptor': 'in'},
    'ID3D12GraphicsCommandList1::SetSamplePositions': {'sample_positions': 'in_array:sample_count * pixel_count'},
    'ID3D12GraphicsCommandList1::ResolveSubresourceRegion': {'src_rect': 'in'},
    'ID3D12GraphicsCommandList4::BeginRenderPass': {'render_targets': 'in_array:render_targets_count'},
    'ID3D12GraphicsCommandList4::BuildRaytracingAccelerationStructure': 'unsupported',
    'ID3D12GraphicsCommandList4::EmitRaytracingAccelerationStructurePostbuildInfo': 'unsupported',
    'ID3D12Device5::GetRaytracingAccelerationStructurePrebuildInfo': 'unsupported',
    'ID3D12Device5::CreateStateObject': 'unsupported',
    'ID3D12Device7::AddToStateObject': 'unsupported',
    'ID3D12GraphicsCommandList5::RSSetShadingRate': {'combiners': 'in_array:2'},
    'ID3D12GraphicsCommandList7::Barrier': {'barrier_groups': 'in_array:barrier_groups_count'},
    'ID3D12CommandQueue::UpdateTileMappings': 'unsupported',
    'ID3D12CommandQueue::GetClockCalibration': {'gpu_timestamp': 'out', 'cpu_timestamp': 'out'},
    'ID3D10Blob::GetBufferPointer': 'special',
    'IDXGIOutput::GetDisplayModeList': {'mode_count': 'inout', 'desc': 'out_array:(desc && mode_count ? *mode_count : 0)'},
    'IDXGIOutput1::GetDisplayModeList1': {'num_modes': 'inout', 'desc': 'out_array:(desc && num_modes ? *num_modes : 0)'},
    'IDXGIOutput::FindClosestMatchingMode': {'mode': 'in', 'closest_match': 'out'},
    'IDXGIOutput1::FindClosestMatchingMode1': {'mode_to_match': 'in', 'closest_match': 'out'},
    'IDXGISwapChain4::SetHDRMetaData': {'metadata': 'bytes_in:size'},
    'IDXGISwapChain3::ResizeBuffers1': {'node_mask': 'in_array:buffer_count', 'present_queue': 'in_array:buffer_count'},
    'IDXGIAdapter::CheckInterfaceSupport': {'umd_version': 'out'},
}

# Passthrough methods written by hand (src/d3d12/passthrough.cpp): objects inside inputs the generic rules do not reach,
# callbacks crossing the calling convention, the caller's synchronization objects (vkd3d-proton's are eventfds) and
# the caller's own objects stored as private data.
PASS_SPECIAL = {'ID3D12Device2::CreatePipelineState', 'ID3D12Device5::CreateStateObject', 'ID3D12Device7::AddToStateObject',
                'ID3D12InfoQueue1::RegisterMessageCallback', 'ID3D12Fence::SetEventOnCompletion',
                'ID3D12Device1::SetEventOnMultipleFenceCompletion', 'IDXGISwapChain2::GetFrameLatencyWaitableObject',
                'ID3D12Object::GetPrivateData', 'ID3D12Object::SetPrivateData', 'ID3D12Object::SetPrivateDataInterface',
                'IDXGIObject::GetPrivateData', 'IDXGIObject::SetPrivateData', 'IDXGIObject::SetPrivateDataInterface'}

# Typedefs the runtime prints through its tables, by spelling.
NAMED_VALUE = {
    'D3D12_GPU_VIRTUAL_ADDRESS': 'PutGpuVa', 'D3D12_CPU_DESCRIPTOR_HANDLE': 'PutCpuHandle',
    'D3D12_GPU_DESCRIPTOR_HANDLE': 'PutGpuHandle', 'HANDLE': 'PutHandle', 'HWND': 'PutWindow', 'HMONITOR': 'PutMonitor',
    'GUID': 'PutGuid', 'IID': 'PutGuid', '_GUID': 'PutGuid', 'LUID': 'PutLuid', '_LUID': 'PutLuid',
    'LARGE_INTEGER': 'PutLargeInteger', '_LARGE_INTEGER': 'PutLargeInteger', 'HDC': 'PutHandle',
}
COUNT_NAME = re.compile(r'count|^num_|_num|^[nN]um[A-Z]|Count')


def bare(spelling):
    s = spelling
    for q in ('const ', 'volatile ', 'struct ', 'union ', 'enum '):
        s = s.replace(q, '')
    return s.strip()


def arg_type(t):
    if t.kind == T.POINTER:
        return t.get_pointee()  # keeps typedef names (HANDLE, D3D12_GPU_VIRTUAL_ADDRESS, ...)
    c = t.get_canonical()
    if c.kind in (T.CONSTANTARRAY, T.INCOMPLETEARRAY):
        return c.get_array_element_type()
    if c.kind == T.POINTER:
        return c.get_pointee()
    return None


class Gen:
    def __init__(self, tu):
        self.tu = tu
        self.ifaces = {}
        self.iids = set()
        self.records = {}
        self.record_order = []
        self.type_expr = {}
        self.enums = {}
        self.unwrap = {}
        self.problems = []
        named = {}
        for c in tu.cursor.walk_preorder():
            if c.kind in (K.STRUCT_DECL, K.CLASS_DECL) and c.is_definition() and INTERFACE.match(c.spelling):
                bases = [bare(b.type.spelling) for b in c.get_children() if b.kind == K.CXX_BASE_SPECIFIER]
                methods = [m for m in c.get_children() if m.kind == K.CXX_METHOD and m.is_virtual_method()]
                self.ifaces.setdefault(c.spelling, (bases[0] if bases else None, methods))
            elif c.kind == K.VAR_DECL and c.spelling.startswith('IID_'):
                self.iids.add(c.spelling[4:])
            elif c.kind == K.TYPEDEF_DECL:
                named.setdefault(c.spelling, c)
        self.ifaces = {n: v for n, v in self.ifaces.items() if n in self.iids}
        self.children = {}
        for n, (b, _) in self.ifaces.items():
            self.children.setdefault(b, []).append(n)
        self.family = {}
        for n in self.ifaces:
            leaf = n
            while len(self.children.get(leaf, [])) == 1:
                leaf = self.children[leaf][0]
            if not self.children.get(leaf):
                self.family[n] = leaf
        self.leaves = sorted(set(self.family.values()))
        for n in EXTRA_RECORDS:
            self.rec_fn(named[n].underlying_typedef_type)
        for n in EXTRA_ENUMS:
            self.enum_fn(named[n].underlying_typedef_type)

    def chain(self, name):
        out = []
        while name:
            out.append(name)
            name = self.ifaces[name][0] if name in self.ifaces else None
        return list(reversed(out))

    def kind_of(self, leaf):
        for n in self.chain(leaf):
            if n in self.family:
                return n
        return leaf

    def is_iface(self, t):
        c = t.get_canonical()
        return c.kind == T.RECORD and bare(c.spelling) in self.ifaces

    # Records ----------------------------------------------------------------------------------------------------------
    def rec_name(self, decl):
        if decl.spelling and re.match(r'^\w+$', decl.spelling) and not decl.is_anonymous():
            return decl.spelling
        return 'anon_%d_%d' % (decl.location.line, decl.location.column)

    def rec_fn(self, t, owner=None, field=None):
        decl = t.get_canonical().get_declaration()
        name = self.rec_name(decl)
        if name not in self.records:
            self.records[name] = decl
            self.record_order.append(name)
        if name.startswith('anon_') and name not in self.type_expr:
            if owner is None:
                raise SystemExit(f'anonymous record {name} without an owner')
            self.type_expr[name] = f'decltype((({self.ctype(owner)}*)nullptr)->{field})'
        return name

    def ctype(self, name):
        return self.type_expr.get(name) or self.records[name].type.get_canonical().spelling

    def enum_fn(self, t):
        decl = t.get_canonical().get_declaration()
        self.enums.setdefault(decl.spelling, decl)
        return decl.spelling

    def members(self, decl):
        """Named members, those of anonymous unions/structs included (accessed through decl)."""
        out = []
        for c in decl.get_children():
            if c.kind == K.FIELD_DECL and c.spelling:
                out.append(c)
            elif c.kind in (K.UNION_DECL, K.STRUCT_DECL) and c.is_anonymous():
                out.extend(self.members(c))
        return out

    def union_rule(self, owner, union_members):
        """(discriminant member, {enumerator: union member or None}) restricted to what these headers declare."""
        rule = self.union_rule_any(owner, union_members)
        if rule is None or rule[0] == '@depth':
            return rule
        disc, mapping = rule
        field = next(c for c in owner.get_children() if c.kind == K.FIELD_DECL and c.spelling == disc)
        enumerators = {v.spelling for v in field.type.get_canonical().get_declaration().get_children()}
        names = {m.spelling for m in union_members}
        return disc, {ev: m for ev, m in mapping.items() if ev in enumerators and (m is None or m in names)}

    def union_rule_any(self, owner, union_members):
        name = self.rec_name(owner)
        if name in UNION_RULES:
            return UNION_RULES[name]
        names = [m.spelling for m in union_members]
        for c in owner.get_children():
            if c.kind == K.FIELD_DECL and c.type.get_canonical().kind == T.ENUM:
                mapping = {}
                for v in c.type.get_canonical().get_declaration().get_children():
                    key = v.spelling.replace('_', '').lower()
                    for m in names:
                        if key.endswith(m.replace('_', '').lower()):
                            mapping[v.spelling] = m
                if mapping:
                    return (c.spelling, mapping)
        return None

    # Printing ---------------------------------------------------------------------------------------------------------
    def put(self, t, e, d, owner=None, field=None):
        """Statements appending the value `e` of type t to std::string o; None when t is a pointer it cannot read."""
        sp = bare(t.spelling)
        c = t.get_canonical()
        if sp in NAMED_VALUE:
            return f'{NAMED_VALUE[sp]}(o, {e});'
        if c.kind == T.RECORD and bare(c.spelling) in NAMED_VALUE:
            return f'{NAMED_VALUE[bare(c.spelling)]}(o, {e});'
        if c.kind == T.ENUM:
            return f'E_{self.enum_fn(t)}(o, {e});'
        if c.kind == T.RECORD:
            return f'P_{self.rec_fn(t, owner, field)}(o, {e});'
        if c.kind == T.CONSTANTARRAY:
            el = c.get_array_element_type()
            n = c.get_array_size()
            if el.get_canonical().kind == T.CHAR16:
                return f'PutWString(o, {e}, {n});'
            if el.get_canonical().kind in (T.CHAR_S, T.SCHAR):
                return f'PutString(o, {e}, {n});'
            inner = self.put(el, f'{e}[i{d}]', d + 1)
            return f'o += "["; for (size_t i{d} = 0; i{d} < {n}; ++i{d}) {{ if (i{d}) o += ","; {inner} }} o += "]";'
        if c.kind == T.POINTER:
            if self.is_iface(c.get_pointee()):
                return f'PutObject(o, {e});'
            return None
        return f'Put(o, {e});'

    def put_array(self, el, base, count, d):
        if el.get_canonical().kind == T.POINTER and self.is_iface(el.get_canonical().get_pointee()):
            inner = f'PutObject(o, {base}[i{d}]);'
        else:
            inner = self.put(el, f'{base}[i{d}]', d + 1)
            if inner is None:
                return f'if ({base}) Unsupported("array of {bare(el.spelling)}"); else o += "null";'
        return (f'if (!{base}) o += "null"; else {{ o += "["; for (size_t i{d} = 0; i{d} < (size_t)({count}); ++i{d}) '
                f'{{ if (i{d}) o += ","; {inner} }} o += "]"; }}')

    def field_put(self, owner, f, e, d):
        key = f'{self.rec_name(owner)}.{f.spelling}'
        acc = f'{e}.{f.spelling}'
        c = f.type.get_canonical()
        if c.kind == T.POINTER and not self.is_iface(c.get_pointee()) and bare(f.type.spelling) not in NAMED_VALUE:
            pt = c.get_pointee()
            rule = FIELD_RULES.get(key)
            if rule is None and pt.get_canonical().kind in (T.CHAR_S, T.SCHAR):
                rule = 'cstr'
            if rule is None and pt.get_canonical().kind == T.CHAR16:
                rule = 'wstr'
            if rule is None or rule == 'unsupported':
                return f'if ({acc}) Unsupported("{key}"); else o += "null";'
            if rule == 'cstr':
                return f'PutString(o, {acc}, SIZE_MAX);'
            if rule == 'wstr':
                return f'PutWString(o, {acc}, SIZE_MAX);'
            if rule == 'one':
                return f'if (!{acc}) o += "null"; else {{ {self.put(pt, "(*" + acc + ")", d + 1)} }}'
            kind, arg = rule.split(':', 1)
            if kind == 'bytes':
                return f'PutBytes(o, {acc}, (size_t){e}.{arg});'
            return self.put_array(pt, acc, f'{e}.{arg}', d)
        s = self.put(f.type, acc, d, self.rec_name(owner), f.spelling)
        if s is None:
            return f'if ({acc}) Unsupported("{key}"); else o += "null";'
        return s

    def gen_record(self, name):
        decl = self.records[name]
        body = []
        first = [True]

        def sep():
            s = '' if first[0] else ','
            first[0] = False
            return s

        for c in decl.get_children():
            if c.kind == K.FIELD_DECL and c.spelling:
                body.append(f'o += "{sep()}{c.spelling}="; {self.field_put(decl, c, "v", 1)}')
            elif c.kind == K.STRUCT_DECL and c.is_anonymous():
                for f in self.members(c):
                    body.append(f'o += "{sep()}{f.spelling}="; {self.field_put(decl, f, "v", 1)}')
            elif c.kind == K.UNION_DECL and c.is_anonymous():
                members = self.members(c)
                rule = self.union_rule(decl, members)
                lead = '' if first[0] else ','
                first[0] = False
                if rule is None:
                    self.problems.append(f'{name}: union without a discriminant')
                    body.append(f'Unsupported("{name} union");')
                    continue
                disc, mapping = rule
                by = {m.spelling: m for m in members}
                if disc == '@depth':
                    body.append(f'if (IsDepthStencilFormat(v.Format)) {{ o += "{lead}DepthStencil="; '
                                f'{self.field_put(decl, by["DepthStencil"], "v", 1)} }} '
                                f'else {{ o += "{lead}Color="; {self.field_put(decl, by["Color"], "v", 1)} }}')
                    continue
                cases = []
                for ev, m in mapping.items():
                    if m:
                        cases.append(f'case {ev}: o += "{lead}{m}="; {self.field_put(decl, by[m], "v", 1)} break;')
                    else:
                        cases.append(f'case {ev}: break;')
                body.append(f'switch (v.{disc}) {{ {" ".join(cases)} default: Unsupported("{name} {disc}"); }}')
        return body

    # Unwrapping -------------------------------------------------------------------------------------------------------
    def needs_unwrap(self, t, stack=()):
        c = t.get_canonical()
        if c.kind == T.POINTER:
            return self.is_iface(c.get_pointee())
        if c.kind == T.CONSTANTARRAY:
            return self.needs_unwrap(c.get_array_element_type(), stack)
        if c.kind != T.RECORD:
            return False
        decl = c.get_declaration()
        name = self.rec_name(decl)
        if name in self.unwrap:
            return self.unwrap[name] is not None
        if name in stack:
            return False
        result = False
        for f in self.members(decl):
            fc = f.type.get_canonical()
            if fc.kind == T.POINTER and not self.is_iface(fc.get_pointee()):
                rule = FIELD_RULES.get(f'{name}.{f.spelling}', '')
                if (rule.startswith('array:') or rule == 'one') and self.needs_unwrap(fc.get_pointee(), stack + (name,)):
                    result = True
            elif self.needs_unwrap(f.type, stack + (name,)):
                result = True
        if result:
            self.unwrap[name] = []
            self.rec_fn(t)
        return result

    def unwrap_member(self, owner, f):
        name = self.rec_name(owner)
        fc = f.type.get_canonical()
        if fc.kind == T.POINTER and self.is_iface(fc.get_pointee()):
            return f'out.{f.spelling} = ({f.type.spelling})Unwrap(in.{f.spelling});'
        if fc.kind == T.POINTER:
            rule = FIELD_RULES.get(f'{name}.{f.spelling}', '')
            if rule.startswith('array:') and self.needs_unwrap(fc.get_pointee()):
                return f'out.{f.spelling} = UnwrapArray(in.{f.spelling}, (size_t)in.{rule[6:]}, a);'
            if rule == 'one' and self.needs_unwrap(fc.get_pointee()):
                return f'out.{f.spelling} = UnwrapArray(in.{f.spelling}, 1, a);'
            return None
        if fc.kind == T.RECORD and self.needs_unwrap(fc):
            return f'Unwrap1(in.{f.spelling}, out.{f.spelling}, a);'
        if fc.kind == T.CONSTANTARRAY and self.needs_unwrap(fc):
            return f'for (size_t i = 0; i < {fc.get_array_size()}; ++i) Unwrap1(in.{f.spelling}[i], out.{f.spelling}[i], a);'
        return None

    def gen_unwrap(self, name):
        decl = self.records[name]
        body = []
        for c in decl.get_children():
            if c.kind == K.FIELD_DECL and c.spelling:
                s = self.unwrap_member(decl, c)
                if s:
                    body.append(s)
            elif c.kind == K.STRUCT_DECL and c.is_anonymous():
                for f in self.members(c):
                    s = self.unwrap_member(decl, f)
                    if s:
                        body.append(s)
            elif c.kind == K.UNION_DECL and c.is_anonymous():
                members = self.members(c)
                need = {m.spelling: self.unwrap_member(decl, m) for m in members}
                need = {k: v for k, v in need.items() if v}
                if not need:
                    continue
                rule = self.union_rule(decl, members)
                if rule is None or rule[0] == '@depth':
                    body.append(f'Unsupported("{name} union");')
                    continue
                disc, mapping = rule
                cases = [f'case {ev}: {need[m]} break;' for ev, m in mapping.items() if m in need]
                body.append(f'switch (in.{disc}) {{ {" ".join(cases)} default: break; }}')
        return body

    # Methods ----------------------------------------------------------------------------------------------------------
    def roles(self, iface, m, rules=None):
        key = f'{iface}::{m.spelling}'
        if rules is None:
            rules = METHOD_RULES.get(key, {})
        params = list(m.get_arguments())
        if isinstance(rules, dict):
            unknown = set(rules) - {p.spelling for p in params}
            if unknown:
                raise SystemExit(f'METHOD_RULES {key}: no parameter {", ".join(sorted(unknown))}')
        out = []
        for i, p in enumerate(params):
            name, t = p.spelling, p.type
            c = t.get_canonical()
            if isinstance(rules, dict) and name in rules:
                role, _, arg = rules[name].partition(':')
                out.append((name, t, role, arg))
                continue
            if name == '__ret':
                out.append((name, t, 'ret', ''))
                continue
            if c.kind == T.LVALUEREFERENCE:
                out.append((name, t, 'guid', ''))
                continue
            if bare(t.spelling) in NAMED_VALUE:
                out.append((name, t, 'value', ''))
                continue
            if t.kind == T.POINTER and bare(t.get_pointee().spelling) in NAMED_VALUE:
                out.append((name, t, 'in' if t.get_pointee().is_const_qualified() else 'out', ''))
                continue
            if c.kind == T.POINTER and c.get_pointee().get_canonical().kind == T.POINTER \
                    and c.get_pointee().get_canonical().get_pointee().get_canonical().kind == T.RECORD \
                    and not self.is_iface(c.get_pointee().get_canonical().get_pointee()):
                out.append((name, t, 'out_ref', ''))
                continue
            if c.kind in (T.CONSTANTARRAY, T.INCOMPLETEARRAY):
                out.append((name, t, 'in_array', str(c.get_array_size())))
                continue
            if c.kind != T.POINTER:
                out.append((name, t, 'value', ''))
                continue
            pt = c.get_pointee()
            ptc = pt.get_canonical()
            prev = params[i - 1] if i else None
            is_count = lambda q: q is not None and q.type.get_canonical().kind in (T.UINT, T.ULONG, T.ULONGLONG, T.INT) \
                and COUNT_NAME.search(q.spelling) is not None
            counted = is_count(prev)
            if not counted:
                # The count after the array (IDXGIDevice::QueryResourceResidency(resources, residency, resource_count)).
                later = [q for q in params[i + 1:] if is_count(q)]
                if len(later) == 1:
                    prev, counted = later[0], True
            if self.is_iface(pt):
                out.append((name, t, 'obj_in', ''))
            elif ptc.kind == T.POINTER and self.is_iface(ptc.get_pointee()):
                if pt.is_const_qualified():
                    out.append((name, t, 'obj_array_in', prev.spelling) if counted else (name, t, 'unsupported', ''))
                else:
                    out.append((name, t, 'obj_out', bare(ptc.get_pointee().spelling)))
            elif ptc.kind == T.POINTER and ptc.get_pointee().get_canonical().kind == T.VOID:
                if prev is not None and prev.type.get_canonical().kind == T.LVALUEREFERENCE:
                    out.append((name, t, 'obj_out_iid', prev.spelling))
                else:
                    out.append((name, t, 'unsupported', ''))
            elif ptc.kind in (T.VOID, T.POINTER):
                out.append((name, t, 'unsupported', ''))
            elif ptc.kind == T.CHAR16 and pt.is_const_qualified():
                out.append((name, t, 'wstr', ''))
            elif ptc.kind in (T.CHAR_S, T.SCHAR) and pt.is_const_qualified():
                out.append((name, t, 'cstr', ''))
            elif pt.is_const_qualified():
                out.append((name, t, 'in_array', prev.spelling) if counted else (name, t, 'in', ''))
            else:
                out.append((name, t, 'out', ''))
        if rules == 'unsupported':
            out = [(n, t, 'unsupported', '') for n, t, _, _ in out] or [('(all)', None, 'unsupported', '')]
        return out

    def param_decl(self, p):
        c = p.type.get_canonical()
        if c.kind in (T.CONSTANTARRAY, T.INCOMPLETEARRAY):
            return f'{p.type.spelling.split("[")[0].strip()} *{p.spelling}'
        return f'{p.type.spelling} {p.spelling}'

    def signature(self, iface, m, prefix='I', abi=''):
        params = ', '.join(['Wrapper* self'] + [self.param_decl(p) for p in m.get_arguments()])
        return f'{m.result_type.spelling} {abi}{prefix}_{iface}_{m.spelling}({params})'

    def gen_method(self, iface, m):
        key = f'{iface}::{m.spelling}'
        sig = self.signature(iface, m)
        params = list(m.get_arguments())
        if METHOD_RULES.get(key) == 'special':
            args = ''.join(', ' + p.spelling for p in params)
            return f'{sig} {{ return Special_{iface}_{m.spelling}(self{args}); }}'
        roles = self.roles(iface, m)
        bad = [n for n, _, r, _ in roles if r == 'unsupported']
        if bad:
            self.problems.append(f'{key}: {", ".join(bad)}')
            return f'{sig} {{ Unsupported("{key} ({", ".join(bad)})"); }}'
        pre, post, fwd = [], [], []
        arena = False
        for name, t, role, arg in roles:
            c = t.get_canonical()
            el = arg_type(t)
            if role == 'value':
                pre.append(f'c.arg("{name}"); {self.put(t, name, 1)}')
                fwd.append(name)
            elif role == 'guid':
                pre.append(f'c.arg("{name}"); PutGuid(o, {name});')
                fwd.append(name)
            elif role == 'obj_in':
                pre.append(f'c.arg("{name}"); PutObject(o, {name});')
                fwd.append(f'({t.spelling})Unwrap({name})')
            elif role == 'obj_array_in':
                arena = True
                pre.append(f'c.arg("{name}"); {self.put_array(el, name, arg, 1)}')
                fwd.append(f'UnwrapObjects({name}, (size_t)({arg}), a)')
            elif role in ('in', 'inout', 'out', 'ret'):
                s = self.put(el, f'(*{name})', 2)
                if s is None:
                    self.problems.append(f'{key}: {name}')
                    return f'{sig} {{ Unsupported("{key} ({name})"); }}'
                text = f'if (!{name}) o += "null"; else {{ {s} }}'
                if role in ('in', 'inout'):
                    pre.append(f'c.arg("{name}"); {text}')
                if role in ('inout', 'out'):
                    post.append(f'c.out("{name}"); {text}')
                if role == 'ret':
                    post.append(f'c.out("result"); {text}')
                if role == 'in' and self.needs_unwrap(el):
                    arena = True
                    fwd.append(f'UnwrapArray({name}, 1, a)')
                else:
                    fwd.append(name)
            elif role == 'out_ref':
                rec = c.get_pointee().get_canonical().get_pointee()
                post.append(f'c.out("{name}"); if (!{name} || !*{name}) o += "null"; else {{ {self.put(rec, f"(**{name})", 2)} }}')
                fwd.append(name)
            elif role == 'in_array':
                pre.append(f'c.arg("{name}"); {self.put_array(el, name, arg, 1)}')
                if el.get_canonical().kind == T.POINTER and self.is_iface(el.get_canonical().get_pointee()):
                    arena = True
                    fwd.append(f'UnwrapObjects({name}, (size_t)({arg}), a)')
                elif self.needs_unwrap(el):
                    arena = True
                    fwd.append(f'UnwrapArray({name}, (size_t)({arg}), a)')
                else:
                    fwd.append(name)
            elif role == 'out_array':
                post.append(f'c.out("{name}"); {self.put_array(el, name, arg, 1)}')
                fwd.append(name)
            elif role == 'bytes_in':
                pre.append(f'c.arg("{name}"); PutBytes(o, {name}, (size_t)({arg}));')
                fwd.append(name)
            elif role == 'bytes_out':
                post.append(f'c.out("{name}"); PutBytes(o, {name}, (size_t)({arg}));')
                fwd.append(name)
            elif role == 'wstr':
                pre.append(f'c.arg("{name}"); PutWString(o, {name}, SIZE_MAX);')
                fwd.append(name)
            elif role == 'cstr':
                pre.append(f'c.arg("{name}"); PutString(o, {name}, SIZE_MAX);')
                fwd.append(name)
            elif role == 'obj_out_iid':
                post.append(f'if (ok && {name} && *{name}) *{name} = WrapOutIid(*{name}, {arg}, "{key}"); '
                            f'c.out("{name}"); PutObject(o, {name} ? *{name} : nullptr);')
                fwd.append(name)
            elif role == 'obj_out':
                if arg not in self.family:
                    self.problems.append(f'{key}: {name} returns the shared base {arg}')
                    return f'{sig} {{ Unsupported("{key} ({name}: {arg})"); }}'
                fam = self.leaves.index(self.family[arg])
                post.append(f'if (ok && {name} && *{name}) *{name} = ({c.get_pointee().spelling})WrapOut(*{name}, &kFamilies[{fam}]); '
                            f'c.out("{name}"); PutObject(o, {name} ? *{name} : nullptr);')
                fwd.append(name)
            else:
                raise SystemExit(f'{key}: role {role}')
        rt = m.result_type
        rk = rt.get_canonical().kind
        lines = [f'{sig} {{', f'  Call c(self, "{m.spelling}");', '  std::string& o = c.o;', '  (void)o;']
        if arena:
            lines.append('  Arena a;')
        lines += ['  ' + s for s in pre]
        real = f'static_cast<{iface}*>(self->real)->{m.spelling}({", ".join(fwd)})'
        if rk == T.VOID:
            lines += [f'  {real};', '  const bool ok = true;']
        else:
            lines.append(f'  {rt.spelling} r = {real};')
            lines.append('  const bool ok = SUCCEEDED(r);' if bare(rt.spelling) == 'HRESULT' else '  const bool ok = true;')
        lines.append('  (void)ok;')
        lines += ['  ' + s for s in post]
        if rk != T.VOID and not (roles and roles[0][2] == 'ret'):
            if bare(rt.spelling) == 'HRESULT':
                lines.append('  c.ret(); PutHresult(o, r);')
            else:
                s = self.put(rt, 'r', 1)
                if s is None and rk == T.POINTER and rt.get_canonical().get_pointee().get_canonical().kind == T.RECORD:
                    s = f'if (!r) o += "null"; else {{ {self.put(rt.get_canonical().get_pointee(), "(*r)", 2)} }}'
                if s is None:
                    self.problems.append(f'{key}: returns {rt.spelling}')
                    return f'{sig} {{ Unsupported("{key} (result)"); }}'
                lines.append(f'  c.ret(); {s}')
        lines.append('  c.done();')
        if rk != T.VOID:
            lines.append('  return r;')
        lines.append('}')
        return '\n'.join(lines)

    # Output -----------------------------------------------------------------------------------------------------------
    def generate(self, out_dir):
        methods = {}
        bodies = []
        for leaf in self.leaves:
            for n in self.chain(leaf):
                if n == 'IUnknown':
                    continue
                for m in self.ifaces[n][1]:
                    if (n, m.spelling) not in methods:
                        methods[(n, m.spelling)] = m
                        bodies.append(self.gen_method(n, m))
        rec_bodies = {}
        i = 0
        while i < len(self.record_order):
            name = self.record_order[i]
            rec_bodies[name] = self.gen_record(name)
            self.needs_unwrap(self.records[name].type)
            i += 1
        unwrap_bodies = {}
        while len(unwrap_bodies) < len(self.unwrap):
            for name in list(self.unwrap):
                if name not in unwrap_bodies:
                    unwrap_bodies[name] = self.gen_unwrap(name)
        while i < len(self.record_order):
            name = self.record_order[i]
            rec_bodies[name] = self.gen_record(name)
            i += 1

        hdr = ['// Generated by engine/tools/d3d12/gen_recorder.py from engine/include/tse/d3d12.h. Do not edit.',
               '#pragma once', '#include "recorder_runtime.h"', '', 'namespace tse::d3d12::rec {']
        for name in self.enums:
            hdr.append(f'void E_{name}(std::string& o, {name} v);')
        for name in self.record_order:
            hdr.append(f'void P_{name}(std::string& o, const {self.ctype(name)}& v);')
        for name in unwrap_bodies:
            hdr.append(f'void U_{name}(const {self.ctype(name)}& in, {self.ctype(name)}& out, Arena& a);')
            hdr.append(f'inline void Unwrap1(const {self.ctype(name)}& in, {self.ctype(name)}& out, Arena& a) {{ U_{name}(in, out, a); }}')
        hdr += ['template <class S> const S* UnwrapArray(const S* in, size_t n, Arena& a) {',
                '  if (!in) return nullptr;',
                '  S* out = a.alloc<S>(n);',
                '  for (size_t i = 0; i < n; ++i) Unwrap1(in[i], out[i], a);',
                '  return out;',
                '}']
        for (n, mn), m in methods.items():
            hdr.append(self.signature(n, m) + ';')
        hdr.append('}  // namespace tse::d3d12::rec')
        (out_dir / 'recorder_gen.h').write_text('\n'.join(hdr) + '\n')

        g = ['// Generated by engine/tools/d3d12/gen_recorder.py from engine/include/tse/d3d12.h. Do not edit.',
             '#include "recorder_gen.h"', '', 'namespace tse::d3d12::rec {']
        for name, decl in self.enums.items():
            g.append(f'void E_{name}(std::string& o, {name} v) {{')
            g.append('  switch ((long long)v) {')
            seen = set()
            for v in decl.get_children():
                if v.kind == K.ENUM_CONSTANT_DECL and v.enum_value not in seen:
                    seen.add(v.enum_value)
                    g.append(f'    case {v.enum_value}LL: o += "{v.spelling}"; return;')
            g.append('  }')
            g.append('  PutHex(o, (unsigned long long)v);')
            g.append('}')
        for name in self.record_order:
            g.append(f'void P_{name}(std::string& o, const {self.ctype(name)}& v) {{')
            g.append('  o += "{";')
            g += ['  ' + b for b in rec_bodies[name]]
            g.append('  o += "}";')
            g.append('}')
        for name, body in unwrap_bodies.items():
            g.append(f'void U_{name}(const {self.ctype(name)}& in, {self.ctype(name)}& out, Arena& a) {{')
            g.append('  (void)a;')
            g.append('  out = in;')
            g += ['  ' + b for b in body]
            g.append('}')
        g += bodies
        for leaf in self.leaves:
            ids = ', '.join(f'&IID_{n}' for n in self.chain(leaf))
            g.append(f'static const IID* const kIids_{leaf}[] = {{{ids}, nullptr}};')
        g.append('const Family kFamilies[] = {')
        for i, leaf in enumerate(self.leaves):
            g.append(f'  {{"{self.kind_of(leaf)}", "{leaf}", kIids_{leaf}, {i}}},')
        g.append('};')
        g.append(f'const size_t kFamilyCount = {len(self.leaves)};')
        g.append('const Family* FamilyOf(REFIID iid) {')
        for n, leaf in sorted(self.family.items()):
            g.append(f'  if (iid == IID_{n}) return &kFamilies[{self.leaves.index(leaf)}];')
        g.append('  return nullptr;')
        g.append('}')
        g.append('const char* InterfaceName(REFIID iid) {')
        for n in sorted(self.ifaces):
            g.append(f'  if (iid == IID_{n}) return "{n}";')
        g.append('  return nullptr;')
        g.append('}')
        for leaf in self.leaves:
            slots = []
            for n in self.chain(leaf):
                if n == 'IUnknown':
                    slots += ['(const void*)&QueryInterface', '(const void*)&AddRef', '(const void*)&Release']
                else:
                    slots += [f'(const void*)&I_{n}_{m.spelling}' for m in self.ifaces[n][1]]
            g.append(f'static const void* const kNative_{leaf}[] = {{{", ".join(slots)}}};')
        g.append('static const void* const* const kNativeTables[] = {' + ', '.join(f'kNative_{l}' for l in self.leaves) + '};')
        g.append('}  // namespace tse::d3d12::rec')
        g.append('namespace tse::d3d12 {')
        g.append('const VtableSet& NativeVtables() { static const VtableSet set{rec::kNativeTables}; return set; }')
        g.append('}  // namespace tse::d3d12')
        (out_dir / 'recorder_gen.cpp').write_text('\n'.join(g) + '\n')

        h = ['// Generated by engine/tools/d3d12/gen_recorder.py. Do not edit. Microsoft x64 ABI entry points of the',
             '// recording objects (oracles: Spider-Man2.exe\'s code calls them).',
             '#include "recorder_gen.h"', '', 'namespace tse::d3d12::rec {', '#define MSABI __attribute__((ms_abi))',
             'static HRESULT MSABI M_QueryInterface(Wrapper* self, REFIID iid, void** out) { return QueryInterface(self, iid, out); }',
             'static ULONG MSABI M_AddRef(Wrapper* self) { return AddRef(self); }',
             'static ULONG MSABI M_Release(Wrapper* self) { return Release(self); }']
        for (n, mn), m in methods.items():
            args = ', '.join(['self'] + [p.spelling for p in m.get_arguments()])
            h.append(f'static {self.signature(n, m, "M", "MSABI ")} {{ return I_{n}_{mn}({args}); }}')
        for leaf in self.leaves:
            slots = []
            for n in self.chain(leaf):
                if n == 'IUnknown':
                    slots += ['(const void*)&M_QueryInterface', '(const void*)&M_AddRef', '(const void*)&M_Release']
                else:
                    slots += [f'(const void*)&M_{n}_{m.spelling}' for m in self.ifaces[n][1]]
            h.append(f'static const void* const kMs_{leaf}[] = {{{", ".join(slots)}}};')
        h.append('static const void* const* const kMsTables[] = {' + ', '.join(f'kMs_{l}' for l in self.leaves) + '};')
        h.append('}  // namespace tse::d3d12::rec')
        h.append('namespace tse::d3d12 {')
        h.append('const VtableSet& MsAbiVtables() { static const VtableSet set{rec::kMsTables}; return set; }')
        h.append('}  // namespace tse::d3d12')
        (out_dir / 'recorder_msabi.cpp').write_text('\n'.join(h) + '\n')

        report = [f'{len(self.ifaces)} interfaces, {len(self.leaves)} families, {len(methods)} methods, '
                  f'{len(self.record_order)} records, {len(self.enums)} enums',
                  'Not recorded (stops when called):'] + ['  ' + p for p in self.problems]
        (out_dir / 'recorder_report.txt').write_text('\n'.join(report) + '\n')
        self.generate_passthrough(out_dir, methods, unwrap_bodies)


    # Passthrough ------------------------------------------------------------------------------------------------------
    def pass_mentions_objects(self, t, depth=0):
        """Whether a value of this type can hold an interface pointer (through pointers, arrays and records)."""
        c = t.get_canonical()
        if depth > 6:
            return False
        if c.kind == T.POINTER:
            p = c.get_pointee()
            return self.is_iface(p) or self.pass_mentions_objects(p, depth + 1)
        if c.kind in (T.CONSTANTARRAY, T.INCOMPLETEARRAY):
            return self.pass_mentions_objects(c.get_array_element_type(), depth + 1)
        if c.kind == T.RECORD:
            if self.is_iface(c):
                return False
            return any(self.pass_mentions_objects(f.type, depth + 1) for f in self.members(c.get_declaration()))
        return False

    def gen_pass_method(self, iface, m):
        key = f'{iface}::{m.spelling}'
        params = list(m.get_arguments())
        sig = self.signature(iface, m, 'F', 'MSABI ')
        if key in PASS_SPECIAL:
            args = ''.join(', ' + p.spelling for p in params)
            self.pass_special.append(key)
            return f'static {sig} {{ return Pass_{iface}_{m.spelling}(self{args}); }}'
        rule = METHOD_RULES.get(key, {})
        roles = self.roles(iface, m, rule if isinstance(rule, dict) else {})
        post, fwd = [], []
        arena = False
        for name, t, role, arg in roles:
            c = t.get_canonical()
            el = arg_type(t)
            if role == 'obj_in':
                fwd.append(f'({t.spelling})Unwrap({name})')
            elif role == 'obj_array_in':
                arena = True
                fwd.append(f'UnwrapObjects({name}, (size_t)({arg}), a)')
            elif role == 'in' and self.needs_unwrap(el):
                arena = True
                fwd.append(f'UnwrapArray({name}, 1, a)')
            elif role == 'in_array' and el.get_canonical().kind == T.POINTER and self.is_iface(el.get_canonical().get_pointee()):
                arena = True
                fwd.append(f'UnwrapObjects({name}, (size_t)({arg}), a)')
            elif role == 'in_array' and self.needs_unwrap(el):
                arena = True
                fwd.append(f'UnwrapArray({name}, (size_t)({arg}), a)')
            elif role == 'obj_out_iid':
                post.append(f'if (ok && {name} && *{name}) *{name} = WrapOutIid(*{name}, {arg}, "{key}");')
                fwd.append(name)
            elif role == 'obj_out':
                if arg not in self.family:
                    self.pass_problems.append(f'{key}: {name} returns the shared base {arg}')
                    return f'static {sig} {{ Unsupported("{key} ({name}: {arg})"); }}'
                fam = self.leaves.index(self.family[arg])
                post.append(f'if (ok && {name} && *{name}) *{name} = ({c.get_pointee().spelling})WrapOut(*{name}, &kFamilies[{fam}]);')
                fwd.append(name)
            elif role == 'unsupported' or role in ('in', 'inout', 'in_array'):
                if self.pass_mentions_objects(t):
                    self.pass_problems.append(f'{key}: {name}')
                    return f'static {sig} {{ Unsupported("{key} ({name}: objects inside)"); }}'
                fwd.append(name)
            else:
                fwd.append(name)
        rt = m.result_type
        rk = rt.get_canonical().kind
        if rk == T.POINTER and self.is_iface(rt.get_canonical().get_pointee()):
            self.pass_problems.append(f'{key}: returns {rt.spelling}')
            return f'static {sig} {{ Unsupported("{key} (result)"); }}'
        lines = [f'static {sig} {{']
        if arena:
            lines.append('  Arena a;')
        real = f'static_cast<{iface}*>(self->real)->{m.spelling}({", ".join(fwd)})'
        if rk == T.VOID:
            lines.append(f'  {real};')
        else:
            lines.append(f'  {rt.spelling} r = {real};')
        if post:
            lines.append('  const bool ok = SUCCEEDED(r);' if bare(rt.spelling) == 'HRESULT' else '  const bool ok = true;')
            lines += ['  ' + p for p in post]
        if rk != T.VOID:
            lines.append('  return r;')
        lines.append('}')
        return '\n'.join(lines)

    def generate_passthrough(self, out_dir, methods, unwrap_bodies):
        self.pass_problems, self.pass_special = [], []
        g = ['// Generated by engine/tools/d3d12/gen_recorder.py from engine/include/tse/d3d12.h. Do not edit. The',
             '// passthrough objects (tse::d3d12::MsAbiPassthrough): every method forwards by slot to the real object.',
             '#include "passthrough_runtime.h"', '', 'namespace tse::d3d12::pass {', '#define MSABI __attribute__((ms_abi))']
        bodies = [self.gen_pass_method(n, m) for (n, mn), m in methods.items()]
        unwrap_bodies = dict(unwrap_bodies)
        while len(unwrap_bodies) < len(self.unwrap):
            for name in list(self.unwrap):
                if name not in unwrap_bodies:
                    unwrap_bodies[name] = self.gen_unwrap(name)
        for name in unwrap_bodies:
            g.append(f'void U_{name}(const {self.ctype(name)}& in, {self.ctype(name)}& out, Arena& a);')
            g.append(f'inline void Unwrap1(const {self.ctype(name)}& in, {self.ctype(name)}& out, Arena& a) {{ U_{name}(in, out, a); }}')
        g += ['template <class S> const S* UnwrapArray(const S* in, size_t n, Arena& a) {',
              '  if (!in) return nullptr;', '  S* out = a.alloc<S>(n);',
              '  for (size_t i = 0; i < n; ++i) Unwrap1(in[i], out[i], a);', '  return out;', '}']
        for name, body in unwrap_bodies.items():
            g.append(f'void U_{name}(const {self.ctype(name)}& in, {self.ctype(name)}& out, Arena& a) {{')
            g.append('  (void)a;')
            g.append('  out = in;')
            g += ['  ' + b for b in body]
            g.append('}')
        for leaf in self.leaves:
            ids = ', '.join(f'&IID_{n}' for n in self.chain(leaf))
            g.append(f'static const IID* const kIids_{leaf}[] = {{{ids}, nullptr}};')
        g.append('const Family kFamilies[] = {')
        for i, leaf in enumerate(self.leaves):
            g.append(f'  {{"{leaf}", kIids_{leaf}, {i}}},')
        g.append('};')
        g.append('const Family* FamilyOf(REFIID iid) {')
        for n, leaf in sorted(self.family.items()):
            g.append(f'  if (iid == IID_{n}) return &kFamilies[{self.leaves.index(leaf)}];')
        g.append('  return nullptr;')
        g.append('}')
        g.append('static HRESULT MSABI F_QueryInterface(Wrapper* self, REFIID iid, void** out) { return QueryInterface(self, iid, out); }')
        g.append('static ULONG MSABI F_AddRef(Wrapper* self) { return AddRef(self); }')
        g.append('static ULONG MSABI F_Release(Wrapper* self) { return Release(self); }')
        g += bodies
        for leaf in self.leaves:
            slots = []
            for n in self.chain(leaf):
                if n == 'IUnknown':
                    slots += ['(const void*)&F_QueryInterface', '(const void*)&F_AddRef', '(const void*)&F_Release']
                else:
                    slots += [f'(const void*)&F_{n}_{m.spelling}' for m in self.ifaces[n][1]]
            g.append(f'static const void* const kPass_{leaf}[] = {{{", ".join(slots)}}};')
        g.append('const void* const* const kTables[] = {' + ', '.join(f'kPass_{l}' for l in self.leaves) + '};')
        g.append('}  // namespace tse::d3d12::pass')
        (out_dir / 'passthrough_gen.cpp').write_text('\n'.join(g) + '\n')
        report = [f'{len(methods)} methods forwarded, {len(self.leaves)} families',
                  'Handwritten (src/d3d12/passthrough.cpp): ' + ', '.join(self.pass_special),
                  'Not forwarded (stops when called):'] + ['  ' + p for p in self.pass_problems]
        (out_dir / 'passthrough_report.txt').write_text('\n'.join(report) + '\n')


def main():
    out_dir = Path(sys.argv[1])
    args = ['-x', 'c++', '-std=c++20'] + sys.argv[3:]
    tu = ci.Index.create().parse(sys.argv[2], args=args)
    errors = [d for d in tu.diagnostics if d.severity >= ci.Diagnostic.Error]
    if errors:
        raise SystemExit('\n'.join(str(d) for d in errors))
    out_dir.mkdir(parents=True, exist_ok=True)
    Gen(tu).generate(out_dir)


if __name__ == '__main__':
    main()
