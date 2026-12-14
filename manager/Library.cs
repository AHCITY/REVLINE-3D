using System;
using System.IO;
using System.IO.Compression;
using System.Text;
using System.Text.RegularExpressions;
using System.Linq;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;

[assembly: System.Reflection.AssemblyVersion("1.8.0.0")]
[assembly: System.Reflection.AssemblyFileVersion("1.8.0.0")]
namespace Revline {
internal sealed class Package {
    internal string Id,Title,Version,Author,Kind,Folder,Problem="";
    internal string Summary="",Description="",Website="",Compatibility="API 1",License="",PreviewFolder="";
    internal string IconFile="";
    internal IEnumerable<string> Images {get{return IconFile==""?Previews:Previews.Union(new[]{IconFile},StringComparer.OrdinalIgnoreCase);}}
    internal string[] Previews=new string[0];
    internal string[] Needs;
    internal HashSet<string> Claims=new HashSet<string>();
    internal List<string> Info=new List<string>();
    internal static bool Token(string s) {
        return Regex.IsMatch(s,@"^[a-z0-9][a-z0-9._-]{0,63}$")&&!s.EndsWith(".")&&
            !Regex.IsMatch(s,@"^(con|aux|prn|nul|com[0-9]|lpt[0-9])(\.|$)");
    }
    internal Package(string path,string error) {
        Id=Title=Path.GetFileName(path);Folder=path;Problem=error;Version="?";Author="Invalid manifest";
        Kind="Unavailable";Needs=new string[0];
    }
    internal Package(string path) {
        Folder=PreviewFolder=path;
        string ini=Path.Combine(path,"mod.ini");
        if(!File.Exists(ini)||new FileInfo(ini).Length>65536) throw new Exception("Missing or oversized mod.ini");
        var map=new Dictionary<string,string>();
        int stages=0,props=0;
        foreach(string line in File.ReadLines(ini)) {
            string s=line.Trim();int split=s.IndexOf('=');
            if(split<1||s.StartsWith("#")||s.StartsWith(";"))continue;
            string k=s.Substring(0,split).Trim(),v=s.Substring(split+1).Trim();
            map[k]=v;
            if(k=="stage")stages++;
            if(k=="prop")props++;
            if(k=="stage"||k=="route") Claims.Add("map");
            else if(!new[]{"api","id","name","version","author","license","requires","car","widget","prop"}.Contains(k)&&!k.StartsWith("x."))Claims.Add(k);
            if(new[]{"fps_limit","draw_scale","power","grip","rain","night","traffic_density"}.Contains(k))
                Info.Add(k.Replace('_',' ')+"  "+v);
        }
        if(!map.TryGetValue("id",out Id)||!Token(Id))throw new Exception("Invalid package ID.");
        Title=map.ContainsKey("name")?map["name"]:Id;
        Author=map.ContainsKey("author")?map["author"]:"Local package";
        Version=map.ContainsKey("version")?map["version"]:"?";
        Needs=map.ContainsKey("requires")?map["requires"].Split(',').Select(x=>x.Trim()).ToArray():new string[0];
        Kind=Claims.Contains("map")?"Highway":map.ContainsKey("car")||map.ContainsKey("player")?"Car":
             map.ContainsKey("widget")||map.ContainsKey("accent")||map.Keys.Any(k=>k.StartsWith("dial_"))?"Instruments":
             map.ContainsKey("fps_limit")||map.ContainsKey("draw_scale")?"Performance":
             map.Keys.Any(k=>k.StartsWith("traffic"))?"Traffic":"Environment";
        Func<string,string> field=k=>map.ContainsKey(k)?map[k]:"";
        if(field("x.type")!="")Kind=field("x.type");
        Summary=field("x.summary");
        Description=field("x.description").Replace("\\n",Environment.NewLine);
        License=field("license");
        if(Kind.Length>42||Summary.Length>240||Description.Length>4000)throw new Exception("Catalogue text is too long.");
        if(field("x.min_version")!="")Compatibility="Revline "+field("x.min_version")+"+";
        var url=field("x.website");
        Uri link;
        if(url.Length>0) {
            if(url.Length>1024||!Uri.TryCreate(url,UriKind.Absolute,out link)||link.Scheme!="https"||
                link.UserInfo.Length>0||link.Host.Length==0||url.Contains("\\"))throw new Exception("Use an HTTPS website URL.");
            Website=link.AbsoluteUri;
        }
        var gallery=new List<string>();
        IconFile=field("x.icon");
        if(IconFile!=""&&(!Token(IconFile.ToLowerInvariant())||!Gallery.IsImage(IconFile)))throw new Exception("Invalid icon filename.");
        if(field("x.cover")!="")gallery.Add(field("x.cover"));
        if(field("x.previews")!="")gallery.AddRange(field("x.previews").Split(',').Select(f=>f.Trim()));
        foreach(string f in gallery)if(!Token(f.ToLowerInvariant())||!Gallery.IsImage(f))throw new Exception("Invalid preview filename.");
        Previews=gallery.Distinct(StringComparer.OrdinalIgnoreCase).ToArray();
        if(Previews.Length>12)throw new Exception("At most 12 preview images per package.");
        if(stages>0)Info.Insert(0,stages+" districts");
        if(props>0)Info.Insert(1>Info.Count?0:1,props+" landmarks");
        if(map.ContainsKey("car"))Info.Insert(0,map["car"].Split(',')[0]+" in Garage");
    }
    // Older installs seeded the same examples once. Read their new catalogue
    // in memory, preserving the installed package and any local edits.
    internal void MatchExample(string stock) {
        if(IconFile!=""||Previews.Length!=0||Summary!=""||Website!="")return;
        string sample=Path.Combine(stock,Id);
        var manifest=Path.Combine(sample,"mod.ini");
        if(!File.Exists(manifest)||new FileInfo(manifest).Length>65536)return;
        var installed=File.ReadAllLines(Path.Combine(Folder,"mod.ini")).Where(x=>!x.StartsWith("x.description="));
        if(!installed.SequenceEqual(File.ReadLines(manifest).Where(x=>!x.StartsWith("x."))))return;
        var factory=new Package(sample);
        Summary=factory.Summary;if(Description=="")Description=factory.Description;Website=factory.Website;
        PreviewFolder=sample;Previews=factory.Previews;
    }
}

internal sealed class Library {
    internal readonly string Home,Root,Game,Cache;
    internal readonly List<Package> Items=new List<Package>();
    internal readonly List<string> Active=new List<string>();
    string Order {get{return Path.Combine(Root,"enabled.txt");}}
    internal string Stock {get{return Path.Combine(Path.GetDirectoryName(Game),"mods");}}
    static string Q(string path){return "\""+path+"\"";}
    internal Library(string home,string game) {
        Home=home;Game=game;Root=Path.Combine(Home,"Packages");Cache=Path.Combine(Home,"Previews");
        if(!File.Exists(Game)) throw new Exception("Put RevlineManager.exe beside Revline.exe.");
        Directory.CreateDirectory(Root);Directory.CreateDirectory(Cache);
        Directory.CreateDirectory(Path.Combine(home,"Archive"));
    }
    static void CheckPath(string path) {
        if((File.GetAttributes(path)&FileAttributes.ReparsePoint)!=0)throw new Exception("Linked files and folders are unsupported.");
    }
    static bool Allowed(string name) {
        return Regex.IsMatch(name,@"^[a-zA-Z0-9._ -]{1,90}\.(ini|obj|txt|md|jpe?g|png|bmp)$",RegexOptions.IgnoreCase)
             &&!name.StartsWith(".")&&!Regex.IsMatch(name,@"^(con|aux|prn|nul|com[0-9]|lpt[0-9])\.",RegexOptions.IgnoreCase);
    }
    static void Copy(string source,string target) {
        CheckPath(source);
        if(new FileInfo(source).Length>(Gallery.IsImage(source)?Gallery.ImageLimit:2097152))
            throw new Exception("Images may use 12 MiB and other files 2 MiB each.");
        File.Copy(source,target);
    }
    static void Unpack(string file,string output) {
        if(new FileInfo(file).Length>33554432)throw new Exception("ZIP exceeds 32 MiB.");
        using(var zip=ZipFile.OpenRead(file)) {
            if(zip.Entries.Count>512)throw new Exception("Too many ZIP entries.");
            long total=0;byte[] buffer=new byte[32768];
            foreach(var entry in zip.Entries) {
                string path=entry.FullName.Replace('\\','/');
                var pieces=path.TrimEnd('/').Split('/');
                if(pieces.Length>8||pieces.Any(p=>p=="."||p==".."||!Regex.IsMatch(p,@"^[a-zA-Z0-9_ -][a-zA-Z0-9._ -]{0,89}$")||p.EndsWith(".")||p.EndsWith(" ")))
                    throw new Exception("Unsafe ZIP path. Use a regular package folder.");
                if(path.EndsWith("/")||!Allowed(pieces.Last())) continue;
                var target=Path.Combine(output,path);
                Directory.CreateDirectory(Path.GetDirectoryName(target));
                long size=0;
                using(var src=entry.Open())using(var dst=new FileStream(target,FileMode.CreateNew)) {
                    int read;
                    while((read=src.Read(buffer,0,buffer.Length))>0) {
                        size+=read;total+=read;
                        if(size>(Gallery.IsImage(path)?Gallery.ImageLimit:2097152)||total>33554432)throw new Exception("Archive expansion limit exceeded.");
                        dst.Write(buffer,0,read);
                    }
                }
            }
        }
    }
    // Descriptor-only imports and standalone vehicle body meshes share the package pipeline.
    static void MakeCar(string file,string target) {
        Copy(file,Path.Combine(target,"body.obj"));
        float w=0,f=0,r=0;
        foreach(var line in File.ReadLines(Path.Combine(target,"body.obj"))) {
            string[] v=line.Trim().Split(new[]{' ','\t'},StringSplitOptions.RemoveEmptyEntries);
            if(v.Length<4||v[0]!="v") continue;
            float x=float.Parse(v[1],CultureInfo.InvariantCulture),z=float.Parse(v[3],CultureInfo.InvariantCulture);
            w=Math.Max(w,Math.Abs(x));f=Math.Max(f,-z);r=Math.Max(r,z);
        }
        string id="local."+Regex.Replace(Path.GetFileNameWithoutExtension(file).ToLowerInvariant(),"[^a-z0-9_-]","-");
        if(id.Length>25)id=id.Substring(0,25);
        string title=id.Substring(6).Replace('-',' ');
        File.WriteAllText(Path.Combine(target,"mod.ini"),string.Format(CultureInfo.InvariantCulture,
            "api=1\nid={0}\nversion=1.0\nname={1}\ncar={1},body.obj,{2:F4},{3:F4},0.33,{4:F3},{4:F3},{5:F3},0.55,0.6\n",
            id,title,2*w,f+r,(f+r)*.30,w*.88),Encoding.ASCII);
    }
    static void Find(string dir,List<string> folders,int depth,ref int entries) {
        CheckPath(dir);
        if(depth>7||++entries>350)throw new Exception("Select a smaller folder.");
        if(File.Exists(Path.Combine(dir,"mod.ini"))) {folders.Add(dir);return;}
        foreach(var child in Directory.EnumerateDirectories(dir))Find(child,folders,depth+1,ref entries);
    }
    internal Package[] Stage(string source,string temp) {
        Directory.CreateDirectory(temp);CheckPath(source);
        var found=new List<string>();int entries=0;
        if(Directory.Exists(source))Find(source,found,0,ref entries);
        else {
            string inbox=Path.Combine(temp,"_in");Directory.CreateDirectory(inbox);
            switch(Path.GetExtension(source).ToLowerInvariant()) {
                case ".zip": Unpack(source,inbox);Find(inbox,found,0,ref entries);break;
                case ".obj": MakeCar(source,inbox);found.Add(inbox);break;
                case ".ini":
                    if(Path.GetFileName(source).ToLowerInvariant()=="mod.ini")found.Add(Path.GetDirectoryName(source));
                    else {
                        Copy(source,Path.Combine(inbox,"mod.ini"));
                        foreach(var name in new Package(inbox).Images){
                            var pic=Path.Combine(Path.GetDirectoryName(source),name);
                            if(File.Exists(pic))Copy(pic,Path.Combine(inbox,name));
                        }
                        foreach(var l in File.ReadLines(source)) {
                            if(!Regex.IsMatch(l,@"^\s*(player|car|prop|traffic\.[0-5])\s*="))continue;
                            var fields=l.Split('=')[1].Split(',');
                            var name=fields[l.TrimStart().StartsWith("prop")?0:1].Trim();
                            if(!Package.Token(name)||!name.EndsWith(".obj"))throw new Exception("Invalid mesh name.");
                            if(!File.Exists(Path.Combine(inbox,name)))Copy(Path.Combine(Path.GetDirectoryName(source),name),Path.Combine(inbox,name));
                        }
                        found.Add(inbox);
                    }
                    break;
                default: throw new Exception("Choose a Revline ZIP, package folder, INI or OBJ.");
            }
        }
        if(found.Count==0||found.Count>32)throw new Exception("Choose a folder or ZIP with 1–32 mod.ini packages.");
        var staged=new List<Package>();long size=0;
        foreach(var dir in found) {
            CheckPath(Path.Combine(dir,"mod.ini"));
            var item=new Package(dir);
            string dest=Path.Combine(temp,item.Id);
            if(Directory.Exists(dest))throw new Exception("Duplicate package "+item.Id);
            Directory.CreateDirectory(dest);
            foreach(string file in Directory.EnumerateFiles(dir)) {
                if(!Allowed(Path.GetFileName(file)))continue;
                if(Gallery.IsImage(file)&&!item.Images.Contains(Path.GetFileName(file),StringComparer.OrdinalIgnoreCase))continue;
                if((size+=new FileInfo(file).Length)>33554432)throw new Exception("Combined package size exceeds 32 MiB.");
                Copy(file,Path.Combine(dest,Path.GetFileName(file)));
            }
            Validate("--inspect",dest);staged.Add(new Package(dest));
        }
        return staged.ToArray();
    }
    internal string Temp(){return Path.Combine(Home,"stage-"+Guid.NewGuid().ToString("N"));}
    void Tool(string args,string log) {
        var start=new ProcessStartInfo(Game,args){UseShellExecute=false,CreateNoWindow=true,WorkingDirectory=Path.GetDirectoryName(Game)};
        using(var p=Process.Start(start)) {
            if(!p.WaitForExit(45000)) {p.Kill();throw new Exception("Revline preview timed out.");}
            if(p.ExitCode!=0)throw new Exception(File.Exists(log)?File.ReadAllText(log).Trim():"Revline rejected the selection.");
        }
    }
    void Validate(string flag,string path) {
        string log=Temp()+".txt";
        try{Tool(flag+" "+Q(path)+" "+Q(log),log);}
        finally{if(File.Exists(log)) File.Delete(log);}
    }
    internal void Load() {
        Items.Clear();Active.Clear();
        foreach(var path in Directory.GetDirectories(Root)) {
            if(!Package.Token(Path.GetFileName(path)))continue;
            CheckPath(path);
            Package p;
            try{
                CheckPath(Path.Combine(path,"mod.ini"));
                p=new Package(path);
                if(Path.GetFileName(path)!=p.Id)throw new Exception("Folder must match ID "+p.Id);
                p.MatchExample(Stock);
            }catch(Exception e){Items.Add(new Package(path,e.Message));continue;}
            try{Validate("--inspect",path);}catch(Exception e){p.Problem=e.Message;}
            Items.Add(p);
        }
        Items.Sort((a,b)=>string.Compare(a.Title,b.Title,StringComparison.CurrentCultureIgnoreCase));
        if(File.Exists(Order))Active.AddRange(File.ReadAllLines(Order).Where(s=>s.Length>0&&Get(s)!=null).Distinct());
    }
    internal Package Get(string id){return Items.Find(p=>p.Id==id);}
    internal void Init() {
        Gallery.Trim(Cache);
        if(!File.Exists(Path.Combine(Home,"seeded"))&&Directory.Exists(Stock)) {
            foreach(var id in new[]{"prism.bay","sprint.gt","amber.dials","northline","lightweight"}) {
                if(Directory.Exists(Path.Combine(Root,id))||!Directory.Exists(Path.Combine(Stock,id)))continue;
                string temp=Temp();
                try {foreach(var p in Stage(Path.Combine(Stock,id),temp))Directory.Move(p.Folder,Path.Combine(Root,p.Id));}
                finally{if(Directory.Exists(temp))Directory.Delete(temp,true);}
            }
            File.WriteAllText(Path.Combine(Home,"seeded"),"1");
        }
        Load();
    }
    internal List<string> Resolve(IEnumerable<string> wanted) {
        var ordered=new List<string>();var stack=new HashSet<string>();
        var claims=new Dictionary<string,string>();
        Action<string> visit=null;
        visit=id=>{
            if(ordered.Contains(id))return;
            var p=Get(id);
            if(p==null)throw new Exception("Missing requirement: "+id);
            if(!stack.Add(id))throw new Exception("Circular dependency at "+id);
            if(p.Problem!="")throw new Exception(p.Problem);
            foreach(var dep in p.Needs)visit(dep);
            foreach(var k in p.Claims) {
                if(claims.ContainsKey(k))throw new Exception(p.Title+" conflicts with "+Get(claims[k]).Title+" ("+k+"). Disable one first.");
                claims.Add(k,id);
            }
            stack.Remove(id);ordered.Add(id);
        };
        foreach(var id in wanted)visit(id);
        if(ordered.Count>32)throw new Exception("At most 32 active packages.");
        return ordered;
    }
    internal void Save(IEnumerable<string> ids) {
        var order=Resolve(ids);
        string tmp=Path.Combine(Root,"order-"+Guid.NewGuid().ToString("N")+".txt");
        try {
            File.WriteAllLines(tmp,order,Encoding.ASCII);Validate("--validate-set",tmp);
            if(File.Exists(Order))File.Replace(tmp,Order,null);else File.Move(tmp,Order);
            Active.Clear();Active.AddRange(order);
        } finally {if(File.Exists(tmp))File.Delete(tmp);}
    }
    internal void Toggle(Package p) {
        var next=new List<string>(Active);
        if(!next.Remove(p.Id))next.Add(p.Id);
        else {
            var dependent=Items.Find(a=>next.Contains(a.Id)&&a.Needs.Contains(p.Id));
            if(dependent!=null)throw new Exception("Disable "+dependent.Title+" first.");
        }
        Save(next);
    }
    string Backup(string id){return Path.Combine(Home,"Archive",id+"-"+Guid.NewGuid().ToString("N"));}
    internal void Commit(Package[] batch) {
        var restore=new Dictionary<string,string>();
        var installed=new List<string>();
        try {
            foreach(var p in batch) {
                string dest=Path.Combine(Root,p.Id);
                if(Directory.Exists(dest)){string old=Backup(p.Id);Directory.Move(dest,old);restore[dest]=old;}
                Directory.Move(p.Folder,dest);installed.Add(dest);
            }
            Load();Save(Active.ToArray());
        } catch {
            foreach(var d in installed)Directory.Move(d,Backup(Path.GetFileName(d)));
            foreach(var r in restore)Directory.Move(r.Value,r.Key);
            Load();throw;
        }
    }
    internal void Remove(Package p) {
        if(Active.Contains(p.Id))Toggle(p);
        Directory.Move(p.Folder,Backup(p.Id));Load();
    }
    internal void Launch(bool stock) {
        if(!stock)Save(Active.ToArray());
        Process.Start(new ProcessStartInfo(Game,stock||Active.Count==0?"":"--managed "+Q(Order)){WorkingDirectory=Path.GetDirectoryName(Game)});
    }
    internal string Thumbnail(string id){
        var p=Get(id);
        if(p!=null&&p.IconFile!=""){
            var file=Gallery.Cached(Cache,id,Path.Combine(p.Folder,p.IconFile),192,true);
            if(file!=null)return file;
        }
        return Preview(id,0,192);
    }
    internal string Preview(string id,int index=0,int maxWidth=1600) {
        var item=Get(id);
        if(item==null)throw new Exception("Package removed.");
        if(index>=0&&index<item.Previews.Length) {
            var file=Path.Combine(item.PreviewFolder,item.Previews[index]);
            var custom=Gallery.Cached(Cache,id,file,maxWidth);
            if(custom!=null)return custom;
        }
        var fallback=Render(id);
        return maxWidth<1280?Gallery.Cached(Cache,id,fallback,maxWidth)??fallback:fallback;
    }
    string Render(string id) {
        var order=Resolve(new[]{id});
        string key=File.GetLastWriteTimeUtc(Game).Ticks+"|"+string.Join("|",order.SelectMany(k=>Directory.GetFiles(Get(k).Folder)
            .Where(f=>!Gallery.IsImage(f)).OrderBy(f=>f,StringComparer.Ordinal).Select(f=>f+":"+File.GetLastWriteTimeUtc(f).Ticks+":"+new FileInfo(f).Length)));
        string cache=Path.Combine(Cache,id+"-"+Gallery.Hash(key)+".jpg");
        if(File.Exists(cache))return cache;
        string list=Path.Combine(Root,"preview-"+Guid.NewGuid().ToString("N")+".txt"),dir=Temp();
        try {
            File.WriteAllLines(list,order,Encoding.ASCII);
            Tool("--preview-set "+Q(list)+" "+Q(dir),Path.Combine(dir,"mods.log"));
            string name=Get(id).Kind=="Car"?"garage.bmp":"route.bmp";
            var rendered=Gallery.Cached(Cache,id,Path.Combine(dir,name),1600);
            if(rendered==null)throw new Exception("The game returned an unreadable preview.");
            try{File.Move(rendered,cache);}catch(IOException){if(!File.Exists(cache))throw;File.Delete(rendered);}
            return cache;
        } finally {if(File.Exists(list))File.Delete(list);if(Directory.Exists(dir))Directory.Delete(dir,true);}
    }
}
}
