using System;
using System.Diagnostics;
using System.IO;
using System.IO.MemoryMappedFiles;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using System.Threading.Tasks;
using Windows.Media.Control;
using Windows.Foundation;

internal static class RadioDesktop {
    const int Magic=0x53505231;
    const int Size=416;
    const int TextBytes=192;
    const int TrackOffset=32;
    const int ArtistOffset=224;
    static readonly object logLock=new object();
    static StreamWriter log;

    [DllImport("kernel32.dll")] static extern ulong GetTickCount64();

    static void Note(string message) {
        lock(logLock) {
            if(log!=null)log.WriteLine(DateTime.Now.ToString("HH:mm:ss.fff")+" "+message);
        }
    }

    static bool PlayingStation(MemoryMappedViewAccessor view, ulong now) {
        ulong tick=view.ReadUInt64(8);
        return (view.ReadInt32(4)&1)!=0 && tick!=0 && tick<=now && now-tick<3000;
    }

    sealed class TuneIn {
        int samples;
        bool latched;
        internal bool Step(bool cabin,bool blocked) {
            if(blocked)return false;
            samples=cabin?Math.Min(2,Math.Max(0,samples)+1):Math.Max(-2,Math.Min(0,samples)-1);
            if(samples==-2)latched=false;
            if(samples!=2||latched)return false;
            latched=true;
            return true;
        }
    }

    static void WriteText(MemoryMappedViewAccessor view,int offset,int lengthOffset,string value) {
        var raw=new byte[TextBytes];
        var chars=(value??"").ToCharArray();
        int consumed, bytes;
        bool complete;
        Encoding.UTF8.GetEncoder().Convert(chars,0,chars.Length,raw,0,TextBytes-1,true,
                                           out consumed,out bytes,out complete);
        view.WriteArray(offset,raw,0,bytes+1);
        view.Write(lengthOffset,bytes);
    }

    static void Publish(MemoryMappedViewAccessor view,string title,string artist) {
        int sequence=view.ReadInt32(16);
        view.Write(16,sequence+1);
        Thread.MemoryBarrier();
        WriteText(view,TrackOffset,20,title);
        WriteText(view,ArtistOffset,24,artist);
        Thread.MemoryBarrier();
        view.Write(16,sequence+2);
    }

    const string ProcessName="youtube-music-desktop-app";
    static readonly string[] AppIds={
        "ytmdesktop", "YouTube Music Desktop App", ProcessName, ProcessName+".exe",
        "com.squirrel.youtube-music-desktop-app.youtube-music-desktop-app",
        "com.squirrel.youtube_music_desktop_app.youtube-music-desktop-app",
        "com.squirrel.youtube_music_desktop_app.youtube_music_desktop_app"
    };

    static bool YTMusicMetadataSource(string id) {
        if(String.IsNullOrWhiteSpace(id))return false;
        int slash=id.LastIndexOfAny(new[]{'\\','/'});
        if(slash>=0)return String.Equals(id.Substring(slash+1),ProcessName+".exe",StringComparison.OrdinalIgnoreCase);
        return AppIds.Contains(id,StringComparer.OrdinalIgnoreCase);
    }

    static bool ParseWindow(string caption,out string title,out string artist) {
        title=artist="";
        const string main=" | YTMDesktop", mini=" | YTMDesktop - Miniplayer";
        string suffix=caption.EndsWith(mini,StringComparison.Ordinal)?mini:main;
        if(!caption.EndsWith(suffix,StringComparison.Ordinal))return false;
        string track=caption.Substring(0,caption.Length-suffix.Length);
        int split=track.LastIndexOf(" - ",StringComparison.Ordinal);
        if(split<1||split+3>=track.Length)return false;
        title=track.Substring(0,split).Trim();
        artist=track.Substring(split+3).Trim();
        return title.Length>0&&artist.Length>0;
    }

    static bool WindowTrack(out string title,out string artist) {
        title=artist="";
        var players=Process.GetProcessesByName(ProcessName);
        try {
            foreach(var player in players) {
                try {
                    if(ParseWindow(player.MainWindowTitle,out title,out artist))return true;
                } catch(InvalidOperationException) {} catch(System.ComponentModel.Win32Exception) {}
            }
        } finally { foreach(var player in players)player.Dispose(); }
        title=artist="";
        return false;
    }

