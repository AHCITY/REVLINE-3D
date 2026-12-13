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
            l.Init();Assert(new[]{"amber.dials","sprint.gt","lightweight"}.All(id=>l.Get(id)!=null)&&l.Active.Count==0,"bundled library isolated");
            if(l.Get("prism.bay")!=null){l.Toggle(l.Get("prism.bay"));
            Assert(Reject(()=>l.Toggle(l.Get("northline")))&&l.Active.SequenceEqual(new[]{"prism.bay"}),"conflicting highways blocked");}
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
            foreach(var p in l.Items)Assert(new FileInfo(l.Preview(p.Id)).Length>5000,"preview "+p.Id);
            var images=Path.Combine(l.Home,"images");Directory.CreateDirectory(images);
            using(var tall=new System.Drawing.Bitmap(600,900)) {using(var g=System.Drawing.Graphics.FromImage(tall))g.Clear(System.Drawing.Color.SlateGray);
                tall.Save(Path.Combine(images,"tall.png"),System.Drawing.Imaging.ImageFormat.Png);}
            File.Copy(l.Preview("sprint.gt"),Path.Combine(images,"wide.jpg"));
            File.Copy(Path.Combine(images,"tall.png"),Path.Combine(images,"badge.png"));
            var meta=Path.Combine(images,"photo.ini");
            var text="api=1\nid=photo\nversion=1.0\nname=Pier\nauthor=AHCITY\nx.type=Weather\nx.min_version=1.6.0\n"+
                "x.website=https://example.org\nx.summary=Evening\nx.description=Cool\\nBlue\nx.previews=wide.jpg,tall.png,missing.jpg\nx.icon=badge.png\nx.cover=tall.png\n";
            File.WriteAllText(meta,text);
            l.Commit(l.Stage(meta,l.Temp()));
            var photo=l.Get("photo");
            Assert(photo.Previews.SequenceEqual(new[]{"tall.png","wide.jpg","missing.jpg"})&&photo.Kind=="Weather"&&photo.Summary=="Evening"&&
                photo.Description=="Cool"+Environment.NewLine+"Blue"&&photo.Author=="AHCITY"&&photo.Compatibility=="Revline 1.6.0+","ordered cover and manifest details");
            using(var badge=System.Drawing.Image.FromFile(l.Thumbnail("photo")))Assert(badge.Width==128&&badge.Height==192&&l.Thumbnail("photo").EndsWith(".png"),"custom icon");
            string thumb=l.Preview("photo",0,192);
            var modified=File.GetLastWriteTimeUtc(thumb);
            using(var image=System.Drawing.Image.FromFile(thumb))Assert(image.Width==128&&image.Height==192,"portrait ratio preserved");
            Assert(l.Preview("photo",0,192)==thumb&&File.GetLastWriteTimeUtc(thumb)==modified,"thumbnail cache hit");
            using(var image=System.Drawing.Image.FromFile(l.Preview("photo",1)))Assert(image.Width>image.Height,"landscape alternate preview");
            Assert(new FileInfo(l.Preview("photo",2)).Length>5000,"missing image falls back to game");
            File.WriteAllText(Path.Combine(photo.Folder,"wide.jpg"),"corrupt");
            Assert(l.Preview("photo",1)==l.Preview("photo",2),"invalid image falls back to game");
            l.Remove(photo);
            File.WriteAllText(meta,text.Replace("tall.png","../x.png"));
            Assert(Reject(()=>l.Stage(meta,l.Temp())),"preview path traversal blocked");
            File.WriteAllText(meta,text.Replace("https://example.org","file:///bad"));
            Assert(Reject(()=>l.Stage(meta,l.Temp())),"unsafe external link blocked");
            File.WriteAllText(meta,text);
            File.Move(meta,Path.Combine(images,"mod.ini"));
            string archive=Path.Combine(l.Home,"gallery.zip");
            ZipFile.CreateFromDirectory(images,archive);
            l.Commit(l.Stage(archive,l.Temp()));
            Assert(File.Exists(Path.Combine(l.Get("photo").Folder,"tall.png")),"gallery ZIP install");
            File.Copy(l.Preview("sprint.gt"),Path.Combine(l.Get("photo").Folder,"wide.jpg"),true);
            Manager.Snapshot(l,Path.Combine(dir,"manager.png"));Assert(true,"window rendering");
            return 0;
        }
    }
}
}
