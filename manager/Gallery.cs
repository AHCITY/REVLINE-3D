using System;
using System.IO;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Linq;
using System.Text.RegularExpressions;
using System.Security.Cryptography;
using System.Text;

namespace Revline {
internal static class Gallery {
    internal const int ImageLimit=12*1024*1024;
    internal static bool IsImage(string path) {
        return Regex.IsMatch(path,@"\.(jpe?g|png|bmp)$",RegexOptions.IgnoreCase|RegexOptions.CultureInvariant);
    }
    static bool SizeOK(int w,int h) {
        return w>0&&h>0&&w<=8192&&h<=8192&&(long)w*h<=16777216;
    }
    static int Big16(BinaryReader r){return r.ReadByte()*256+r.ReadByte();}
    static int Big32(BinaryReader r){return Big16(r)*65536+Big16(r);}
    // Bound decompression before asking GDI+ to decode a creator-supplied image.
    static bool Header(Stream stream,string ext) {
        using(var r=new BinaryReader(stream,Encoding.ASCII,true)){
            if(ext==".png"){
                return r.ReadUInt64()==0x0a1a0a0d474e5089UL&&Big32(r)==13&&Big32(r)==0x49484452&&SizeOK(Big32(r),Big32(r));
            }
            if(ext==".bmp"){
                if(r.ReadUInt16()!=0x4d42)return false;
                stream.Position=14;
                return r.ReadUInt32()>=40&&SizeOK(r.ReadInt32(),Math.Abs(r.ReadInt32()));
            }
            if(Big16(r)!=0xffd8)return false;
            for(int segment=0;segment<512;segment++){
                if(r.ReadByte()!=255)return false;
                int marker;do marker=r.ReadByte();while(marker==255);
                int len=Big16(r);
                if(len<2||marker==0xda||marker==0xd9)return false;
                if(marker>=0xc0&&marker<=0xc2){
                    return len>=8&&r.ReadByte()==8&&SizeOK(Big16(r),Big16(r));
                }
                stream.Position+=len-2;
            }
            return false;
        }
    }
    internal static string Hash(string text) {
        using(var sha=SHA256.Create())
            return BitConverter.ToString(sha.ComputeHash(Encoding.UTF8.GetBytes(text)),0,12).Replace("-","");
    }
    internal static void Trim(string folder) {
        long total=0;
        foreach(var file in new DirectoryInfo(folder).EnumerateFiles().OrderByDescending(f=>f.LastWriteTimeUtc)){
            if(!Regex.IsMatch(file.Name,@"^[a-z0-9._-]+-(?:[a-f0-9]{24}|[a-f0-9]{8})\.(jpg|png)$",RegexOptions.IgnoreCase))continue;
            try{
                if((total+=file.Length)>128*1024*1024)file.Delete();
            }catch(IOException){}catch(UnauthorizedAccessException){}
        }
    }
    internal static string Cached(string dir,string id,string path,int width,bool icon=false) {
        string temp=null;
        try {
            var info=new FileInfo(path);
            if(!info.Exists||info.Length>ImageLimit||(info.Attributes&FileAttributes.ReparsePoint)!=0)return null;
            width=Math.Min(2048,Math.Max(32,width));
            string target=Path.Combine(dir,id+"-"+Hash(info.FullName+"|"+info.Length+"|"+info.LastWriteTimeUtc.Ticks+"|"+info.CreationTimeUtc.Ticks+"|"+width)+(icon?".png":".jpg"));
            if(File.Exists(target))return target;
            using(var stream=File.OpenRead(path)){
                if(stream.Length>ImageLimit||!Header(stream,info.Extension.ToLowerInvariant()))return null;
                stream.Position=0;
                using(var img=Image.FromStream(stream,false,true)){
                    if(!SizeOK(img.Width,img.Height))return null;
                    if(img.PropertyIdList.Contains(274)){
                        int o=img.GetPropertyItem(274).Value[0];
                        if(o==6)img.RotateFlip(RotateFlipType.Rotate90FlipNone);
                        if(o==8)img.RotateFlip(RotateFlipType.Rotate270FlipNone);
                        if(o==3)img.RotateFlip(RotateFlipType.Rotate180FlipNone);
                    }
                    double scale=Math.Min(1.0,(double)width/Math.Max(img.Width,img.Height));
                    int w=Math.Max(1,(int)Math.Round(img.Width*scale)),h=Math.Max(1,(int)Math.Round(img.Height*scale));
                    using(var dest=new Bitmap(w,h,icon?PixelFormat.Format32bppArgb:PixelFormat.Format24bppRgb)){
                        using(var g=Graphics.FromImage(dest)){
                            g.Clear(icon?Color.Transparent:Color.FromArgb(16,21,28));
                            g.InterpolationMode=InterpolationMode.HighQualityBicubic;
                            g.PixelOffsetMode=PixelOffsetMode.HighQuality;
                            g.DrawImage(img,new Rectangle(0,0,w,h));
                        }
                        temp=Path.Combine(dir,Guid.NewGuid().ToString("N")+".tmp");
                        if(icon)dest.Save(temp,ImageFormat.Png);
                        else using(var enc=new EncoderParameters(1)){
                            enc.Param[0]=new EncoderParameter(System.Drawing.Imaging.Encoder.Quality,93L);
                            dest.Save(temp,ImageCodecInfo.GetImageEncoders().First(e=>e.FormatID==ImageFormat.Jpeg.Guid),enc);
                        }
                    }
                }
            }
            try {File.Move(temp,target);temp=null;}catch(IOException){if(!File.Exists(target))throw;}
            return target;
        }catch(Exception){return null;}
        finally{if(temp!=null&&File.Exists(temp))File.Delete(temp);}
    }
}
}
