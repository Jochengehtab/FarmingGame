using System;
using System.IO;
using System.Linq;
using System.Collections.Generic;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using System.Diagnostics;
namespace Morgenhain {
    sealed partial class Studio {

        void Tick() {
            if(!playing||frames.Count==0)return;
            elapsed+=watch.Elapsed.TotalMilliseconds*rates[Math.Max(0,speed.SelectedIndex)];watch.Restart();
            int pos=at;
            while(elapsed>=frames[pos].Ms) {
                elapsed-=frames[pos].Ms;
                pos=(pos+1)%frames.Count;
            }
            if(pos!=at)Display(pos);
        }
        void Play(bool start) {
            playing=start&&frames.Count>1;
            Btn("Play").Content=playing?"Pause":"Start";
            watch.Restart();
            if(playing)ClearPin();
        }
        void Step(int n) {if(frames.Count>0)Jump((at+n+frames.Count)%frames.Count);}
        void Jump(int i) {
            if(frames.Count==0)return;
            Play(false);elapsed=0;
            Display(Math.Min(frames.Count-1,Math.Max(0,i)));
        }
        void Display(int i) {
            if(at>=0)cells[at].Background=Plain;
            if(at!=i)pinX=pinY=-1;
            at=i;cells[i].Background=Accent;
            updating=true;seek.Value=i;updating=false;
            sprite.Source=images[i];
            Text("Active").Text=(second==null?"":i<split?"A   ":"B   ")+(i<split?first:second);
            Text("Time").Text=String.Format("{0:00} / {1:00}   {2:0.00} s",i+1,frames.Count,frames.Take(i).Sum(f=>f.Ms)/1000.0);
            var film=UI<ScrollViewer>("Film");
            double x=i*59+(i>=split?14:0);
            if(x<film.HorizontalOffset||x+57>film.HorizontalOffset+film.ViewportWidth)
                film.ScrollToHorizontalOffset(Math.Max(0,x-film.ViewportWidth*.35));
            Layout();UpdateTarget();
        }
        double FitScale() {
            double scale=Math.Min((surface.ActualWidth-48)/bounds.Width,(surface.ActualHeight-46)/bounds.Height);
            return Math.Min(14,Math.Max(.25,scale<1?scale:Math.Floor(scale)));
        }
        void Zoom(int delta) {
            zoom=Math.Min(24,Math.Max(1,(zoom==0?FitScale():zoom)+delta));
            Layout();
        }
        void Layout() {
            if(at<0||at>=frames.Count||surface.ActualWidth<=0)return;
            Frame f=frames[at];double s=zoom==0?FitScale():zoom;
            Btn("Fit").Content=s.ToString("0.#")+"×";
            double x=surface.ActualWidth*.5-(bounds.Left+bounds.Width*.5)*s;
            double y=surface.ActualHeight*.5-(bounds.Top+bounds.Height*.5)*s;
            double left=Math.Round(x-f.X*s),top=Math.Round(y-f.Y*s);
            sprite.Width=f.Rect.Width*s;sprite.Height=f.Rect.Height*s;
            Canvas.SetLeft(sprite,left);Canvas.SetTop(sprite,top);
            Border pin=UI<Border>("Pin");pin.Visibility=Show(pinX>=0);
            Canvas.SetLeft(pin,left+pinX*s-9);Canvas.SetTop(pin,top+pinY*s-9);
        }
        void ClearPin(){pinX=pinY=-1;UI<Border>("Pin").Visibility=Visibility.Collapsed;UpdateTarget();}
        string Description() {
            if(current==null||at<0)return "";
            string label=current.Name+" · Stufe "+Rank;
            if(scope.SelectedIndex==2)return label;
            if(angle.IsEnabled)label+=" · "+angle.SelectedItem;
            label+="\n"+first+(second==null?"":" → "+second);
            if(scope.SelectedIndex==1)return label;
            label+=(second==null?"":at<split?" · A":" · B")+" · Bild "+(at<split?at+1:at-split+1)+"/"+(at<split?split:frames.Count-split);
            if(pinX>=0){
                Frame f=frames[at];
                int x=(int)(pinX*f.Rect.Width);
                label+=" · "+(f.Mirror?f.Rect.Width-1-x:x)+", "+(int)(pinY*f.Rect.Height)+" px im Originalbild";
            }
            return label;
        }
        void Anchor() {
            if(anchored!=null&&current!=null)anchored=Capture(draft.Text);
            UpdateTarget();
        }
        bool Available(Note n) {
            var actor=catalog.All.FirstOrDefault(f=>f.Id==n.Figure);
            if(actor==null||n.Direction<0||n.Direction>=actor.Directions)return false;
            int rank=Array.IndexOf(actor.Ranks,n.Level);
            if(rank<0)return false;
            int raw=actor.Directions==8?Math.Min(n.Direction,8-n.Direction):0;
            var clips=actor.Get(rank+1,raw);
            bool after=n.Next!=null&&n.Position>=n.Cut;
            Frame[] take;
            return n.Clip!=null&&clips.TryGetValue(after?n.Next:n.Clip,out take)&&n.Position-(after?n.Cut:0)<take.Length;
        }
        void UpdateTarget() {
            string target=Description();
            bool ready=current!=null;
            if(anchored!=null){
                string old=anchored.Context.Split(new[]{"\nassets/","\nart/pixelart/"},StringSplitOptions.None)[0];
                if(old!=target)target="Angeheftet · "+old;
                ready=Available(anchored);
                if(!ready)target="Nicht mehr verfügbar · "+old;
            }
            send.IsEnabled=ready&&!String.IsNullOrWhiteSpace(draft.Text);
            Text("Target").Text=target;
        }
        public Note Capture(string text) {
            Frame frame=frames[at];
            string context=Description();
            if(scope.SelectedIndex==0)
                context+="\n"+catalog.Relative(frame.Sheet)+" · Ausschnitt "+frame.Rect.X+","+frame.Rect.Y+" ("+
                    frame.Rect.Width+"×"+frame.Rect.Height+")"+(frame.Mirror?" · gespiegelt":"");
            return new Note{Id=Guid.NewGuid().ToString(),Thread=chat.Thread,Figure=current.Id,Name=current.Name,
                Created=DateTime.UtcNow.ToString("O"),Level=Rank,Direction=angle.SelectedIndex,
                Message=text.Trim(),Clip=first,Next=second,Position=at,Cut=split,PinX=pinX,PinY=pinY,Context=context};
        }
        void Submit() {
            if(!send.IsEnabled||String.IsNullOrWhiteSpace(draft.Text))return;
            Play(false);
            var comment=anchored??Capture(draft.Text);
            comment.Message=draft.Text.Trim();
            comment.Created=DateTime.UtcNow.ToString("O");
            Dispatch(comment,true);
        }
        readonly Queue<Note> pending=new Queue<Note>();
        readonly HashSet<string> expanded=new HashSet<string>();
        readonly Stopwatch lastWrite=new Stopwatch();
        Note lastResult;
        internal bool Busy { get {return sending;} }
        void Dispatch(Note note,bool fresh) {
            try {
                note.Status=chat.Thread==null?"Lokal":Note.Queued;
                note.Detail=null;note.Fork=null;
                book.Store(note);
                if(fresh)draft.Clear();
                Text("Status").Text=note.Status;
                if(chat.Thread!=null) {
                    pending.Enqueue(note);
                    if(!sending)ProcessQueue();
                    else Text("Status").Text="In Bearbeitung · "+pending.Count+" weitere in der Warteschlange";
                }
                History();
            } catch(Exception ex) {
                Text("Status").Text="Fehler beim Speichern. "+ex.Message;
            }
        }
        void SaveProgress(Note n,string status,string fork,string detail) {
            // The first successful result is saved before the fork is deleted.
            // Keep the fork for inspection if the new catalog cannot be opened.
            if(status==Note.Updated && n.Status==Note.Working)Reload();
            n.Status=status;n.Fork=fork;n.Detail=detail;
            book.Store(n);
            History();
        }
        void ShowProgress(Note n,string text,bool keep) {
            if(keep) {
                n.AddUpdate(text);
                // Save complete messages only. The final status always flushes the log.
                if(!lastWrite.IsRunning||lastWrite.ElapsedMilliseconds>=1000) {
                    book.Store(n);
                    lastWrite.Restart();
                }
            }
            var log=n.Updates.AsEnumerable().Reverse().Take(8);
            if(!keep)log=new[]{text}.Concat(log);
            Text("LiveText").Text=String.Join("\n\n",log);
            UI<Border>("Live").Visibility=Visibility.Visible;
        }
        async void ProcessQueue() {
            sending=true;
            try {
                while(pending.Count>0) {
                    var n=pending.Dequeue();
                    lastWrite.Reset();
                    string activeClip=n.Next!=null && n.Position>=n.Cut?n.Next:n.Clip;
                    Text("LiveTitle").Text="Live · "+n.Name+" · "+activeClip;
                    Text("LiveTitle").ToolTip=n.Context+"\n"+n.Message;
                    UI<ScrollViewer>("LiveScroll").ScrollToHome();
                    Text("Status").Text=n.Name+" · Astra arbeitet"+(pending.Count==0?"":" · "+pending.Count+" warten");
                    SaveProgress(n,Note.Working,null,null);
                    try {
                        await Task.Run(()=>chat.Process(n,(status,fork,detail)=>
                            View.Dispatcher.Invoke(()=>SaveProgress(n,status,fork,detail)),
                            question=>View.Dispatcher.Invoke(()=>MessageBox.Show(View,question+"\n\nDiesen Befehl einmal erlauben?",
                                n.Name+" · Codex-Freigabe",MessageBoxButton.YesNo,MessageBoxImage.Question,MessageBoxResult.No)==MessageBoxResult.Yes),
                            (text,keep)=>View.Dispatcher.Invoke(()=>ShowProgress(n,text,keep))));
                    } catch(Exception ex) {
                        SaveProgress(n,ex is TimeoutException?Note.Unknown:Note.Failed,n.Fork,ex.GetBaseException().Message);
                    } finally {
                        UI<Border>("Live").Visibility=Visibility.Collapsed;
                        Text("LiveText").Text="";
                    }
                    Notify(n);
                }
            } catch(Exception ex) {
                Text("Status").Text="Lokaler Fehler. "+ex.Message;
            } finally {sending=false;}
        }
        void Notify(Note n) {
            lastResult=n;
            string label=n.Name+" · "+n.Status;
            bool complete=n.Status==Note.Updated||n.Status==Note.Unchanged;
            if(complete && n.Fork!=null)label+=" · Fork behalten";
            Text("Status").ToolTip=n.Detail;
            Text("Status").Text=label;
            Text("NoticeTitle").Text=label;
            Text("NoticeTitle").Foreground=complete && n.Fork==null?AccentText:Gold;
            Text("NoticeDetail").Text=(n.Detail??"").Replace('\n',' ');
            Btn("NoticeOpen").ToolTip=n.Detail;
            UI<Border>("Notice").Visibility=Visibility.Visible;
        }
        void OpenNote(Note note) {
            var f=catalog.All.FirstOrDefault(x=>x.Id==note.Figure);
            if(f==null||!Available(note)) {Text("Status").Text="Die kommentierte Stelle ist nicht mehr verfügbar.";return;}
            if(!DiscardDraft())return;
            draft.Clear();
            search.Clear(); filter.SelectedIndex=0;
            var row=library.Items.Cast<ListBoxItem>().First(b=>b.Tag==f);
            loading=true;library.SelectedItem=row;loading=false;library.ScrollIntoView(row);
            Select(f,note);
        }
        void History() {
            var panel=UI<StackPanel>("History");panel.Children.Clear();
            foreach(Note n in book.Notes.Where(n=>current==null||n.Figure==current.Id||UI<CheckBox>("ShowAll").IsChecked==true)) {
                Note note=n;
                var stack=new StackPanel();
                var meta=new TextBlock{Text=n.Context.Split('\n')[0],FontWeight=FontWeights.SemiBold,Foreground=Gold,FontSize=12,TextWrapping=TextWrapping.Wrap};
                stack.Children.Add(meta);
                var parts=n.Context.Split('\n');
                if(parts.Length>1)stack.Children.Add(new TextBlock{Text=parts[1],Foreground=Subtle,FontSize=12,TextWrapping=TextWrapping.Wrap});
                stack.Children.Add(new TextBlock{Text=n.Message,Margin=new Thickness(0,5,0,6),Foreground=Brushes.White,TextWrapping=TextWrapping.Wrap});
                stack.Children.Add(new TextBlock{Text=DateTime.Parse(n.Created).ToLocalTime().ToString("dd.MM. HH:mm")+" · "+n.Status,Foreground=n.Status==Note.Updated?AccentText:Subtle,FontSize=11});
                if(!String.IsNullOrWhiteSpace(n.Detail)&&n.Status!="In Codex eingereiht")
                    stack.Children.Add(new TextBlock{Text=n.Detail,TextWrapping=TextWrapping.Wrap,Margin=new Thickness(0,4,0,0),Foreground=Subtle,FontSize=12});
                if(n.Fork!=null)
                    stack.Children.Add(new TextBlock{Text="Fork · "+n.Fork,TextWrapping=TextWrapping.Wrap,Foreground=Gold,FontSize=11});
                var card=new Button{Content=stack,Background=Plain,HorizontalContentAlignment=HorizontalAlignment.Stretch,ToolTip="Zur Stelle springen",Margin=new Thickness(0,0,4,8)};
                card.Click+=(s,e)=>OpenNote(note);
                panel.Children.Add(card);
                if(n.Updates.Count>0 && n.Status!=Note.Working) {
                    var details=new Expander {
                        Header=n.Updates.Count+(n.Updates.Count==1?" Zwischenmeldung":" Zwischenmeldungen"),
                        Foreground=AccentText,FontSize=12,Margin=new Thickness(4,0,4,10),IsExpanded=expanded.Contains(n.Id),
                        Content=new TextBlock { Text=String.Join("\n\n",n.Updates),TextWrapping=TextWrapping.Wrap,
                            Foreground=Brushes.White,Margin=new Thickness(4,6,4,4) }
                    };
                    details.Expanded+=(s,e)=>expanded.Add(note.Id);
                    details.Collapsed+=(s,e)=>expanded.Remove(note.Id);
                    panel.Children.Add(details);
                }
                if((n.Status=="Nicht versandt"||n.Status==Note.Failed||n.Status==Note.Unknown)&&n.Thread==chat.Thread){
                    var retry=new Button{Content="Erneut senden",ToolTip=n.Detail,Margin=new Thickness(0,0,4,12)};
                    retry.Click+=(s,e)=>{
                        if((note.Status!=Note.Unknown && note.Fork==null) || MessageBox.Show(View,"Es kann schon Änderungen geben. In einem neuen Fork erneut bearbeiten?","Versand prüfen",MessageBoxButton.YesNo)==MessageBoxResult.Yes)
                            Dispatch(note,false);
                    };panel.Children.Add(retry);
                }
            }
            if(panel.Children.Count==0)panel.Children.Add(new TextBlock{Text="Noch keine Kommentare.",Foreground=Subtle,TextWrapping=TextWrapping.Wrap});
        }
        [STAThread]
        public static void Main(string[] args) {
            try {
                var app=new Application();
                string root=Path.GetFullPath(Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"../.."));
                var dir=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"Morgenhain","Animationen");
                Directory.CreateDirectory(dir);
                var chat=Chat.Open(dir,root,args);
                if(args.Length==3&&args[0]=="--bind")return;
                var notes=new Notebook(Path.Combine(dir,chat.Thread??"offline"));
                Studio studio;
                try {studio=new Studio(new Catalog(root),chat,notes);}
                catch(Exception ex) {
                    // An export can be in flight at startup as well as during playback.
                    studio=new Studio(new Catalog(root,true),chat,notes);
                    studio.SyncError(ex);
                }
                app.Run(studio.View);
            } catch(Exception ex){MessageBox.Show(ex.Message,"Animationsstudio",MessageBoxButton.OK,MessageBoxImage.Error);}
        }
    }
}
