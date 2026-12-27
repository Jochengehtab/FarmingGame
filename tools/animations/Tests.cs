using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Threading;

namespace Morgenhain {
    static class Tests {
        static void Check(bool success,string text){if(!success)throw new Exception(text);}
        static void Click(Studio app,string id){app.UI<Button>(id).RaiseEvent(new RoutedEventArgs(Button.ClickEvent));}
        static void Act(Studio app) {
            app.View.Dispatcher.Invoke(DispatcherPriority.Background,new Action(()=>{}));
            app.View.UpdateLayout();
        }
        static void CheckImages(Catalog c) {
            int clips=0,frames=0;
            var pictures=new Pictures(c);
            var positions=new Dictionary<string,HashSet<Int32Rect>>();
            foreach(var figure in c.All) for(int l=1;l<=figure.Levels;l++)for(int d=0;d<figure.Directions;d++){
                var takes=figure.Get(l,d);
                Check(takes.Keys.SequenceEqual(figure.Clips),figure.Id);
                foreach(var pair in takes){
                    clips++;
                    Check(pair.Value.Length>0,figure.Name);
                    foreach(var f in pair.Value) {
                        Check(f.Ms>0,figure.Id);
                        if(!positions.ContainsKey(f.Sheet))positions[f.Sheet]=new HashSet<Int32Rect>();
                        positions[f.Sheet].Add(f.Rect); frames++;
                    }
                }
            }
            int transparent=0;
            foreach(var pair in positions) {
                var img=pictures.Sheet(pair.Key);int empty=0;
                foreach(var r in pair.Value){
                    Check(r.X>=0&&r.Y>=0&&r.X+r.Width<=img.PixelWidth&&r.Y+r.Height<=img.PixelHeight,pair.Key+" "+r);
                    byte[] pixels=new byte[r.Width*r.Height*4];img.CopyPixels(r,pixels,r.Width*4,0);
                    bool visible=false;
                    for(int i=3;i<pixels.Length;i+=4)if(pixels[i]!=0){visible=true;break;}
                    if(!visible){empty++;transparent++;}
                }
                if(empty>0) Console.WriteLine("{0}: {1} transparent cells",pair.Key,empty);
                Check(empty==0||pair.Key=="roster_volley"||pair.Key.StartsWith("collapse_")||
                    pair.Key=="village_hall_impact"||pair.Key=="village_hut_smoke",pair.Key);
            }
            Console.WriteLine("{0} entries, {1} variants, {2} frames, {3} sheets, {4} transparent effect cells",c.All.Count,clips,frames,positions.Count,transparent);
        }
        static void Screen(Window w,string file) {
            var path=Environment.GetEnvironmentVariable("MORGENHAIN_STUDIO_TEST");
            if(path==null)return;
            var img=new RenderTargetBitmap((int)w.ActualWidth,(int)w.ActualHeight,96,96,PixelFormats.Pbgra32);
            img.Render(w);
            var enc=new PngBitmapEncoder();enc.Frames.Add(BitmapFrame.Create(img));
            using(var output=File.Create(Path.Combine(path,file)))enc.Save(output);
        }

