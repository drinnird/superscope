using Superscope.Flasher;
using System.IO.Compression;
using System.Text.Json;
using System.Buffers.Binary;
void Check(bool value){if(!value)throw new Exception("Test failed");}
void Reject(Action action){try{action();}catch(InvalidDataException){return;}throw new Exception("Invalid package accepted");}
byte[] Make(bool bad=false,bool extra=false){
    byte[] table=new byte[0xc00];Array.Fill(table,(byte)255);
    void Part(int i,byte t,byte sub,uint o,uint n){var s=table.AsSpan(i*32,32);s.Clear();BinaryPrimitives.WriteUInt16LittleEndian(s,0x50aa);s[2]=t;s[3]=sub;BinaryPrimitives.WriteUInt32LittleEndian(s[4..],o);BinaryPrimitives.WriteUInt32LittleEndian(s[8..],n);}
    Part(0,1,2,0x9000,0x5000);Part(1,1,0,0xe000,0x2000);Part(2,0,0x10,0x10000,0x300000);
    var files=new Dictionary<string,byte[]>{{"bootloader.bin",[0xe9,0]},{"partitions.bin",table},{"boot_app0.bin",[1,2]},{"firmware.bin",[0xe9,1]}};
    var parts=FirmwarePackage.Regions.Select(r=>new{name=r.Name,offset=r.Offset,size=files[r.Name].Length,sha256=FirmwarePackage.Sha(files[r.Name])}).ToArray();
    var manifest=new{format="superscope-firmware-v1",board="lilygo-tdisplay-esp32",flash_bytes=0x400000,flash_mode="dio",flash_freq="40m",commit=new string('a',40),run="12-1",tag="superscope-build-12-1",parts};
    if(bad)files["firmware.bin"][1]=2;if(extra)files["../evil"]=[1];files["manifest.json"]=JsonSerializer.SerializeToUtf8Bytes(manifest);
    using var ms=new MemoryStream();using(var zip=new ZipArchive(ms,ZipArchiveMode.Create,true)){foreach(var f in files){using var e=zip.CreateEntry(f.Key).Open();e.Write(f.Value);}}return ms.ToArray();
}
var p=FirmwarePackage.Load(Make());Check(p.Parts.Length==4);Reject(()=>FirmwarePackage.Load(Make(true)));Reject(()=>FirmwarePackage.Load(Make(false,true)));Check(FlashTool.WriteArgs("COM3",115200,p,"test").Contains("0x10000"));Check(!FlashTool.WriteArgs("COM3",115200,p,"test",true).Contains("0xe000"));Check(!FlashTool.WriteArgs("COM3",115200,p,"test",true).Contains("0x1000"));
var serial=new SerialText();Check(serial.Feed("a\r")=="a"&&serial.Feed("\nb\n")=="\r\nb\r\n");
using var doc=JsonDocument.Parse(JsonSerializer.Serialize(new{draft=false,prerelease=false,tag_name="superscope-build-12-1",target_commitish=new string('a',40),published_at="2026-01-01T00:00:00Z",assets=new[]{new{name=FirmwarePackage.AssetName,state="uploaded",size=100,digest="sha256:"+new string('b',64)}}}));Check(ReleaseClient.Parse(doc.RootElement)?.VersionLabel=="Unknown version");Console.WriteLine("PASS: package, tamper, traversal, release, flash args and serial tests");

var blank=new byte[FlashTool.FlashBytes];Array.Fill(blank,(byte)0xff);FlashTool.CheckErased(blank);blank[^1]=0xfe;Reject(()=>FlashTool.CheckErased(blank));Reject(()=>FlashTool.CheckErased(new byte[1]));Check(FlashTool.EraseReadArgs("COM5","readback.bin").Contains("0x400000"));Console.WriteLine("PASS: complete erase readback length/content and arguments");

var program=FlashTool.WriteArgs("COM5",2000000,p,"test",true);Check(program.Contains("0x10000")&&!program.Contains("0x8000")&&!program.Contains("0xe000")&&!program.Contains("0x1000")&&program.Contains("--compress"));Check(FlashTool.FallbackSpeeds(921600).SequenceEqual(new[]{921600,460800,230400,115200}));Check(FlashTool.WriteArgs("COM5",2000000,p,"test",false).Contains("0xe000"));Console.WriteLine("PASS: program-only regions and baud fallback");

Check(ReleaseClient.VersionFromTitle("Superscope v0.2.13 / Flasher v1.3 | abc")=="v0.2.13");
Check(ReleaseClient.VersionFromTitle("Superscope v0.2.8 / Flasher v1.2 | abc")=="v0.2.8");
Check(ReleaseClient.VersionFromTitle(null)=="Unknown version");
Check(ReleaseClient.VersionFromTitle("Superscope build 12-1 / Flasher v1.2")=="Unknown version");
Check(ReleaseClient.VersionFromTitle("Superscope v0.2.13oops")=="Unknown version");
using var named=JsonDocument.Parse(JsonSerializer.Serialize(new{draft=false,prerelease=false,name="Superscope v0.2.13 / Flasher v1.3 | abc",tag_name="superscope-build-12-1",target_commitish=new string('a',40),published_at="2026-01-01T00:00:00Z",assets=new[]{new{name=FirmwarePackage.AssetName,state="uploaded",size=100,digest="sha256:"+new string('b',64)}}}));
var namedRelease=ReleaseClient.Parse(named.RootElement);Check(namedRelease!=null&&namedRelease.VersionLabel=="v0.2.13"&&namedRelease.ToString().StartsWith("v0.2.13 | ")&&namedRelease.ToString().Contains("superscope-build-12-1"));
Console.WriteLine("PASS: GitHub firmware title version, fallback and release display");
