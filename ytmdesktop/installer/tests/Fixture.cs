using System;
using System.IO;
using System.Linq;
static class Fixture {
    static void Check(bool v,string why){if(!v)throw new Exception(why);}
    static void Reject(Action run,string message){bool rejected=false;try{run();}catch(InvalidOperationException){rejected=true;}Check(rejected,message);}
    static int Main(string[] args){
        string work=args[0], stock=Engine.Hash(Path.Combine(work,"input.bin"));
        foreach(string layout in new[]{"mods","bin/mods"}){
            string root=Path.Combine(work,layout=="mods"?"root test":"bin test");
            string dir=Path.Combine(root,layout);
            string game=Path.Combine(root,"game");
            string ui=Path.Combine(game,"data","ttdb","ui","ttdb_ui.ttpf");
            Directory.CreateDirectory(Path.GetDirectoryName(ui));
            Directory.CreateDirectory(dir);
            File.WriteAllText(Path.Combine(Path.GetDirectoryName(dir),"larp.exe"),"fixture");
            File.WriteAllText(Path.Combine(dir,"ViceHook.dll"),"fixture");
            File.WriteAllText(Path.Combine(root,"game-dir.txt"),game);
            File.Copy(Path.Combine(work,"input.bin"),ui);
            var e=new Engine(root,stock);
            Action<string> quiet=s=>{};
            Check(e.Game()==game && e.Mods==dir,"location");
            Reject(()=>new Engine(root).Apply("install",game,true,quiet),"production stock gate");
            Check(!e.Installed,"changed on refusal");
            string marker=Path.Combine(dir,"YTMusicRadio.artwork");
            bool failed=false;
            e.EnablePopups=true;
            try{
                e.Apply("install",game,true,s=>{if(s.StartsWith("Applying"))Directory.CreateDirectory(marker);});
            }catch(IOException){failed=true;}
            Check(failed && !e.Installed && !File.Exists(ui+".ytmusic-original") && Engine.Hash(ui)==stock &&
                !File.Exists(Path.Combine(dir,Engine.Audio)),"rollback after failed receipt write");
            Directory.Delete(marker);
            Check(!e.Popups,"rollback left popup flag");
            e.EnablePopups=false;
            Console.WriteLine(layout+": forced final-step failure restored original and removed staged mod files PASS");
            e.Apply("install",game,false,quiet);
            Check(e.Installed&&!e.HasArt&&Engine.Hash(ui)==stock,"audio-only");
            var ini=Path.Combine(dir,Engine.Config);
            File.WriteAllText(ini,"[AudioRouting]\r\nConfirmSilentEndpoint=1\r\nSilentEndpointId=TEST");
            var saved=Engine.Hash(ini);
            Check(e.AutoPlay,"default autoplay");
            e.EnableAutoPlay=false;
            e.Apply("install",game,false,quiet);
            Check(!new Engine(root,stock).AutoPlay,"disable autoplay");
            e.EnableAutoPlay=true;
            e.Apply("install",game,false,quiet);
            Check(new Engine(root,stock).AutoPlay && Engine.Hash(ini)==saved,"enable autoplay");
            File.WriteAllText(Path.Combine(dir,"YTMusicRadioDesktop.log"),"Published seq=6 titleBytes=11 artistBytes=7 app=private");
            File.WriteAllText(Path.Combine(dir,"ViceHook.log"),"unrelated private info\n[YTMusicMetadataDiag] UI seq=6 native layout pass");
            var report=e.Report();
            Check(report.Contains("Published seq=6") && report.Contains("native layout pass") && !report.Contains("private"),"metadata diagnostic filter");
            var clash=Path.Combine(dir,"zSpotifyRadioTrial.dll");
            File.WriteAllText(clash,"fixture");
            Reject(()=>e.Apply("install",game,true,quiet),"conflict");
            File.Delete(clash);
            e.Apply("install",game,true,quiet);
            Check(e.HasArt&&e.Installed&&Engine.Hash(ini)==saved&&Engine.Hash(ui+".ytmusic-original")==stock,"adoption");
            File.AppendAllText(ui+".ytmusic-original","bad");
            Reject(()=>e.Apply("restore",game,false,quiet),"damaged backup");
            File.Copy(Path.Combine(work,"input.bin"),ui+".ytmusic-original",true);
            File.Copy(ui,Path.Combine(root,"output.bin"));
            var logo=Engine.Hash(ui);
            Check(!e.Popups,"popups should default off");
            e.EnablePopups=true;
            e.Apply("install",game,true,quiet);
            Check(new Engine(root,stock).Popups && Engine.Hash(ini)==saved && Engine.Hash(ui)==logo,"enable popups");
            e.EnablePopups=false;
            e.Apply("install",game,true,quiet);
            Check(!new Engine(root,stock).Popups && Engine.Hash(ini)==saved && Engine.Hash(ui)==logo,"disable popups");
            Console.WriteLine(layout+": default off, on, reload, off, unchanged artwork and audio PASS");
            e.Apply("install",game,true,quiet);
            Check(Engine.Hash(ui)==logo,"repeated update");
            File.AppendAllText(ui,"other");
            Reject(()=>e.Apply("uninstall",game,false,quiet),"modified archive");
            Check(e.HasArt && e.Installed,"removed during failed check");
            File.Copy(Path.Combine(root,"output.bin"),ui,true);
            e.Apply("restore",game,false,quiet);
            Check(e.Installed&&!e.HasArt&&Engine.Hash(ui)==stock,"restore");
            e.Apply("install",game,true,quiet);
            e.Apply("uninstall",game,false,quiet);
            Check(!e.HasArt&&!e.Installed&&Engine.Hash(ui)==stock&&Engine.Hash(ini)==saved,"uninstall");
            Check(!Directory.GetFiles(root,"*.tmp",SearchOption.AllDirectories).Any(),"temp files");
            Console.WriteLine(layout+": stock gate, conflict, install, update, preservation, refusal, restore, uninstall PASS");
        }
        return 0;
    }
}
