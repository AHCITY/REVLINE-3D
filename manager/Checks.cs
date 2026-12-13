using System;
using System.IO;
using System.IO.Compression;
using System.Linq;
namespace Revline {
internal static class Checks {
    static StreamWriter log;
    static void Assert(bool pass,string label) {
        log.WriteLine((pass?"PASS ":"FAIL ")+label);log.Flush();
        if(!pass)throw new Exception(label);
    }
    static bool Reject(Action fn) {try{fn();return false;}catch(Exception){return true;}}
    internal static int Run(string dir,string game) {
        Directory.CreateDirectory(dir);
        using(log=File.CreateText(Path.Combine(dir,"test.txt"))) {
            var l=new Library(Path.Combine(dir,"test-"+Guid.NewGuid().ToString("N")),game);
            l.Init();Assert(l.Items.Count==5&&l.Active.Count==0,"bundled library isolated");
            l.Toggle(l.Get("prism.bay"));
            Assert(Reject(()=>l.Toggle(l.Get("northline")))&&l.Active.SequenceEqual(new[]{"prism.bay"}),"conflicting highways blocked");
            var ini=Path.Combine(dir,"more.ini");
            File.WriteAllText(ini,"api=1\nid=more\nversion=1.0\nrequires=amber.dials\nnight=0.7\n");
            l.Commit(l.Stage(ini,l.Temp()));l.Toggle(l.Get("more"));
            Assert(l.Active.IndexOf("more")>l.Active.IndexOf("amber.dials")&&Reject(()=>l.Toggle(l.Get("amber.dials"))),"dependency order and dependent guard");
            File.WriteAllText(ini,"api=1\nid=more\nversion=2\nrequires=missing\n");
            Assert(Reject(()=>l.Commit(l.Stage(ini,l.Temp())))&&l.Get("more").Version=="1.0","invalid enabled update restored");
            File.WriteAllText(ini,"api=1\nid=more\nversion=2\nrequires=amber.dials\nnight=0.6\n");
            l.Commit(l.Stage(ini,l.Temp()));l.Load();
            Assert(l.Active.Contains("more")&&l.Get("more").Version=="2","update and persistent activation");
            l.Remove(l.Get("more"));Assert(l.Get("more")==null&&!l.Active.Contains("more"),"removal");
            string zip=Path.Combine(l.Home,"test.zip");
            ZipFile.CreateFromDirectory(Path.Combine(l.Stock,"sprint.gt"),zip,CompressionLevel.Fastest,true);
            l.Commit(l.Stage(zip,l.Temp()));Assert(l.Get("sprint.gt")!=null,"ZIP import");
            var obj=l.Stage(Path.Combine(l.Stock,"sprint.gt","sprint.obj"),l.Temp());
            Assert(obj.First().Kind=="Car","standalone OBJ");
            File.WriteAllText(ini,"api=1\nid=invalid\nversion=2\ngrip=-2\n");
            Assert(Reject(()=>l.Stage(ini,l.Temp())),"invalid parameter blocked");
            using(var z=ZipFile.Open(Path.Combine(l.Home,"bad.zip"),ZipArchiveMode.Create)) z.CreateEntry("../mod.ini");
            Assert(Reject(()=>l.Stage(Path.Combine(l.Home,"bad.zip"),l.Temp())),"ZIP traversal blocked");
            foreach(var p in l.Items)Assert(new FileInfo(l.Preview(p.Id)).Length>5000,"in-game preview "+p.Id);
            Manager.Snapshot(l,Path.Combine(dir,"manager.png"));Assert(true,"window rendering");
            return 0;
        }
    }
}
}