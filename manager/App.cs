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
    static readonly Color bg=Color.FromArgb(14,20,28), rail=Color.FromArgb(21,30,40),surface=Color.FromArgb(33,45,57),
        muted=Color.FromArgb(166,184,197), white=Color.FromArgb(240,246,248),mint=Color.FromArgb(109,239,211),amber=Color.FromArgb(255,173,102);
    readonly Library lib;
    readonly ListBox list=new ListBox();
    readonly TextBox search=new TextBox();
    readonly PictureBox photo=new PictureBox();
    readonly Label counter,heading,group,byline,attributes,status,empty,searchLabel,hint;
    readonly Button install,folder,toggle,remove,update,start,clean,filter;
    readonly Font itemFont=new Font("Segoe UI",11,FontStyle.Bold),small=new Font("Segoe UI",9);
    int generation=0;
    bool enabledOnly,busy;
    float scale;
    readonly SemaphoreSlim previews=new SemaphoreSlim(1);
    int railWidth;
    int Px(int n){return (int)Math.Round(scale*n);}
    void Place(Control c,int x,int y,int w,int h){c.SetBounds(Px(x),Px(y),Px(w),Px(h));}
    Label TextBoxLabel(string text,int size,Color color,bool strong=false) {
        var l=new Label{Text=text,ForeColor=color,Font=new Font("Segoe UI",size,strong?FontStyle.Bold:FontStyle.Regular),
            TextAlign=ContentAlignment.MiddleLeft,AutoEllipsis=true};
        Controls.Add(l);return l;
    }
    Button ActionButton(string text,EventHandler click,bool accent=false) {
        var b=new Button{Text=text,FlatStyle=FlatStyle.Flat,BackColor=accent?mint:surface,ForeColor=accent?bg:white,
            Cursor=Cursors.Hand,Font=new Font("Segoe UI",10,FontStyle.Bold),UseVisualStyleBackColor=false};
        b.FlatAppearance.BorderSize=0;b.FlatAppearance.MouseOverBackColor=accent?Color.Aquamarine:Color.FromArgb(46,66,79);
        b.Click+=click;Controls.Add(b);return b;
    }
    Package Selected {get{return list.SelectedItem as Package;}}
    Manager(Library library) {
        lib=library;Text="Revline Content Manager";Icon=Icon.ExtractAssociatedIcon(Application.ExecutablePath);
        BackColor=bg;ForeColor=white;DoubleBuffered=true;AutoScaleMode=AutoScaleMode.None;
        using(var g=CreateGraphics())scale=g.DpiX/96;
        StartPosition=FormStartPosition.CenterScreen;
        var area=Screen.FromControl(this).WorkingArea;
        MinimumSize=new Size(Math.Min(area.Width,Px(900)),Math.Min(area.Height,Px(627)));
        ClientSize=new Size(Math.Min(Px(1110),area.Width-24),Math.Min(Px(738),area.Height-62));
        install=ActionButton("+   Install files",Pick);
        folder=ActionButton("Add folder",PickFolder);
        filter=ActionButton("All",delegate{enabledOnly=!enabledOnly;filter.Text=enabledOnly?"Enabled":"All";RefreshList(null);});
        start=ActionButton("Launch Revline    ›",delegate{Launch(false);},true);
        clean=ActionButton("Play stock",delegate{Launch(true);});
        toggle=ActionButton("Enable",async delegate{var p=Selected;if(p!=null)await Work(()=>lib.Toggle(p),p.Id);});
        update=ActionButton("Update",Pick);
        remove=ActionButton("Remove",async delegate{
            var p=Selected;
            if(p!=null&&Ask("Remove "+p.Title+" from the library? A copy stays in Archive."))await Work(()=>lib.Remove(p),null);
        });
        counter=TextBoxLabel("",10,muted);counter.TextAlign=ContentAlignment.MiddleRight;
        heading=TextBoxLabel("",23,white,true);
        group=TextBoxLabel("",10,amber,true);
        byline=TextBoxLabel("",11,muted);attributes=TextBoxLabel("",10,white);
        status=TextBoxLabel("",10,amber);status.AutoEllipsis=true;
        hint=TextBoxLabel("Drop a ZIP, folder, INI or vehicle OBJ",9,muted);
        searchLabel=TextBoxLabel("SEARCH",8,muted,true);searchLabel.BackColor=rail;
        empty=TextBoxLabel("Select a package",12,muted);empty.BackColor=rail;empty.TextAlign=ContentAlignment.MiddleCenter;
        search.BackColor=surface;search.ForeColor=white;search.BorderStyle=BorderStyle.FixedSingle;
        search.Font=new Font("Segoe UI",11);search.TextChanged+=delegate{RefreshList(null);};Controls.Add(search);
        list.BackColor=rail;list.ForeColor=white;list.BorderStyle=BorderStyle.None;list.IntegralHeight=false;
        list.ItemHeight=Px(68);list.DrawMode=DrawMode.OwnerDrawFixed;
        list.DrawItem+=DrawPackage;list.SelectedIndexChanged+=delegate{Details();};
        list.DoubleClick+=delegate{toggle.PerformClick();};Controls.Add(list);
        photo.BackColor=rail;photo.SizeMode=PictureBoxSizeMode.Zoom;Controls.Add(photo);empty.BringToFront();
        AllowDrop=true;
        DragEnter+=delegate(object o,DragEventArgs e){if(!busy&&e.Data.GetDataPresent(DataFormats.FileDrop))e.Effect=DragDropEffects.Copy;};
        DragDrop+=async delegate(object o,DragEventArgs e){await Install((string[])e.Data.GetData(DataFormats.FileDrop),null);};
        KeyPreview=true;KeyDown+=delegate(object o,KeyEventArgs e) {
            if(e.Control&&e.KeyCode==Keys.F){search.Focus();e.SuppressKeyPress=true;}
            if(e.Control&&e.KeyCode==Keys.O){install.PerformClick();e.SuppressKeyPress=true;}
            if(e.KeyCode==Keys.Space&&list.Focused){toggle.PerformClick();e.SuppressKeyPress=true;}
        };
        FormClosing+=delegate(object o,FormClosingEventArgs e){if(busy&&e.CloseReason==CloseReason.UserClosing)e.Cancel=true;};
        Resize+=delegate{LayoutPage();};LayoutPage();
    }
    protected override void OnPaint(PaintEventArgs e) {
        base.OnPaint(e);
        if(Icon==null)return;
        using(var fill=new SolidBrush(rail)) e.Graphics.FillRectangle(fill,0,Px(75),railWidth,Math.Max(0,ClientSize.Height-Px(157)));
        e.Graphics.DrawIcon(Icon,new Rectangle(Px(22),Px(16),Px(41),Px(41)));
        using(var head=new Font("Bahnschrift",18,FontStyle.Bold)) {
            TextRenderer.DrawText(e.Graphics,"REVLINE",head,new Point(Px(72),Px(21)),white);
        }
        TextRenderer.DrawText(e.Graphics,"Content Manager",Font,new Point(Px(195),Px(31)),muted);
        using(var p=new Pen(surface)){e.Graphics.DrawLine(p,0,Px(74),Width,Px(74));e.Graphics.DrawLine(p,0,ClientSize.Height-Px(82),Width,ClientSize.Height-Px(82));}
    }
    void LayoutPage() {
        int w=(int)(ClientSize.Width/scale),h=(int)(ClientSize.Height/scale);
        int side=Math.Min(354,w/3),x=side+32,r=w-x-32;
        railWidth=Px(side);Place(searchLabel,21,91,70,18);
        Place(search,22,116,side-133,32);Place(filter,side-100,115,79,29);
        Place(list,0,163,side,h-255);
        Place(hint,24,h-67,side,42);
        Place(counter,w-500,17,181,38);Place(install,w-297,17,143,39);Place(folder,w-143,17,121,39);
        int ph=Math.Max(95,Math.Min((r*9)/16,h-434));
        Place(group,x,95,r,23);Place(heading,x,117,r,48);
        Place(photo,x,180,r,ph);Place(empty,x,180,r,ph);
        int y=ph+190;
        Place(byline,x,y,r,27);Place(attributes,x,y+30,r,28);
        Place(toggle,x,h-154,141,43);Place(update,x+151,h-154,107,43);Place(remove,x+268,h-154,103,43);
        Place(status,x,h-183,r,25);
        Place(clean,w-371,h-63,125,45);Place(start,w-234,h-63,211,45);
        Invalidate();
    }
    void DrawPackage(object o,DrawItemEventArgs e) {
        if(e.Index<0||e.Index>=list.Items.Count)return;
        var p=(Package)list.Items[e.Index];bool on=lib.Active.Contains(p.Id),selected=e.Index==list.SelectedIndex;
        var rect=e.Bounds;
        using(var fill=new SolidBrush(selected?Color.FromArgb(42,58,70):rail))e.Graphics.FillRectangle(fill,rect);
        using(var ink=new SolidBrush(on?mint:muted)){
            if(selected)e.Graphics.FillRectangle(Brushes.SandyBrown,0,rect.Top,Px(3),rect.Height);
            if(on)e.Graphics.FillEllipse(ink,Px(23),rect.Top+Px(29),Px(9),Px(9));
            else using(var pen=new Pen(ink))e.Graphics.DrawEllipse(pen,Px(23),rect.Top+Px(29),Px(9),Px(9));
        }
        var flags=TextFormatFlags.NoPrefix|TextFormatFlags.EndEllipsis|TextFormatFlags.SingleLine;
        TextRenderer.DrawText(e.Graphics,p.Title,itemFont,new Rectangle(Px(46),rect.Top+Px(11),rect.Width-Px(53),Px(25)),white,flags);
        TextRenderer.DrawText(e.Graphics,p.Kind+"    /    "+p.Version,small,new Rectangle(Px(46),rect.Top+Px(37),rect.Width-Px(55),Px(22)),muted,flags);
    }
    void RefreshList(string select) {
        list.BeginUpdate();list.Items.Clear();int index=0;
        var items=lib.Items.OrderBy(x=>x.Id!="prism.bay").Where(p=>(!enabledOnly||lib.Active.Contains(p.Id))&&
            (p.Title+" "+p.Id+" "+p.Kind).IndexOf(search.Text,StringComparison.OrdinalIgnoreCase)>=0);
        foreach(var p in items){if(p.Id==select)index=list.Items.Count;list.Items.Add(p);}
        list.EndUpdate();counter.Text=lib.Active.Count+" enabled   /   "+lib.Items.Count+" installed";
        if(list.Items.Count>0)list.SelectedIndex=index;else Details();
    }
    async void Details() {
        int token=++generation;
        var p=Selected;
        toggle.Enabled=update.Enabled=remove.Enabled=p!=null&&!busy;
        var old=photo.Image;photo.Image=null;if(old!=null)old.Dispose();
        empty.Visible=true;status.Text="";byline.Text=attributes.Text=group.Text="";
        if(p==null){heading.Text="Library";empty.Text="No matching packages";return;}
        bool active=lib.Active.Contains(p.Id);
        toggle.Text=active?"Disable":"Enable";toggle.ForeColor=active?mint:amber;
        group.Text=p.Kind.ToUpperInvariant()+"     /     "+(active?"ENABLED":"DISABLED");
        group.ForeColor=active?mint:amber;heading.Text=p.Title;
        byline.Text=p.Author+"      /      v"+p.Version+"      /      "+p.Id;
        attributes.Text=string.Join("     ·     ",p.Info.ToArray());
        if(p.Needs.Length>0)attributes.Text+="    Requires "+string.Join(", ",p.Needs);
        try{lib.Resolve(lib.Active.Concat(new[]{p.Id}));}catch(Exception e){status.Text=e.Message;}
        empty.Text="Rendering preview…";
        await Task.Delay(145);
        if(token!=generation||busy||IsDisposed)return;
        await previews.WaitAsync();
        try {
            if(token!=generation||busy||IsDisposed)return;
            string file=await Task.Run(()=>lib.Preview(p.Id));
            if(token!=generation||IsDisposed)return;
            using(var source=Image.FromFile(file))photo.Image=new Bitmap(source);
            empty.Visible=false;
        }catch(Exception e){if(token==generation&&!IsDisposed)empty.Text=e.Message;}
        finally{previews.Release();}
    }
    void SetBusy(bool value) {
        busy=value;generation++;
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
            var edits=parts.Where(p=>lib.Get(p.Id)!=null).Select(p=>p.Title+"   "+lib.Get(p.Id).Version+" → "+p.Version).ToArray();
            if(edits.Length>0&&!Ask("Replace these installed versions?\n\n"+string.Join("\n",edits)+"\n\nPrevious versions stay in Archive."))return;
            await Task.Run(()=>lib.Commit(parts));select=parts[0].Id;
            enabledOnly=false;filter.Text="All";search.Clear();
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
                using(var ui=new Manager(lib)){ui.Shown+=delegate{ui.RefreshList(null);};Application.Run(ui);}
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
            ui.LayoutPage();ui.RefreshList("prism.bay");ui.generation++;
            using(var source=Image.FromFile(lib.Preview("prism.bay")))ui.photo.Image=new Bitmap(source);
            ui.empty.Visible=false;ui.Update();
            using(var b=new Bitmap(ui.Width,ui.Height)){ui.DrawToBitmap(b,new Rectangle(Point.Empty,ui.Size));
                if(b.GetPixel(ui.Width/2,ui.Height/2)==bg)throw new Exception("Missing preview");
                b.Save(file);}
        }
    }
}
}