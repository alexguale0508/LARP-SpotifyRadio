using System;
using System.Windows.Forms;
using System.Reflection;
using System.IO;
using System.Linq;
using System.Drawing;
class ReleaseTest {
    [STAThread] static void Main(string[] args){
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        var asm=Assembly.LoadFile(Path.GetFullPath(args[0]));
        foreach(var name in asm.GetManifestResourceNames()){
            var expected=File.ReadAllBytes(Path.Combine(name.StartsWith("station.")?"art":"../build/mods",name));
            using(var stream=asm.GetManifestResourceStream(name))
            using(var bytes=new MemoryStream()){
                stream.CopyTo(bytes);
                if(!bytes.ToArray().SequenceEqual(expected))throw new Exception(name+" payload mismatch");
            }
        }
        Console.WriteLine("All seven embedded files match the build inputs.");
        var type=asm.GetType("Setup");
        var flags=BindingFlags.Instance|BindingFlags.NonPublic;
        var temp=Path.Combine(Path.GetTempPath(),"ytm-release-"+Guid.NewGuid().ToString("N"));
        var mods=Path.Combine(temp,"mods");
        var pref=Path.Combine(temp,"profile","last-larp.txt");
        type.GetField("preference",BindingFlags.Static|BindingFlags.NonPublic).SetValue(null,pref);
        Func<Form,string> location=f=>((TextBox)type.GetField("root",flags).GetValue(f)).Text;
        try{
            Directory.CreateDirectory(mods);
            File.WriteAllText(Path.Combine(temp,"larp.exe"),"fixture");
            File.WriteAllText(Path.Combine(mods,"ViceHook.dll"),"fixture");
            File.WriteAllText(Path.Combine(mods,"YTMusicRadio.ini"),"preserve me");
            File.WriteAllText(Path.Combine(temp,"game-dir.txt"),temp);
            if(args.Length>1){
                var previous=Assembly.Load(System.IO.File.ReadAllBytes(args[1]));
                using(var src=previous.GetManifestResourceStream("zYTMusicRadioTrial.dll"))
                using(var dest=File.Create(Path.Combine(mods,"zYTMusicRadioTrial.dll")))src.CopyTo(dest);
                using(var src=previous.GetManifestResourceStream("YTMusicRadioMetadata.exe"))
                using(var dest=File.Create(Path.Combine(mods,"YTMusicRadioMetadata.exe")))src.CopyTo(dest);
                using(var src=previous.GetManifestResourceStream("YTMusicSpatialAudio.exe"))
                using(var dest=File.Create(Path.Combine(mods,"YTMusicSpatialAudio.exe")))src.CopyTo(dest);
            }
            using(var form=(Form)Activator.CreateInstance(type)){
                form.Show();Application.DoEvents();
                type.GetMethod("Choose",flags).Invoke(form,new object[]{temp});
                var t=asm.GetType("Engine");
                var engine=Activator.CreateInstance(t,flags,null,new object[]{temp,t.GetField("Stock",BindingFlags.Static|BindingFlags.NonPublic).GetRawConstantValue()},null);
                Action<string> ignore=s=>{};
                var box=(CheckBox)type.GetField("popups",flags).GetValue(form);
                var auto=(CheckBox)type.GetField("autoPlay",flags).GetValue(form);
                if(!auto.Checked)throw new Exception("Autoplay should default on");
                if(box.Checked)throw new Exception("Wrong default");
                box.Checked=true;
                t.GetField("EnablePopups",flags).SetValue(engine,box.Checked);
                t.GetMethod("Apply",flags).Invoke(engine,new object[]{"install",temp,false,ignore});
                if(!File.ReadAllBytes(Path.Combine(mods,"zYTMusicRadioTrial.dll")).SequenceEqual(File.ReadAllBytes("../build/mods/zYTMusicRadioTrial.dll")))
                    throw new Exception("Plugin upgrade failed");
                if(!File.ReadAllBytes(Path.Combine(mods,"YTMusicRadioMetadata.exe")).SequenceEqual(File.ReadAllBytes("../build/mods/YTMusicRadioMetadata.exe")))
                    throw new Exception("Metadata helper upgrade failed");
                if(args.Length>1)Console.WriteLine("Previous packaged plugin and metadata helper upgraded PASS");
                using(var reopened=(Form)Activator.CreateInstance(type)){
                    if(location(reopened)!=temp)throw new Exception("Folder not restored on startup");
                    if(!((CheckBox)type.GetField("popups",flags).GetValue(reopened)).Checked)throw new Exception("Popup preference lost");
                }
                for(int lang=0;lang<2;lang++){
                    type.GetField("es",flags).SetValue(form,lang==1);
                    for(int page=0;page<3;page++){
                        type.GetMethod("Page",flags).Invoke(form,new object[]{page});Application.DoEvents();
                        if(!box.Checked || (page==0 && !box.Visible))throw new Exception("Popup checkbox lost");
                        if(!auto.Checked || (page==0 && !auto.Visible))throw new Exception("Autoplay checkbox lost");
                        if(page==0&&lang==0&&((Button)type.GetField("install",flags).GetValue(form)).Text!="Update installation")
                            throw new Exception("Update not detected");
                        if(((TextBox)type.GetField("game",flags).GetValue(form)).Text!=temp)throw new Exception("Bad folder");
                    }
                }
                if(!File.ReadAllBytes(Path.Combine(mods,"YTMusicSpatialAudio.exe")).SequenceEqual(File.ReadAllBytes("../build/mods/YTMusicSpatialAudio.exe")))
                    throw new Exception("Audio helper upgrade failed");
                string ini=Path.Combine(mods,"YTMusicRadio.ini");
                if(File.ReadAllText(ini)!="preserve me")throw new Exception("Settings lost during update");
                var original="[Spatial]\r\nRadioVolume = 1.00 ; keep\r\nInteriorVolume=0.277\r\n[AudioRouting]\r\nSilentEndpointId=é-test\r\n";
                foreach(var enc in new System.Text.Encoding[]{System.Text.Encoding.UTF8,System.Text.Encoding.Unicode,System.Text.Encoding.GetEncoding(1252)}){
                    File.WriteAllText(ini,original,enc);
                    foreach(int pct in new[]{0,1,50,100,137,200}){
                        type.GetMethod("Page",flags).Invoke(form,new object[]{1});
                        var slider=(TrackBar)type.GetField("volume",flags).GetValue(form);
                        slider.Value=pct;
                        type.GetMethod("SaveVolume",flags).Invoke(form,null);
                        type.GetMethod("Page",flags).Invoke(form,new object[]{1});
                        if(((TrackBar)type.GetField("volume",flags).GetValue(form)).Value!=pct)throw new Exception("Volume not restored");
                        var expected=original.Replace("1.00",(pct/100m).ToString("0.00",System.Globalization.CultureInfo.InvariantCulture));
                        if(!File.ReadAllBytes(ini).SequenceEqual(enc.GetPreamble().Concat(enc.GetBytes(expected))))throw new Exception("Other INI bytes changed");
                    }
                }
                Console.WriteLine("Audio upgrade and slider save/reload at 0, 1, 50, 100, 137, 200 percent in three INI encodings PASS");
                File.WriteAllText(ini,"preserve me");
                t.GetMethod("Apply",flags).Invoke(engine,new object[]{"uninstall",temp,false,ignore});
                if(File.ReadAllText(Path.Combine(mods,"YTMusicRadio.ini"))!="preserve me")throw new Exception("Settings lost");
            }
            string other=Path.Combine(temp,"Second copy é"),bin=Path.Combine(other,"bin");
            Directory.CreateDirectory(Path.Combine(bin,"mods"));
            File.WriteAllText(Path.Combine(bin,"larp.exe"),"fixture");
            File.WriteAllText(Path.Combine(bin,"mods","ViceHook.dll"),"fixture");
            using(var after=(Form)Activator.CreateInstance(type)){
                if(location(after)!=temp)throw new Exception("Uninstall lost folder");
                type.GetMethod("Choose",flags).Invoke(after,new object[]{Path.Combine(bin,"mods")});
                if(File.ReadAllText(pref)!=other)throw new Exception("Second root not stored");
            }
            using(var next=(Form)Activator.CreateInstance(type)){
                if(location(next)!=other)throw new Exception("Changed path not loaded");
                ((TextBox)type.GetField("root",flags).GetValue(next)).Text=Path.Combine(temp,"missing");
                type.GetMethod("RefreshPath",flags).Invoke(next,new object[]{false});
                if(File.ReadAllText(pref)!=other)throw new Exception("Invalid selection replaced good path");
            }
            File.Delete(Path.Combine(bin,"larp.exe"));
            using(var stale=(Form)Activator.CreateInstance(type)){
                if(location(stale)!="")throw new Exception("Stale folder silently redirected");
            }
            Console.WriteLine("Saved path, uninstall retention, bin/mods, changed path, invalid and stale paths PASS.");
            Console.WriteLine("Production EXE: forms, path detection, settings, install/update state, EN/ES navigation and removal PASS.");
        }finally{Directory.Delete(temp,true);}
    }
}
