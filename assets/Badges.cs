using System;
using System.IO;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
// Vector master at 256 units. Each Windows size gets its own antialiased PNG.
class Badges {
    static PointF[] PathOf(params int[] p) {
        PointF[] a=new PointF[p.Length/2];
        for(int i=0;i<a.Length;i++) a[i]=new PointF(p[2*i],p[2*i+1]);
        return a;
    }
    static void Make(bool manager) {
        int[] sizes={16,24,32,48,64,96,128,256};
        using(var file=new BinaryWriter(File.Create(manager?"assets/RevlineManager.ico":"assets/Revline.ico"))) {
            file.Write((short)0);file.Write((short)1);file.Write((short)sizes.Length);
            int offset=6+16*sizes.Length;
            foreach(int n in sizes) using(var image=new Bitmap(n,n)) using(var g=Graphics.FromImage(image))
            using(var dark=new LinearGradientBrush(new Rectangle(0,0,n,n),Color.FromArgb(32,51,67),Color.FromArgb(5,13,23),64))
            using(var accent=new SolidBrush(manager?Color.FromArgb(255,162,88):Color.FromArgb(86,244,208)))
            using(var shape=new GraphicsPath()) using(var stream=new MemoryStream()) {
                g.SmoothingMode=SmoothingMode.AntiAlias;
                g.ScaleTransform(n/256f,n/256f);
                dark.ScaleTransform(256f/n,256f/n);
                for(int j=0;j<4;j++)shape.AddArc(j==0||j==3?5:157,j<2?5:157,94,94,180+90*j,90);
                shape.CloseFigure();g.FillPath(dark,shape);
                if(manager) {g.TranslateTransform(14,-5);g.ScaleTransform(.89f,.89f);}
                g.FillPolygon(Brushes.White,PathOf(55,69,199,69,219,89,202,132,167,146,203,193,150,193,108,131,168,116,173,103,42,103));
                g.FillPolygon(accent,PathOf(68,116,108,116,79,193,38,193));
                if(manager) {
                    g.ResetTransform();g.ScaleTransform(n/256f,n/256f);
                    g.FillPolygon(accent,PathOf(37,186,203,186,191,212,25,212));
                    g.FillPolygon(accent,PathOf(64,35,226,35,221,46,59,46));
                } else {
                    g.FillPolygon(accent,PathOf(62,47,138,47,134,56,58,56));
                    g.FillPolygon(accent,PathOf(150,47,195,47,191,56,146,56));
                }
                image.Save(stream,ImageFormat.Png);
                file.BaseStream.Position=6+Array.IndexOf(sizes,n)*16;
                file.Write((byte)n);file.Write((byte)n);file.Write((short)0);file.Write((short)1);
                file.Write((short)32);file.Write((int)stream.Length);file.Write(offset);
                file.BaseStream.Position=offset;file.Write(stream.ToArray());offset+=(int)stream.Length;
            }
        }
    }
    static void Main(){Make(false);Make(true);}
}
