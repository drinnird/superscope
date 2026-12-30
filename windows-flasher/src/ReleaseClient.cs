using System.Text.Json;
using System.Text.RegularExpressions;
namespace Superscope.Flasher;
internal sealed record FirmwareRelease(string Tag,string Commit,DateTimeOffset Timestamp,long Bytes,string Digest,string VersionLabel){public override string ToString()=> $"{VersionLabel} | {Timestamp.ToLocalTime():yyyy-MM-dd HH:mm} | {Commit[..12]} | {Tag}";}
internal static class ReleaseClient{
    private const string Api="https://api.github.com/repos/drinnird/superscope/releases";
    private const string Assets="https://github.com/drinnird/superscope/releases/download/";
    private static readonly HttpClient Http=new(){Timeout=TimeSpan.FromSeconds(60)};
    static ReleaseClient(){Http.DefaultRequestHeaders.UserAgent.ParseAdd("SuperscopeFlasher/1.3");Http.DefaultRequestHeaders.Accept.ParseAdd("application/vnd.github+json");}
    private static async Task<byte[]> Get(string url,int limit,CancellationToken token){using var r=await Http.GetAsync(url,HttpCompletionOption.ResponseHeadersRead,token);r.EnsureSuccessStatusCode();FirmwarePackage.Require(r.Content.Headers.ContentLength is null||r.Content.Headers.ContentLength<=limit,"Download exceeds limit.");using var s=await r.Content.ReadAsStreamAsync(token);using var m=new MemoryStream();byte[] b=new byte[8192];int n;while((n=await s.ReadAsync(b.AsMemory(),token))>0){FirmwarePackage.Require(m.Length+n<=limit,"Download exceeds limit.");m.Write(b,0,n);}return m.ToArray();}
    internal static string VersionFromTitle(string? title){
        var match=Regex.Match(title??"", @"\ASuperscope\s+(v[0-9]{1,6}\.[0-9]{1,6}\.[0-9]{1,6})(?=\s|\z)",RegexOptions.CultureInvariant);
        return match.Success?match.Groups[1].Value:"Unknown version";
    }
    internal static FirmwareRelease? Parse(JsonElement r){
        if(r.GetProperty("draft").GetBoolean()||r.GetProperty("prerelease").GetBoolean())return null;
        string tag=r.GetProperty("tag_name").GetString()??"",commit=r.GetProperty("target_commitish").GetString()??"";
        if(!Regex.IsMatch(tag,@"\Asuperscope-build-[0-9]{1,20}-[0-9]{1,10}\z")||!Regex.IsMatch(commit,@"\A[0-9a-f]{40}\z"))return null;
        if(!DateTimeOffset.TryParse(r.GetProperty("published_at").GetString(),out var stamp))return null;
        var a=r.GetProperty("assets").EnumerateArray().Where(x=>x.GetProperty("name").GetString()==FirmwarePackage.AssetName).ToArray();if(a.Length!=1||a[0].GetProperty("state").GetString()!="uploaded")return null;
        long size=a[0].GetProperty("size").GetInt64();string d=a[0].TryGetProperty("digest",out var dv)?dv.GetString()??"":"";
        if(size<=0||size>FirmwarePackage.MaxZip||!d.StartsWith("sha256:",StringComparison.Ordinal)||!FirmwarePackage.IsHash(d[7..]))return null;
        string? title=r.TryGetProperty("name",out var nv)&&nv.ValueKind==JsonValueKind.String?nv.GetString():null;
        return new(tag,commit,stamp,size,d[7..],VersionFromTitle(title));
    }
    internal static async Task<FirmwareRelease[]> List(CancellationToken token){var list=new List<FirmwareRelease>();for(int page=1;page<=5;page++){using var j=JsonDocument.Parse(await Get(Api+"?per_page=50&page="+page,8*1024*1024,token));foreach(var r in j.RootElement.EnumerateArray()){var item=Parse(r);if(item!=null)list.Add(item);}if(j.RootElement.GetArrayLength()<50)break;}return list.OrderByDescending(x=>x.Timestamp).ToArray();}
    internal static async Task<FirmwarePackage> Download(FirmwareRelease r,CancellationToken token){var b=await Get(Assets+r.Tag+"/"+FirmwarePackage.AssetName,FirmwarePackage.MaxZip,token);FirmwarePackage.Require(b.LongLength==r.Bytes&&FirmwarePackage.Sha(b)==r.Digest,"GitHub asset digest or length mismatch.");var p=FirmwarePackage.Load(b);FirmwarePackage.Require(p.Commit==r.Commit&&"superscope-build-"+p.Run==r.Tag,"Release identity differs from manifest.");return p with {Label=$"Superscope {r.VersionLabel} | {r.Tag}"};}
}