        [STAThread]
        public static int Main(string[] args) {
            // Executed as an isolated stand-in. No real chat or credentials required.
            if(args.Length>0&&args[0]=="queue") {
                if(args.Length!=6||args[1]!="--thread"||args[3]!="--resume"||args[4]!="--message")return 2;
                File.WriteAllText("received.txt",args[2]+"\n"+args[5]);return 0;
            }
            string tmp=Path.Combine(Path.GetTempPath(),Guid.NewGuid().ToString());
            Directory.CreateDirectory(tmp);
            try {
                var c=new Catalog(args[0]);
                var application=new Application();
                System.Threading.SynchronizationContext.SetSynchronizationContext(new DispatcherSynchronizationContext(Dispatcher.CurrentDispatcher));
                string exe=Path.Combine(tmp,"codex.exe");
                File.Copy(typeof(Tests).Assembly.Location,exe);
                string id=Guid.NewGuid().ToString();
                var chat=Chat.Open(tmp,c.Root,new[]{"--bind",id,exe});
                var book=new Notebook(Path.Combine(tmp,"notes"));
                Check(Chat.Open(tmp,c.Root,new string[0]).Thread==id,"binding");
                var ui=new Studio(c,chat,book);
                var w=ui.View;
                w.ShowInTaskbar=false;w.WindowStartupLocation=WindowStartupLocation.Manual;w.Left=-9000;w.ShowActivated=false;
                w.Show();Act(ui);Screen(w,"start.png");
                var list=ui.UI<ListBox>("Library");
                Check(list.Items.Count==c.All.Count,"library");
                ui.UI<ComboBox>("Filter").SelectedIndex=1;
                Check(list.Items.Count==40,"companies");
                ui.UI<TextBox>("Search").Text="spulenhirsch";
                Check(list.Items.Count==1,"search");
                ui.UI<ComboBox>("Level").SelectedIndex=2;
                ui.UI<ComboBox>("Angle").SelectedIndex=1;
                ui.UI<ComboBox>("Next").SelectedIndex=2;
                Click(ui,"Cut");Click(ui,"Forward");Act(ui);
                var note=ui.Capture("Test");
                Check(note.Position==8&&note.Direction==1&&note.Level==3&&note.Name=="Spulenhirsch"&&note.Next=="Laufen","clip switch");
                Click(ui,"Refresh");
                Check(ui.Capture("Test").Context==note.Context,"asset reload");
                string message="Äpfel & Tee \"Zweig\" \\Test\\\nZweite Zeile & <alles> 💐\\";
                ui.UI<TextBox>("Draft").Text=message;
                Act(ui);Screen(w,"detail.png");Click(ui,"Forward");
                Click(ui,"Send");Click(ui,"Send");
                var start=DateTime.UtcNow;
                while(book.Notes.First().Status=="Versand läuft" && (DateTime.UtcNow-start).TotalSeconds<10){Act(ui);System.Threading.Thread.Sleep(10);}
                Check(book.Notes.Count==1&&book.Notes[0].Status=="In Codex eingereiht","queue");
                Check(File.ReadAllText(Path.Combine(tmp,"received.txt"))==id+"\n"+book.Notes.First().Prompt() && book.Notes.First().Context==note.Context && book.Notes.First().Message==message,"literal message");
                Check(new Notebook(book.DirectoryPath).Notes.Single().Message==message,"saved");
                ui.UI<TextBox>("Search").Clear();
                ui.UI<ComboBox>("Filter").SelectedIndex=0;
                list.SelectedIndex=0;Act(ui);
                ui.UI<CheckBox>("ShowAll").IsChecked=true;
                ui.UI<CheckBox>("ShowAll").RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
                var card=(Button)ui.UI<StackPanel>("History").Children[0];
                card.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));Act(ui);
                Check(ui.Capture(message).Context==note.Context,"jump back");
                w.Width=w.MinWidth;w.Height=w.MinHeight;Act(ui);Screen(w,"history.png");
                var failed=new Note{Id=Guid.NewGuid().ToString(),Thread=id,Context="Test",Created=DateTime.UtcNow.ToString("O"),Status="Versand läuft"};
                book.Store(failed);
                Check(new Notebook(book.DirectoryPath).Notes.Any(n=>n.Status=="Status unklar"),"retry safety");
                chat.Exe=Path.Combine(tmp,"missing.exe");
                ui.UI<TextBox>("Draft").Text="Fehlerfall";
                Click(ui,"Send");
                start=DateTime.UtcNow;
                while(book.Notes.First().Status=="Versand läuft" && (DateTime.UtcNow-start).TotalSeconds<10){Act(ui);System.Threading.Thread.Sleep(10);}
                Check(book.Notes[0].Status=="Nicht versandt","failed send");
                chat.Exe=exe;
                var retry=(Button)ui.UI<StackPanel>("History").Children[1];
                retry.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
                while(book.Notes.First().Status=="Versand läuft" && (DateTime.UtcNow-start).TotalSeconds<10){Act(ui);System.Threading.Thread.Sleep(10);}
                Check(book.Notes[0].Status=="In Codex eingereiht"&&book.Notes.Count==3,"retry");
                w.Close();
                Console.WriteLine("OK UI, filtering, transition, queue arguments, persistence, history");
                CheckImages(c);
                return 0;
            }catch(Exception e){Console.Error.WriteLine(e);return 1;}
            finally {
                if(Path.GetDirectoryName(Path.GetFullPath(tmp))==Path.GetTempPath().TrimEnd(Path.DirectorySeparatorChar))
                    Directory.Delete(tmp,true);
            }
        }
    }
}
