using System.IO.Compression;
using System.Security.Cryptography;
using System.Text.Json;
using System.Text.RegularExpressions;
using System.Buffers.Binary;
namespace Superscope.Flasher;
internal sealed record FlashPart(string Name,int Offset,byte[] Data,string Hash);
internal sealed record FirmwarePackage(string Commit,string Run,FlashPart[] Parts,string Label)
{
    internal const string AssetName="Superscope-Firmware-ESP32.zip";
    internal const int MaxZip=5*1024*1024;
    internal static readonly (string Name,int Offset,int Max)[] Regions=[("bootloader.bin",0x1000,0x7000),("partitions.bin",0x8000,0x1000),("boot_app0.bin",0xe000,0x2000),("firmware.bin",0x10000,0x300000)];
    internal static void Require(bool condition,string message){if(!condition)throw new InvalidDataException(message);}
    internal static string Sha(byte[] b)=>Convert.ToHexString(SHA256.HashData(b)).ToLowerInvariant();
    internal static bool IsHash(string? s)=>s!=null&&Regex.IsMatch(s,@"\A[0-9a-f]{64}\z");
    internal static byte[] BoundedRead(Stream stream,int limit){using var m=new MemoryStream();byte[] b=new byte[8192];int n;while((n=stream.Read(b,0,b.Length))>0){Require(m.Length+n<=limit,"Input exceeds size limit.");m.Write(b,0,n);}return m.ToArray();}
    private static byte[] Read(ZipArchiveEntry e,int limit){Require(e.Length>0&&e.Length<=limit,"Invalid entry size: "+e.FullName);using var s=e.Open();var b=BoundedRead(s,limit);Require(b.LongLength==e.Length,"ZIP size mismatch.");return b;}
    private static void Unique(JsonElement e){if(e.ValueKind==JsonValueKind.Object){var names=new HashSet<string>();foreach(var p in e.EnumerateObject()){Require(names.Add(p.Name),"Duplicate JSON key.");Unique(p.Value);}}else if(e.ValueKind==JsonValueKind.Array)foreach(var item in e.EnumerateArray())Unique(item);}
    internal static FirmwarePackage Load(byte[] zip){
        Require(zip.Length>0&&zip.Length<=MaxZip,"Invalid firmware ZIP size.");
        using var z=new ZipArchive(new MemoryStream(zip,false),ZipArchiveMode.Read);
        var entries=new Dictionary<string,ZipArchiveEntry>(StringComparer.Ordinal);
        foreach(var e in z.Entries){Require(e.FullName=="manifest.json"||Regions.Any(r=>r.Name==e.FullName),"Unexpected ZIP entry: "+e.FullName);Require(entries.TryAdd(e.FullName,e),"Duplicate ZIP entry.");}
        Require(entries.Count==5&&entries.ContainsKey("manifest.json")&&Regions.All(r=>entries.ContainsKey(r.Name)),"Not a Superscope firmware package; select the firmware ZIP, not the source or flasher ZIP.");
        using var doc=JsonDocument.Parse(Read(entries["manifest.json"],16384));var m=doc.RootElement;Unique(m);
        Require(m.GetProperty("format").GetString()=="superscope-firmware-v1"&&m.GetProperty("board").GetString()=="lilygo-tdisplay-esp32"&&m.GetProperty("flash_bytes").GetInt32()==0x400000&&m.GetProperty("flash_mode").GetString()=="dio"&&m.GetProperty("flash_freq").GetString()=="40m","Wrong firmware target or package format.");
        string commit=m.GetProperty("commit").GetString()??"",run=m.GetProperty("run").GetString()??"",tag=m.GetProperty("tag").GetString()??"";
        Require(Regex.IsMatch(commit,@"\A[0-9a-f]{40}\z")&&Regex.IsMatch(run,@"\A[0-9]{1,20}-[0-9]{1,10}\z")&&tag=="superscope-build-"+run,"Invalid build identity.");
        var parts=m.GetProperty("parts").EnumerateArray().ToArray();Require(parts.Length==4,"Expected four firmware regions.");
        var result=new List<FlashPart>();
        foreach(var r in Regions){var p=parts.Where(x=>x.GetProperty("name").GetString()==r.Name).ToArray();Require(p.Length==1,"Missing or duplicate region: "+r.Name);var v=p[0];var b=Read(entries[r.Name],r.Max);string h=v.GetProperty("sha256").GetString()??"";Require(v.GetProperty("offset").GetInt32()==r.Offset&&v.GetProperty("size").GetInt32()==b.Length&&IsHash(h)&&Sha(b)==h,"Firmware region mismatch: "+r.Name);if(r.Name is "bootloader.bin" or "firmware.bin")Require(b[0]==0xe9,"Invalid ESP image header.");if(r.Name=="partitions.bin")CheckPartitions(b);result.Add(new(r.Name,r.Offset,b,h));}
        return new(commit,run,result.ToArray(),"Superscope | "+tag);
    }
    private static void CheckPartitions(byte[] b){bool app=false,ota=false,nvs=false;for(int i=0;i+32<=b.Length;i+=32){ushort magic=BinaryPrimitives.ReadUInt16LittleEndian(b.AsSpan(i));if(magic is 0xffff or 0xebeb)break;Require(magic==0x50aa,"Invalid partition table.");int type=b[i+2],sub=b[i+3];uint offset=BinaryPrimitives.ReadUInt32LittleEndian(b.AsSpan(i+4)),size=BinaryPrimitives.ReadUInt32LittleEndian(b.AsSpan(i+8));Require(size>0&&(ulong)offset+size<=0x400000,"Partition outside flash.");if(type==0){Require(offset==0x10000&&size==0x300000&&!app,"Wrong application partition.");app=true;}if(type==1&&sub==0&&offset==0xe000&&size==0x2000)ota=true;if(type==1&&sub==2&&offset==0x9000&&size==0x5000)nvs=true;}Require(app&&ota&&nvs,"Expected huge_app layout.");}
    internal void Stage(string dir){Directory.CreateDirectory(dir);foreach(var p in Parts){Require(Sha(p.Data)==p.Hash,"Image changed after validation.");File.WriteAllBytes(Path.Combine(dir,p.Name),p.Data);}}
}
