using System;
using System.Drawing;
using System.Collections.Generic;
using System.Windows.Forms;
namespace Revline {
internal sealed class LibraryList:Control {
    internal readonly List<Package> Items=new List<Package>();
    internal int ItemHeight=75;
    internal event DrawItemEventHandler DrawItem;
    internal event EventHandler SelectedIndexChanged;
    readonly Timer timer=new Timer{Interval=15};
    int selected=-1,offset,target,grab=-1;
    int Max {get{return Math.Max(0,Items.Count*ItemHeight-Height);}}
    int Bar {get{return Math.Max(10,ItemHeight/6);}}
    int Thumb {get{return Math.Min(Height,Math.Max(Bar*3,(int)((long)Height*Height/Math.Max(1,Height+Max))));}}
    int TopY {get{return (int)((long)offset*(Height-Thumb)/Math.Max(1,Max));}}
    internal int TopIndex {get{return offset/ItemHeight;}}
    internal Package SelectedItem {get{return selected<0||selected>=Items.Count?null:Items[selected];}}
    internal int SelectedIndex {
        get{return selected;}
        set{
            if(value<0||value>=Items.Count)return;
            bool changed=value!=selected;selected=value;
            ScrollTo(Math.Max(value*ItemHeight+ItemHeight-Height,Math.Min(value*ItemHeight,offset)),false);
            Invalidate();
            if(changed&&SelectedIndexChanged!=null)SelectedIndexChanged(this,EventArgs.Empty);
        }
    }
    internal LibraryList(){
        DoubleBuffered=true;ResizeRedraw=true;TabStop=true;AccessibleRole=AccessibleRole.List;
        timer.Tick+=delegate{
            int d=target-offset;
            offset+=Math.Abs(d)<4?d:(int)(d*.45);
            if(offset==target)timer.Stop();
            Invalidate();
        };
    }
    internal void BeginUpdate(){selected=-1;}
    internal void EndUpdate(){ScrollTo(offset,false);Invalidate();}
    void ScrollTo(int y,bool smooth){
        target=Math.Max(0,Math.Min(Max,y));
        if(smooth)timer.Start();else{timer.Stop();offset=target;Invalidate();}
    }
    protected override void OnResize(EventArgs e){base.OnResize(e);ScrollTo(offset,false);}
    protected override void OnMouseWheel(MouseEventArgs e){
        int lines=SystemInformation.MouseWheelScrollLines;
        ScrollTo(target-(int)Math.Round(e.Delta*(lines<0?Height:lines*ItemHeight/3.0)/120),true);
    }
    protected override void OnMouseDown(MouseEventArgs e){
        if(e.Button!=MouseButtons.Left)return;
        Focus();ScrollTo(offset,false);
        if(Max>0&&e.X>=Width-Bar){
            grab=e.Y>=TopY&&e.Y<TopY+Thumb?e.Y-TopY:Thumb/2;
            Capture=true;OnMouseMove(e);return;
        }
        SelectedIndex=(offset+e.Y)/ItemHeight;
    }
    protected override void OnMouseCaptureChanged(EventArgs e){if(!Capture)grab=-1;base.OnMouseCaptureChanged(e);}
    protected override void OnMouseMove(MouseEventArgs e){
        if(grab>=0&&Capture)ScrollTo((int)((long)(e.Y-grab)*Max/Math.Max(1,Height-Thumb)),false);
    }
    protected override void OnDoubleClick(EventArgs e){
        var p=PointToClient(Cursor.Position);
        if((Max==0||p.X<Width-Bar)&&(p.Y+offset)/ItemHeight==selected)base.OnDoubleClick(e);
    }
    protected override bool IsInputKey(Keys k){return (k>=Keys.PageUp&&k<=Keys.Down)||base.IsInputKey(k);}
    protected override void OnKeyDown(KeyEventArgs e){
        int page=Math.Max(1,Height/ItemHeight);
        switch(e.KeyCode){
            case Keys.Home:SelectedIndex=0;break;
            case Keys.End:SelectedIndex=Items.Count-1;break;
            case Keys.Up:SelectedIndex=selected-1;break;
            case Keys.Down:SelectedIndex=selected+1;break;
            case Keys.PageUp:SelectedIndex=Math.Max(0,selected-page);break;
            case Keys.PageDown:SelectedIndex=Math.Min(Items.Count-1,selected+page);break;
            default:base.OnKeyDown(e);return;
        }
        e.Handled=true;
    }
    protected override void OnPaint(PaintEventArgs e){
        for(int i=TopIndex;i<Items.Count&&i*ItemHeight-offset<Height;i++)
            DrawItem(this,new DrawItemEventArgs(e.Graphics,Font,new Rectangle(0,i*ItemHeight-offset,Width-(Max>0?Bar:0),ItemHeight),i,DrawItemState.None));
        if(Max>0)using(var pen=new Pen(grab<0?Color.FromArgb(92,116,132):Color.FromArgb(108,237,205),Bar*.48f)){
            pen.StartCap=pen.EndCap=System.Drawing.Drawing2D.LineCap.Round;
            e.Graphics.SmoothingMode=System.Drawing.Drawing2D.SmoothingMode.AntiAlias;
            e.Graphics.DrawLine(pen,Width-Bar/2,TopY+Bar/2,Width-Bar/2,TopY+Thumb-Bar/2);
        }
    }
    protected override void Dispose(bool disposing){if(disposing)timer.Dispose();base.Dispose(disposing);}
}
}