    static GlobalSystemMediaTransportControlsSession ActivePlayer(GlobalSystemMediaTransportControlsSessionManager manager) {
        var current=manager.GetCurrentSession();
        return manager.GetSessions().Where(s=>YTMusicMetadataSource(s.SourceAppUserModelId))
            .OrderByDescending(s=>SessionPriority(s,current)).ThenByDescending(SessionUpdated).FirstOrDefault();
    }

    // The pause flag is separate from the spatial audio and radio-selection state.
    static void WatchGamePause(MemoryMappedViewAccessor view, ManualResetEvent stop) {
        try {
            var request=GlobalSystemMediaTransportControlsSessionManager.RequestAsync().AsTask();
            if(!request.Wait(4000)) { Note("YTMusic pause control initialization timed out.");return; }
            var manager=request.Result;
            GlobalSystemMediaTransportControlsSession owner=null;
            Task<bool> pendingPause=null;
            bool inMenu=false, sawPaused=false;
            bool autoPlay=!File.Exists(Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"YTMusicRadio.autoplay.disabled"));
            var tune=new TuneIn();
            int lastGameState=0;
            while(!stop.WaitOne(100)) {
                int gameState=view.ReadInt32(28);
                if(gameState!=lastGameState) {
                    Note(gameState==2 ? "Game pause/map opened." :
                         gameState==1 ? "Gameplay active." : "Game pause signal unavailable.");
                    lastGameState=gameState;
                }
                bool entered=gameState==2&&!inMenu;
                if(gameState!=0)inMenu=gameState==2;
                try {
                    if(pendingPause!=null) {
                        if(!pendingPause.IsCompleted)continue;
                        var completed=pendingPause;
                        pendingPause=null;
                        if(!completed.GetAwaiter().GetResult()) { owner=null;continue; }
                        Note("YTMusic pause accepted.");
                    }

                    if(owner!=null) {
                        if(!manager.GetSessions().Contains(owner)) { owner=null;continue; }
                        var status=owner.GetPlaybackInfo().PlaybackStatus;
                        if(status==GlobalSystemMediaTransportControlsSessionPlaybackStatus.Paused) {
                            sawPaused=true;
                            if(gameState==1) {
                                var resume=owner.TryPlayAsync().AsTask();
                                owner=null;
                                Note(resume.Wait(1000)&&resume.Result ? "YTMusic resumed." :
                                                                       "YTMusic resume was not confirmed.");
                            }
                        } else if(sawPaused || gameState==1) {
                            // A play/stop the user makes during the menu ends our ownership.
                            owner=null;
                        }
                        continue;
                    }

                    bool cabin=(view.ReadInt32(4)&2)!=0 && PlayingStation(view,GetTickCount64());
                    if(autoPlay && tune.Step(cabin,inMenu)) {
                        var player=ActivePlayer(manager);
                        if(player==null){Note("Tune-in: no YTMDesktop session.");continue;}
                        var state=player.GetPlaybackInfo();
                        if(state.PlaybackStatus==GlobalSystemMediaTransportControlsSessionPlaybackStatus.Playing){
                            Note("Tune-in: already playing.");continue;
                        }
                        if(!state.Controls.IsPlayEnabled ||
                           (state.PlaybackStatus!=GlobalSystemMediaTransportControlsSessionPlaybackStatus.Paused &&
                            state.PlaybackStatus!=GlobalSystemMediaTransportControlsSessionPlaybackStatus.Stopped)){
                            Note("Tune-in: Play unavailable.");continue;
                        }
                        if(view.ReadInt32(28)==2 || (view.ReadInt32(4)&2)==0 || stop.WaitOne(0))continue;
                        var play=player.TryPlayAsync().AsTask();
                        Note(play.Wait(1000)&&play.Result?"Tune-in: Play accepted.":"Tune-in: Play not confirmed.");
                        continue;
                    }
                    if(!entered)continue;
                    var session=ActivePlayer(manager);
                    if(session==null)continue;
                    var info=session.GetPlaybackInfo();
                    if(info.PlaybackStatus!=GlobalSystemMediaTransportControlsSessionPlaybackStatus.Playing||
                       !info.Controls.IsPauseEnabled)continue;
                    sawPaused=false;
                    pendingPause=session.TryPauseAsync().AsTask();
                    owner=session;
                } catch(Exception e) {
                    owner=null;
                    pendingPause=null;
                    Note("YTMusic pause control failed: "+e.GetBaseException().Message);
                }
            }
        } catch(Exception e) { Note("YTMusic pause control unavailable: "+e.GetBaseException().Message); }
    }

    static int SessionPriority(GlobalSystemMediaTransportControlsSession session,
                               GlobalSystemMediaTransportControlsSession current) {
        int result=Object.Equals(session,current)?1:0;
        try {
            var status=session.GetPlaybackInfo().PlaybackStatus;
            if(status==GlobalSystemMediaTransportControlsSessionPlaybackStatus.Playing)return result+4;
            if(status==GlobalSystemMediaTransportControlsSessionPlaybackStatus.Paused)return result+2;
        } catch(Exception) {}
        return result;
    }

    static DateTimeOffset SessionUpdated(GlobalSystemMediaTransportControlsSession session) {
        try { return session.GetTimelineProperties().LastUpdatedTime; }
        catch(Exception) { return DateTimeOffset.MinValue; }
    }

    static string LogValue(string value) {
        value=value??"";
        return new string(value.Take(160).Select(ch=>Char.IsControl(ch)?' ':ch).ToArray());
    }

    static string SessionLabel(GlobalSystemMediaTransportControlsSession session) {
        if(session==null)return "(none)";
        string id=session.SourceAppUserModelId??"";
        return LogValue(id.Substring(id.LastIndexOfAny(new[]{'\\','/'})+1));
    }

    const int SignalSettleMs=15;
    // Windows sometimes signals before both fields change. Two bounded
    // follow-ups also catch a late artist without delaying a usable title.
    static int MetadataDelay(bool playing,int remaining) {
        if(remaining==2)return 75;
        if(remaining==1)return 175;
        return playing?350:2000;
    }

    static void TrackWatcher(string name, ManualResetEvent stop) {
        try { WatchSessions(name,stop); }
        catch(Exception e) { Note("Windows media unavailable: "+e.GetType().Name); }
        if(stop.WaitOne(0))return;
        try {
            Note("Falling back to YTMDesktop window titles only.");
            using(var map=MemoryMappedFile.OpenExisting(name,MemoryMappedFileRights.ReadWrite))
            using(var view=map.CreateViewAccessor(0,Size,MemoryMappedFileAccess.ReadWrite)) {
                string lastTitle=null,lastArtist=null;
                do {
                    string title,artist;
                    WindowTrack(out title,out artist);
                    if(title!=lastTitle||artist!=lastArtist) {
                        Publish(view,title,artist);
                        lastTitle=title;lastArtist=artist;
                    }
                } while(!stop.WaitOne(MetadataDelay(PlayingStation(view,GetTickCount64()),0)));
            }
        } catch(Exception e) { Note("Window titles unavailable: "+e.GetType().Name); }
    }

    static void WatchSessions(string name, ManualResetEvent stop) {
        try {
            using(var map=MemoryMappedFile.OpenExisting(name,MemoryMappedFileRights.ReadWrite))
            using(var view=map.CreateViewAccessor(0,Size,MemoryMappedFileAccess.ReadWrite))
            using(var changed=new AutoResetEvent(true)) {
                var request=GlobalSystemMediaTransportControlsSessionManager.RequestAsync().AsTask();
                if(!request.Wait(4000)) { Note("YTMusic metadata initialization timed out.");return; }
                var manager=request.Result;
                GlobalSystemMediaTransportControlsSession observed=null;
                Note("GSMTC metadata manager ready.");
                int sessionEvents=0, mediaEvents=0, currentEvents=0;
                TypedEventHandler<GlobalSystemMediaTransportControlsSessionManager,SessionsChangedEventArgs> sessionsChanged =
                    (sender,args)=>{Interlocked.Increment(ref sessionEvents);Signal(changed);};
                TypedEventHandler<GlobalSystemMediaTransportControlsSession,MediaPropertiesChangedEventArgs> mediaChanged =
                    (sender,args)=>{Interlocked.Increment(ref mediaEvents);Signal(changed);};
                TypedEventHandler<GlobalSystemMediaTransportControlsSessionManager,CurrentSessionChangedEventArgs> currentChanged =
                    (sender,args)=>{Interlocked.Increment(ref currentEvents);Signal(changed);};
                string lastTitle=null, lastArtist=null;
                bool hadError=false, timedOut=false;
                string previousInventory=null;
                int wake;
                manager.SessionsChanged+=sessionsChanged;
                try {
                    manager.CurrentSessionChanged+=currentChanged;
                    var signals=new WaitHandle[]{stop,changed};
                    int remaining=0;
                    while((wake=WaitHandle.WaitAny(signals,MetadataDelay(PlayingStation(view,GetTickCount64()),remaining)))!=0) {
                        if(wake!=WaitHandle.WaitTimeout) {
                            if(stop.WaitOne(SignalSettleMs))break;
                            remaining=2;
                        } else if(remaining>0) --remaining;
                        try {
                            int sessions=Interlocked.Exchange(ref sessionEvents,0);
                            int media=Interlocked.Exchange(ref mediaEvents,0);
                            int focus=Interlocked.Exchange(ref currentEvents,0);
                            var current=manager.GetCurrentSession();
                            var available=manager.GetSessions();
                            var candidates=available.Where(item=>YTMusicMetadataSource(item.SourceAppUserModelId)).ToList();
                            if(current!=null&&YTMusicMetadataSource(current.SourceAppUserModelId)&&!candidates.Contains(current))
                                candidates.Add(current);
                            var session=candidates.OrderByDescending(item=>SessionPriority(item,current))
                                .ThenByDescending(SessionUpdated).ThenByDescending(item=>Object.Equals(item,observed))
                                .FirstOrDefault();
                            string inventory=String.Format("total={0} ytMusic={1} candidates=[{2}]",
                                available.Count,candidates.Count,String.Join(", ",candidates.Select(SessionLabel)));
                            if(inventory!=previousInventory||!Object.Equals(session,observed)) {
                                Note("GSMTC sessions "+inventory+" selected="+SessionLabel(session));
                                previousInventory=inventory;
                            }
                            if(!Object.Equals(session,observed)) {
                                if(observed!=null) {
                                    try { observed.MediaPropertiesChanged-=mediaChanged; }
                                    catch(Exception e) { Note("GSMTC unsubscribe failed: "+e.GetType().Name); }
                                }
                                observed=session;
                                if(observed!=null) {
                                    try { observed.MediaPropertiesChanged+=mediaChanged; }
                                    catch(Exception e) { Note("GSMTC subscribe failed; polling continues: "+e.GetType().Name); }
                                }
                            }
                            string title="",artist="";
                            if(observed!=null) {
                                using(var cancel=new CancellationTokenSource()) {
                                    var requestTrack=observed.TryGetMediaPropertiesAsync().AsTask(cancel.Token);
                                    if(!requestTrack.Wait(750)) {
                                        cancel.Cancel();
                                        if(!timedOut)Note("GSMTC metadata read timed out for "+SessionLabel(observed));
                                        timedOut=true;
                                    } else {
                                        var track=requestTrack.Result;
                                        if(track!=null) {
                                            title=track.Title??"";
                                            artist=track.Artist??"";
                                        }
                                        timedOut=false;
                                    }
                                }
                            }
                            bool fallback=String.IsNullOrWhiteSpace(title)&&WindowTrack(out title,out artist);
                            if(title!=lastTitle||artist!=lastArtist) {
                                Publish(view,title,artist);
                                Note(String.Format("Published seq={0} titleBytes={1} artistBytes={2} wake={3} sessionEvents={4} mediaEvents={5} currentEvents={6} app={7}",
                                    view.ReadInt32(16),view.ReadInt32(20),view.ReadInt32(24),
                                    wake==WaitHandle.WaitTimeout?"poll":"signal",sessions,media,focus,
                                    fallback?"YTMDesktop window":SessionLabel(observed)));
                                lastTitle=title;lastArtist=artist;
                            } else if(sessions!=0||media!=0) {
                                Note(String.Format("GSMTC metadata unchanged seq={0} sessionEvents={1} mediaEvents={2}",
                                    view.ReadInt32(16),sessions,media));
                            }
                            hadError=false;
                        } catch(Exception e) {
                            if(!hadError)Note("YTMusic metadata read failed: "+e.GetBaseException().Message);
                            hadError=true;
                        }
                    }
                } finally {
                    manager.CurrentSessionChanged-=currentChanged;
                    manager.SessionsChanged-=sessionsChanged;
                    if(observed!=null)observed.MediaPropertiesChanged-=mediaChanged;
                }
            }
        } catch(Exception e) { Note("YTMusic metadata unavailable: "+e.GetBaseException().Message); }
    }

    static void Signal(EventWaitHandle changed) {
        try { changed.Set(); }
        catch(ObjectDisposedException) { }
    }

    static bool MatchesLarpLayout(string helperFolder, string executable) {
        var directory = Path.GetDirectoryName(Path.GetFullPath(executable));
        if (!String.Equals(Path.GetFileName(executable), "larp.exe", StringComparison.OrdinalIgnoreCase))
            return false;
        string mods = Path.GetFullPath(helperFolder).TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar);
        if (String.Equals(mods, Path.Combine(directory, "mods"), StringComparison.OrdinalIgnoreCase))
            return true;
        var parent = Directory.GetParent(directory);
        return parent != null && String.Equals(Path.GetFileName(directory), "bin", StringComparison.OrdinalIgnoreCase) &&
               String.Equals(mods, Path.Combine(parent.FullName, "mods"), StringComparison.OrdinalIgnoreCase);
    }

    static int SelfTest() {
        string root = Path.GetFullPath("Test LARP");
        string bin = Path.Combine(root, "bin");
        string executable = Path.Combine(bin, "larp.exe");
        if (!MatchesLarpLayout(Path.Combine(root, "mods"), executable) ||
            !MatchesLarpLayout(Path.Combine(bin, "mods") + Path.DirectorySeparatorChar, executable) ||
            !MatchesLarpLayout(Path.Combine(root, "mods"), Path.Combine(root, "larp.exe")) ||
            MatchesLarpLayout(Path.Combine(root, "other", "mods"), executable) ||
            MatchesLarpLayout(Path.Combine(bin, "mods"), Path.Combine(bin, "other.exe")) ||
            MatchesLarpLayout(Path.Combine(bin, "mods"), Path.Combine(root, "other", "bin", "larp.exe")))
            return 15;
        if(!YTMusicMetadataSource("YTMDesktop") ||
           !YTMusicMetadataSource(@"C:\Apps\youtube-music-desktop-app.EXE") ||
           !YTMusicMetadataSource("com.squirrel.youtube-music-desktop-app.youtube-music-desktop-app") ||
           YTMusicMetadataSource("Spotify.exe") || YTMusicMetadataSource("chrome.exe") ||
           YTMusicMetadataSource("msedge.exe") || YTMusicMetadataSource("Browser.YTMDesktop") ||
           YTMusicMetadataSource(null))return 14;
        string song,performer;
        if(!ParseWindow("Song - Live - Artist | YTMDesktop",out song,out performer)||
           song!="Song - Live"||performer!="Artist"||
           !ParseWindow("A - B | YTMDesktop - Miniplayer",out song,out performer)||song!="A"||performer!="B"||
           ParseWindow("YTMDesktop",out song,out performer)||
           ParseWindow("A - B | Browser",out song,out performer))return 16;
        using(var map=MemoryMappedFile.CreateNew("YTMusicRadioTest-"+Guid.NewGuid().ToString("N"),Size))
        using(var view=map.CreateViewAccessor()) {
            view.Write(8,1000UL);
            var tune=new TuneIn();
            if(tune.Step(true,true)||tune.Step(true,false)||!tune.Step(true,false)||
               tune.Step(true,false)||tune.Step(false,false)||tune.Step(true,false)||tune.Step(true,false)||
               tune.Step(false,false)||tune.Step(false,false)||tune.Step(true,false)||!tune.Step(true,false))return 18;
            view.Write(4,3);
            if(!PlayingStation(view,1050))return 19;
            view.Write(4,1);
            if(!PlayingStation(view,1050)||PlayingStation(view,4100))return 10;
            if(SignalSettleMs!=15||MetadataDelay(true,2)!=75||MetadataDelay(true,1)!=175||
               MetadataDelay(PlayingStation(view,1050),0)!=350||
               MetadataDelay(PlayingStation(view,4100),0)!=2000)return 17;
            view.Write(4,0);
            if(PlayingStation(view,1050))return 11;
            Publish(view,"Canción ♪","Artista");
            int length=view.ReadInt32(20);
            var title=new byte[length+1];
            view.ReadArray(TrackOffset,title,0,title.Length);
            if(view.ReadInt32(16)!=2||view.ReadInt32(24)!=7||title[length]!=0||
                Encoding.UTF8.GetString(title,0,length)!="Canción ♪")return 12;
            Publish(view,new string('é',300),"");
            length=view.ReadInt32(20);
            title=new byte[length+1];
            view.ReadArray(TrackOffset,title,0,title.Length);
            if(length>=TextBytes||length%2!=0||title[length]!=0||view.ReadInt32(16)!=4)return 13;
        }
        return 0;
    }

    static bool HasMediaSession() {
        var request=GlobalSystemMediaTransportControlsSessionManager.RequestAsync().AsTask();
        return request.Wait(4000)&&ActivePlayer(request.Result)!=null;
    }

    static int CheckPlayer() {
        try { if(HasMediaSession())return 0; } catch(Exception) {}
        string title,artist;
        try { if(WindowTrack(out title,out artist))return 1; } catch(Exception) {}
        return 2;
    }

    [MTAThread]
    static int Main(string[] args) {
        if(args.Length==1&&args[0]=="--self-test")return SelfTest();
        if(args.Length==1&&args[0]=="--check-player")return CheckPlayer();
        int pid;
        if(args.Length!=1||!Int32.TryParse(args[0],out pid)||pid<=0)return 2;
        string folder=AppDomain.CurrentDomain.BaseDirectory;
        string name=@"Local\LarpYTMusicRadio-"+pid;
        try {
            using(var game=Process.GetProcessById(pid)) {
                using(var output=new StreamWriter(Path.Combine(folder,"YTMusicRadioDesktop.log"),false)) {
                    log=output;
                    output.AutoFlush=true;
                    try {
                        if(!MatchesLarpLayout(folder,game.MainModule.FileName)) {
                            Note("Bridge rejected: YTMusicRadioMetadata.exe must be in mods beside larp.exe or in the installation root mods when larp.exe is in bin.");
                            return 3;
                        }
                        using(var map=MemoryMappedFile.OpenExisting(name,MemoryMappedFileRights.Read))
                        using(var view=map.CreateViewAccessor(0,Size,MemoryMappedFileAccess.Read)) {
                            if(view.ReadInt32(0)!=Magic) {
                                Note("Bridge rejected: unexpected shared memory signature.");
                                return 4;
                            }
                            Note("Connected to LARP native radio station.");
                            var stop=new ManualResetEvent(false);
                            var metadata=new Thread(()=>TrackWatcher(name,stop));
                            metadata.IsBackground=true;
                            metadata.Start();
                            var pause=new Thread(()=>WatchGamePause(view,stop));
                            pause.IsBackground=true;
                            pause.Start();
                            try {
                                while(!game.WaitForExit(350)) {}
                                Note("LARP exited. Metadata watcher stopped.");
                            } finally {
                                stop.Set();
                                bool pauseStopped=pause.Join(1100);
                                if(metadata.Join(1000)&&pauseStopped)stop.Dispose();
                            }
                        }
                    } catch(Exception e) {
                        Note("YTMusic helper stopped: "+e.GetBaseException().GetType().Name);
                        return 1;
                    } finally { lock(logLock){log=null;} }
                }
            }
            return 0;
        } catch(Exception e) {
            Note("YTMusic helper stopped: "+e.GetBaseException().Message);
            return 1;
        }
    }
}
