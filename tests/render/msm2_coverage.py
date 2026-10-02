"""Writes a block-coverage copy of a lifted MSM2 compute shader for its differential test: every `{` line that opens a
block in main gets `imageStore(g_Coverage, k, 1)` (an R32_UINT storage texel buffer at set 6 binding 0), k counted
in source order, and a header with the block count and each block's line in the lifted source.

Usage: msm2_coverage.py <in.comp> <out.comp> <out.h>
"""
import sys

src = open(sys.argv[1]).read().splitlines()
out, lines, in_main = [], [], False
for n, line in enumerate(src, 1):
    if line.startswith("void main()"):
        in_main = True
        out.append("layout(set = 6, binding = 0, r32ui) uniform writeonly uimageBuffer g_Coverage;")
    out.append(line)
    if in_main and line.strip() == "{":
        out.append(f"imageStore(g_Coverage, {len(lines)}, uvec4(1u));")
        lines.append(n)
open(sys.argv[2], "w").write("\n".join(out) + "\n")
open(sys.argv[3], "w").write(f"constexpr uint32_t kBlocks = {len(lines)};\n"
                             f"constexpr uint32_t kBlockLines[kBlocks] = {{{', '.join(map(str, lines))}}};\n")
