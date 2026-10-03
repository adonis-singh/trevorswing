"""Exercise the production instruction emitter with the four real REP STOS encodings."""
import importlib.util
from pathlib import Path
import sys
import types

root = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location("lift", root / "engine/tools/lift.py")
lift = importlib.util.module_from_spec(spec)
spec.loader.exec_module(lift)
decoder = lift.capstone.Cs(lift.capstone.CS_ARCH_X86, lift.capstone.CS_MODE_64)
decoder.detail = True
output = []
for suffix, encoding in (("b", "f3aa"), ("w", "f366ab"), ("d", "f3ab"), ("q", "f348ab")):
    instruction = next(decoder.disasm(bytes.fromhex(encoding), lift.BASE + 0x4dc0ebb))
    assert instruction.mnemonic == "rep stos" + suffix
    emitter = lift.Lifter.__new__(lift.Lifter)
    emitter.prog = types.SimpleNamespace(pause=None)
    emitter.out = []
    emitter.one(instruction)
    output.append("inline void stos" + suffix + "(State& state) { auto* g=state.g.data();\n" + "\n".join(emitter.out) + "\n}")
Path(sys.argv[1]).write_text("\n".join(output) + "\n")
