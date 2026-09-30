// psoxml <file.ymt|.pso>: GTA PSO metadata to XML on stdout (CodeWalker's PsoXml).
using System;
using System.IO;
using CodeWalker.GameFiles;

class Program
{
    static void Main(string[] args)
    {
        var pso = new PsoFile();
        pso.Load(File.ReadAllBytes(args[0]));
        Console.Write(PsoXml.GetXml(pso));
    }
}
