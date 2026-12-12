// Unofficial YouTube Music Radio installer for LARP. GPL-3.0-or-later.
using System;
using System.IO;
using System.Reflection;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Windows.Forms;
using System.Threading;
using System.Threading.Tasks;
using System.Diagnostics;
using System.Collections.Generic;
[assembly: AssemblyTitle("YouTube Music Radio Setup")]
[assembly: AssemblyProduct("YouTube Music Radio for LARP")]
[assembly: AssemblyVersion("1.2.0.12")]
[assembly: AssemblyInformationalVersion("1.2.0-alpha.12")]

sealed class Setup : Form {
    static string preference=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
        "YTMusicRadio","last-larp.txt");
    string remembered;
    void InitialFolder(){
        if(!File.Exists(preference)){Detect(false);return;}
        try{
            var saved=File.ReadAllText(preference).Trim();
            if(!Path.IsPathRooted(saved)||!Directory.Exists(saved))throw new IOException();
            var engine=new Engine(saved);
            if(!String.Equals(saved,engine.Root,StringComparison.OrdinalIgnoreCase))throw new IOException();
            remembered=engine.Root;
            Choose(remembered);
        }catch{
            Note(T("Saved LARP folder unavailable. Browse to your installation or use Auto-detect.",
                   "Carpeta guardada no disponible. Usa Examinar o Detectar."),true);
        }
    }
    void Remember(string folder){
        if(String.Equals(folder,remembered,StringComparison.OrdinalIgnoreCase))return;
        string tmp=preference+"."+Guid.NewGuid().ToString("N")+".tmp";
        try{
            Directory.CreateDirectory(Path.GetDirectoryName(preference));
            File.WriteAllText(tmp,folder);
            if(File.Exists(preference))File.Replace(tmp,preference,null);
            else File.Move(tmp,preference);
            remembered=folder;
        }catch{
            Note(T("Could not remember this folder. You can still continue.","No se pudo guardar la carpeta. Puedes continuar."),true);
        }finally{try{File.Delete(tmp);}catch{}}
    }
    static readonly Color Ink=Color.FromArgb(32,23,46), Muted=Color.FromArgb(91,81,101),
       Accent=Color.FromArgb(197,35,76), Paper=Color.FromArgb(251,249,248), Soft=Color.FromArgb(240,234,235),
       Plum=Color.FromArgb(42,23,54), Pink=Color.FromArgb(255,139,151);
    readonly Panel rail=new Panel(), content=new Panel();
    readonly Button[] navigation=new Button[3];
    readonly TextBox root=new TextBox(),game=new TextBox();
    readonly Label status=new Label();
    readonly CheckBox art=new CheckBox();
    readonly CheckBox popups=new CheckBox();
    readonly CheckBox autoPlay=new CheckBox{Checked=true};
    string loadedMods;
    readonly ProgressBar progress=new ProgressBar();
    readonly Bitmap logo;
    Button install,gameBrowse;
    TrackBar volume;
    Label volumeValue;
    int savedVolume=100;
    string volumeFolder;
    bool working=false, ready=false, es=false, lastChoice=true;
    int page=0;
    float scale;
    string T(string en,string sp){return es?sp:en;}
    int U(int x){return (int)Math.Round(x*scale);}
    Rectangle R(int x,int y,int w,int h){return new Rectangle(U(x),U(y),U(w),U(h));}
    Font Face(int px,bool bold=false){return new Font("Segoe UI",U(px),bold?FontStyle.Bold:FontStyle.Regular,GraphicsUnit.Pixel);}
    Label TextAt(Control parent,string s,int x,int y,int w,int h,int size,Color fg,bool bold=false){
        var l=new Label{Text=s,Bounds=R(x,y,w,h),Font=Face(size,bold),ForeColor=fg,
            BackColor=Color.Transparent,UseMnemonic=false,TextAlign=ContentAlignment.MiddleLeft};
        parent.Controls.Add(l);return l;
    }
    Button Btn(Control p,string s,int x,int y,int w,int h,Color bg,Color fg,Action fn){
        var b=new Button{Bounds=R(x,y,w,h),Text=s,Font=Face(14,true),FlatStyle=FlatStyle.Flat,
            UseVisualStyleBackColor=false,BackColor=bg,ForeColor=fg,Cursor=Cursors.Hand,UseMnemonic=false};
        b.FlatAppearance.BorderSize=0;
        b.FlatAppearance.MouseOverBackColor=bg==Accent?Color.FromArgb(168,23,64):
            (p==rail?Color.FromArgb(80,42,79):Color.FromArgb(225,214,219));
        b.Click+=(s1,e)=>{if(!working)try{fn();}catch(Exception ex){Error(ex.Message);}};
        p.Controls.Add(b);return b;
    }
    void Error(string message){Note(message,true);MessageBox.Show(this,message,Text,MessageBoxButtons.OK,MessageBoxIcon.Warning);}
    void Note(string s,bool error=false){status.ForeColor=error?Accent:Muted;status.Text=s;}
    bool Ask(string s){return MessageBox.Show(this,s,Text,MessageBoxButtons.YesNo,MessageBoxIcon.Question,
        MessageBoxDefaultButton.Button2)==DialogResult.Yes;}
    public Setup(){
        AutoScaleMode=AutoScaleMode.None;
        using(var g=CreateGraphics())scale=Math.Min(g.DpiX/96f,Math.Min((Screen.PrimaryScreen.WorkingArea.Height-55)/584f,(Screen.PrimaryScreen.WorkingArea.Width-24)/814f));
        scale=Math.Max(.76f,scale);
        DoubleBuffered=true;Text="YouTube Music Radio  |  LARP Setup";BackColor=Paper;
        FormBorderStyle=FormBorderStyle.FixedSingle;MaximizeBox=false;StartPosition=FormStartPosition.CenterScreen;
        ClientSize=new Size(U(814),U(584));
        try{Icon=Icon.ExtractAssociatedIcon(Application.ExecutablePath);}catch{}
        using(var ms=new MemoryStream(Engine.Data("station.png")))using(var image=Image.FromStream(ms))logo=new Bitmap(image);
        rail.Bounds=R(0,0,224,584);rail.BackColor=Plum;Controls.Add(rail);
        rail.Paint+=(s,e)=>{
            var g=e.Graphics;g.SmoothingMode=SmoothingMode.AntiAlias;
            g.InterpolationMode=InterpolationMode.HighQualityBicubic;
            using(var bg=new LinearGradientBrush(rail.ClientRectangle,Color.FromArgb(61,25,64),Ink,90f))
                g.FillRectangle(bg,rail.ClientRectangle);
            g.DrawImage(logo,R(32,24,160,160));
            using(var p=new Pen(Color.FromArgb(113,63,100),U(2))){
                for(int i=0;i<43;i++){
                    int dy=(int)(3+Math.Abs(Math.Sin(i*.56)*Math.Cos(i*.167))*22);
                    g.DrawLine(p,U(28+i*4),U(476-dy),U(28+i*4),U(476+dy));
                }
            }
        };
        var badge=TextAt(rail,"L A R P    /    R A D I O",8,190,208,24,12,Pink,true);badge.TextAlign=ContentAlignment.MiddleCenter;
        for(int i=0;i<3;i++){
            int n=i;
            navigation[i]=Btn(rail,"",16,244+52*i,192,44,Plum,Color.White,()=>Page(n));
            navigation[i].TextAlign=ContentAlignment.MiddleLeft;
            navigation[i].Padding=new Padding(U(12),0,0,0);
        }
        var ver=TextAt(rail,"v"+Engine.Version+"    /    x64",6,522,212,36,12,Color.FromArgb(220,192,215));
        ver.TextAlign=ContentAlignment.MiddleCenter;
        content.Bounds=R(224,0,590,485);content.BackColor=Paper;Controls.Add(content);
        status.Bounds=R(262,500,514,64);status.TextAlign=ContentAlignment.MiddleLeft;
        status.Font=Face(14);status.UseMnemonic=false;Controls.Add(status);
        progress.Bounds=R(262,485,514,4);progress.Style=ProgressBarStyle.Marquee;progress.Visible=false;Controls.Add(progress);
        Paint+=(s,e)=>{using(var p=new Pen(Color.FromArgb(223,213,219)))e.Graphics.DrawLine(p,U(262),U(487),U(776),U(487));};
        root.Leave+=(s,e)=>{if(!working&&ready)RefreshPath(false);};
        root.TextChanged+=(s,e)=>{if(ready&&!working){game.Clear();}};
        art.CheckedChanged+=(s,e)=>{if(ready&&art.Enabled)lastChoice=art.Checked;};
        FormClosing+=(s,e)=>{if(working)e.Cancel=true;else if(root.Focused)RefreshPath(false);};
        FormClosed+=(s,e)=>logo.Dispose();
        AllowDrop=true;
        DragEnter+=(s,e)=>{if(!working&&e.Data.GetDataPresent(DataFormats.FileDrop))e.Effect=DragDropEffects.Copy;};
        DragDrop+=(s,e)=>{if(!working){var files=(string[])e.Data.GetData(DataFormats.FileDrop);if(files.Length>0)Choose(files[0]);}};
        Page(0);InitialFolder();
    }
    void Choose(string folder){
        string found=Engine.FindRoot(folder);
        if(found==null){Error(T("Choose a folder that contains larp.exe or bin/larp.exe.","Selecciona la carpeta que contiene larp.exe o bin/larp.exe."));return;}
        root.Text=found;RefreshPath(true);
    }
    void Detect(bool show){
        var dirs=new List<string>{AppDomain.CurrentDomain.BaseDirectory,Environment.CurrentDirectory,
            Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"LARP"),
            Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles),"LARP"),
            Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments),"LARP"),
            Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory),"LARP")};
        var up=new DirectoryInfo(AppDomain.CurrentDomain.BaseDirectory).Parent;
        if(up!=null)dirs.Add(up.FullName);
        foreach(var drive in DriveInfo.GetDrives())if(drive.DriveType==DriveType.Fixed){
            dirs.Add(Path.Combine(drive.Name,"LARP"));dirs.Add(Path.Combine(drive.Name,"Games","LARP"));
        }
        foreach(string path in dirs){string found=Engine.FindRoot(path);if(found!=null){Choose(found);return;}}
        if(show)Note(T("No installation found nearby. Browse to your LARP folder.","No se encontró LARP. Selecciona su carpeta."),true);
    }
    void RefreshPath(bool force){
        if(!ready)return;
        ready=false;
        try{
            var engine=new Engine(root.Text);
            if(page==1 && !String.Equals(volumeFolder,engine.Mods,StringComparison.OrdinalIgnoreCase)){
                savedVolume=engine.Volume();
                volume.Value=savedVolume;
                volumeFolder=engine.Mods;
            }
            if(!String.Equals(loadedMods,engine.Mods,StringComparison.OrdinalIgnoreCase)){
                popups.Checked=engine.Popups;
                autoPlay.Checked=engine.AutoPlay;
                loadedMods=engine.Mods;
            }
            if(force||game.TextLength==0||engine.HasArt)game.Text=engine.Game();
            art.Checked=engine.HasArt||lastChoice;art.Enabled=!engine.HasArt;
            game.ReadOnly=engine.HasArt;
            if(page==0)gameBrowse.Enabled=!game.ReadOnly;
            if(page==0)install.Text=engine.Installed?T("Update installation","Actualizar"):T("Install radio","Instalar radio");
            Note((engine.Installed?T("Radio detected. Your audio settings will be kept.","Radio detectada. Se conservan los ajustes."):T("Ready to install.","Listo para instalar."))+
                (engine.HasArt?T(" Custom artwork installed."," Diseño instalado."):"")+"\n"+engine.Mods);
            Remember(engine.Root);
        }catch(Exception ex){
            art.Enabled=true;art.Checked=lastChoice;game.ReadOnly=false;
            if(page==0){install.Text=T("Install radio","Instalar radio");gameBrowse.Enabled=true;}
            Note(root.TextLength==0?T("Select or drop your LARP folder to begin. Close the game before making changes.","Selecciona o arrastra la carpeta LARP. Cierra el juego antes de continuar."):ex.Message,root.TextLength>0);
        }finally{ready=true;}
    }
    void Browse(TextBox field){
        if(field.ReadOnly)return;
        using(var dialog=new FolderBrowserDialog{ShowNewFolderButton=false,Description=field==root?
                T("Choose your LARP folder","Carpeta de LARP"):T("Choose the game folder containing data","Carpeta del juego que contiene data")}){
            if(Directory.Exists(field.Text))dialog.SelectedPath=field.Text;
            if(dialog.ShowDialog(this)!=DialogResult.OK)return;
            if(field==root)Choose(dialog.SelectedPath);else field.Text=dialog.SelectedPath;
        }
    }
    void Field(TextBox f,string label,int y){
        TextAt(content,label,38,y,365,26,14,Ink,true);
        var shell=new Panel{Bounds=R(38,y+32,397,38),BackColor=Color.White};
        shell.Paint+=(s,e)=>{using(var p=new Pen(Color.FromArgb(210,199,207)))e.Graphics.DrawRectangle(p,0,0,shell.Width-1,shell.Height-1);};
        content.Controls.Add(shell);f.BorderStyle=BorderStyle.None;f.BackColor=Color.White;f.ForeColor=Ink;
        f.Font=Face(14);f.AccessibleName=label;f.Bounds=R(10,9,376,21);shell.Controls.Add(f);
        var browse=Btn(content,T("Browse...","Examinar"),446,y+32,106,38,Soft,Ink,()=>Browse(f));
        if(f==game){gameBrowse=browse;browse.Enabled=!f.ReadOnly;}
    }
    void Page(int number){
        ready=false;page=number;content.SuspendLayout();
        foreach(var c in new Control[]{root,game,art,popups,autoPlay})if(c.Parent!=null)c.Parent.Controls.Remove(c);
        while(content.Controls.Count>0)content.Controls[0].Dispose();
        var names=new[]{T("Installation","Instalación"),T("Audio check","Prueba de audio"),T("Maintenance","Mantenimiento")};
        for(int i=0;i<3;i++){
            var b=navigation[i];b.Text="0"+(i+1)+"     "+names[i];
            b.BackColor=i==number?Color.FromArgb(103,42,77):Plum;
            b.ForeColor=i==number?Color.White:Color.FromArgb(220,201,224);
        }
        TextAt(content,"YOUTUBE MUSIC RADIO",38,27,330,26,13,Accent,true);
        Btn(content,es?"English":"Español",452,22,100,32,Soft,Ink,()=>{es=!es;Page(page);});
        string[] titles={T("Install or update","Instalar o actualizar"),T("Check your sound","Comprobar el audio"),T("Manage your radio","Gestionar la radio")};
        TextAt(content,titles[number],36,57,522,50,30,Ink,true);
        Field(root,T("LARP folder","Carpeta de LARP"),128);
        var find=Btn(content,T("Auto-detect","Detectar"),425,121,127,32,Paper,Accent,()=>Detect(true));
        find.TextAlign=ContentAlignment.MiddleRight;
        if(page==0){
            Field(game,T("Game folder","Carpeta del juego"),215);
            art.Bounds=R(38,307,517,31);art.Font=Face(15,true);art.ForeColor=Ink;
            art.Text=T("Use the custom WKTT station icon","Usar el icono personalizado de WKTT");content.Controls.Add(art);
            popups.Bounds=R(38,340,517,31);popups.Font=Face(15,true);popups.ForeColor=Ink;
            popups.Text=T("Show pop-ups for new songs and station selection","Mostrar avisos al cambiar de canción o elegir la emisora");
            content.Controls.Add(popups);
            autoPlay.Bounds=R(38,373,517,31);autoPlay.Font=Face(15,true);autoPlay.ForeColor=Ink;
            autoPlay.Text=T("Start playback in YTMDesktop when tuning in","Iniciar la música en YTMDesktop al sintonizar");
            content.Controls.Add(autoPlay);
            install=Btn(content,T("Install radio","Instalar radio"),38,409,248,49,Accent,Color.White,()=>Apply("install"));
            Btn(content,T("Go to audio check","Prueba de audio"),302,409,250,49,Soft,Ink,()=>Page(1));
        }else if(page==1){
            volumeFolder=null;
            var label=T("Radio volume","Volumen de la radio");
            TextAt(content,label,38,210,235,29,16,Ink,true);
            volumeValue=TextAt(content,"100%",245,210,137,29,17,Accent,true);
            volumeValue.TextAlign=ContentAlignment.MiddleRight;
            volume=new TrackBar{AutoSize=false,Minimum=0,Maximum=200,SmallChange=1,LargeChange=10,
                TickFrequency=20,Value=100,Bounds=R(31,242,360,37),BackColor=Paper,AccessibleName=label};
            volume.ValueChanged+=(s,e)=>volumeValue.Text=volume.Value==0?T("0%  Muted","0%  Silencio"):volume.Value+"%";
            content.Controls.Add(volume);
            TextAt(content,"0%",39,275,60,23,12,Muted);
            TextAt(content,T("100% default","100% normal"),136,275,150,23,12,Muted).TextAlign=ContentAlignment.MiddleCenter;
            TextAt(content,"200%",323,275,59,23,12,Muted).TextAlign=ContentAlignment.MiddleRight;
            Btn(content,T("Save volume","Guardar volumen"),399,222,153,38,Accent,Color.White,SaveVolume);
            Btn(content,T("Reset to 100%","Volver al 100%"),399,266,153,32,Soft,Ink,()=>{volume.Value=100;SaveVolume();});
            TextAt(content,T("Play YTMDesktop unmuted on a silent, non-default output. Keep your speakers or headphones as the Windows default.",
                "Reproduce YTMDesktop sin silenciar en otra salida inaudible. Mantén los altavoces como salida predeterminada."),38,303,515,48,14,Muted);
            Btn(content,T("Open Windows volume mixer","Abrir el mezclador de Windows"),38,357,514,36,Soft,Ink,
                ()=>Process.Start(new ProcessStartInfo("ms-settings:apps-volume"){UseShellExecute=true}));
            Btn(content,T("Confirm and test","Confirmar y probar"),38,409,248,49,Accent,Color.White,()=>Audio(true));
            Btn(content,T("Test saved output","Probar salida guardada"),302,409,250,49,Soft,Ink,()=>Audio(false));
        }else{
            TextAt(content,T("Restore only the icon or remove the mod. Your personal INI and diagnostic logs are kept in either case.",
                "Restaura solo el icono o desinstala el mod. Se conservan el archivo INI y los registros."),38,214,514,61,15,Muted);
            Btn(content,T("Restore original WKTT icon","Restaurar el icono de WKTT"),38,291,514,43,Soft,Ink,()=>Apply("restore"));
            Btn(content,T("Save diagnostics","Guardar diagnóstico"),38,348,514,43,Soft,Ink,Report);
            Btn(content,T("Uninstall radio","Desinstalar radio"),38,409,514,49,Accent,Color.White,()=>Apply("uninstall"));
        }
        content.ResumeLayout();ready=true;RefreshPath(false);
    }
    void Busy(bool value){working=value;content.Enabled=rail.Enabled=!value;progress.Visible=value;UseWaitCursor=value;}
    async void Job(Func<Action<string>,string> work){
        Busy(true);
        try{
            string msg=await Task.Run(()=>work(s=>BeginInvoke((Action)(()=>Note(s)))));
            Busy(false);Page(page);Note(msg);
        }catch(Exception ex){Busy(false);Error(ex.Message);}
    }
    void Apply(string op){
        var e=new Engine(root.Text);
        bool include=art.Checked;string folder=game.Text;
        e.EnablePopups=popups.Checked;
        e.EnableAutoPlay=autoPlay.Checked;
        if(e.HasArt)folder=e.Game();
        string prompt=op=="install"?T("Install or update the radio here?","¿Instalar o actualizar aquí?"):
            op=="restore"?T("Restore WKTT and keep the radio installed?","¿Restaurar WKTT sin quitar la radio?"):
            T("Remove the radio and restore any managed artwork?","¿Quitar la radio y restaurar el diseño?");
        prompt+="\n\n"+e.Mods;
        if(op=="install")prompt+="\n\n"+(e.EnablePopups?T("Radio menu and pop-ups","Menú y avisos"):T("Radio menu only (no pop-ups)","Solo menú (sin avisos)"));
        if(op=="install"&&e.EnableAutoPlay)prompt+="\n"+T("Start YTMDesktop playback when tuning in.","Iniciar la música al sintonizar.");
        if((include&&op=="install")||e.HasArt)prompt+="\n\n"+T("Game UI archive: ","Interfaz del juego: ")+folder+@"\data\ttdb\ui\ttdb_ui.ttpf";
        if(!Ask(prompt))return;
        Remember(e.Root);
        Job(update=>{
            e.Apply(op,folder,include,update);
            return op=="restore"?T("Original WKTT artwork restored. Audio is unchanged.","Icono original restaurado. Audio sin cambios."):
                op=="uninstall"?T("Radio removed. Settings and logs were kept.","Radio desinstalada. Ajustes y registros conservados."):
                T("Radio ready. ","Radio lista. ")+(e.HasArt?T("Custom icon verified. ","Icono verificado. "):"")+T("Open Audio check to test playback.","Abre Prueba de audio.");
        });
    }
    void SaveVolume(){
        var e=new Engine(root.Text);
        e.SaveVolume(volume.Value);
        savedVolume=volume.Value;
        Note(savedVolume==0?T("Radio muted. The playback test will also be silent.","Radio silenciada. La prueba también será silenciosa."):
            T("Radio volume saved: ","Volumen guardado: ")+savedVolume+"%. "+T("Use Test saved output to listen.","Usa Probar salida guardada para escuchar."));
    }
    void Audio(bool confirm){
        var e=new Engine(root.Text);
        if(volume.Value!=savedVolume){
            if(!Ask(T("Save this volume before testing?","¿Guardar el volumen antes de probar?")))return;
            SaveVolume();
        }
        bool muted=savedVolume==0;
        if(muted&&!confirm){Note(T("Radio muted at 0%. Raise and save the volume to hear the test.","Radio al 0%. Sube y guarda el volumen para escuchar."));return;}
        if(confirm&&!Ask(T("Is the song still playing but inaudible? This saves the alternate output for the mod and plays a seven-second test.",
            "¿La canción sigue en marcha sin oírse? Se guardará esta salida y se hará una prueba de siete segundos.")))return;
        Job(update=>{
            update(T("Checking output and media controls...","Comprobando salida y controles..."));
            if(confirm&&e.Run(Engine.Audio,"--confirm-silent-route")!=0)throw new Exception(T("No single alternate output detected. Check the volume mixer and try again.","Comprueba la salida alternativa en el mezclador."));
            int media=e.Run(Engine.Metadata,"--check-player");
            if(muted)return T("Route saved. Radio muted at 0%.","Salida guardada. Radio al 0%.");
            update(T("Listen for the music moving from left to right...","Escucha la música de izquierda a derecha..."));
            if(e.Run(Engine.Audio,"--test-playback")!=0)throw new Exception(T("Audio test failed. Save diagnostics in Maintenance before retrying.","Falló el audio. Guarda el diagnóstico en Mantenimiento."));
            return T("Audio submitted. Did you hear it pan left to right? ","Audio enviado. ¿Lo escuchaste de izquierda a derecha? ")+
                (media==0?T("Windows media session found.","Sesión multimedia detectada."):T("Check YTMDesktop media integration.","Revisa la integración multimedia."));
        });
    }
    void Report(){
        var e=new Engine(root.Text);
        using(var d=new SaveFileDialog{FileName="YTMusicRadio-diagnostics.txt",Filter="Text (*.txt)|*.txt"}){
            if(d.ShowDialog(this)!=DialogResult.OK)return;
            File.WriteAllText(d.FileName,e.Report());Note(T("Diagnostics saved.","Diagnóstico guardado."));
        }
    }
    [STAThread] static void Main(){
        using(var mutex=new Mutex(false,@"Local\LarpYTMusicRadioSetup")){
            try{if(!mutex.WaitOne(0)){MessageBox.Show("Setup is already open.");return;}}catch(AbandonedMutexException){}
            Application.EnableVisualStyles();Application.SetCompatibleTextRenderingDefault(false);
            using(var form=new Setup()){
#if PREVIEW
                form.Show();Application.DoEvents();
                for(int i=0;i<3;i++){
                    form.Page(i);Application.DoEvents();
                    using(var bmp=new Bitmap(form.Width,form.Height)){
                        form.DrawToBitmap(bmp,form.ClientRectangle);
                        bmp.Save("preview"+i+".png",System.Drawing.Imaging.ImageFormat.Png);
                    }
                }
#else
                Application.Run(form);
#endif
            }
        }
    }
}
