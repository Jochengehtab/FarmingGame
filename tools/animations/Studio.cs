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
            if(!playing)return;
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
        void Step(int n) {Jump((at+n+frames.Count)%frames.Count);}
        void Jump(int i) {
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
            string label=current.Name+" · Stufe "+(level.SelectedIndex+1);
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
            if(anchored!=null)anchored=Capture(draft.Text);
            UpdateTarget();
        }
        void UpdateTarget() {
            string target=Description();
            if(anchored!=null){
                string old=anchored.Context.Split(new[]{"\nassets/"},StringSplitOptions.None)[0];
                if(old!=target)target="Angeheftet · "+old;
            }
            Text("Target").Text=target;
        }
        public Note Capture(string text) {
            Frame frame=frames[at];
            string context=Description();
            if(scope.SelectedIndex==0)
                context+="\nassets/"+frame.Sheet+".png · Ausschnitt "+frame.Rect.X+","+frame.Rect.Y+" ("+
                    frame.Rect.Width+"×"+frame.Rect.Height+")"+(frame.Mirror?" · gespiegelt":"");
            return new Note{Id=Guid.NewGuid().ToString(),Thread=chat.Thread,Figure=current.Id,Name=current.Name,
                Created=DateTime.UtcNow.ToString("O"),Level=level.SelectedIndex+1,Direction=angle.SelectedIndex,
                Message=text.Trim(),Clip=first,Next=second,Position=at,Cut=split,PinX=pinX,PinY=pinY,Context=context};
        }
        void Submit() {
            if(sending||String.IsNullOrWhiteSpace(draft.Text))return;
            Play(false);
            var comment=anchored??Capture(draft.Text);
            comment.Message=draft.Text.Trim();
            comment.Created=DateTime.UtcNow.ToString("O");
            Dispatch(comment,true);
        }
        async void Dispatch(Note note,bool fresh) {
            if(sending)return;
            sending=true;send.IsEnabled=false;
            try {
                note.Status=chat.Thread==null?"Lokal":"Versand läuft";
                book.Store(note);
                if(fresh)draft.Clear();
                Text("Status").Text=note.Status;
                History();
                if(chat.Thread==null)return;
                try {
                    note.Detail=await Task.Run(()=>chat.Enqueue(note));
                    note.Status="In Codex eingereiht";
                    Text("Status").Text=note.Detail.IndexOf("warn",StringComparison.OrdinalIgnoreCase)>=0?
                        "Eingereiht. Chat gegebenenfalls öffnen.":"An Codex übergeben. Die Bearbeitung kann etwas dauern.";
                } catch(Exception ex) {
                    note.Status=ex is TimeoutException?"Status unklar":"Nicht versandt";
                    note.Detail=ex.Message;
                    Text("Status").Text="Lokal gesichert. Details und erneuter Versand im Verlauf.";
                }
                book.Store(note);
            } catch(Exception ex) {
                Text("Status").Text="Fehler beim Speichern. "+ex.Message;
            } finally {
                sending=false;send.IsEnabled=!String.IsNullOrWhiteSpace(draft.Text);History();
            }
        }
        void OpenNote(Note note) {
            var f=catalog.All.FirstOrDefault(x=>x.Id==note.Figure);
            if(f==null || !DiscardDraft())return;
            draft.Clear();
            search.Clear(); filter.SelectedIndex=0;
            var row=library.Items.Cast<ListBoxItem>().First(b=>b.Tag==f);
            loading=true;library.SelectedItem=row;loading=false;library.ScrollIntoView(row);
            Select(f,note);
        }
        void History() {
            var panel=UI<StackPanel>("History");panel.Children.Clear();
            foreach(Note n in book.Notes.Where(n=>n.Figure==current.Id||UI<CheckBox>("ShowAll").IsChecked==true)) {
                Note note=n;
                var stack=new StackPanel();
                var meta=new TextBlock{Text=n.Context.Split('\n')[0],FontWeight=FontWeights.SemiBold,Foreground=Gold,FontSize=12,TextWrapping=TextWrapping.Wrap};
                stack.Children.Add(meta);
                var parts=n.Context.Split('\n');
                if(parts.Length>1)stack.Children.Add(new TextBlock{Text=parts[1],Foreground=Subtle,FontSize=12,TextWrapping=TextWrapping.Wrap});
                stack.Children.Add(new TextBlock{Text=n.Message,Margin=new Thickness(0,5,0,6),Foreground=Brushes.White,TextWrapping=TextWrapping.Wrap});
                stack.Children.Add(new TextBlock{Text=DateTime.Parse(n.Created).ToLocalTime().ToString("dd.MM. HH:mm")+" · "+n.Status,Foreground=Subtle,FontSize=11});
                var card=new Button{Content=stack,Background=Plain,HorizontalContentAlignment=HorizontalAlignment.Stretch,ToolTip="Zur Stelle springen",Margin=new Thickness(0,0,4,8)};
                card.Click+=(s,e)=>OpenNote(note);
                panel.Children.Add(card);
                if((n.Status=="Nicht versandt"||n.Status=="Status unklar")&&n.Thread==chat.Thread){
                    var retry=new Button{Content="Erneut senden",ToolTip=n.Detail,IsEnabled=!sending,Margin=new Thickness(0,0,4,12)};
                    retry.Click+=(s,e)=>{
                        if(note.Status!="Status unklar" || MessageBox.Show(View,"Möglicherweise wurde der Kommentar bereits übergeben. Erneut senden?","Versand prüfen",MessageBoxButton.YesNo)==MessageBoxResult.Yes)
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
                var studio=new Studio(new Catalog(root),chat,notes);
                app.Run(studio.View);
            } catch(Exception ex){MessageBox.Show(ex.Message,"Animationsstudio",MessageBoxButton.OK,MessageBoxImage.Error);}
        }
    }
}
