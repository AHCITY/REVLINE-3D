using System;
using System.IO;
using System.Linq;
using System.Drawing;
using System.Windows.Forms;
using System.Collections.Generic;
using System.Threading;
using System.Threading.Tasks;
using System.Runtime.InteropServices;

namespace Revline {
internal sealed class Manager : Form {
    static readonly Color bg=Color.FromArgb(16,21,28),rail=Color.FromArgb(22,29,38),surface=Color.FromArgb(34,44,56),
        muted=Color.FromArgb(166,183,199),white=Color.FromArgb(242,246,250),mint=Color.FromArgb(108,237,205),
        amber=Color.FromArgb(255,170,96),edge=Color.FromArgb(48,59,71),deep=Color.FromArgb(8,12,17);
    readonly Library lib;
    readonly HashSet<string> active=new HashSet<string>();
    readonly HashSet<string> unavailable=new HashSet<string>();
    bool thumbQueued;
    readonly LibraryList list=new LibraryList();
    readonly TextBox search=new TextBox();
    readonly PictureBox photo=new PictureBox();
    readonly Panel body=new Panel {AutoScroll=true};
    readonly Label heading,group,byline,status,empty,counts,info,page,authors,keys;
    readonly Button install,folder,toggle,remove,update,start,clean,filter,category,prior,next,overview,details,website;
    readonly Font itemFont=new Font("Segoe UI",10.5f,FontStyle.Bold),small=new Font("Segoe UI",9),
        brand=new Font("Bahnschrift",17,FontStyle.Bold);
    int generation=0,revision=0,index=0;
    bool enabledOnly,busy,technical,refreshing;
    string kind="",issue="";
    float scale;
    readonly SemaphoreSlim previews=new SemaphoreSlim(1);
    readonly Dictionary<string,Bitmap> thumbs=new Dictionary<string,Bitmap>();
    readonly ToolTip tips=new ToolTip();
    int side,w,h,ph;
    int Px(int n){return (int)Math.Round(scale*n);}
    void Place(Control c,int x,int y,int width,int height){c.SetBounds(Px(x),Px(y),Px(Math.Max(1,width)),Px(Math.Max(1,height)));}
    Label Caption(string text,float size,Color color,bool strong=false) {
        var l=new Label{Text=text,ForeColor=color,Font=new Font("Segoe UI",size,strong?FontStyle.Bold:FontStyle.Regular),
            TextAlign=ContentAlignment.MiddleLeft,AutoEllipsis=true,UseMnemonic=false};
        Controls.Add(l);return l;
    }
    Button ActionButton(string text,EventHandler click,Bitmap icon=null,bool accent=false) {
        var b=new Button{Text=text,FlatStyle=FlatStyle.Flat,BackColor=accent?mint:surface,ForeColor=accent?deep:white,
            Cursor=Cursors.Hand,Font=new Font("Segoe UI",9.75f,FontStyle.Bold),UseVisualStyleBackColor=false,
            TextAlign=icon==null?ContentAlignment.MiddleCenter:ContentAlignment.MiddleLeft,UseMnemonic=false};
        if(icon!=null){
            b.Padding=new Padding(Px(33),0,0,0);
            b.Paint+=delegate(object o,PaintEventArgs e){e.Graphics.DrawImage(icon,Px(11),(b.Height-Px(19))/2,Px(19),Px(19));};
        }
        b.FlatAppearance.BorderSize=0;b.FlatAppearance.MouseOverBackColor=accent?Color.Aquamarine:Color.FromArgb(47,64,79);
        b.FlatAppearance.MouseDownBackColor=accent?Color.Turquoise:edge;
        b.Click+=click;Controls.Add(b);return b;
    }
    Package Selected {get{return list.SelectedItem as Package;}}
    bool Active(Package p){return active.Contains(p.Id);}
    Manager(Library library) {
        lib=library;Text="Revline Content Manager";Icon=Icon.ExtractAssociatedIcon(Application.ExecutablePath);
        BackColor=bg;ForeColor=white;DoubleBuffered=true;AutoScaleMode=AutoScaleMode.None;
        using(var g=CreateGraphics())scale=g.DpiX/96;
        StartPosition=FormStartPosition.CenterScreen;
        var area=Screen.FromControl(this).WorkingArea;
        MinimumSize=new Size(Math.Min(area.Width,Px(870)),Math.Min(area.Height,Px(605)));
        ClientSize=new Size(Math.Min(Px(1180),area.Width-32),Math.Min(Px(819),area.Height-66));
        install=ActionButton("Install files",Pick,Icons.download);
        folder=ActionButton("Add folder",PickFolder,Icons.folder_plus);
        category=ActionButton("All categories",Categories,Icons.filter);
        filter=ActionButton("Enabled",delegate{enabledOnly=!enabledOnly;RefreshList(null);});
        tips.SetToolTip(filter,"Show only enabled mods");
        start=ActionButton("Launch Revline",delegate{Launch(false); },Icons.player_play,true);
        clean=ActionButton("Play stock",delegate{Launch(true);});clean.BackColor=bg;
        toggle=ActionButton("Enable",async delegate{var p=Selected;if(p!=null)await Work(()=>lib.Toggle(p),p.Id);});
        update=ActionButton("Update",Pick,Icons.refresh);
        remove=ActionButton("Remove",async delegate{
            var p=Selected;
            if(p!=null&&Ask("Remove "+p.Title+" from the library? A copy stays in Archive."))await Work(()=>lib.Remove(p),null);
        },Icons.trash);
        remove.ForeColor=muted;update.BackColor=remove.BackColor=bg;
        overview=ActionButton("Overview",delegate{technical=false;ShowInfo();LayoutPage();});
        details=ActionButton("Details",delegate{technical=true;ShowInfo();LayoutPage();});
        overview.BackColor=details.BackColor=bg;
        website=ActionButton("Website",delegate{
            var p=Selected;Uri url;
            if(p!=null&&Uri.TryCreate(p.Website,UriKind.Absolute,out url)&&url.Scheme=="https"&&url.UserInfo==""&&
                Ask("Open "+url.AbsoluteUri+" in your browser?"))
                try{System.Diagnostics.Process.Start(url.AbsoluteUri);}catch(Exception ex){Error(ex);}
        },Icons.external_link);website.BackColor=bg;
        prior=ActionButton("",delegate{Turn(-1);});next=ActionButton("",delegate{Turn(1);});
        prior.Paint+=delegate(object sender,PaintEventArgs e){e.Graphics.DrawImage(Icons.chevron_left,Px(7),Px(7),Px(22),Px(22));};
        next.Paint+=delegate(object sender,PaintEventArgs e){e.Graphics.DrawImage(Icons.chevron_right,Px(7),Px(7),Px(22),Px(22));};
        prior.AccessibleName="Previous image";next.AccessibleName="Next image";
        page=Caption("",10,muted);page.TextAlign=ContentAlignment.MiddleCenter;
        heading=Caption("",22,white,true);
        group=Caption("",9,amber,true);
        byline=Caption("",10,muted);
        status=Caption("",10,muted);
        counts=Caption("",10,white,true);
        counts.BackColor=rail;
        authors=Caption("",9,muted);authors.BackColor=rail;authors.TextAlign=ContentAlignment.MiddleRight;
        info=Caption("",10.5f,muted);info.TextAlign=ContentAlignment.TopLeft;info.AutoEllipsis=false;
        body.Controls.Add(info);
        keys=Caption("",10.5f,muted);keys.TextAlign=ContentAlignment.TopLeft;keys.AutoEllipsis=false;
        body.Controls.Add(keys);Controls.Add(body);
        tips.SetToolTip(website,"Open creator website");
        empty=Caption("Select a package",11,muted);empty.BackColor=deep;empty.TextAlign=ContentAlignment.MiddleCenter;
        search.BackColor=surface;search.ForeColor=white;search.BorderStyle=BorderStyle.None;search.AccessibleName="Find content";
        search.Font=new Font("Segoe UI",10.5f);search.TextChanged+=delegate{if(!busy)RefreshList(null);};Controls.Add(search);
        list.BackColor=rail;list.ForeColor=white;
        list.ItemHeight=Px(75);list.AccessibleName="Installed content";
        list.DrawItem+=DrawPackage;list.SelectedIndexChanged+=delegate{if(!refreshing)Details();};
        list.DoubleClick+=delegate{toggle.PerformClick();};Controls.Add(list);
        photo.BackColor=empty.BackColor=bg;photo.SizeMode=PictureBoxSizeMode.Zoom;Controls.Add(photo);empty.BringToFront();photo.Controls.Add(prior);photo.Controls.Add(next);photo.Controls.Add(page);page.BackColor=surface;
        AllowDrop=true;
        DragEnter+=delegate(object o,DragEventArgs e){if(!busy&&e.Data.GetDataPresent(DataFormats.FileDrop))e.Effect=DragDropEffects.Copy;};
        DragDrop+=async delegate(object o,DragEventArgs e){await Install((string[])e.Data.GetData(DataFormats.FileDrop),null);};
        KeyPreview=true;KeyDown+=delegate(object o,KeyEventArgs e) {
            if(e.Control&&e.KeyCode==Keys.F){search.Focus();e.SuppressKeyPress=true;}
            if(e.Control&&e.KeyCode==Keys.O){install.PerformClick();e.SuppressKeyPress=true;}
            if(e.KeyCode==Keys.Space&&list.Focused){toggle.PerformClick();e.SuppressKeyPress=true;}
            if(!search.Focused&&next.Visible&&(e.KeyCode==Keys.Right||e.KeyCode==Keys.Left)){
                Turn(e.KeyCode==Keys.Right?1:-1);e.SuppressKeyPress=true;
            }
        };
        FormClosing+=delegate(object o,FormClosingEventArgs e){if(busy&&e.CloseReason==CloseReason.UserClosing)e.Cancel=true;};
        Resize+=delegate{LayoutPage();};LayoutPage();
    }
    [DllImport("user32.dll",CharSet=CharSet.Unicode)]static extern IntPtr SendMessage(IntPtr h,int msg,int w,string value);
    protected override void OnShown(EventArgs e){
        base.OnShown(e);SendMessage(search.Handle,0x1501,1,"Search library");
    }
    void Categories(object sender,EventArgs args){
        var menu=new ContextMenuStrip{ShowCheckMargin=true,ShowImageMargin=false,Font=search.Font};
        foreach(string k in new[]{""}.Concat(lib.Items.Select(p=>p.Kind).Distinct().OrderBy(x=>x))){
            var row=new ToolStripMenuItem(k==""?"All categories":k.Replace("&","&&")) {Checked=k==kind};
            row.Click+=delegate{kind=k;RefreshList(null);};
            menu.Items.Add(row);
        }
        menu.Closed+=delegate{BeginInvoke(new Action(menu.Dispose));};
        menu.Show(category,new Point(0,category.Height));
    }
    protected override void OnPaint(PaintEventArgs e){
        base.OnPaint(e);
        if(Icon==null||side==0)return;
        var g=e.Graphics;
        using(var fill=new SolidBrush(rail))g.FillRectangle(fill,0,Px(65),Px(side),Px(h-137));
        using(var fill=new SolidBrush(surface))g.FillRectangle(fill,Px(18),Px(120),Px(side-36),Px(36));
        g.DrawIcon(Icon,new Rectangle(Px(18),Px(13),Px(38),Px(38)));
        TextRenderer.DrawText(g,"REVLINE",brand,new Point(Px(66),Px(17)),white);
        TextRenderer.DrawText(g,"Content Manager",search.Font,new Point(Px(187),Px(22)),muted);
        g.DrawImage(Icons.search,Px(28),Px(130),Px(18),Px(18));
        using(var p=new Pen(edge)){
            g.DrawLine(p,0,Px(64),Width,Px(64));g.DrawLine(p,0,Px(h-72),Width,Px(h-72));
            g.DrawLine(p,Px(side),Px(64),Px(side),Px(h-72));g.DrawLine(p,Px(174),Px(21),Px(174),Px(44));
            int y=Px(ph+213);g.DrawLine(p,Px(side+27),y,Px(w-27),y);
            var a=technical?details:overview;
            if(a.Visible)using(var line=new Pen(mint,Px(2)))g.DrawLine(line,a.Left+Px(8),y,a.Right-Px(8),y);
        }
    }
    void LayoutPage(){
        if(WindowState==FormWindowState.Minimized||ClientSize.Height<100)return;
        SuspendLayout();
        w=(int)(ClientSize.Width/scale);h=(int)(ClientSize.Height/scale);
        side=Math.Min(352,Math.Max(286,w*29/100));
        int x=side+27,r=w-x-27,button=w-147;
        Place(counts,18,77,144,32);Place(authors,side-148,77,128,32);
        Place(search,53,128,side-79,24);Place(category,18,165,side-141,33);Place(filter,side-115,165,97,33);
        Place(list,0,214,side,h-288);
        Place(install,w-284,14,130,36);Place(folder,w-145,14,125,36);
        ph=Math.Max(100,Math.Min(r*9/16,h-(technical?525:386)));
        Place(group,x,77,r-135,21);Place(heading,x-2,97,r-130,39);Place(byline,x,136,r-134,22);
        Place(toggle,button,101,120,39);
        Place(photo,x,168,r,ph);Place(empty,x,168,r,ph);
        int y=ph+174;
        Place(overview,x-7,y,92,36);Place(details,x+85,y,74,36);
        Place(update,w-232,y,98,36);Place(remove,w-132,y,103,36);
        Place(website,w-337,y,103,36);
        Overlay();
        bool compact=prior.Visible&&r<633;
        website.Text=compact?"":"Website";
        if(compact){
            Place(website,w-275,y,43,36);
            if(r<522){
                update.Text=remove.Text="";
                Place(website,w-163,y,42,36);Place(update,w-120,y,42,36);Place(remove,w-77,y,42,36);
                tips.SetToolTip(update,"Update");tips.SetToolTip(remove,"Remove");
            }
        }
        if(!compact||r>=522){
            update.Text="Update";remove.Text="Remove";
        }
        Place(body,x,y+53,r,h-141-y);
        int pad=technical?122:0;
        int tw=Math.Max(100,r-23-pad);
        var flags=TextFormatFlags.WordBreak|TextFormatFlags.NoPrefix;
        int th=TextRenderer.MeasureText(info.Text,info.Font,new Size(Px(tw),0),flags).Height;
        Place(info,pad,0,tw,(int)(th/scale)+6);
        keys.Visible=technical;
        if(technical){
            string[] fields={"Content","Creator","Package","Compatibility","Requires","License"};
            var labels=new List<string>();
            var lines=info.Text.Split(new[]{Environment.NewLine},StringSplitOptions.None);
            int lineHeight=TextRenderer.MeasureText("Aa",info.Font,new Size(Px(tw),0),flags).Height;
            for(int i=0;i<Math.Min(fields.Length,lines.Length);++i){
                labels.Add(fields[i]);
                int n=TextRenderer.MeasureText(lines[i],info.Font,new Size(Px(tw),0),flags).Height;
                while((n-=lineHeight)>lineHeight/2)labels.Add("");
            }
            keys.Text=string.Join(Environment.NewLine,labels);
            Place(keys,0,0,pad,(int)(th/scale)+6);
        }
        Place(status,22,h-59,w-374,44);Place(clean,w-322,h-57,117,42);Place(start,w-195,h-57,175,42);
        ResumeLayout();Invalidate();
    }
    void Overlay(){
        var img=photo.Image;
        int width=img==null?photo.Width:Math.Min(photo.Width,(int)((double)img.Width*photo.Height/img.Height));
        int left=(photo.Width-width)/2;
        int pad=width<Px(150)?-Px(41):Px(10);
        int y=(photo.Height-Px(36))/2;
        prior.SetBounds(left+pad,y,Px(36),Px(36));
        next.SetBounds(left+width-pad-Px(36),y,Px(36),Px(36));
        page.SetBounds((photo.Width-Px(62))/2,photo.Height-Px(34),Px(62),Px(24));
    }
    void DrawPackage(object o,DrawItemEventArgs e) {
        if(e.Index<0||e.Index>=list.Items.Count)return;
        var p=(Package)list.Items[e.Index];bool on=Active(p),selected=e.Index==list.SelectedIndex;
        var rect=e.Bounds;
        using(var fill=new SolidBrush(selected?Color.FromArgb(37,56,64):rail))e.Graphics.FillRectangle(fill,rect);
        Color accent=p.Problem!=""?amber:on?mint:muted;
        using(var ink=new SolidBrush(accent)){
            if(selected)using(var bar=new SolidBrush(mint))e.Graphics.FillRectangle(bar,0,rect.Top,Px(3),rect.Height);
            if(on||p.Problem!="")e.Graphics.FillEllipse(ink,rect.Right-Px(27),rect.Top+Px(33),Px(9),Px(9));
            else using(var pen=new Pen(ink))e.Graphics.DrawEllipse(pen,rect.Right-Px(27),rect.Top+Px(33),Px(9),Px(9));
        }
        var thumb=new Rectangle(Px(18),rect.Top+Px(14),Px(84),Px(47));
        e.Graphics.InterpolationMode=System.Drawing.Drawing2D.InterpolationMode.HighQualityBicubic;
        Bitmap img;
        if(thumbs.TryGetValue(p.Id,out img)){
            float fit=Math.Min((float)thumb.Width/img.Width,(float)thumb.Height/img.Height);
            int dw=(int)(img.Width*fit),dh=(int)(img.Height*fit);
            e.Graphics.DrawImage(img,thumb.Left+(thumb.Width-dw)/2,thumb.Top+(thumb.Height-dh)/2,dw,dh);
        } else {
            e.Graphics.DrawImage(Icons.photo,thumb.Left+Px(32),thumb.Top+Px(13),Px(21),Px(21));
            if(p.Problem==""&&!unavailable.Contains(p.Id))QueueThumbs();
        }
        var flags=TextFormatFlags.NoPrefix|TextFormatFlags.EndEllipsis|TextFormatFlags.SingleLine;
        TextRenderer.DrawText(e.Graphics,p.Title,itemFont,new Rectangle(Px(114),rect.Top+Px(15),rect.Width-Px(148),Px(25)),white,flags);
        TextRenderer.DrawText(e.Graphics,p.Kind+"   ·   v"+p.Version,small,new Rectangle(Px(114),rect.Top+Px(40),rect.Width-Px(148),Px(22)),muted,flags);
    }
    void RefreshList(string select){
        refreshing=true;
        active.Clear();active.UnionWith(lib.Active);
        if(select==null&&Selected!=null)select=Selected.Id;
        if(!lib.Items.Any(p=>p.Kind==kind))kind="";
        category.Text=kind==""?"All categories":kind;
        filter.ForeColor=enabledOnly?deep:muted;filter.BackColor=enabledOnly?mint:surface;
        filter.FlatAppearance.MouseOverBackColor=enabledOnly?Color.Aquamarine:edge;
        list.BeginUpdate();list.Items.Clear();int slot=0;
        var items=lib.Items.Where(p=>(!enabledOnly||Active(p))&&(kind==""||kind==p.Kind)&&
            (p.Title+" "+p.Id+" "+p.Kind+" "+p.Author).IndexOf(search.Text.Trim(),StringComparison.OrdinalIgnoreCase)>=0);
        foreach(var p in items){if(p.Id==select)slot=list.Items.Count;list.Items.Add(p);}
        if(list.Items.Count>0)list.SelectedIndex=slot;
        list.EndUpdate();refreshing=false;
        counts.Text="Library   "+list.Items.Count;authors.Text=lib.Active.Count+" enabled";
        Details();
        ++revision;QueueThumbs();
    }
    void QueueThumbs(){
        if(!thumbQueued&&!busy&&!refreshing&&!IsDisposed){thumbQueued=true;LoadThumbs();}
    }
    async void LoadThumbs(){
        await Task.Delay(180);
        thumbQueued=false;
        if(busy||IsDisposed)return;
        int token=revision;
        int top=Math.Max(0,list.TopIndex);
        var visible=list.Items.Cast<Package>().Skip(top).Take(2+list.Height/list.ItemHeight).ToArray();
        if(thumbs.Count>72){
            foreach(var key in thumbs.Keys.Where(k=>!visible.Any(p=>p.Id==k)).ToArray()){
                thumbs[key].Dispose();thumbs.Remove(key);
            }
        }
        foreach(var p in visible){
            if(token!=revision||busy||IsDisposed)return;
            if(thumbs.ContainsKey(p.Id)||p.Problem!=""||unavailable.Contains(p.Id))continue;
            await previews.WaitAsync();
            try{
                if(token!=revision||busy||IsDisposed)return;
                if(thumbs.ContainsKey(p.Id))continue;
                var file=await Task.Run(()=>lib.Thumbnail(p.Id));
                if(token!=revision||busy||IsDisposed)return;
                using(var src=Image.FromFile(file))thumbs[p.Id]=new Bitmap(src);
                list.Invalidate();
            }catch(Exception){unavailable.Add(p.Id);}finally{previews.Release();}
        }
    }
    void ShowInfo(){
        var p=Selected;
        body.AutoScrollPosition=Point.Empty;
        overview.ForeColor=technical?muted:mint;details.ForeColor=technical?mint:muted;
        if(p==null){info.Text="";return;}
        var lines=new List<string>();
        if(technical){
            lines.Add(p.Title+"    ·    "+p.Kind+"    ·    v"+p.Version);
            lines.Add(p.Author);
            lines.Add(p.Id);
            lines.Add(p.Compatibility);
            lines.Add(p.Needs.Length==0?"No dependencies":string.Join(", ",p.Needs));
            lines.Add(p.License==""?"Unspecified":p.License);
            if(p.Info.Count>0)lines.Add("\n"+string.Join("    /    ",p.Info));
            if(p.Website!="")lines.Add(p.Website);
            if(issue!="")lines.Add("\n"+issue);
        }else{
            if(p.Summary!="")lines.Add(p.Summary);
            if(p.Description!=""&&p.Description!=p.Summary)lines.Add(p.Description);
            if(lines.Count==0&&p.Info.Count>0)lines.Add(string.Join("    /    ",p.Info));
            if(lines.Count==0)lines.Add(p.Id+"    ·    "+p.Compatibility);
        }
        info.ForeColor=technical?white:muted;info.Text=string.Join(Environment.NewLine,lines);
    }
    void Details(){
        if(busy||refreshing)return;
        var p=Selected;index=0;
        foreach(Control c in new Control[]{toggle,update,remove,overview,details})c.Visible=p!=null;
        website.Visible=p!=null&&p.Website!="";
        prior.Visible=page.Visible=next.Visible=p!=null&&p.Previews.Length>1;
        issue="";technical=false;
        if(p==null){
            heading.Text=lib.Items.Count==0?"Install your first mod":"No results";group.Text=byline.Text="";
        }else{
            bool active=Active(p);
            toggle.Text=active?"Disable":"Enable";toggle.ForeColor=active?mint:deep;toggle.BackColor=active?surface:mint;
            toggle.FlatAppearance.MouseOverBackColor=active?edge:Color.Aquamarine;
            group.Text=p.Kind.ToUpperInvariant()+"    /    "+(active?"ENABLED":"DISABLED");
            group.ForeColor=active?mint:amber;heading.Text=p.Title;
            byline.Text=p.Author+"    ·    Version "+p.Version;
            try{lib.Resolve(lib.Active.Concat(new[]{p.Id}));}catch(Exception e){issue=e.Message;}
            toggle.Enabled=active||issue=="";
        }
        status.Text=issue!=""?issue:"Drop a ZIP, folder, INI or vehicle OBJ to install";
        status.ForeColor=issue!=""?amber:muted;
        tips.SetToolTip(status,status.Text);
        ShowInfo();LayoutPage();Turn(0);
    }
    async void Turn(int change){
        var p=Selected;
        if(busy)return;
        int token=++generation;
        if(change==0){var old=photo.Image;photo.Image=null;if(old!=null)old.Dispose();empty.Visible=true;}
        if(p==null){empty.Text=lib.Items.Count==0?"Choose Install files or drop a package here":"Try a different search or category";return;}
        int total=Math.Max(1,p.Previews.Length);
        index=(index+total+change)%total;
        page.Text=(index+1)+" / "+total;
        int target=index;
        empty.Text="Loading preview…";
        await Task.Delay(change==0?105:25);
        if(token!=generation||busy||IsDisposed)return;
        await previews.WaitAsync();
        try {
            if(token!=generation||busy||IsDisposed)return;
            var bmp=await Task.Run(()=>{using(var src=Image.FromFile(lib.Preview(p.Id,target,1600)))return new Bitmap(src);});
            if(token!=generation||IsDisposed){bmp.Dispose();return;}
            var last=photo.Image;photo.Image=bmp;if(last!=null)last.Dispose();empty.Visible=false;Overlay();
        }catch(Exception e){if(token==generation&&!IsDisposed){empty.Text=e.Message;empty.Visible=true;}}
        finally{previews.Release();}
    }
    void ClearThumbs(){foreach(var t in thumbs.Values)t.Dispose();thumbs.Clear();unavailable.Clear();}
    protected override void Dispose(bool disposing){
        if(disposing&&!IsDisposed){
            generation++;revision++;
            if(photo.Image!=null)photo.Image.Dispose();
            ClearThumbs();tips.Dispose();small.Dispose();itemFont.Dispose();brand.Dispose();
        }
        base.Dispose(disposing);
    }

