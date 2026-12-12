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
using Windows.Storage.Streams;
using System.Windows.Forms;

internal static class RadioDesktop {
    const int Magic=0x53505231;
    const int Size=432;
    const int TextBytes=192;
    const int TrackOffset=32;
    const int ArtistOffset=224;
    const int DeviceTransportOffset=428;
    const int DeviceListening=1, DeviceStopped=2;
    static readonly object logLock=new object();
    static StreamWriter log;
    static CardState cardState;

    [DllImport("kernel32.dll")] static extern ulong GetTickCount64();

    static void Note(string message) {
        lock(logLock) {
            if(log!=null)log.WriteLine(DateTime.Now.ToString("HH:mm:ss.fff")+" "+message);
        }
    }

    static bool PlayingStation(MemoryMappedViewAccessor view, ulong now) {
        ulong tick=view.ReadUInt64(8);
        return view.ReadInt32(4)==1 && tick!=0 && tick<=now && now-tick<3000;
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

    static string Option(string folder, string section, string key, string fallback) {
        var value = new StringBuilder(8192);
        GetPrivateProfileString(section, key, fallback, value, (uint)value.Capacity,
            Path.Combine(folder, "SpotifyRadio.ini"));
        return value.ToString();
    }

    static Func<GlobalSystemMediaTransportControlsSession,bool> SessionFilter(string folder) {
        var mode = Option(folder, "Source", "Mode", "app");
        if (String.Equals(mode, "app", StringComparison.OrdinalIgnoreCase) ||
            String.Equals(mode, "spotify", StringComparison.OrdinalIgnoreCase))
            return session => SpotifyMetadataSource(session.SourceAppUserModelId);
        if (String.Equals(mode, "ytmdesktop", StringComparison.OrdinalIgnoreCase))
            return session => YTMusicMetadataSource(session.SourceAppUserModelId);
        if (!String.Equals(mode, "external", StringComparison.OrdinalIgnoreCase)) return session => false;
        var image = Option(folder, "Source", "ExecutablePath", "");
        var selected = Option(folder, "Source", "SessionId", "");
        var names = new[]{"vlc.exe", "AppleMusic.exe", "TIDAL.exe", "Deezer.exe"};
        if (image.Length < 4 || image[1] != ':' || image[2] != '\\' || !File.Exists(image) ||
            !names.Contains(Path.GetFileName(image), StringComparer.OrdinalIgnoreCase) || String.IsNullOrWhiteSpace(selected))
            return session => false;
        // A browser session can represent any tab in the browser process.
        if (new[]{"chrome", "firefox", "msedge", "opera", "vivaldi", "brave", "discord"}.Any(
            id => selected.IndexOf(id, StringComparison.OrdinalIgnoreCase) >= 0)) return session => false;
        if (selected.IndexOf(Path.GetFileNameWithoutExtension(image),StringComparison.OrdinalIgnoreCase)<0) return session => false;
        return session => String.Equals(session.SourceAppUserModelId, selected, StringComparison.OrdinalIgnoreCase);
    }

    static GlobalSystemMediaTransportControlsSession UniqueSession(
        GlobalSystemMediaTransportControlsSessionManager manager,
        Func<GlobalSystemMediaTransportControlsSession,bool> filter) {
        var candidates = manager.GetSessions().Where(filter).Take(2).ToArray();
        return candidates.Length == 1 ? candidates[0] : null;
    }

    static void Transport(GlobalSystemMediaTransportControlsSession session, int commands) {
        var info = session.GetPlaybackInfo();
        Task<bool> pending = null;
        if ((commands & 1) != 0) {
            if (info.PlaybackStatus == GlobalSystemMediaTransportControlsSessionPlaybackStatus.Playing) {
                if (info.Controls.IsPauseEnabled) pending = session.TryPauseAsync().AsTask();
            } else if (info.Controls.IsPlayEnabled) pending = session.TryPlayAsync().AsTask();
        } else if ((commands & 2) != 0 && info.Controls.IsNextEnabled) pending = session.TrySkipNextAsync().AsTask();
        else if ((commands & 4) != 0 && info.Controls.IsPreviousEnabled) pending = session.TrySkipPreviousAsync().AsTask();
        if (pending != null) pending.Wait(750);
    }

    // The pause flag is separate from the spatial audio and radio-selection state.
    static EventWaitHandle OpenTransportEvent(int pid) {
        try { return new EventWaitHandle(false, EventResetMode.AutoReset, @"Local\SpotifyRadio-Transport-"+pid); }
        catch (UnauthorizedAccessException) { return null; }
        catch (WaitHandleCannotBeOpenedException) { return null; }
        catch (IOException) { return null; }
    }

    static void WatchGamePause(MemoryMappedViewAccessor view, ManualResetEvent stop,
                               EventWaitHandle transportReady, Func<GlobalSystemMediaTransportControlsSession,bool> filter,
                               bool autoPlayOnTune, bool autoPlayPersonal) {
        try {
            var request=GlobalSystemMediaTransportControlsSessionManager.RequestAsync().AsTask();
            if(!request.Wait(4000)) { Note("Spotify pause control initialization timed out.");return; }
            var manager=request.Result;
            GlobalSystemMediaTransportControlsSession owner=null;
            GlobalSystemMediaTransportControlsSession deviceSession=null, pausedDeviceSession=null;
            Task<bool> pendingPause=null;
            bool inMenu=false, sawPaused=false;
            int lastGameState=0, lastCommand=0, lastDevice=0;
            bool lastSelected=false;
            var wakes = transportReady == null ? new WaitHandle[]{stop} : new WaitHandle[]{stop,transportReady};
            while(WaitHandle.WaitAny(wakes,100)!=0) {
                int gameState=view.ReadInt32(28);
                if(gameState!=lastGameState) {
                    Note(gameState==2 ? "Game pause/map opened." :
                         gameState==1 ? "Gameplay active." : "Game pause signal unavailable.");
                    lastGameState=gameState;
                }
                bool entered=gameState==2&&!inMenu;
                if(gameState!=0)inMenu=gameState==2;
                try {
                    bool selected = view.ReadInt32(420)==1 && PlayingStation(view,GetTickCount64());
                    int device=view.ReadInt32(DeviceTransportOffset);
                    int deviceMode=device&3;
                    if(device!=lastDevice && !inMenu && owner==null && pendingPause==null) {
                        lastDevice=device;
                        ulong now=GetTickCount64(), tick=view.ReadUInt64(8);
                        if(tick!=0 && tick<=now && now-tick<=1000) {
                            if(deviceMode==DeviceListening) {
                                deviceSession=UniqueSession(manager,filter);
                                if(deviceSession!=null) {
                                    var status=deviceSession.GetPlaybackInfo();
                                    if((autoPlayPersonal || Object.Equals(pausedDeviceSession,deviceSession)) &&
                                       status.Controls.IsPlayEnabled &&
                                       (status.PlaybackStatus==GlobalSystemMediaTransportControlsSessionPlaybackStatus.Paused ||
                                        status.PlaybackStatus==GlobalSystemMediaTransportControlsSessionPlaybackStatus.Stopped) &&
                                       view.ReadInt32(DeviceTransportOffset)==device) {
                                        var play=deviceSession.TryPlayAsync().AsTask();
                                        Note(play.Wait(750)&&play.Result ? "Personal device: play accepted." :
                                                                        "Personal device: play not confirmed.");
                                    }
                                }
                                pausedDeviceSession=null;
                            } else if(deviceMode==DeviceStopped && deviceSession!=null) {
                                var player=UniqueSession(manager,filter);
                                if(Object.Equals(player,deviceSession)) {
                                    var status=player.GetPlaybackInfo();
                                    if(status.PlaybackStatus==GlobalSystemMediaTransportControlsSessionPlaybackStatus.Playing &&
                                       status.Controls.IsPauseEnabled && view.ReadInt32(DeviceTransportOffset)==device) {
                                        var pause=player.TryPauseAsync().AsTask();
                                        if(pause.Wait(750)&&pause.Result) {
                                            pausedDeviceSession=player;
                                            Note("Personal device: pause accepted.");
                                        } else Note("Personal device: pause not confirmed.");
                                    }
                                }
                                deviceSession=null;
                            }
                        }
                    }
                    if (autoPlayOnTune && selected && !lastSelected && deviceMode!=DeviceListening) {
                        var tuned = UniqueSession(manager, filter);
                        if (tuned != null) {
                            var playback = tuned.GetPlaybackInfo();
                            if (playback.Controls.IsPlayEnabled &&
                                (playback.PlaybackStatus==GlobalSystemMediaTransportControlsSessionPlaybackStatus.Paused ||
                                 playback.PlaybackStatus==GlobalSystemMediaTransportControlsSessionPlaybackStatus.Stopped)) {
                                var play = tuned.TryPlayAsync().AsTask();
                                Note(play.Wait(1000)&&play.Result ? "Tune-in: selected media session started." :
                                                                    "Tune-in: selected media session did not start.");
                            }
                        }
                    }
                    lastSelected = selected;
                    int command = view.ReadInt32(416);
                    if (command != lastCommand) {
                        lastCommand = command;
                        ulong now = GetTickCount64(), tick = view.ReadUInt64(8);
                        if (view.ReadInt32(420) == 1 && tick != 0 && tick <= now && now-tick <= 400) {
                            var chosen = UniqueSession(manager, filter);
                            if (chosen != null) {
                                owner = null;
                                pendingPause = null;
                                Transport(chosen, command & 7);
                            }
                        }
                    }
                    if(pendingPause!=null) {
                        if(!pendingPause.IsCompleted)continue;
                        var completed=pendingPause;
                        pendingPause=null;
                        if(!completed.GetAwaiter().GetResult()) { owner=null;continue; }
                        Note("Spotify pause accepted.");
                    }

                    if(owner!=null) {
                        var current=UniqueSession(manager, filter);
                        if(!Object.Equals(current,owner)) { owner=null;continue; }
                        var status=owner.GetPlaybackInfo().PlaybackStatus;
                        if(status==GlobalSystemMediaTransportControlsSessionPlaybackStatus.Paused) {
                            sawPaused=true;
                            if(gameState==1) {
                                var resume=owner.TryPlayAsync().AsTask();
                                owner=null;
                                Note(resume.Wait(1000)&&resume.Result ? "Spotify resumed." :
                                                                       "Spotify resume was not confirmed.");
                            }
                        } else if(sawPaused || gameState==1) {
                            // A play/stop the user makes during the menu ends our ownership.
                            owner=null;
                        }
                        continue;
                    }

                    if(!entered || view.ReadInt32(420)!=1)continue;
                    var session=UniqueSession(manager, filter);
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
                    Note("Spotify pause control failed: "+e.GetBaseException().Message);
                }
            }
            // Closing the runner from the pause menu never produces a gameplay transition.
            // Only undo a pause that this worker requested on the still-selected session.
            if(owner!=null &&
               (pendingPause==null || (pendingPause.Wait(250) && pendingPause.Result)) &&
               Object.Equals(UniqueSession(manager,filter),owner)) {
                var info=owner.GetPlaybackInfo();
                if(info.PlaybackStatus==GlobalSystemMediaTransportControlsSessionPlaybackStatus.Paused &&
                   info.Controls.IsPlayEnabled) {
                    var resume=owner.TryPlayAsync().AsTask();
                    Note(resume.Wait(500)&&resume.Result ? "Spotify resumed after game exit." :
                                                          "Spotify resume after game exit was not confirmed.");
                }
            }
        } catch(Exception e) { Note("Spotify pause control unavailable: "+e.GetBaseException().Message); }
    }

    static bool SpotifyMetadataSource(string id) {
        if(String.IsNullOrWhiteSpace(id))return false;
        int slash=id.LastIndexOfAny(new[]{'\\','/'});
        string app=id.Substring(slash+1);
        return String.Equals(app,"Spotify",StringComparison.OrdinalIgnoreCase) ||
               String.Equals(app,"Spotify.exe",StringComparison.OrdinalIgnoreCase) ||
               String.Equals(app,"Spotify.Spotify",StringComparison.OrdinalIgnoreCase) ||
               String.Equals(app,"SpotifyAB.SpotifyMusic",StringComparison.OrdinalIgnoreCase) ||
               app.StartsWith("SpotifyAB.SpotifyMusic_",StringComparison.OrdinalIgnoreCase) ||
               app.StartsWith("SpotifyAB.SpotifyMusic!",StringComparison.OrdinalIgnoreCase);
    }

    static bool YTMusicMetadataSource(string id) {
        if (String.IsNullOrWhiteSpace(id)) return false;
        int slash = id.LastIndexOfAny(new[]{'\\','/'});
        string app = id.Substring(slash + 1);
        return String.Equals(app, "youtube-music-desktop-app.exe", StringComparison.OrdinalIgnoreCase) ||
               String.Equals(app, "youtube-music-desktop-app", StringComparison.OrdinalIgnoreCase) ||
               String.Equals(app, "ytmdesktop", StringComparison.OrdinalIgnoreCase) ||
               app.StartsWith("com.squirrel.youtube-music-desktop-app", StringComparison.OrdinalIgnoreCase) ||
               app.StartsWith("com.squirrel.youtube_music_desktop_app", StringComparison.OrdinalIgnoreCase);
    }

    static bool TryParseYTWindowTitle(string caption, out string title, out string artist) {
        title = artist = "";
        if (String.IsNullOrWhiteSpace(caption)) return false;
        const string suffix = " | YTMDesktop";
        const string mini = " | YTMDesktop - Miniplayer";
        string end = caption.EndsWith(mini, StringComparison.OrdinalIgnoreCase) ? mini : suffix;
        if (!caption.EndsWith(end, StringComparison.OrdinalIgnoreCase)) return false;
        string track = caption.Substring(0, caption.Length - end.Length);
        int split = track.LastIndexOf(" - ", StringComparison.Ordinal);
        if (split < 1 || split + 3 >= track.Length) return false;
        title = track.Substring(0, split).Trim();
        artist = track.Substring(split + 3).Trim();
        return title.Length > 0 && artist.Length > 0;
    }

    static bool YTWindowTrack(out string title, out string artist) {
        title = artist = "";
        string processName = "youtube-music-desktop-app";
        Process[] players;
        try { players = Process.GetProcessesByName(processName); }
        catch { return false; }
        try {
            foreach (var player in players) {
                try {
                    string caption = player.MainWindowTitle ?? "";
                    if (TryParseYTWindowTitle(caption, out title, out artist)) return true;
                } catch (InvalidOperationException) { } catch (System.ComponentModel.Win32Exception) { }
            }
        } finally { foreach (var player in players) player.Dispose(); }
        title = artist = "";
        return false;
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

    static byte[] ReadThumbnail(IRandomAccessStreamReference source) {
        if (source == null) return null;
        try {
            using(var cancel = new CancellationTokenSource(500)) {
                using(var stream=source.OpenReadAsync().AsTask(cancel.Token).GetAwaiter().GetResult()) {
                    if(stream.Size==0||stream.Size>1024*1024)return null;
                    using(var reader=new DataReader(stream)) {
                        var size=reader.LoadAsync((uint)stream.Size).AsTask(cancel.Token).GetAwaiter().GetResult();
                        if(size==0||size>1024*1024)return null;
                        var bytes=new byte[size];
                        reader.ReadBytes(bytes);
                        return bytes;
                    }
                }
            }
        } catch(Exception) { return null; }
    }

    static CardSettings ReadCardSettings(string folder) {
        Func<string,int,int,int,int> read=(name,fallback,min,max)=>{
            int value;
            return Int32.TryParse(Option(folder,"Card",name,""),out value) ? Math.Min(max,Math.Max(min,value)) : fallback;
        };
        return new CardSettings {Enabled=read("Enabled",0,0,1)==1, AutoShow=read("AutoShow",1,0,1)==1,
            X=read("X",95,0,100), Y=read("Y",13,0,100), Scale=read("Size",20,12,35),
            Opacity=read("Opacity",94,25,100), Seconds=read("DurationSeconds",6,1,30)};
    }

    static void TrackWatcher(string name, ManualResetEvent stop, Func<GlobalSystemMediaTransportControlsSession,bool> filter,
                             bool renderCard, string sourceLabel, bool mediaNotices) {
        try {
            using(var map=MemoryMappedFile.OpenExisting(name,MemoryMappedFileRights.ReadWrite))
            using(var view=map.CreateViewAccessor(0,Size,MemoryMappedFileAccess.ReadWrite))
            using(var changed=new AutoResetEvent(true)) {
                var request=GlobalSystemMediaTransportControlsSessionManager.RequestAsync().AsTask();
                if(!request.Wait(4000)) { Note("Media metadata initialization timed out."); if(mediaNotices)view.Write(424,1); return; }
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
                byte[] artwork=null;
                bool hadError=false, timedOut=false;
                string previousInventory=null;
                int wake;
                manager.SessionsChanged+=sessionsChanged;
                try {
                    manager.CurrentSessionChanged+=currentChanged;
                    var signals=new WaitHandle[]{stop,changed};
                    while((wake=WaitHandle.WaitAny(signals,2000))!=0) {
                        if(wake!=WaitHandle.WaitTimeout&&stop.WaitOne(150))break;
                        try {
                            int sessions=Interlocked.Exchange(ref sessionEvents,0);
                            int media=Interlocked.Exchange(ref mediaEvents,0);
                            int focus=Interlocked.Exchange(ref currentEvents,0);
                            var current=manager.GetCurrentSession();
                            var available=manager.GetSessions();
                            var candidates=available.Where(filter).ToList();
                            if(current!=null&&filter(current)&&!candidates.Contains(current))
                                candidates.Add(current);
                            var session=candidates.OrderByDescending(item=>SessionPriority(item,current))
                                .ThenByDescending(SessionUpdated).ThenByDescending(item=>Object.Equals(item,observed))
                                .FirstOrDefault();
                            if(sourceLabel!="Spotify" && candidates.Count!=1)session=null;
                            string inventory=String.Format("total={0} matching={1}", available.Count,candidates.Count);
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
                            IRandomAccessStreamReference thumbnail=null;
                            if(observed!=null) {
                                using(var cancel=new CancellationTokenSource()) {
                                    var requestTrack=observed.TryGetMediaPropertiesAsync().AsTask(cancel.Token);
                                    if(!requestTrack.Wait(750)) {
                                        cancel.Cancel();
                                        if(!timedOut)Note("GSMTC metadata read timed out for "+SessionLabel(observed));
                                        timedOut=true;
                                        continue;
                                    }
                                    var track=requestTrack.Result;
                                    if(track==null)continue;
                                    title=track.Title??"";
                                    artist=track.Artist??"";
                                    if(renderCard)thumbnail=track.Thumbnail;
                                }
                            }
                            if (String.IsNullOrWhiteSpace(title) && String.Equals(sourceLabel, "YTMDesktop", StringComparison.OrdinalIgnoreCase))
                                YTWindowTrack(out title, out artist);
                            timedOut=false;
                            if(renderCard && observed!=null) {
                                if(title!=lastTitle||artist!=lastArtist||sessions!=0)artwork=ReadThumbnail(thumbnail);
                                var timeline=observed.GetTimelineProperties();
                                var playing=observed.GetPlaybackInfo().PlaybackStatus==GlobalSystemMediaTransportControlsSessionPlaybackStatus.Playing;
                                double lag=playing?Math.Max(0,(DateTimeOffset.UtcNow-timeline.LastUpdatedTime).TotalMilliseconds):0;
                                Volatile.Write(ref cardState,new CardState {Title=title,Artist=artist,Source=sourceLabel,
                                    Position=(long)(timeline.Position-timeline.StartTime).TotalMilliseconds+(long)Math.Min(lag,60000),
                                    Duration=(long)(timeline.EndTime-timeline.StartTime).TotalMilliseconds,Playing=playing,
                                    Cover=artwork,Stamp=GetTickCount64()});
                            } else if(renderCard)Volatile.Write(ref cardState,null);
                            if(title!=lastTitle||artist!=lastArtist) {
                                Publish(view,title,artist);
                                Note(String.Format("GSMTC published seq={0} titleBytes={1} artistBytes={2} wake={3} sessionEvents={4} mediaEvents={5} currentEvents={6} app={7} title=<{8}> artist=<{9}>",
                                    view.ReadInt32(16),view.ReadInt32(20),view.ReadInt32(24),
                                    wake==WaitHandle.WaitTimeout?"poll":"signal",sessions,media,focus,
                                    SessionLabel(observed),LogValue(title),LogValue(artist)));
                                lastTitle=title;lastArtist=artist;
                            } else if(sessions!=0||media!=0) {
                                Note(String.Format("GSMTC metadata unchanged seq={0} sessionEvents={1} mediaEvents={2}",
                                    view.ReadInt32(16),sessions,media));
                            }
                            hadError=false;
                        } catch(Exception e) {
                            if(!hadError)Note("Spotify metadata read failed: "+e.GetBaseException().Message);
                            hadError=true;
                        }
                    }
                } finally {
                    manager.CurrentSessionChanged-=currentChanged;
                    manager.SessionsChanged-=sessionsChanged;
                    if(observed!=null)observed.MediaPropertiesChanged-=mediaChanged;
                }
            }
        } catch(Exception e) { Note("Spotify metadata unavailable: "+e.GetBaseException().Message); }
    }

    static void Signal(EventWaitHandle changed) {
        try { changed.Set(); }
        catch(ObjectDisposedException) { }
    }

    static bool MatchesViseLayout(string folder, string executable) {
        var install = new DirectoryInfo(folder);
        if (!File.Exists(Path.Combine(install.FullName, "SpotifyRadioVise.asi"))) return false;
        for (var parent = install.Parent; parent != null && install.FullName.Length - parent.FullName.Length < 180; parent = parent.Parent) {
            if (File.Exists(Path.Combine(parent.FullName, "vise_core.dll"))) {
                string runner = Path.GetDirectoryName(Path.GetFullPath(executable));
                string host = String.Equals(parent.Name, "vise", StringComparison.OrdinalIgnoreCase) ?
                    parent.Parent.FullName : parent.FullName;
                return String.Equals(host, runner, StringComparison.OrdinalIgnoreCase) ||
                    String.Equals(host, Path.Combine(runner, "bin"), StringComparison.OrdinalIgnoreCase);
            }
        }
        return false;
    }

    static bool MatchesLarpLayout(string helperFolder, string executable) {
        var directory = Path.GetDirectoryName(Path.GetFullPath(executable));
        if (!RunnerIdentity.IsRunner(executable))
            return false;
        string mods = Path.GetFullPath(helperFolder).TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar);
        if (String.Equals(mods, Path.Combine(directory, "mods"), StringComparison.OrdinalIgnoreCase))
            return true;
        var parent = Directory.GetParent(directory);
        return parent != null && String.Equals(Path.GetFileName(directory), "bin", StringComparison.OrdinalIgnoreCase) &&
               String.Equals(mods, Path.Combine(parent.FullName, "mods"), StringComparison.OrdinalIgnoreCase);
    }

    static int SelfTest() {
        var defaults=ReadCardSettings(Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "missing-card-config"));
        if(defaults.Enabled||!defaults.AutoShow||defaults.Seconds!=6||defaults.Opacity!=94)return 16;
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
        if(!SpotifyMetadataSource("SpotifyAB.SpotifyMusic_random!Spotify") ||
           !SpotifyMetadataSource(@"C:\Apps\Spotify.exe") ||
           !SpotifyMetadataSource("Spotify.Spotify") ||
           SpotifyMetadataSource("Browser.Spotify") || SpotifyMetadataSource(null))return 14;
        string ytmTitle, ytmArtist;
        if (!YTMusicMetadataSource("youtube-music-desktop-app.exe") ||
            !YTMusicMetadataSource("com.squirrel.youtube-music-desktop-app") ||
            YTMusicMetadataSource("Chrome") ||
            !TryParseYTWindowTitle("Track name - Performer | YTMDesktop", out ytmTitle, out ytmArtist) ||
            ytmTitle != "Track name" || ytmArtist != "Performer" ||
            !TryParseYTWindowTitle("Track name - Performer | YTMDesktop - Miniplayer", out ytmTitle, out ytmArtist) ||
            TryParseYTWindowTitle("YouTube Music - Google Chrome", out ytmTitle, out ytmArtist)) return 17;
        using(var map=MemoryMappedFile.CreateNew(null,Size))
        using(var view=map.CreateViewAccessor()) {
            view.Write(8,1000UL);
            view.Write(4,1);
            if(!PlayingStation(view,1050)||PlayingStation(view,4100))return 10;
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

    [DllImport("kernel32.dll", CharSet=CharSet.Unicode)]
    static extern uint GetPrivateProfileString(string section, string key, string fallback,
        StringBuilder value, uint size, string path);

    static bool FolderMode(string folder) {
        var mode = new StringBuilder(32);
        GetPrivateProfileString("Source", "Mode", "app", mode, (uint)mode.Capacity,
            Path.Combine(folder, "SpotifyRadio.ini"));
        return String.Equals(mode.ToString(), "folder", StringComparison.OrdinalIgnoreCase);
    }

    static void WaitForGame(Process game, EventWaitHandle lifetime, MemoryMappedViewAccessor view, bool folderMode, CardSettings settings) {
        if (!settings.Enabled) {
            while(!game.WaitForExit(350)&&!lifetime.WaitOne(0)) {}
            return;
        }
        ShowCard(game,lifetime,view,folderMode,settings);
    }

    [System.Runtime.CompilerServices.MethodImpl(System.Runtime.CompilerServices.MethodImplOptions.NoInlining)]
    static void ShowCard(Process game, EventWaitHandle lifetime, MemoryMappedViewAccessor view, bool folderMode, CardSettings settings) {
        Application.EnableVisualStyles();
        using(var card=new MediaCard(settings,game,lifetime,view,folderMode,()=>Volatile.Read(ref cardState))) {
            card.FormClosed+=(sender,args)=>Application.ExitThread();
            Application.Run();
        }
    }

    [STAThread]
    static int Main(string[] args) {
        if(args.Length==1&&args[0]=="--self-test")return SelfTest();
        int pid;
        if(args.Length!=1||!Int32.TryParse(args[0],out pid)||pid<=0)return 2;
        string folder=AppDomain.CurrentDomain.BaseDirectory;
        string name=@"Local\LarpSpotifyRadio-"+pid;
        try {
            using(var game=Process.GetProcessById(pid))
            using(var lifetime=EventWaitHandle.OpenExisting(@"Local\SpotifyRadio-Stop-"+pid)) {
                using(var output=new StreamWriter(Path.Combine(folder,"SpotifyRadioDesktop.log"),false)) {
                    log=output;
                    output.AutoFlush=true;
                    try {
                        if(!MatchesLarpLayout(folder,game.MainModule.FileName) && !MatchesViseLayout(folder,game.MainModule.FileName)) {
                            Note("Bridge rejected: SpotifyRadioMetadata.exe does not match the ViceHook or VISE directories for this runner.");
                            return 3;
                        }
                        using(var map=MemoryMappedFile.OpenExisting(name,MemoryMappedFileRights.Read))
                        using(var view=map.CreateViewAccessor(0,Size,MemoryMappedFileAccess.Read)) {
                            if(view.ReadInt32(0)!=Magic) {
                                Note("Bridge rejected: unexpected shared memory signature.");
                                return 4;
                            }
                            Note("Connected to LARP native radio station.");
                            var card=ReadCardSettings(folder);
                            if(FolderMode(folder)) {
                                WaitForGame(game,lifetime,view,true,card);
                                return 0;
                            }
                            var stop=new ManualResetEvent(false);
                            var transportReady=OpenTransportEvent(pid);
                            var filter=SessionFilter(folder);
                            string selectedSource = Option(folder,"Source","Mode","app");
                            var metadata=new Thread(()=>TrackWatcher(name,stop,filter,card.Enabled,
                                String.Equals(selectedSource,"external",StringComparison.OrdinalIgnoreCase) ?
                                Path.GetFileNameWithoutExtension(Option(folder,"Source","ExecutablePath","")) :
                                String.Equals(selectedSource,"ytmdesktop",StringComparison.OrdinalIgnoreCase) ? "YTMDesktop" : "Spotify",
                                Option(folder,"UI","MediaNotices","0")=="1"));
                            metadata.IsBackground=true;
                            metadata.Start();
                            bool autoPlayOnTune = String.Equals(Option(folder,"Source","Mode","app"),"ytmdesktop",StringComparison.OrdinalIgnoreCase) &&
                                Option(folder,"YTMDesktop","AutoPlayOnTune","0")=="1";
                            bool autoPlayPersonal=autoPlayOnTune ||
                                String.Equals(selectedSource,"app",StringComparison.OrdinalIgnoreCase) ||
                                String.Equals(selectedSource,"spotify",StringComparison.OrdinalIgnoreCase);
                            var pause=new Thread(()=>WatchGamePause(view,stop,transportReady,filter,autoPlayOnTune,autoPlayPersonal));
                            pause.IsBackground=true;
                            pause.Start();
                            try {
                                WaitForGame(game,lifetime,view,false,card);
                                Note("Game session ended. Stopping media workers.");
                            } finally {
                                stop.Set();
                                bool pauseStopped=pause.Join(1100);
                                if(pauseStopped&&transportReady!=null)transportReady.Dispose();
                                if(metadata.Join(1000)&&pauseStopped)stop.Dispose();
                            }
                        }
                    } catch(Exception e) {
                        Note("Spotify helper stopped: "+e.GetBaseException().GetType().Name);
                        return 1;
                    } finally { lock(logLock){log=null;} }
                }
            }
            return 0;
        } catch(Exception e) {
            Note("Spotify helper stopped: "+e.GetBaseException().Message);
            return 1;
        }
    }
}
