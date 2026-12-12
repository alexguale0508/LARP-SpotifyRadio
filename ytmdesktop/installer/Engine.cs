// YouTube Music Radio for LARP, installer 1.2.0-alpha.12, GPL-3.0-or-later.
using System;
using System.IO;
using System.Text;
using System.Security.Cryptography;
using System.Collections.Generic;
using System.Diagnostics;
using System.Reflection;
using System.Linq;
using System.Text.RegularExpressions;
using System.Globalization;

sealed class Engine {
    internal const string Version="1.2.0-alpha.12";
    string PopupFlag {get{return Path.Combine(Mods,"YTMusicRadio.popups.enabled");}}
    internal bool Popups {get{return File.Exists(PopupFlag);}}
    internal bool EnablePopups;
    string ManualPlayFlag {get{return Path.Combine(Mods,"YTMusicRadio.autoplay.disabled");}}
    internal bool AutoPlay {get{return !File.Exists(ManualPlayFlag);}}
    internal bool EnableAutoPlay=true;
    internal const string Stock="dc983ed7f6b78d1693fa5757f17c03bafb790e851594fdf4d412579b61d867f6";
    const string backup=".ytmusic-original";
    internal const string Plugin="zYTMusicRadioTrial.dll", Audio="YTMusicSpatialAudio.exe",
        Metadata="YTMusicRadioMetadata.exe", Config="YTMusicRadio.ini", Script="Configure Audio.cmd";
    static readonly string[] Files={Audio,Metadata,Script,Config,Plugin};
    internal readonly string Root,Mods;
    readonly string expected;
    string Receipt {get{return Path.Combine(Mods,"YTMusicRadio.artwork");}}
    internal bool Installed {get{return File.Exists(Path.Combine(Mods,Plugin));}}
    internal bool HasArt {get{return File.Exists(Receipt);}}
    internal static byte[] Data(string name) {
        using(var s=Assembly.GetExecutingAssembly().GetManifestResourceStream(name))
        using(var b=new MemoryStream()){
            if(s==null)throw new InvalidDataException("Setup component missing: "+name);
            s.CopyTo(b);return b.ToArray();
        }
    }
    static string Hex(byte[] b){return BitConverter.ToString(b).Replace("-","").ToLowerInvariant();}
    internal static string Hash(string path){
        using(var sha=SHA256.Create())using(var s=File.OpenRead(path))return Hex(sha.ComputeHash(s));
    }
    static string Digest(byte[] b){using(var sha=SHA256.Create())return Hex(sha.ComputeHash(b));}
    static bool Same(string a,string b){return String.Equals(a,b,StringComparison.OrdinalIgnoreCase);}
    static void Require(bool ok,string message){if(!ok)throw new InvalidOperationException(message);}
    static string Clean(string p){return Path.GetFullPath(p.Trim().Trim('"'));}
    static string Archive(string folder){
        Require(!String.IsNullOrWhiteSpace(folder),"Select the game folder containing the data subfolder.");
        return Path.Combine(Clean(folder),"data","ttdb","ui","ttdb_ui.ttpf");
    }
    internal static string FindRoot(string path){
        if(String.IsNullOrWhiteSpace(path))return null;
        try{
            if(File.Exists(path))path=Path.GetDirectoryName(Clean(path));
            var d=new DirectoryInfo(Clean(path));
            if(Same(d.Name,"mods"))d=d.Parent;
            if(d==null)return null;
            if(Same(d.Name,"bin") && d.Parent!=null && File.Exists(Path.Combine(d.FullName,"larp.exe")))d=d.Parent;
            if(File.Exists(Path.Combine(d.FullName,"larp.exe"))||File.Exists(Path.Combine(d.FullName,"bin","larp.exe")))return d.FullName;
        } catch{}
        return null;
    }
    internal Engine(string path,string stock=Stock){
        Root=FindRoot(path);
        Require(Root!=null,"Choose the LARP folder containing larp.exe or bin/larp.exe.");
        expected=stock;
        var all=new[]{Path.Combine(Root,"mods"),Path.Combine(Root,"bin","mods")};
        var prior=all.Where(m=>File.Exists(Path.Combine(m,Plugin))||File.Exists(Path.Combine(m,"YTMusicRadio.artwork"))).ToArray();
        Require(prior.Length<2,"Two YTMusic installations found. Resolve the duplicate first.");
        var hooks=all.Where(m=>File.Exists(Path.Combine(m,"ViceHook.dll"))).ToArray();
        Require(prior.Length>0||hooks.Length==1,"Expected one active ViceHook.dll in mods or bin/mods.");
        Mods=prior.Length>0?prior[0]:hooks[0];
    }
    internal string Game(){
        if(HasArt)return File.ReadAllLines(Receipt)[0];
        foreach(var parent in new[]{Root,Path.Combine(Root,"bin")}){
            string file=Path.Combine(parent,"game-dir.txt");
            if(!File.Exists(file))continue;
            string value=File.ReadAllText(file).Trim().Trim('"');
            if(value.Length>0)return Clean(Path.IsPathRooted(value)?value:Path.Combine(parent,value));
        }
        return "";
    }
    static void Stopped(){
        foreach(var p in Process.GetProcesses()){
            using(p){
                string n;
                try{n=p.ProcessName;}catch{continue;}
                if(Regex.IsMatch(n,@"^(larp|game_scarlett.*|YTMusicSpatialAudio|YTMusicRadioMetadata|SpotifySpatialAudio|SpotifyRadioMetadata)$",RegexOptions.IgnoreCase))
                    throw new InvalidOperationException("Close "+n+" and wait for the audio helpers to exit.");
            }
        }
    }
    static bool Known(string name,string digest){
        return Digest(Data(name))==digest ||
            (name==Plugin && digest=="1faae59af51ac1853ee415f135d4d7eafa6ce9ec54a4186d14f1d517a806f66a") ||
            (name==Metadata && digest=="3ea93ecb5f445ccda1fb634ee9a5e781ec2cc1faf1cfa5ff85514a76b0876465") ||
            (name==Plugin && digest=="c25d67f2ab32cc4a3fccc0155b149ca5e369b607718907fd573c3e951d9966a3") ||
            (name==Audio && digest=="511df55dfb8030a5ba1ae5b4d6d9b080ef07349026ff6af0e7978199efaada15") ||
            (name==Metadata && digest=="3ca359a477d3815a1d3ca764e046ecc3e13ae731036872135417dbc8b628448b") ||
            (name==Plugin && digest=="2d27555eca8cfc33455d4948287d9a685b83bc74615accbb0b98721cdacc7af8") ||
            (name==Plugin && digest=="a38851c8704fa5518d0be6c12d2c2c2ccc5a2cb5056b68cd75a0c71ff04909e5") ||
            (name==Plugin && digest=="623dbd9ae77e7a99c3369e2c9bd5940657a24e1f3e126c6a4868d40e13fdb815") ||
            (name==Plugin && digest=="39c4ee4ce2f344999e237141e882ee99151a075a6d8a025a6247e0ffbcb361c9") ||
            (name==Metadata && digest=="0d7e643adcaae9d7c4efb519a6dec54018cceadfbbcf09bfc0f9ceccce495d5e") ||
            (name==Audio && digest=="3b9c37448d407d960279bfe150c859a5c835b0616461d6e732e13c955db06cdc") ||
            (name==Script && digest=="a67e2b0af02d3b5334ae43f4dfef3a0b6f403b64cd0ee5a7e945cbf2bf006718") ||
            (name==Audio && digest=="d714d236eff5fefface3c149029bd89a6a64c356b9eb2123e74e895ed9abbb01") ||
            (name==Script && digest=="2ee073487b26d535f8274e9e5ac4f92d137492f16d7f775b4069606ab7d307af");
    }
    static void Safe(string file) {
        Require(!Directory.Exists(file),"A directory blocks "+file);
        if(File.Exists(file))Require((File.GetAttributes(file)&FileAttributes.ReparsePoint)==0,"A linked file cannot be changed: "+file);
    }
    void CheckFiles(){
        foreach(var name in Files){
            var p=Path.Combine(Mods,name);Safe(p);
            if(!File.Exists(p)||name==Config)continue;
            Require(Known(name,Hash(p)),"Unrecognized or modified "+name+". Back it up and move it out of mods first.");
        }
    }
    void CheckInstall(){
        Require(File.Exists(Path.Combine(Mods,"ViceHook.dll")),"ViceHook.dll is missing beside the plugin.");
        foreach(var dir in new[]{Root,Path.Combine(Root,"bin")}){
            foreach(var file in new[]{"SpotifyRadio-install.json","mods/zSpotifyRadioTrial.dll","mods/SpotifyRadioTrial.dll"})
                Require(!File.Exists(Path.Combine(dir,file)),"Uninstall Spotify Radio first. Both mods use WKTT.");
        }
        CheckFiles();
    }
    string VerifiedArchive(string game){
        string[] lines=File.ReadAllLines(Receipt);
        Require(lines.Length==2 && Same(Clean(lines[0]),Clean(game)),"Select the original game folder used for the artwork.");
        string target=Archive(game);Safe(target);Safe(target+backup);
        Require(File.Exists(target+backup)&&Hash(target+backup)==expected,"Original artwork backup missing or changed. No files replaced.");
        Require(File.Exists(target)&&Hash(target)==lines[1],"Game UI archive has changed since installation. Restore or reconcile other changes first.");
        return target;
    }
    // Changes use same-directory atomic replacements with reverse-order rollback.
    sealed class Transaction : IDisposable {
        readonly Stack<Action> undo=new Stack<Action>();
        readonly List<string> discard=new List<string>();
        bool done;
        public string Temp(string p){
            string name=p+".ytm-"+Guid.NewGuid().ToString("N")+".tmp";
            discard.Add(name);return name;
        }
        public void Place(string temp,string dest,string keep=null){
            if(File.Exists(dest)){
                string old=keep??Temp(dest);
                Require(!File.Exists(old),"Backup already exists: "+old);
                File.Replace(temp,dest,old);
                undo.Push(()=>File.Replace(old,dest,temp));
            }else{
                File.Move(temp,dest);undo.Push(()=>File.Move(dest,temp));
            }
        }
        public void Remove(string file){
            if(!File.Exists(file))return;
            string held=Temp(file);File.Move(file,held);undo.Push(()=>File.Move(held,file));
        }
        public void Commit(){done=true;}
        public void Dispose(){
            bool failed=false;
            if(!done)while(undo.Count>0)try{undo.Pop()();}catch{failed=true;}
            if(failed)throw new IOException("Rollback incomplete. Keep all .ytm-* files and .ytmusic-original for recovery.");
            foreach(var p in discard)try{File.Delete(p);}catch{}
        }
    }
    internal void Apply(string action,string game,bool art,Action<string> progress) {
        bool install=action=="install", remove=action=="uninstall";
        Require(install||remove||action=="restore","Unknown setup operation.");
        Stopped(); Safe(Receipt);
        if(install)CheckInstall();else if(remove)CheckFiles();
        bool restore=!install&&HasArt, add=install&&art&&!HasArt;
        Require(install||remove||restore,"No managed artwork to restore.");
        string archive=null,packed=null,patched=null;
        progress("Checking files and backups...");
        if(HasArt)archive=VerifiedArchive(game);
        using(var tx=new Transaction()){
            if(add){
                archive=Archive(game); Safe(archive);Safe(archive+backup);
                Require(File.Exists(archive),"Could not find data/ttdb/ui/ttdb_ui.ttpf. Select the game root or disable artwork.");
                Require(!File.Exists(archive+backup),"A backup already exists. Preserve it and check for an earlier installation.");
                Require(Hash(archive)==expected,"Unsupported or modified UI archive. No files changed. Disable artwork to install only the audio mod.");
                progress("Preparing and verifying the WKTT texture...");
                packed=tx.Temp(archive);
                Artwork.Patch(archive,packed,Data("station.tile"));
                patched=Hash(packed);
            }
            progress("Applying verified files...");
            Stopped();
            if(install){
                Safe(ManualPlayFlag);
                if(!EnableAutoPlay && AutoPlay){
                    var manual=tx.Temp(ManualPlayFlag);
                    File.WriteAllBytes(manual,new byte[0]);
                    tx.Place(manual,ManualPlayFlag);
                }else if(EnableAutoPlay && !AutoPlay){
                    Require(new FileInfo(ManualPlayFlag).Length==0,"Unexpected nonempty file: "+ManualPlayFlag);
                    tx.Remove(ManualPlayFlag);
                }
                Safe(PopupFlag);
                if(EnablePopups && !Popups){
                    var flag=tx.Temp(PopupFlag);
                    File.WriteAllBytes(flag,new byte[0]);
                    tx.Place(flag,PopupFlag);
                }else if(!EnablePopups && Popups){
                    Require(new FileInfo(PopupFlag).Length==0,"Unexpected nonempty file: "+PopupFlag);
                    tx.Remove(PopupFlag);
                }
                foreach(string name in Files){
                    string path=Path.Combine(Mods,name);
                    if(name==Config&&File.Exists(path))continue;
                    byte[] payload=Data(name);
                    if(File.Exists(path)&&Hash(path)==Digest(payload))continue;
                    string temp=tx.Temp(path);File.WriteAllBytes(temp,payload);
                    Require(Hash(temp)==Digest(payload),"Staged file did not verify: "+name);
                    tx.Place(temp,path);
                }
            }
            if(add){
                var receiptTemp=tx.Temp(Receipt);
                File.WriteAllLines(receiptTemp,new[]{Clean(game),patched},Encoding.UTF8);
                Require(Hash(archive)==expected,"Archive changed during setup.");
                tx.Place(packed,archive,archive+backup);
                Require(Hash(archive)==patched&&Hash(archive+backup)==expected,"Artwork transaction failed verification.");
                tx.Place(receiptTemp,Receipt);
            }
            if(restore){
                progress("Restoring original WKTT artwork...");
                var original=tx.Temp(archive);
                File.Copy(archive+backup,original);
                Require(Hash(original)==expected,"Could not verify original copy.");
                tx.Place(original,archive);
                Require(Hash(archive)==expected,"Restored archive did not verify.");
                tx.Remove(Receipt);tx.Remove(archive+backup);
            }
            if(remove)foreach(var name in Files)if(name!=Config)tx.Remove(Path.Combine(Mods,name));
            tx.Commit();
        }
    }
    // Preserve unrelated bytes, including Windows endpoint IDs, comments and line endings.
    static int VolumeSetting(byte[] input,int? change,out byte[] result){
        var encoding=input.Length>=2 && input[0]==255 && input[1]==254
            ? (Encoding)new UnicodeEncoding(false,false,true) : Encoding.GetEncoding(28591);
        int bom=input.Length>=3 && input[0]==239 && input[1]==187 && input[2]==191 ? 3 :
            encoding.CodePage==1200 ? 2 : 0;
        var text=encoding.GetString(input,bom,input.Length-bom);
        Require(!text.Contains("\0"),"Unsupported INI format.");
        var section=Regex.Match(text,@"(?im)^[ \t]*\[Spatial\][^\r\n]*(?:\r?\n|\z)",RegexOptions.CultureInvariant);
        int start=section.Index+section.Length;
        var next=Regex.Match(text.Substring(start),@"(?m)^[ \t]*\[");
        var body=text.Substring(start,next.Success?next.Index:text.Length-start);
        var match=Regex.Match(body,@"(?im)^[ \t]*RadioVolume[ \t]*=[ \t]*([^;\r\n]*?)[ \t]*(?=;|\r?$)",RegexOptions.CultureInvariant);
        double level;
        int percent=section.Success && match.Success && Double.TryParse(match.Groups[1].Value,NumberStyles.Float,CultureInfo.InvariantCulture,out level) && !Double.IsNaN(level) && !Double.IsInfinity(level)
            ? (int)Math.Round(Math.Max(0,Math.Min(2,level))*100,MidpointRounding.AwayFromZero) : 100;
        result=input;
        if(!change.HasValue)return percent;
        string value=(change.Value/100m).ToString("0.00",CultureInfo.InvariantCulture);
        string nl=text.Contains("\r\n")?"\r\n":"\n";
        if(!section.Success)text="[Spatial]"+nl+"RadioVolume="+value+nl+text;
        else if(!match.Success)text=text.Insert(start,(section.Value.EndsWith("\n")?"":nl)+"RadioVolume="+value+nl);
        else {
            var g=match.Groups[1];
            text=text.Remove(start+g.Index,g.Length).Insert(start+g.Index,value);
        }
        result=input.Take(bom).Concat(encoding.GetBytes(text)).ToArray();
        return percent;
    }
    internal int Volume(){
        string file=Path.Combine(Mods,Config);
        byte[] unused;
        return File.Exists(file)?VolumeSetting(File.ReadAllBytes(file),null,out unused):100;
    }
    internal void SaveVolume(int value){
        Require(value>=0 && value<=200,"Choose a volume between 0 and 200%.");
        Stopped();
        string file=Path.Combine(Mods,Config),audio=Path.Combine(Mods,Audio);
        Safe(file);
        Require(Installed && File.Exists(file) && File.Exists(audio) && Hash(audio)==Digest(Data(Audio)),
                "Install or update the radio before saving volume.");
        byte[] original=File.ReadAllBytes(file),edited;
        VolumeSetting(original,value,out edited);
        using(var tx=new Transaction()){
            string tmp=tx.Temp(file);
            File.WriteAllBytes(tmp,edited);
            Require(Hash(file)==Digest(original),"Settings changed. Reopen Audio check and try again.");
            tx.Place(tmp,file);
            Require(Volume()==value && Hash(file)==Digest(edited),"Could not verify volume.");
            tx.Commit();
        }
    }
    internal int Run(string name,string arg){
        Stopped();
        string p=Path.Combine(Mods,name);
        Require(File.Exists(p)&&Hash(p)==Digest(Data(name)),"Install or update this mod before testing "+name+".");
        using(var proc=Process.Start(new ProcessStartInfo(p,arg){WorkingDirectory=Mods,UseShellExecute=false,CreateNoWindow=true})){
            if(!proc.WaitForExit(45000))throw new TimeoutException("Audio check timed out. Close the helper before retrying.");
            return proc.ExitCode;
        }
    }
    void MetadataReport(StringBuilder b,string name,string pattern){
        b.AppendLine("== "+name+" (metadata only) ==");
        try{
            using(var f=new FileStream(Path.Combine(Mods,name),FileMode.Open,FileAccess.Read,FileShare.ReadWrite)){
                f.Position=Math.Max(0,f.Length-524288);
                using(var r=new StreamReader(f)){
                    var lines=r.ReadToEnd().Split('\n').Select(l=>Regex.Match(l,pattern))
                        .Where(m=>m.Success).Select(m=>m.Value.Trim()).ToArray();
                    if(lines.Length==0)b.AppendLine("No matching metadata events.");
                    if(name=="ViceHook.log")lines=lines.Reverse().Distinct().Reverse().ToArray();
                    foreach(var line in lines.Skip(Math.Max(0,lines.Length-160)))b.AppendLine(line);
                }
            }
        }catch(IOException){b.AppendLine("Log missing or busy.");}
        catch(UnauthorizedAccessException){b.AppendLine("Log not readable.");}
    }
    internal string Report(){
        var b=new StringBuilder("YouTube Music Radio "+Version+Environment.NewLine);
        b.AppendLine("LARP layout: "+(Same(Mods,Path.Combine(Root,"mods"))?"mods":"bin/mods"));
        foreach(string file in Files){
            string path=Path.Combine(Mods,file);
            b.AppendLine(file+": "+(!File.Exists(path)?"missing":file==Config?"present":Known(file,Hash(path))?"recognized":"modified"));
        }
        b.AppendLine("Artwork receipt: "+HasArt);
        b.AppendLine("Play on tune-in: "+AutoPlay);
        MetadataReport(b,"YTMusicRadioDesktop.log",@"Tune-in: (?:Play accepted|Play not confirmed|already playing|no YTMDesktop session|Play unavailable)\.|YTMusic pause control (?:unavailable|failed|initialization timed out)");
        MetadataReport(b,"YTMusicRadioDesktop.log",@"Published seq=\d+ titleBytes=\d+ artistBytes=\d+|GSMTC sessions total=\d+ ytMusic=\d+|GSMTC metadata unchanged seq=\d+|Falling back to YTMDesktop window titles only|YTMusic metadata (?:read failed|unavailable|initialization timed out|read timed out)|Connected to LARP native radio station");
        MetadataReport(b,"ViceHook.log",@"\[YTMusicMetadata(?:Preview|Diag)\][^\r\n]{0,200}");
        string audio=Path.Combine(Mods,"YTMusicSpatialAudio.log");
        if(File.Exists(audio))using(var fs=new FileStream(audio,FileMode.Open,FileAccess.Read,FileShare.ReadWrite)){
            fs.Position=Math.Max(0,fs.Length-16384);
            using(var reader=new StreamReader(fs))foreach(var line in reader.ReadToEnd().Split('\n').Where(l=>Regex.IsMatch(l,@"^(\[audio\] stage=|\[diag\] (output_mix|alternate_mix|capture_pcm)|YTMusic WASAPI|Spatial YTMusic|No single alternate|Waiting for an exclusive)")).Take(12))
                b.AppendLine(line.Trim());
        }
        return b.ToString();
    }
}
