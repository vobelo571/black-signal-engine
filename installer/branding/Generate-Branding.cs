// Original Black Signal geometric mark, authored 2026-12-02.
// Reproduce with Framework csc /r:System.Drawing.dll, then Generator.exe <branding-output-dir>.
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.IO;
using System.Text;

internal static class GenerateBranding
{
    static GraphicsPath Rounded(float x,float y,float width,float height,float radius)
    {
        GraphicsPath p=new GraphicsPath();float d=radius*2;
        p.AddArc(x,y,d,d,180,90);p.AddArc(x+width-d,y,d,d,270,90);
        p.AddArc(x+width-d,y+height-d,d,d,0,90);p.AddArc(x,y+height-d,d,d,90,90);p.CloseFigure();return p;
    }
    static Bitmap Draw(int size)
    {
        int scale=4;Bitmap large=new Bitmap(size*scale,size*scale,PixelFormat.Format32bppArgb);
        using(Graphics g=Graphics.FromImage(large))
        {
            g.Clear(Color.Transparent);g.SmoothingMode=SmoothingMode.AntiAlias;g.PixelOffsetMode=PixelOffsetMode.HighQuality;
            g.ScaleTransform((float)large.Width/256F,(float)large.Height/256F);
            using(GraphicsPath background=Rounded(4,4,248,248,44))using(SolidBrush dark=new SolidBrush(Color.FromArgb(17,23,31)))g.FillPath(dark,background);
            // Deliberate gap on the right, and open upper-left corner: broken signal frame.
            float stroke=Math.Max(9F,256F/size*0.8F);
            using(Pen pen=new Pen(Color.FromArgb(100,122,142),stroke))
            {
                pen.StartCap=LineCap.Round;pen.EndCap=LineCap.Round;pen.LineJoin=LineJoin.Round;
                g.DrawLines(pen,new[]{new PointF(128,32),new PointF(212,80),new PointF(212,124)});
                g.DrawLines(pen,new[]{new PointF(212,154),new PointF(212,176),new PointF(128,224),new PointF(44,176),new PointF(44,80),new PointF(100,48)});
            }
            using(SolidBrush amber=new SolidBrush(Color.FromArgb(255,181,71)))
            {
                g.FillRectangle(amber,82,132,20,42);
                g.FillRectangle(amber,118,106,20,68);
                g.FillRectangle(amber,154,80,20,94);
            }
        }
        Bitmap result=new Bitmap(size,size,PixelFormat.Format32bppArgb);
        using(Graphics g=Graphics.FromImage(result))
        {
            g.CompositingMode=CompositingMode.SourceCopy;g.InterpolationMode=InterpolationMode.HighQualityBicubic;g.PixelOffsetMode=PixelOffsetMode.HighQuality;
            g.DrawImage(large,new Rectangle(0,0,size,size),0,0,large.Width,large.Height,GraphicsUnit.Pixel);
        }
        large.Dispose();return result;
    }
    static void Main(string[] args)
    {
        if(args.Length!=1)throw new ArgumentException("Supply explicit output directory");
        string root=Path.GetFullPath(args[0]);Directory.CreateDirectory(root);
        string svg="<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 256 256\" width=\"256\" height=\"256\"><title>Black Signal — original signal mark</title><rect x=\"4\" y=\"4\" width=\"248\" height=\"248\" rx=\"44\" fill=\"#11171f\"/><path d=\"M128 32 L212 80 L212 124 M212 154 L212 176 L128 224 L44 176 L44 80 L100 48\" fill=\"none\" stroke=\"#647a8e\" stroke-width=\"9\" stroke-linecap=\"round\" stroke-linejoin=\"round\"/><g fill=\"#ffb547\"><rect x=\"82\" y=\"132\" width=\"20\" height=\"42\"/><rect x=\"118\" y=\"106\" width=\"20\" height=\"68\"/><rect x=\"154\" y=\"80\" width=\"20\" height=\"94\"/></g></svg>\n";
        File.WriteAllText(Path.Combine(root,"BlackSignal.svg"),svg,new UTF8Encoding(false));
        foreach(int size in new[]{256,512})using(Bitmap bitmap=Draw(size))bitmap.Save(Path.Combine(root,"BlackSignal-"+size+".png"),ImageFormat.Png);
        int[] sizes={16,24,32,48,64,128,256};List<byte[]> images=new List<byte[]>();
        foreach(int size in sizes)using(Bitmap bitmap=Draw(size))using(MemoryStream stream=new MemoryStream()){bitmap.Save(stream,ImageFormat.Png);images.Add(stream.ToArray());}
        using(BinaryWriter writer=new BinaryWriter(File.Create(Path.Combine(root,"BlackSignal.ico"))))
        {
            writer.Write((ushort)0);writer.Write((ushort)1);writer.Write((ushort)sizes.Length);
            uint offset=(uint)(6+16*sizes.Length);
            for(int i=0;i<sizes.Length;i++)
            {
                writer.Write((byte)(sizes[i]==256?0:sizes[i]));writer.Write((byte)(sizes[i]==256?0:sizes[i]));
                writer.Write((byte)0);writer.Write((byte)0);writer.Write((ushort)1);writer.Write((ushort)32);
                writer.Write((uint)images[i].Length);writer.Write(offset);offset+=(uint)images[i].Length;
            }
            foreach(byte[] bytes in images)writer.Write(bytes);
        }
        // Explicit 1x contact sheet for small-size inspection; no generated imagery.
        using(Bitmap sheet=new Bitmap(512,110,PixelFormat.Format32bppArgb))using(Graphics g=Graphics.FromImage(sheet))
        {
            g.Clear(Color.FromArgb(238,241,245));int x=16;
            foreach(int size in new[]{16,24,32,48,64})using(Bitmap bitmap=Draw(size)){g.DrawImageUnscaled(bitmap,x,12);using(Font font=new Font("Segoe UI",9))g.DrawString(size.ToString(),font,Brushes.Black,x,80);x+=size+22;}
            sheet.Save(Path.Combine(root,"BlackSignal-small-sizes.png"),ImageFormat.Png);
        }
        Console.WriteLine("Generated SVG, PNG 256/512, ICO 16/24/32/48/64/128/256 and small-size preview at "+root);
    }
}
