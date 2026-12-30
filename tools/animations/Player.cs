using System;
using System.IO;
using System.Linq;
using System.Collections.Generic;
using System.Diagnostics;
using System.Reflection;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Markup;
using System.Windows.Threading;

namespace Morgenhain {
    // Keep only a handful of sheets. A thumbnail owns a small copy instead of
    // retaining an entire atlas when the user browses other groups.
    sealed class Pictures {
        readonly Catalog catalog;
        readonly Dictionary<string,BitmapSource> cache=new Dictionary<string,BitmapSource>();
        readonly Queue<string> order=new Queue<string>();
        public Pictures(Catalog c) {catalog=c;}
        public BitmapSource Sheet(string key) {
            if(cache.ContainsKey(key))return cache[key];
            using(var f=new FileStream(catalog.PathFor(key),FileMode.Open,FileAccess.Read,FileShare.ReadWrite|FileShare.Delete)) {
                var png=new PngBitmapDecoder(f,BitmapCreateOptions.PreservePixelFormat,BitmapCacheOption.OnLoad);
                var b=new FormatConvertedBitmap(png.Frames[0],PixelFormats.Bgra32,null,0);
                b.Freeze();
                if(order.Count>=5) cache.Remove(order.Dequeue());
                order.Enqueue(key);cache[key]=b;
                return b;
            }
        }
        // Use the visible bounds for zoom only, keeping every pivot fixed.
        public static Int32Rect Ink(BitmapSource src) {
            int w=src.PixelWidth,h=src.PixelHeight,left=w,top=h,right=-1,bottom=-1;
            var raw=new byte[w*h*4];
            src.CopyPixels(raw,w*4,0);
            for(int y=0;y<h;y++)for(int x=0;x<w;x++){
                if(raw[(y*w+x)*4+3]==0)continue;
                left=Math.Min(x,left);right=Math.Max(x,right);
                top=Math.Min(y,top);bottom=Math.Max(y,bottom);
            }
            return right<0?Int32Rect.Empty:new Int32Rect(left,top,right-left+1,bottom-top+1);
        }
        public BitmapSource Cell(Frame f) {
            var r=f.Rect;
            var raw=new byte[r.Width*r.Height*4];
            Sheet(f.Sheet).CopyPixels(r,raw,r.Width*4,0);
            BitmapSource img=BitmapSource.Create(r.Width,r.Height,96,96,PixelFormats.Bgra32,null,raw,r.Width*4);
            if(f.Mirror)img=new TransformedBitmap(img,new ScaleTransform(-1,1));
            img.Freeze();
            return img;
        }
    }

    sealed partial class Studio {
        public readonly Window View;
        Catalog catalog;
        Pictures pics;
        readonly Notebook book;
        readonly Chat chat;
        readonly Dictionary<string,BitmapSource> thumbs=new Dictionary<string,BitmapSource>();
        readonly ComboBox filter,level,angle,clip,next,speed,scope;
        readonly ListBox library;
        readonly TextBox draft,search;
        readonly Canvas surface;
        readonly Image sprite,referenceSprite;
        readonly CheckBox compare;
        readonly Slider seek;
        readonly Button send;
        readonly Stopwatch watch=Stopwatch.StartNew();
        readonly DispatcherTimer timer=new DispatcherTimer();
        readonly List<Button> cells=new List<Button>();
        readonly List<Frame> frames=new List<Frame>();
        readonly List<BitmapSource> images=new List<BitmapSource>();
        readonly List<Frame> reference=new List<Frame>();
        readonly List<BitmapSource> referenceImages=new List<BitmapSource>();
        Figure current;
        string first,second;
        int split,at,background;
        double elapsed,zoom,pinX=-1,pinY=-1;
        Rect bounds,activeBounds;
        Note anchored;
        bool loading,playing,updating;
        static readonly double[] rates={.1,.25,.5,.75,1,1.5,2};
        static readonly string[] backgrounds={"#1B2F3D","#F2EBDB","#212025","#536E49"};
        static readonly Brush AccentText=BrushFor("#79DFBD"), Plain=BrushFor("#20323E"), Accent=BrushFor("#256759"), Gold=BrushFor("#FFCF7D"), Subtle=BrushFor("#A2BDCB");
        static Brush BrushFor(string value){var brush=(Brush)new BrushConverter().ConvertFromString(value);brush.Freeze();return brush;}
        public T UI<T>(string name) where T:class{return View.FindName(name) as T;}
        Button Btn(string name){return UI<Button>(name);}
        TextBlock Text(string name){return UI<TextBlock>(name);}
        ComboBox Pick(string name){return UI<ComboBox>(name);}
        static Visibility Show(bool on){return on?Visibility.Visible:Visibility.Collapsed;}
        static string Normal(string text){return text.ToLowerInvariant().Replace("ä","ae").Replace("ö","oe").Replace("ü","ue").Replace("ß","ss");}
        static void Set(ComboBox b,IEnumerable<string> options,int index=0) {
            var values=options.ToArray();
            b.ItemsSource=values;b.SelectedIndex=Math.Max(0,Math.Min(index,values.Length-1));
        }

