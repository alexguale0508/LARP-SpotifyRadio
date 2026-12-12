// GPL-3.0-or-later. C# port of the upstream prepare-wktt-logo.mjs layout
// by Alex Guale Muñoz. Rewritten 2026-12-11 for the YTMDesktop installer.
using System;
using System.IO;
using System.IO.Compression;
using System.Linq;

static class Artwork {
    const int Offset=169357312, TileSize=32768;
    static long Physical(uint a){return (a&0x03ffffffu)*256L;}
    static long Logical(uint a,uint b){return 4096L+(b&0xfffffu)*16384L+(a>>30)*4096L;}
    static uint Word(byte[] b,int p){return BitConverter.ToUInt32(b,p);}
    static void Put(byte[] b,int p,uint n){Buffer.BlockCopy(BitConverter.GetBytes(n),0,b,p,4);}
    static void Need(bool ok){if(!ok)throw new InvalidDataException("WKTT archive validation failed. No artwork was installed.");}
    static byte[] Read(Stream s,long p,long len){
        Need(p>=0 && len>0 && len<=256*1024*1024 && p+len<=s.Length);
        var b=new byte[(int)len];s.Position=p;
        for(int i=0,n;i<b.Length;i+=n){n=s.Read(b,i,b.Length-i);Need(n>0);}
        return b;
    }
    static uint Adler(byte[] b){
        uint a=1,c=0;
        foreach(byte x in b){a=(a+x)%65521;c=(c+a)%65521;}
        return (c<<16)|a;
    }
    static byte[] Inflate(byte[] packed,long size) {
        Need(packed.Length>=7 && size>=TileSize && size<=256*1024*1024 &&
            (packed[0]&15)==8 && ((packed[0]<<8)+packed[1])%31==0 && (packed[1]&32)==0);
        var output=new byte[(int)size];
        using(var data=new MemoryStream(packed,2,packed.Length-6,false))
        using(var zip=new DeflateStream(data,CompressionMode.Decompress)){
            for(int i=0,n;i<output.Length;i+=n){n=zip.Read(output,i,output.Length-i);Need(n>0);}
            Need(zip.ReadByte()==-1);
        }
        uint sum=Adler(output);
        for(int i=0;i<4;i++)Need(packed[packed.Length-1-i]==(byte)(sum>>(8*i)));
        return output;
    }
    static byte[] Deflate(byte[] data){
        using(var s=new MemoryStream()){
            s.WriteByte(0x78);s.WriteByte(0x9c);
            using(var zip=new DeflateStream(s,CompressionLevel.Optimal,true))zip.Write(data,0,data.Length);
            uint sum=Adler(data);
            for(int i=3;i>=0;i--)s.WriteByte((byte)(sum>>(8*i)));
            return s.ToArray();
        }
    }
    static void Copy(Stream src,Stream dst,long start,long end){
        src.Position=start;
        var buffer=new byte[1024*1024];
        while(src.Position<end){
            int count=src.Read(buffer,0,(int)Math.Min(end-src.Position,buffer.Length));
            Need(count>0);dst.Write(buffer,0,count);
        }
    }
    sealed class Block {
        internal byte[] prefix,raw;
        internal long first,start,end;
        internal int index,rows,offset;
    }
    static Block Parse(Stream input){
        var head=Read(input,0,32);
        Need(System.Text.Encoding.ASCII.GetString(head,0,4)=="RDS5");
        int rows=checked((int)Word(head,4)-1);
        long first=Physical(Word(head,24));
        Need(rows>=2 && first>=24L+8L*rows && first<input.Length);
        byte[] prefix=Read(input,0,first);
        Block found=null;
        for(int i=0;i<rows-1;i++){
            int p=24+i*8;
            uint a=Word(prefix,p),b=Word(prefix,p+4),na=Word(prefix,p+8),nb=Word(prefix,p+12);
            long pos=Logical(a,b),next=Logical(na,nb);
            if(pos>Offset || next<Offset+TileSize)continue;
            long start=Physical(a),end=Physical(na);
            Need(found==null && ((a>>24)&0x3c)==0x20 && start>=first && end<=input.Length);
            var raw=Inflate(Read(input,start,end-start-(b>>20)),next-pos);
            found=new Block{prefix=prefix,raw=raw,first=first,start=start,end=end,
                index=i,rows=rows,offset=checked((int)(Offset-pos))};
        }
        Need(found!=null);return found;
    }
    internal static void Patch(string source,string temp,byte[] tile){
        Need(tile.Length==TileSize);
        using(var input=File.OpenRead(source)){
            var b=Parse(input);
            Buffer.BlockCopy(tile,0,b.raw,b.offset,TileSize);
            byte[] packed=Deflate(b.raw);
            int pad=(256-packed.Length%256)%256;
            long delta=packed.Length+pad-(b.end-b.start);
            int pos=28+8*b.index;
            Put(b.prefix,pos,(Word(b.prefix,pos)&0xfffffu)|((uint)pad<<20));
            for(int j=b.index+1;j<b.rows;j++){
                int p=24+j*8;uint a=Word(b.prefix,p);
                long physical=Physical(a);
                if(physical==0)continue;
                long units=(physical+delta)/256;
                Need(units>0 && units<=0x03ffffff && (physical+delta)%256==0);
                Put(b.prefix,p,(a&0xfc000000u)|(uint)units);
            }
            using(var output=new FileStream(temp,FileMode.CreateNew,FileAccess.ReadWrite,FileShare.None)){
                output.Write(b.prefix,0,b.prefix.Length);
                Copy(input,output,b.first,b.start);
                output.Write(packed,0,packed.Length);output.Write(new byte[pad],0,pad);
                Copy(input,output,b.end,input.Length);
                output.Flush(true);
                Need(output.Length==input.Length+delta);
                var check=Parse(output);
                Need(check.offset==b.offset && check.raw.SequenceEqual(b.raw));
            }
        }
    }
}
