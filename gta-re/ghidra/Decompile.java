// Decompile functions by RVA without whole-program analysis.
// Args: <outdir> <names.tsv> <rva[:end]> ...   (rva = hex function start; end optional, from .pdata)
// For each function: disassemble, create the function (and functions for its direct call targets so
// calls get signatures), apply names from names.tsv, decompile to <outdir>/<rva>.c.
// @category trevorswing

import java.io.*;
import java.nio.file.*;
import java.util.*;

import ghidra.app.cmd.disassemble.DisassembleCommand;
import ghidra.app.decompiler.*;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;

public class Decompile extends GhidraScript {
    private long base;

    private Address addr(long rva) {
        return currentProgram.getAddressFactory().getDefaultAddressSpace().getAddress(base + rva);
    }

    private Function ensureFunction(Address a) throws Exception {
        Function f = getFunctionAt(a);
        if (f != null) return f;
        if (getInstructionAt(a) == null) {
            DisassembleCommand cmd = new DisassembleCommand(a, null, true);
            cmd.applyTo(currentProgram, monitor);
        }
        f = createFunction(a, null);
        return f;
    }

    @Override
    public void run() throws Exception {
        String[] args = getScriptArgs();
        base = currentProgram.getImageBase().getOffset();
        Path out = Paths.get(args[0]);
        Files.createDirectories(out);
        SymbolTable st = currentProgram.getSymbolTable();
        for (String line : Files.readAllLines(Paths.get(args[1]))) {
            if (line.startsWith("#") || line.isBlank()) continue;
            String[] p = line.split("\t");
            Address a = addr(Long.parseLong(p[0], 16));
            String name = p[1].replaceAll("[^A-Za-z0-9_:~]", "_");
            Symbol s = st.getPrimarySymbol(a);
            if (s == null || !s.getName().equals(name)) {
                try { st.createLabel(a, name, SourceType.USER_DEFINED).setPrimary(); } catch (Exception e) { }
            }
        }
        List<Function> funcs = new ArrayList<>();
        for (int i = 2; i < args.length; i++) {
            long rva = Long.parseLong(args[i].split(":")[0], 16);
            Function f = ensureFunction(addr(rva));
            if (f == null) { println("could not create function at " + args[i]); continue; }
            funcs.add(f);
            for (Instruction ins : currentProgram.getListing().getInstructions(f.getBody(), true)) {
                if (!ins.getFlowType().isCall()) continue;
                for (Address t : ins.getFlows()) ensureFunction(t);
            }
        }
        DecompInterface di = new DecompInterface();
        DecompileOptions opts = new DecompileOptions();
        di.setOptions(opts);
        di.toggleCCode(true);
        di.openProgram(currentProgram);
        for (Function f : funcs) {
            DecompileResults r = di.decompileFunction(f, 180, monitor);
            long rva = f.getEntryPoint().getOffset() - base;
            String text = r.decompileCompleted() ? r.getDecompiledFunction().getC() : ("// failed: " + r.getErrorMessage());
            Files.writeString(out.resolve(String.format("%x.c", rva)),
                String.format("// %s RVA 0x%x VA 0x%x\n", f.getName(), rva, f.getEntryPoint().getOffset()) + text);
            println(String.format("decompiled %x %s", rva, f.getName()));
        }
        di.dispose();
    }
}