    void SetBusy(bool value) {
        busy=value;generation++;revision++;
        foreach(Control c in Controls)c.Enabled=!value;
        UseWaitCursor=value;
    }
    async Task Work(Action action,string select) {
        if(busy)return;
        SetBusy(true);await previews.WaitAsync();
        try{await Task.Run(action);}
        catch(Exception e){Error(e);}
        finally{previews.Release();SetBusy(false);RefreshList(select);}
    }
    bool Ask(string text){return MessageBox.Show(this,text,Text,MessageBoxButtons.YesNo,MessageBoxIcon.Question)==DialogResult.Yes;}
    void Error(Exception e){MessageBox.Show(this,e.Message,Text,MessageBoxButtons.OK,MessageBoxIcon.Warning);}
    async void Pick(object sender,EventArgs e) {
        using(var dialog=new OpenFileDialog {Filter="Revline content|*.zip;*.ini;*.obj",Multiselect=true})
            if(dialog.ShowDialog(this)==DialogResult.OK)await Install(dialog.FileNames,sender==update&&Selected!=null?Selected.Id:null);
    }
    async void PickFolder(object sender,EventArgs e) {
        using(var f=new FolderBrowserDialog {Description="Choose a Revline package or collection",ShowNewFolderButton=false})
            if(f.ShowDialog(this)==DialogResult.OK)await Install(new[]{f.SelectedPath},null);
    }
    async Task Install(string[] files,string expected) {
        if(busy||files==null)return;
        SetBusy(true);await previews.WaitAsync();
        var temp=lib.Temp();string select=null;
        try {
            if(files.Length>32)throw new Exception("Install up to 32 packages at a time.");
            var parts=await Task.Run(()=>files.SelectMany((file,i)=>lib.Stage(file,Path.Combine(temp,i.ToString()))).ToArray());
            if(parts.Length>32||parts.Select(x=>x.Id).Distinct().Count()!=parts.Length)throw new Exception("Duplicate IDs or too many packages.");
            if(expected!=null&&(parts.Length!=1||parts[0].Id!=expected))throw new Exception("Choose the update for "+expected+".");
            if(parts.Length==0)throw new Exception("No packages found.");
            var edits=parts.Where(p=>lib.Get(p.Id)!=null).Select(p=>p.Title+"   "+lib.Get(p.Id).Version+" → "+p.Version).ToArray();
            if(edits.Length>0&&!Ask("Replace these installed versions?\n\n"+string.Join("\n",edits)+"\n\nPrevious versions stay in Archive."))return;
            await Task.Run(()=>lib.Commit(parts));select=parts[0].Id;
            enabledOnly=false;kind="";search.Clear();ClearThumbs();
        }catch(Exception e){Error(e);}
        finally{
            try{if(Directory.Exists(temp))Directory.Delete(temp,true);}catch(IOException){}
            previews.Release();SetBusy(false);RefreshList(select);
        }
    }
    async void Launch(bool stock) {
        if(busy)return;var id=Selected==null?null:Selected.Id;
        await Work(()=>lib.Launch(stock),id);
    }
    [DllImport("user32.dll")]static extern bool SetProcessDPIAware();
    [STAThread]static int Main(string[] args) {
        SetProcessDPIAware();Application.EnableVisualStyles();Application.SetCompatibleTextRenderingDefault(false);
        string root=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"Revline","Manager");
        string game=Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"Revline.exe");
        bool test=args.Length==2&&args[0]=="--verify";
        bool acquired;
        using(var gate=new Mutex(true,test?"RevlineQAManager":"RevlineContentManager",out acquired)) {
            if(!acquired)return 1;
            try {
                if(test)return Checks.Run(Path.GetFullPath(args[1]),game);
                var lib=new Library(root,game);lib.Init();
                using(var ui=new Manager(lib)){ui.Shown+=delegate{var initial=lib.Items.OrderByDescending(p=>lib.Active.Contains(p.Id)).ThenByDescending(p=>p.Previews.Length).FirstOrDefault();
                    ui.RefreshList(initial==null?null:initial.Id);};Application.Run(ui);}
                return 0;
            }catch(Exception e){
                if(test)File.WriteAllText(Path.Combine(args[1],"error.txt"),e.ToString());
                else MessageBox.Show(e.Message,"Revline Content Manager");
                return 2;
            }
        }
    }
    internal static void Snapshot(Library lib,string file) {
        using(var ui=new Manager(lib)){
            ui.StartPosition=FormStartPosition.Manual;ui.Location=new Point(-24000,-24000);
            ui.ShowInTaskbar=false;ui.Opacity=0;ui.Show();Application.DoEvents();
            ui.LayoutPage();ui.RefreshList("photo");ui.list.SelectedIndex=0;ui.list.SelectedIndex=ui.list.Items.FindIndex(p=>p.Id=="photo");ui.generation++;
            if(ui.heading.Text!=ui.Selected.Title)throw new Exception("Selection details mismatch");
            using(var source=Image.FromFile(lib.Preview("photo")))ui.photo.Image=new Bitmap(source);
            foreach(var p in lib.Items)using(var src=Image.FromFile(lib.Thumbnail(p.Id)))ui.thumbs[p.Id]=new Bitmap(src); ui.Overlay();ui.list.Invalidate();ui.empty.Visible=false;ui.Update();
            using(var b=new Bitmap(ui.Width,ui.Height)){ui.DrawToBitmap(b,new Rectangle(Point.Empty,ui.Size));
                if(b.GetPixel(ui.photo.Left+ui.photo.Width/2,ui.photo.Top+ui.photo.Height/2).ToArgb()==bg.ToArgb())throw new Exception("Missing preview");
                b.Save(file);}
            ui.ClientSize=new Size(ui.Px(892),ui.Px(600));
            ui.technical=true;ui.ShowInfo();ui.LayoutPage();
            if(ui.Selected.Previews.Length>1){
                ui.Turn(1);ui.generation++;
                if(ui.index!=1)throw new Exception("Image selector unavailable");
                using(var src=Image.FromFile(lib.Preview("photo",1))){ui.photo.Image.Dispose();ui.photo.Image=new Bitmap(src);ui.Overlay();}
                ui.empty.Visible=false;
            }
            using(var b=new Bitmap(ui.Width,ui.Height)){ui.DrawToBitmap(b,new Rectangle(Point.Empty,ui.Size));
                b.Save(Path.Combine(Path.GetDirectoryName(file),"details.png"));}
            ui.list.Items.AddRange(ui.list.Items.ToArray());ui.list.SelectedIndex=ui.list.Items.Count-1;
            if(ui.list.TopIndex!=(ui.list.Items.Count*ui.list.ItemHeight-ui.list.Height)/ui.list.ItemHeight||ui.Selected.Title!=ui.heading.Text)throw new Exception("Scroll selection");
            ui.list.SelectedIndex=0;
            if(ui.list.TopIndex!=0||ui.Selected.Title!=ui.heading.Text)throw new Exception("Scroll home");
            ui.search.Text="Sprint GT";
            if(ui.list.Items.Count!=1||ui.Selected.Id!="sprint.gt")throw new Exception("Library search failed");
            ui.search.Clear();ui.filter.PerformClick();
            if(ui.list.Items.Count!=lib.Active.Count)throw new Exception("Enabled filter failed");
        }
    }
}
}