        public Studio(Catalog data,Chat link,Notebook notebook) {
            catalog=data;pics=new Pictures(data);book=notebook;chat=link;
            using(var input=Assembly.GetExecutingAssembly().GetManifestResourceStream("Studio.xaml"))
                View=(Window)XamlReader.Load(input);
            var work=SystemParameters.WorkArea;
            double scale=Math.Min(1,Math.Min(work.Width/1080,work.Height/715));
            View.MinWidth*=scale;View.MinHeight*=scale;
            UI<Grid>("Root").LayoutTransform=new ScaleTransform(scale,scale);
            View.Width=Math.Min(View.Width,work.Width);View.Height=Math.Min(View.Height,work.Height);
            if(data.Stamp!=null&&File.Exists(data.PathFor("morgenhain_icon")))UI<Image>("Logo").Source=View.Icon=pics.Sheet("morgenhain_icon");
            filter=Pick("Filter"); level=Pick("Level"); angle=Pick("Angle"); clip=Pick("Clip"); next=Pick("Next");
            speed=Pick("Speed");scope=Pick("Scope");library=UI<ListBox>("Library");draft=UI<TextBox>("Draft");
            search=UI<TextBox>("Search");surface=UI<Canvas>("Surface");sprite=UI<Image>("Sprite");
            referenceSprite=UI<Image>("ReferenceSprite");compare=UI<CheckBox>("Compare");
            seek=UI<Slider>("Seek");send=Btn("Send");
            Groups();
            Set(speed,rates.Select(r=>r.ToString("0.##",System.Globalization.CultureInfo.GetCultureInfo("de-DE"))+" ×"),4);
            Set(scope,new[]{"Einzelbild","Ganze Animation","Gesamte Figur"});
            Text("Link").Text=chat.Thread==null?"Nur lokale Ablage":"●  Astra 6.3 Medium  ·  "+chat.Thread.Substring(0,8);
            Text("Link").ToolTip=chat.Thread;
            if(chat.Thread==null){send.Content="Lokal speichern";Text("Status").Text="Kein Chat eingerichtet. Kommentare bleiben lokal.";}
            SetupSessions();
            Btn("NoticeOpen").Click+=(s,e)=>{
                if(lastResult==null)return;
                if(sessionsOpen) {
                    session=lastResult;
                    sessionFilter=Group.All;
                    UI<TextBox>("SessionSearch").Clear();
                    RefreshSessions(true);
                    ShowSession(lastResult);
                }
                else OpenNote(lastResult);
            };
            Btn("NoticeClose").Click+=(s,e)=>UI<Border>("Notice").Visibility=Visibility.Collapsed;
            Pick("ForkPicker").SelectionChanged+=(s,e)=>DisplayJob();
            Btn("Refresh").Click+=(s,e)=>RefreshView();
            Btn("Folder").Click+=(s,e)=>Process.Start("explorer.exe","\""+book.DirectoryPath+"\"");
            filter.SelectionChanged+=(s,e)=>{if(!loading)Filter();};
            search.TextChanged+=(s,e)=>Filter();
            library.SelectionChanged+=(s,e)=>{
                var item=library.SelectedItem as ListBoxItem;
                if(!loading && item!=null)Select((Figure)item.Tag);
            };
            foreach(var b in new[]{angle,level})b.SelectionChanged+=(s,e)=>{if(!loading&&current!=null)ChangeView();};
            compare.Checked+=ToggleComparison;
            compare.Unchecked+=ToggleComparison;
            foreach(var b in new[]{clip,next})b.SelectionChanged+=(s,e)=>{if(!loading&&current!=null)LoadClips();};
            Btn("Play").Click+=(s,e)=>Play(!playing);
            Btn("Prev").Click+=(s,e)=>Step(-1);Btn("Forward").Click+=(s,e)=>Step(1);
            Btn("Cut").Click+=(s,e)=>Jump(split-1);
            Btn("Minus").Click+=(s,e)=>Zoom(-1);Btn("Plus").Click+=(s,e)=>Zoom(1);
            Btn("Fit").Click+=(s,e)=>{zoom=0;Layout();};
            Btn("Background").Click+=(s,e)=>UI<Border>("Stage").Background=BrushFor(backgrounds[++background%backgrounds.Length]);
            seek.ValueChanged+=(s,e)=>{if(!updating)Jump((int)Math.Round(seek.Value));};
            surface.SizeChanged+=(s,e)=>Layout();
            surface.MouseWheel+=(s,e)=>Zoom(e.Delta>0?1:-1);
            UI<Canvas>("ReferenceSurface").MouseWheel+=(s,e)=>Zoom(e.Delta>0?1:-1);
            surface.MouseLeftButtonDown+=(s,e)=>{
                if(sessionsOpen){Play(!playing);return;}
                Play(false);Point p=e.GetPosition(sprite);
                if(p.X<0||p.Y<0||p.X>=sprite.Width||p.Y>=sprite.Height)pinX=pinY=-1;
                else {pinX=p.X/sprite.Width;pinY=p.Y/sprite.Height;}
                scope.SelectedIndex=0;Layout();Anchor();draft.Focus();
            };
            surface.MouseRightButtonDown+=(s,e)=>{if(!sessionsOpen){ClearPin();Anchor();}};
            scope.SelectionChanged+=(s,e)=>{if(scope.SelectedIndex!=0)ClearPin();Anchor();};
            draft.GotKeyboardFocus+=(s,e)=>Play(false);
            draft.TextChanged+=(s,e)=>{
                Text("Prompt").Visibility=Show(draft.Text.Length==0);
                if(String.IsNullOrWhiteSpace(draft.Text))anchored=null;
                else if(anchored==null&&current!=null)anchored=Capture(draft.Text);
                UpdateTarget();
            };
            send.IsEnabled=false;
            send.Click+=(s,e)=>Submit();
            UI<CheckBox>("ShowAll").Click+=(s,e)=>History();
            View.PreviewKeyDown+=OnKey;
            View.Closing+=(s,e)=>{
                if(Busy){e.Cancel=true;View.WindowState=WindowState.Minimized;return;}
                if(!DiscardDraft())e.Cancel=true;
            };
            View.Closed+=(s,e)=>{closed=true;timer.Stop();monitor.Stop();};
            timer.Interval=TimeSpan.FromMilliseconds(16);
            timer.Tick+=(s,e)=>Tick();
            Filter();timer.Start();
            monitor.Interval=TimeSpan.FromMilliseconds(550);
            monitor.Tick+=(s,e)=>CheckSources();
            monitor.Start();
        }
        bool DiscardDraft() {
            return String.IsNullOrWhiteSpace(draft.Text) || MessageBox.Show(View,"Ungesendeten Kommentar verwerfen?",
                "Morgenhain",MessageBoxButton.YesNo,MessageBoxImage.Question)==MessageBoxResult.Yes;
        }
        void OnKey(object sender,KeyEventArgs e) {
            if(e.Key==Key.F5){RefreshView();e.Handled=true;return;}
            if((e.Key==Key.J && Keyboard.Modifiers==ModifierKeys.Control) ||
               (sessionsOpen && e.Key==Key.Escape && !new[]{level,angle,clip,next,speed}.Any(b=>b.IsDropDownOpen))) {
                ToggleSessions();e.Handled=true;return;
            }
            if(e.Key==Key.F && Keyboard.Modifiers==ModifierKeys.Control) {
                var target=sessionsOpen?UI<TextBox>("SessionSearch"):search;
                target.Focus();target.SelectAll();e.Handled=true;return;
            }
            if(draft.IsKeyboardFocusWithin&&e.Key==Key.Enter&&Keyboard.Modifiers==ModifierKeys.Control) {
                Submit();e.Handled=true;return;
            }
            if(Keyboard.FocusedElement is TextBox || new[]{level,angle,filter,speed,next,scope,clip,Pick("ForkPicker")}.Any(b=>b.IsDropDownOpen))return;
            if(current==null)return;
            int digit=e.Key>=Key.NumPad1&&e.Key<=Key.NumPad6?e.Key-Key.NumPad1:e.Key-Key.D1;
            if(current.RepairStages&&Keyboard.Modifiers==ModifierKeys.None&&digit>=0&&digit<6)level.SelectedIndex=digit;
            else if(e.Key==Key.Space) Play(!playing);
            else if(e.Key==Key.Left)Step(-1);
            else if(e.Key==Key.Right)Step(1);
            else return;
            e.Handled=true;
        }
        static Image Thumbnail(BitmapSource src,int size) {
            var region=Pictures.Ink(src);
            if(!region.IsEmpty)src=new CroppedBitmap(src,region);
            var img=new Image{Source=src,Width=size-6,Height=size-6,Margin=new Thickness(3),Stretch=Stretch.Uniform};
            RenderOptions.SetBitmapScalingMode(img,BitmapScalingMode.NearestNeighbor);
            return img;
        }
        readonly DispatcherTimer monitor=new DispatcherTimer();
        bool checking,closed,applying;
        string pendingStamp;
        DateTime retryAfter;
        int revision;
        void Groups() {
            int index=filter.SelectedIndex;
            string group=(string)filter.SelectedItem;
            var options=new[]{"Alle Gruppen",catalog.All.Count(f=>f.CompanyMember)+" Truppen",
                catalog.All.Count(f=>f.RepairStages)+" Figuren · Stufen 1–6"}.Concat(catalog.All.Select(f=>f.Group).Distinct()).ToArray();
            loading=true;
            Set(filter,options,index<=2?index:Array.IndexOf(options,group));
            loading=false;
        }
        // Decode the new thumbnails before replacing the visible catalog. Only
        // frozen bitmaps and value types cross the dispatcher boundary.
        sealed class Snapshot {
            public readonly Catalog Data;
            public readonly Pictures Pictures;
            public readonly Dictionary<string,BitmapSource> Thumbs=new Dictionary<string,BitmapSource>();
            public Snapshot(string root) {
                Data=new Catalog(root);Pictures=new Pictures(Data);
                foreach(var f in Data.All)Thumbs[f.Id]=Pictures.Cell(f.Get(1,0).First().Value[0]);
                if(Data.Stamp!=Catalog.SourceStamp(root))throw new IOException("Dateien werden noch geschrieben.");
            }
        }
        void SyncError(Exception ex) {
            Text("Sync").Text="Änderung noch nicht lesbar";
            Text("Sync").Foreground=Gold;
            Text("Sync").ToolTip=ex.GetBaseException().Message;
        }
        async void CheckSources() {
            if(checking||closed)return;
            checking=true;
            int request=revision;
            string root=catalog.Root;
            try {
                string stamp=await Task.Run(()=>Catalog.SourceStamp(root));
                if(closed||request!=revision)return;
                if(stamp==catalog.Stamp) {pendingStamp=null;return;}
                // Require two identical observations so a burst of file saves is one refresh.
                if(stamp!=pendingStamp) {pendingStamp=stamp;retryAfter=DateTime.MinValue;return;}
                if(DateTime.UtcNow<retryAfter)return;
                Text("Sync").Text="Aktualisiere …";
                var fresh=await Task.Run(()=>new Snapshot(root));
                if(!closed&&request==revision&&fresh.Data.Stamp==pendingStamp)Apply(fresh);
            } catch(Exception ex) {
                if(!closed&&request==revision) {
                    retryAfter=DateTime.UtcNow.AddSeconds(5);
                    SyncError(ex);
                }
            } finally {checking=false;}
        }
        void RefreshView() {
            try {Reload();}
            catch(Exception e) {SyncError(e);}
        }
        void Reload() {
            revision++;
            Apply(new Snapshot(catalog.Root));
        }
        void Apply(Snapshot fresh) {
            Note mark=current==null?null:Capture("");
            bool running=playing;
            var savedAnchor=anchored;int savedScope=scope.SelectedIndex;double savedZoom=zoom;
            var found=mark==null?null:fresh.Data.All.FirstOrDefault(f=>f.Id==mark.Figure);
            if(found!=null) {
                var options=found.Get(Math.Max(0,Array.IndexOf(found.Ranks,mark.Level))+1,Math.Min(mark.Direction,found.Directions-1));
                foreach(var p in options.Where(p=>p.Key==mark.Clip||p.Key==mark.Next))
                    foreach(var sheet in p.Value.Select(f=>f.Sheet).Distinct())fresh.Pictures.Sheet(sheet);
            }
            if(File.Exists(fresh.Data.PathFor("morgenhain_icon")))
                UI<Image>("Logo").Source=View.Icon=fresh.Pictures.Sheet("morgenhain_icon");
            catalog=fresh.Data;pics=fresh.Pictures;current=found;
            thumbs.Clear();
            foreach(var pair in fresh.Thumbs)thumbs.Add(pair.Key,pair.Value);
            anchored=null;
            applying=true;
            try {
                Groups();
                Filter();
                if(found!=null&&current==found) {
                    Select(found,mark);
                    Play(running);
                    zoom=savedZoom;
                }
                scope.SelectedIndex=savedScope;
            } finally {anchored=savedAnchor;applying=false;}
            Layout();UpdateTarget();
            if(library.SelectedItem!=null)library.ScrollIntoView(library.SelectedItem);
            pendingStamp=null;
            Text("Sync").Text="Aktualisiert · "+DateTime.Now.ToString("HH:mm:ss");
            Text("Sync").Foreground=AccentText;
            Text("Sync").ToolTip=null;
            if(sessionsOpen)RefreshSessions();
        }
        void Empty() {
            CheckArt(null);
            Play(false);
            current=null;at=-1;first=second=null;pinX=pinY=-1;
            frames.Clear();images.Clear();cells.Clear();sprite.Source=null;
            UpdateComparison();
            UI<Border>("Pin").Visibility=Visibility.Collapsed;
            UI<StackPanel>("Frames").Children.Clear();
            loading=true;
            foreach(var b in new[]{clip,next,angle,level})b.ItemsSource=null;
            loading=false;
            Text("Title").Text="Keine passenden Figuren";
            Text("Group").Text=Text("Active").Text=Text("Time").Text="";
            Btn("Cut").Visibility=Visibility.Collapsed;
            foreach(var b in new[]{"Prev","Forward","Play","Plus","Minus"})Btn(b).IsEnabled=false;
            seek.IsEnabled=surface.IsEnabled=false;
            draft.IsEnabled=!String.IsNullOrEmpty(draft.Text);
            History();UpdateTarget();
        }
        void Filter() {
            loading=true;
            Text("Placeholder").Visibility=Show(search.Text.Length==0);
            string term=Normal(search.Text.Trim());
            library.Items.Clear();
            foreach(var f in catalog.All) {
                if(filter.SelectedIndex==1&&!f.CompanyMember || filter.SelectedIndex==2&&!f.RepairStages ||
                    filter.SelectedIndex>2&&f.Group!=(string)filter.SelectedItem)continue;
                if(!Normal(f.Name+" "+f.Group).Contains(term))continue;
                if(!thumbs.ContainsKey(f.Id))thumbs[f.Id]=pics.Cell(f.Get(1,0).First().Value[0]);
                var row=new DockPanel();
                row.Children.Add(Thumbnail(thumbs[f.Id],44));
                var label=new StackPanel{Margin=new Thickness(9,0,0,0),VerticalAlignment=VerticalAlignment.Center};
                label.Children.Add(new TextBlock{Text=f.Name,Foreground=Brushes.White,FontSize=13,FontWeight=FontWeights.SemiBold,TextTrimming=TextTrimming.CharacterEllipsis});
                label.Children.Add(new TextBlock{Text=f.Group,Foreground=Subtle,FontSize=11});
                row.Children.Add(label);
                var item=new ListBoxItem{Tag=f,Content=row,ToolTip=f.Name+" · "+f.Clips.Count+" Animationen"};
                library.Items.Add(item);
                if(current==f)item.IsSelected=true;
            }
            Text("Count").Text=library.Items.Count+(library.Items.Count==1?" Eintrag":" Einträge");
            loading=false;
            if(library.Items.Count==0){Empty();return;}
            if(library.SelectedIndex<0 && library.Items.Count>0)library.SelectedIndex=0;
        }
        void Select(Figure f,Note saved=null) {
            loading=true;
            current=f;
            CheckArt(f);
            Text("Title").Text=f.Name;
            Text("Group").Text=f.Group.ToUpperInvariant();
            foreach(var b in new[]{"Prev","Forward","Plus","Minus"})Btn(b).IsEnabled=true;
            seek.IsEnabled=surface.IsEnabled=draft.IsEnabled=true;
            level.Width=f.RepairStages?185:107;
            Set(level,f.Ranks.Select(f.RankName),saved==null?0:Array.IndexOf(f.Ranks,saved.Level));
            Set(angle,f.Angles,saved==null?0:saved.Direction);
            level.IsEnabled=f.Levels>1;angle.IsEnabled=f.Directions>1;
            Options(saved==null?null:saved.Clip,saved==null?null:saved.Next);
            if(saved!=null&&current!=null){
                bool after=saved.Next!=null&&saved.Position>=saved.Cut;
                int local=saved.Position-(after?saved.Cut:0);
                bool same=after?saved.Next==second:saved.Clip==first;
                int length=after?frames.Count-split:split;
                Jump(same?(after?split:0)+Math.Min(local,length-1):0);
                if(same&&local<length&&saved.Level==Rank){pinX=saved.PinX;pinY=saved.PinY;}
                if(!sessionsOpen||anchored==null)scope.SelectedIndex=0;
                Layout();UpdateTarget();
            }
            History();
        }
        int Rank {get{return current.Ranks[level.SelectedIndex];}}
        void ChangeView() {
            bool running=playing,after=at>=split;
            int local=at-(after?split:0);
            double savedZoom=zoom,phase=elapsed/frames[at].Ms;
            string active=after?second:first;
            Options(first,second);
            if(current==null)return;
            if(active==(after?second:first)) {
                int start=after?split:0,length=after?frames.Count-split:split;
                zoom=savedZoom;
                Display(start+Math.Min(local,length-1));
                elapsed=phase*frames[at].Ms;
            }
            Play(running);
        }
        void Options(string preferred,string follow) {
            loading=true;
            var names=current.Get(level.SelectedIndex+1,angle.SelectedIndex).Keys.ToList();
            Set(clip,names,preferred==null&&names[0]=="Grundpose"?1:names.IndexOf(preferred));
            Set(next,new[]{"Ohne Folgeclip"}.Concat(names),names.IndexOf(follow)+1);
            loading=false;
            LoadClips();
        }
        void LoadClips() {
            try {ReadClips();}
            catch(Exception ex) {
                Empty();SyncError(ex);
                if(applying)throw;
            }
        }
        void ReadClips() {
            var source=current.Get(level.SelectedIndex+1,angle.SelectedIndex);
            first=(string)clip.SelectedItem;
            second=next.SelectedIndex>0?(string)next.SelectedItem:null;
            frames.Clear();frames.AddRange(source[first]);split=frames.Count;
            if(second!=null)frames.AddRange(source[second]);
            Btn("Cut").Visibility=Show(second!=null);
            Btn("Play").IsEnabled=frames.Count>1;
            images.Clear(); cells.Clear();activeBounds=Rect.Empty;
            var row=UI<StackPanel>("Frames");
            row.Children.Clear();
            for(int i=0;i<frames.Count;i++) {
                int position=i;
                var frame=frames[i];var bmp=pics.Cell(frame);images.Add(bmp);
                IncludeInk(ref activeBounds,frame,bmp);
                var p=new StackPanel();p.Children.Add(Thumbnail(bmp,45));
                p.Children.Add(new TextBlock{Text=(i<split?i+1:i-split+1).ToString("00"),HorizontalAlignment=HorizontalAlignment.Center,
                    FontFamily=new FontFamily("Consolas"),FontSize=11,Foreground=i==split?Gold:Subtle});
                var b=new Button{Content=p,Padding=new Thickness(5,3,5,4),Margin=new Thickness(i==split?14:0,0,4,0),
                    Background=Plain,ToolTip=(i<split?first:second)+" · "+frame.Ms+" ms",Focusable=false};
                b.Click+=(s,e)=>Jump(position);
                row.Children.Add(b);cells.Add(b);
            }
            UpdateComparison();
            updating=true;seek.Maximum=frames.Count-1;updating=false;
            UI<ScrollViewer>("Film").ScrollToHome();
            pinX=pinY=-1;at=-1;zoom=0;elapsed=0;
            Display(0);Play(frames.Count>1);
        }
        static void IncludeInk(ref Rect area,Frame f,BitmapSource image) {
            var ink=Pictures.Ink(image);
            if(!ink.IsEmpty)area.Union(new Rect(ink.X-f.X,ink.Y-f.Y,ink.Width,ink.Height));
        }
        void ToggleComparison(object sender,RoutedEventArgs e) {
            try {UpdateComparison();Layout();}
            catch(Exception ex) {compare.IsChecked=false;SyncError(ex);}
        }
        void UpdateComparison() {
            reference.Clear();referenceImages.Clear();referenceSprite.Source=null;
            bounds=activeBounds;
            bool staged=current!=null&&current.RepairStages;
            UI<DockPanel>("ReviewTools").Visibility=Show(staged);
            var source=staged&&Rank!=4?current.Get(4,angle.SelectedIndex):null;
            compare.IsEnabled=source!=null&&source.ContainsKey(first)&&(second==null||source.ContainsKey(second));
            if(compare.IsEnabled&&compare.IsChecked==true) {
                AddReference(source[first],split);
                if(second!=null)AddReference(source[second],frames.Count-split);
            }
            if(bounds.IsEmpty)bounds=new Rect(-32,-32,64,64);
            UI<ColumnDefinition>("ReferenceColumn").Width=reference.Count==0?new GridLength(0):new GridLength(1,GridUnitType.Star);
            UI<Border>("ReferencePane").Visibility=Show(reference.Count>0);
        }
        void AddReference(Frame[] take,int count) {
            // Sync A and B independently, even when one rank has only a still.
            var bitmaps=take.Select(pics.Cell).ToArray();
            for(int i=0;i<count;i++) {
                int j=i*take.Length/count;
                reference.Add(take[j]);referenceImages.Add(bitmaps[j]);
                IncludeInk(ref bounds,take[j],bitmaps[j]);
            }
        }
    }
}
